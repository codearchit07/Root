#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_sema.h"
#include "gs_borrow_check.h"
#include "gs_borrow_tracker.h"
#include "gs_ast_walk.h"

namespace gsborrow {
namespace {

struct Var {
    int  id{0};
    bool isObj{false};
    bool isRef{false};           // local reference: `mut &int h = mut &p.Health;`
    int  store{0};               // storage object of a value-typed variable
    std::set<int> objs;          // objects an object-typed variable may refer to
    vector<Loc> refLocs;         // places a reference variable is bound to
};

class Checker {
    Tracker tr_;
    vector<Diagnostic>& out_;
    const unordered_set<string>& structs_;
    vector<unordered_map<string, Var>> scopes_;
    vector<int> scopeIds_;
    std::set<int> immObjs_;      // objects reachable only through immutable parameters
    std::map<int, string> immName_;
    int thisObj_{0}, nextVar_{0};
    string unit_;

    static string stripNull(string t) { while (!t.empty() && t.back() == '?') t.pop_back(); return t; }
    bool objType(string t) const {
        t = stripNull(t);
        if (t.empty() || t == "var" || t == "auto") return true;
        if (t.size() > 2 && t.compare(t.size() - 2, 2, "[]") == 0) return true;
        static const unordered_set<string> prim = {"int","int8","int16","int32","int64","uint","uint8","uint16","uint32","uint64",
            "long","short","byte","float","float32","float64","double","bool","boolean","char","String","string","CString","void"};
        if (prim.count(t) || structs_.count(t)) return false;
        return true;
    }
    static bool looksValue(const Expr* e) {
        return dynamic_cast<const NumExpr*>(e) || dynamic_cast<const StrExpr*>(e) || dynamic_cast<const BoolExpr*>(e)
            || dynamic_cast<const BinaryExpr*>(e) || dynamic_cast<const UnaryExpr*>(e) || dynamic_cast<const StructLitExpr*>(e);
    }
    Var* lookup(const string& n) {
        for (int i = (int)scopes_.size() - 1; i >= 0; --i) { auto it = scopes_[i].find(n); if (it != scopes_[i].end()) return &it->second; }
        return nullptr;
    }
    Var& declare(const string& name, bool isObj) {
        Var v; v.id = ++nextVar_; v.isObj = isObj;
        if (isObj) v.objs.insert(tr_.fresh()); else v.store = tr_.fresh();
        return scopes_.back()[name] = v;
    }
    void err(int line, int col, int span, const char* code, const string& msg, const string& hint = "") {
        Diagnostic d{DiagLevel::Error, line, msg}; d.code = code; d.col = col; d.spanLen = span; d.hint = hint;
        out_.push_back(std::move(d));
    }
    static string text(const Expr* e) {
        if (auto* v = dynamic_cast<const VarExpr*>(e)) return v->name;
        if (dynamic_cast<const ThisExpr*>(e)) return "this";
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) return text(f->obj.get()) + "." + f->field;
        if (auto* i = dynamic_cast<const IndexExpr*>(e)) {
            if (auto* n = dynamic_cast<const NumExpr*>(i->idx.get())) return text(i->arr.get()) + "[" + std::to_string((long long)n->v) + "]";
            return text(i->arr.get()) + "[" + text(i->idx.get()) + "]";
        }
        return "<expr>";
    }

    // roots (abstract objects) + path of an lvalue-ish expression
    struct RP { vector<int> roots; Path path; int via{-1}; };
    RP rootPath(const Expr* e) {
        RP r;
        if (auto* v = dynamic_cast<const VarExpr*>(e)) {
            Var* var = lookup(v->name);
            if (!var) { r.roots = {thisObj_}; r.path = {v->name}; return r; }       // implicit this.field / static
            if (var->isRef) {
                if (var->refLocs.empty()) { r.roots = {tr_.fresh()}; return r; }
                for (auto& l : var->refLocs) r.roots.push_back(l.obj);
                r.path = var->refLocs[0].path; r.via = var->id; return r;
            }
            if (var->isObj) r.roots.assign(var->objs.begin(), var->objs.end()); else r.roots = {var->store};
            return r;
        }
        if (dynamic_cast<const ThisExpr*>(e)) { r.roots = {thisObj_}; return r; }
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) { r = rootPath(f->obj.get()); r.path.push_back(f->field); return r; }
        if (auto* i = dynamic_cast<const IndexExpr*>(e)) {
            r = rootPath(i->arr.get());
            if (auto* n = dynamic_cast<const NumExpr*>(i->idx.get())) r.path.push_back("[" + std::to_string((long long)n->v) + "]");
            else { string t = text(i->idx.get()); r.path.push_back(t == "<expr>" ? "[*]" : "[" + t + "]"); }   // tracked per index expression
            return r;
        }
        r.roots = {tr_.fresh()};
        return r;
    }
    vector<Loc> locsOf(const Expr* e) {
        RP r = rootPath(e); vector<Loc> out;
        for (int root : r.roots) { Loc l = tr_.norm(root, r.path); l.via = r.via; out.push_back(l); }
        return out;
    }
    std::set<int> objectsOf(const Expr* e) {
        std::set<int> s;
        if (!e || dynamic_cast<const NullExpr*>(e)) return s;
        if (dynamic_cast<const VarExpr*>(e) || dynamic_cast<const ThisExpr*>(e) || dynamic_cast<const FieldExpr*>(e) || dynamic_cast<const IndexExpr*>(e)) {
            RP r = rootPath(e);
            for (int root : r.roots) s.insert(r.path.empty() ? root : tr_.derive(root, r.path));
            if (!r.path.empty()) { for (int root : r.roots) { Loc l = tr_.norm(root, r.path); s.insert(l.path.empty() ? l.obj : tr_.derive(l.obj, l.path)); } }
            return s;
        }
        s.insert(tr_.fresh());
        return s;
    }

    // ---- immutable parameters -------------------------------------------------------------------------------------
    void checkMutation(const Expr* target, int line, int col) {
        const Expr* e = target; bool member = false;
        while (true) {
            if (auto* f = dynamic_cast<const FieldExpr*>(e)) { e = f->obj.get(); member = true; }
            else if (auto* i = dynamic_cast<const IndexExpr*>(e)) { e = i->arr.get(); member = true; }
            else break;
        }
        if (!member) return;
        auto* v = dynamic_cast<const VarExpr*>(e);
        if (!v) return;
        Var* var = lookup(v->name);
        if (!var || !var->isObj) return;
        for (int o : var->objs) if (immObjs_.count(o)) {
            string p = immName_.count(o) ? immName_[o] : v->name;
            err(target->line ? target->line : line, target->col ? target->col : col, (int)text(target).size(), "GS0226",
                "Cannot modify '" + text(target) + "': '" + p + "' is an immutable reference parameter",
                "Objects and arrays are passed by immutable reference. Declare the parameter as 'mut &" + std::string("T ") + p + "' to modify it.");
            return;
        }
    }

    // ---- borrows --------------------------------------------------------------------------------------------------
    void acquire(const AddrOfExpr* a, int scope, int owner) {
        string t = text(a->operand.get());
        int span = (int)t.size() + (a->isMut ? 5 : 1);
        for (auto& loc : locsOf(a->operand.get())) {
            if (a->isMut && immObjs_.count(loc.obj)) {
                err(a->line, a->col, span, "GS0227", "Cannot borrow '" + t + "' as mutable: it belongs to an immutable reference parameter",
                    "Declare the parameter as 'mut &T name' to allow mutable borrows.");
            }
            if (const Borrow* b = tr_.conflict(loc, a->isMut)) {
                string code, msg, hint;
                bool same = b->text == t;
                if (b->isMut && a->isMut) {
                    code = "GS0221";
                    msg = same ? "'" + t + "' is already mutably borrowed; a second 'mut &' borrow of the same object is not allowed"
                               : "'" + t + "' refers to the same memory as '" + b->text + "', which is already mutably borrowed";
                    hint = "An object can have only one mutable borrow at a time. Finish the first borrow (end its block) before taking another, or borrow a different field.";
                } else if (b->isMut) {
                    code = "GS0223";
                    msg = "Cannot borrow '" + t + "' as readonly '&': '" + b->text + "' is already mutably borrowed";
                    hint = "While a 'mut &' borrow is active no other borrow of that memory is allowed.";
                } else {
                    code = "GS0222";
                    msg = "Cannot borrow '" + t + "' as 'mut &': '" + b->text + "' is already borrowed as readonly '&'";
                    hint = "A mutable borrow needs the memory to have no other active borrow.";
                }
                Diagnostic d{DiagLevel::Error, a->line, msg}; d.code = code; d.col = a->col; d.spanLen = span; d.hint = hint;
                d.relLine = b->line; d.relCol = b->col; d.relSpan = b->span;
                d.relLabel = std::string("Already borrowed here (") + (b->isMut ? "'mut &" : "'&") + b->text + "'):";
                d.found = std::string("second ") + (a->isMut ? "'mut &" : "'&") + t + "' while the first borrow is still active";
                out_.push_back(std::move(d));
            }
            Borrow nb; nb.loc = loc; nb.isMut = a->isMut; nb.line = a->line; nb.col = a->col; nb.span = span; nb.text = t; nb.scope = scope; nb.owner = owner;
            tr_.add(std::move(nb));
        }
    }

    // ---- traversal ------------------------------------------------------------------------------------------------
    void pushScope() { scopes_.emplace_back(); scopeIds_.push_back(tr_.newScope()); }
    void popScope() { tr_.release(scopeIds_.back()); scopeIds_.pop_back(); scopes_.pop_back(); }

    void visitCallArgs(vector<unique_ptr<Expr>>& args) {
        int sc = tr_.newScope();
        for (auto& a : args) {
            if (auto* ad = dynamic_cast<AddrOfExpr*>(a.get())) acquire(ad, sc, -1);
            expr(a.get());
        }
        tr_.release(sc);
    }

    void expr(Expr* e) {
        if (!e) return;
        if (auto* c = dynamic_cast<CallExpr*>(e)) { expr(c->callee.get()); visitCallArgs(c->args); return; }
        if (auto* n = dynamic_cast<NewExpr*>(e))  { visitCallArgs(n->args); return; }
        if (auto* n = dynamic_cast<IntrinsicExpr*>(e)) { visitCallArgs(n->args); return; }
        if (auto* a = dynamic_cast<AssignExpr*>(e)) {
            expr(a->val.get()); expr(a->target.get());
            checkMutation(a->target.get(), a->line, a->col);
            if (auto* v = dynamic_cast<VarExpr*>(a->target.get())) {
                Var* var = lookup(v->name);
                if (var && var->isObj && !var->isRef && a->op == TT::Eq) var->objs = objectsOf(a->val.get());   // `p2 = p` : p2 now names p's object
            }
            return;
        }
        if (auto* p = dynamic_cast<PostfixExpr*>(e)) { expr(p->target.get()); checkMutation(p->target.get(), p->line, p->col); return; }
        if (auto* u = dynamic_cast<UnaryExpr*>(e)) {
            expr(u->right.get());
            if (u->op == TT::PlusPlus || u->op == TT::MinusMinus) checkMutation(u->right.get(), u->line, u->col);
            return;
        }
        if (auto* l = dynamic_cast<LambdaExpr*>(e)) {
            pushScope();
            for (auto& p : l->params) declare(p.name, objType(p.typeAnnot));
            if (l->exprBody) expr(l->exprBody.get());
            block(l->blockBody);
            popScope();
            return;
        }
        gsast::children(e, [&](unique_ptr<Expr>& c) { expr(c.get()); }, [&](unique_ptr<Stmt>& s) { stmt(s.get()); });
    }

    void block(vector<unique_ptr<Stmt>>& v) { for (auto& s : v) stmt(s.get()); }

    void refDecl(VarStmt* vs) {
        auto* ad = dynamic_cast<AddrOfExpr*>(vs->init.get());
        if (!ad) {
            err(vs->line, vs->col, (int)vs->name.size(), "GS0231", "Reference '" + vs->name + "' must be bound to a borrow",
                vs->isMutRef ? "Write  mut &" + vs->typeAnnot + " " + vs->name + " = mut &place;" : "Write  &" + vs->typeAnnot + " " + vs->name + " = &place;");
            declare(vs->name, false); return;
        }
        expr(ad->operand.get());
        if (ad->isMut != vs->isMutRef)
            err(ad->line, ad->col, 1, "GS0231", vs->isMutRef ? "'mut &" + vs->typeAnnot + " " + vs->name + "' must be bound with 'mut &', not '&'"
                                                           : "'&" + vs->typeAnnot + " " + vs->name + "' must be bound with '&', not 'mut &'");
        acquire(ad, scopeIds_.back(), nextVar_ + 1);
        Var& v = declare(vs->name, false);
        v.isRef = true; v.refLocs = locsOf(ad->operand.get());
        for (auto& l : v.refLocs) l.via = -1;
    }

    void stmt(Stmt* s) {
        if (!s) return;
        if (auto* vs = dynamic_cast<VarStmt*>(s)) {
            if (vs->isRef) { refDecl(vs); return; }
            expr(vs->init.get());
            bool isObj = objType(vs->typeAnnot);
            if ((vs->typeAnnot.empty() || vs->typeAnnot == "var" || vs->typeAnnot == "auto") && vs->init && looksValue(vs->init.get())) isObj = false;
            Var& v = declare(vs->name, isObj);
            if (isObj && vs->init && vs->hasInit) v.objs = objectsOf(vs->init.get());
            return;
        }
        if (auto* b = dynamic_cast<BlockStmt*>(s)) { pushScope(); block(b->body); popScope(); return; }
        if (auto* f = dynamic_cast<ForStmt*>(s)) { pushScope(); stmt(f->init.get()); expr(f->cond.get()); expr(f->incr.get()); stmt(f->body.get()); popScope(); return; }
        if (auto* f = dynamic_cast<ForRangeStmt*>(s)) { expr(f->start.get()); expr(f->end.get()); expr(f->step.get()); pushScope(); declare(f->var, false); stmt(f->body.get()); popScope(); return; }
        if (auto* f = dynamic_cast<ForEachStmt*>(s)) { expr(f->iterable.get()); pushScope(); declare(f->var, objType(f->varType)); stmt(f->body.get()); popScope(); return; }
        gsast::children(s, [&](unique_ptr<Expr>& c) { expr(c.get()); }, [&](unique_ptr<Stmt>& c) { stmt(c.get()); });
    }

public:
    Checker(vector<Diagnostic>& out, const unordered_set<string>& structs) : out_(out), structs_(structs) {}

    void unit(gsast::Unit& u) {
        if (!u.body) return;
        tr_ = Tracker(); scopes_.clear(); scopeIds_.clear(); immObjs_.clear(); immName_.clear(); nextVar_ = 0;
        unit_ = u.name; thisObj_ = tr_.fresh();
        pushScope();
        if (u.params) for (auto& p : *u.params) {
            bool obj = objType(p.typeAnnot);
            Var& v = declare(p.name, obj);
            if (obj && !p.isMutRef && p.name != "zz_self") { for (int o : v.objs) { immObjs_.insert(o); immName_[o] = p.name; } }     // objects/arrays: immutable reference by default
        }
        if (u.name.size() > 4 && u.name.compare(u.name.size() - 4, 4, ".set") == 0) declare("value", true);
        block(*u.body);
        popScope();
    }
};
} // namespace

void check(const vector<unique_ptr<Stmt>>& stmts, const unordered_set<string>& structNames, vector<Diagnostic>& out) {
    unordered_set<string> structs = structNames;                       // structs declared as `struct X {}` in this unit are value types too
    for (auto& st : stmts) if (auto* cd = dynamic_cast<const ClassDeclStmt*>(st.get())) if (cd->isStruct) structs.insert(cd->name);
    Checker c(out, structs);
    gsast::forEachUnit(const_cast<vector<unique_ptr<Stmt>>&>(stmts), [&](gsast::Unit& u) { c.unit(u); });
}
} // namespace gsborrow
