#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_sema.h"
#include "gs_null_check.h"
#include "gs_ast_walk.h"

namespace gsnull {
namespace {
using KeySet = std::set<string>;

struct Info { string type; bool nullable{false}; };

class Checker {
    vector<Diagnostic>& out_;
    std::map<string, std::map<string, string>> fieldType_, retType_;   // class -> member -> declared type
    vector<unordered_map<string, Info>> scopes_;
    KeySet nn_;                       // places known to be non-null at this point
    string cls_;
    int tryDepth_{0};

    static bool isNullable(const string& t) { return !t.empty() && t.back() == '?'; }
    static string baseType(string t) {
        while (!t.empty() && t.back() == '?') t.pop_back();
        auto lt = t.find('<'); if (lt != string::npos) t = t.substr(0, lt);
        return t;
    }
    const Info* local(const string& n) const {
        for (int i = (int)scopes_.size() - 1; i >= 0; --i) { auto it = scopes_[i].find(n); if (it != scopes_[i].end()) return &it->second; }
        return nullptr;
    }
    void declare(const string& n, const string& type, bool nullable) { scopes_.back()[n] = {type, nullable}; nn_.erase(n); killPrefix(n); }
    void killPrefix(const string& k) { for (auto it = nn_.begin(); it != nn_.end(); ) it = (it->compare(0, k.size() + 1, k + ".") == 0) ? nn_.erase(it) : std::next(it); }

    static string key(const Expr* e) {
        if (auto* v = dynamic_cast<const VarExpr*>(e)) return v->name;
        if (dynamic_cast<const ThisExpr*>(e)) return "this";
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) {
            if (dynamic_cast<const ThisExpr*>(f->obj.get())) return f->field;
            string b = key(f->obj.get()); return b.empty() ? "" : b + "." + f->field;
        }
        return "";
    }
    static string text(const Expr* e) {
        if (auto* c = dynamic_cast<const CallExpr*>(e)) return text(c->callee.get()) + "()";
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) { string k = key(e); return k.empty() ? text(f->obj.get()) + "." + f->field : k; }
        string k = key(e); return k.empty() ? "value" : k;
    }

    // declared class of an expression (empty: unknown)
    string classOf(const Expr* e) {
        if (dynamic_cast<const ThisExpr*>(e)) return cls_;
        if (auto* v = dynamic_cast<const VarExpr*>(e)) {
            if (auto* i = local(v->name)) return baseType(i->type);
            auto it = fieldType_[cls_].find(v->name); return it != fieldType_[cls_].end() ? baseType(it->second) : "";
        }
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) {
            string c = classOf(f->obj.get()); if (c.empty()) return "";
            auto ci = fieldType_.find(c); if (ci == fieldType_.end()) return "";
            auto it = ci->second.find(f->field); return it != ci->second.end() ? baseType(it->second) : "";
        }
        if (auto* n = dynamic_cast<const NewExpr*>(e)) return n->typeName;
        if (auto* c = dynamic_cast<const CallExpr*>(e)) return baseType(callRet(c));
        return "";
    }
    string callRet(const CallExpr* c) {
        string cls, name;
        if (auto* v = dynamic_cast<const VarExpr*>(c->callee.get())) { cls = cls_; name = v->name; }
        else if (auto* f = dynamic_cast<const FieldExpr*>(c->callee.get())) { cls = classOf(f->obj.get()); name = f->field; }
        if (cls.empty()) return "";
        auto ci = retType_.find(cls); if (ci == retType_.end()) return "";
        auto it = ci->second.find(name); return it != ci->second.end() ? it->second : "";
    }

    bool nullable(const Expr* e) {
        if (!e) return false;
        if (dynamic_cast<const NullExpr*>(e)) return true;
        if (auto* v = dynamic_cast<const VarExpr*>(e)) {
            if (nn_.count(v->name)) return false;
            if (auto* i = local(v->name)) return i->nullable;
            auto it = fieldType_[cls_].find(v->name); return it != fieldType_[cls_].end() && isNullable(it->second);
        }
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) {
            if (f->isSafeNav) return false;
            string k = key(e); if (!k.empty() && nn_.count(k)) return false;
            string c = classOf(f->obj.get()); if (c.empty()) return false;
            auto ci = fieldType_.find(c); if (ci == fieldType_.end()) return false;
            auto it = ci->second.find(f->field); return it != ci->second.end() && isNullable(it->second);
        }
        if (auto* c = dynamic_cast<const CallExpr*>(e)) return isNullable(callRet(c));
        if (auto* t = dynamic_cast<const TernaryExpr*>(e)) return nullable(t->thenExpr.get()) || nullable(t->elseExpr.get());
        return false;
    }

    void report(const Expr* recv) {
        if (tryDepth_ > 0) return;                                   // inside try: suppressed
        string t = text(recv);
        Diagnostic d{DiagLevel::Error, recv->line, "'" + t + "' may be null here"};
        d.code = "GS0240"; d.col = recv->col; d.spanLen = (int)t.size();
        d.hint = "Use '" + t + "?.member', '" + t + "!', '" + t + " ?? fallback', or check '" + t + " != null' first (or wrap the access in try).";
        out_.push_back(std::move(d));
    }

    // facts implied by a condition
    void condFacts(const Expr* c, KeySet& whenTrue, KeySet& whenFalse) {
        if (auto* b = dynamic_cast<const BinaryExpr*>(c)) {
            if (b->op == TT::BangEq || b->op == TT::EqEq) {
                const Expr* other = dynamic_cast<const NullExpr*>(b->r.get()) ? b->l.get() : dynamic_cast<const NullExpr*>(b->l.get()) ? b->r.get() : nullptr;
                if (other) { string k = key(other); if (!k.empty()) (b->op == TT::BangEq ? whenTrue : whenFalse).insert(k); }
            } else if (b->op == TT::AndAnd) {
                KeySet t1, f1, t2, f2; condFacts(b->l.get(), t1, f1); condFacts(b->r.get(), t2, f2);
                whenTrue.insert(t1.begin(), t1.end()); whenTrue.insert(t2.begin(), t2.end());
            } else if (b->op == TT::OrOr) {
                KeySet t1, f1, t2, f2; condFacts(b->l.get(), t1, f1); condFacts(b->r.get(), t2, f2);
                whenFalse.insert(f1.begin(), f1.end()); whenFalse.insert(f2.begin(), f2.end());
            }
        } else if (auto* u = dynamic_cast<const UnaryExpr*>(c)) {
            if (u->op == TT::Bang) condFacts(u->right.get(), whenFalse, whenTrue);
        }
    }

    static bool exits(const Stmt* s) {
        if (!s) return false;
        if (dynamic_cast<const ReturnStmt*>(s) || dynamic_cast<const BreakStmt*>(s) || dynamic_cast<const ContinueStmt*>(s)) return true;
        if (auto* b = dynamic_cast<const BlockStmt*>(s)) { for (auto& x : b->body) if (exits(x.get())) return true; return false; }
        if (auto* i = dynamic_cast<const IfStmt*>(s)) return i->else_ && exits(i->then_.get()) && exits(i->else_.get());
        return false;
    }

    // places assigned anywhere inside (so facts about them cannot survive a loop / branch)
    void assigned(Expr* e, KeySet& out) {
        if (!e) return;
        if (auto* a = dynamic_cast<AssignExpr*>(e)) { string k = key(a->target.get()); if (!k.empty()) out.insert(k); }
        gsast::children(e, [&](unique_ptr<Expr>& c) { assigned(c.get(), out); }, [&](unique_ptr<Stmt>& s) { assigned(s.get(), out); });
    }
    void assigned(Stmt* s, KeySet& out) {
        if (!s) return;
        if (auto* v = dynamic_cast<VarStmt*>(s)) out.insert(v->name);
        gsast::children(s, [&](unique_ptr<Expr>& c) { assigned(c.get(), out); }, [&](unique_ptr<Stmt>& c) { assigned(c.get(), out); });
    }
    void kill(const KeySet& ks) { for (auto& k : ks) { nn_.erase(k); killPrefix(k); } }

    void expr(Expr* e) {
        if (!e) return;
        if (auto* b = dynamic_cast<BinaryExpr*>(e); b && (b->op == TT::AndAnd || b->op == TT::OrOr)) {
            expr(b->l.get());
            KeySet t, f; condFacts(b->l.get(), t, f);
            KeySet saved = nn_;
            const KeySet& add = b->op == TT::AndAnd ? t : f; nn_.insert(add.begin(), add.end());
            expr(b->r.get());
            nn_ = saved; return;
        }
        if (auto* t = dynamic_cast<TernaryExpr*>(e)) {
            expr(t->cond.get());
            KeySet tf, ff; condFacts(t->cond.get(), tf, ff); KeySet saved = nn_;
            nn_.insert(tf.begin(), tf.end()); expr(t->thenExpr.get()); nn_ = saved;
            nn_.insert(ff.begin(), ff.end()); expr(t->elseExpr.get()); nn_ = saved; return;
        }
        if (auto* f = dynamic_cast<FieldExpr*>(e)) {
            expr(f->obj.get());
            if (!f->isSafeNav && nullable(f->obj.get())) report(f->obj.get());
            return;
        }
        if (auto* i = dynamic_cast<IndexExpr*>(e)) {
            expr(i->arr.get()); expr(i->idx.get());
            if (nullable(i->arr.get())) report(i->arr.get());
            return;
        }
        if (auto* a = dynamic_cast<AssignExpr*>(e)) {
            expr(a->val.get()); expr(a->target.get());
            string k = key(a->target.get());
            if (!k.empty() && a->op == TT::Eq) { killPrefix(k); if (nullable(a->val.get())) nn_.erase(k); else nn_.insert(k); }
            return;
        }
        if (auto* l = dynamic_cast<LambdaExpr*>(e)) {
            KeySet saved = nn_; scopes_.emplace_back();
            for (auto& p : l->params) declare(p.name, p.typeAnnot, isNullable(p.typeAnnot));
            expr(l->exprBody.get()); for (auto& s : l->blockBody) stmt(s.get());
            scopes_.pop_back(); nn_ = saved; return;
        }
        gsast::children(e, [&](unique_ptr<Expr>& c) { expr(c.get()); }, [&](unique_ptr<Stmt>& s) { stmt(s.get()); });
    }

    void stmt(Stmt* s) {
        if (!s) return;
        if (auto* v = dynamic_cast<VarStmt*>(s)) {
            expr(v->init.get());
            bool isVar = v->typeAnnot.empty() || v->typeAnnot == "var" || v->typeAnnot == "auto";
            bool initNull = !v->init || !v->hasInit || nullable(v->init.get());
            string type = v->typeAnnot;
            if (isVar && v->init) type = classOf(v->init.get());
            bool nul = isVar ? (v->hasInit && v->init && nullable(v->init.get())) : isNullable(v->typeAnnot);
            declare(v->name, type, nul);
            if (nul && !initNull) nn_.insert(v->name);
            return;
        }
        if (auto* b = dynamic_cast<BlockStmt*>(s)) { scopes_.emplace_back(); for (auto& x : b->body) stmt(x.get()); scopes_.pop_back(); return; }
        if (auto* i = dynamic_cast<IfStmt*>(s)) {
            expr(i->cond.get());
            KeySet t, f; condFacts(i->cond.get(), t, f); KeySet base = nn_;
            nn_.insert(t.begin(), t.end()); stmt(i->then_.get()); KeySet afterThen = nn_;
            nn_ = base; nn_.insert(f.begin(), f.end()); if (i->else_) stmt(i->else_.get()); KeySet afterElse = nn_;
            bool te = exits(i->then_.get()), ee = i->else_ && exits(i->else_.get());
            if (te && ee) nn_ = base;
            else if (te) nn_ = afterElse;
            else if (ee) nn_ = afterThen;
            else { KeySet r; for (auto& k : afterThen) if (afterElse.count(k)) r.insert(k); nn_ = r; }
            return;
        }
        if (auto* w = dynamic_cast<WhileStmt*>(s)) {
            KeySet as; assigned(w->body.get(), as); kill(as);
            expr(w->cond.get());
            KeySet t, f; condFacts(w->cond.get(), t, f); KeySet base = nn_;
            nn_.insert(t.begin(), t.end()); stmt(w->body.get()); nn_ = base; return;
        }
        if (auto* f = dynamic_cast<ForStmt*>(s)) {
            scopes_.emplace_back(); stmt(f->init.get());
            KeySet as; assigned(f->body.get(), as); assigned(f->incr.get(), as); kill(as);
            expr(f->cond.get());
            KeySet t, fl; condFacts(f->cond.get(), t, fl); KeySet base = nn_;
            nn_.insert(t.begin(), t.end()); stmt(f->body.get()); expr(f->incr.get()); nn_ = base; scopes_.pop_back(); return;
        }
        if (auto* f = dynamic_cast<ForRangeStmt*>(s)) { expr(f->start.get()); expr(f->end.get()); expr(f->step.get()); scopes_.emplace_back(); declare(f->var, "int", false); stmt(f->body.get()); scopes_.pop_back(); return; }
        if (auto* f = dynamic_cast<ForEachStmt*>(s)) {
            expr(f->iterable.get()); KeySet as; assigned(f->body.get(), as); kill(as);
            scopes_.emplace_back(); declare(f->var, f->varType, isNullable(f->varType)); KeySet base = nn_; stmt(f->body.get()); nn_ = base; scopes_.pop_back(); return;
        }
        gsast::children(s, [&](unique_ptr<Expr>& c) { expr(c.get()); }, [&](unique_ptr<Stmt>& c) { stmt(c.get()); });
    }

public:
    explicit Checker(vector<Diagnostic>& out) : out_(out) {}

    void collect(vector<unique_ptr<Stmt>>& stmts) {
        for (auto& s : stmts) {
            if (auto* c = dynamic_cast<ClassDeclStmt*>(s.get())) {
                for (auto& m : c->members) {
                    if (m.kind == ClassMember::Kind::Field) fieldType_[c->name][m.fieldName] = m.fieldType;
                    else if (m.kind == ClassMember::Kind::Property && m.property) fieldType_[c->name][m.property->name] = m.property->typeName;
                    else if (m.kind == ClassMember::Kind::Method && m.method) retType_[c->name][m.method->name] = m.method->returnType;
                }
            } else if (auto* f = dynamic_cast<FuncStmt*>(s.get())) retType_[""][f->name] = f->returnType;
        }
    }
    void unit(gsast::Unit& u) {
        if (!u.body) return;
        scopes_.clear(); nn_.clear(); cls_ = u.cls; tryDepth_ = 0;
        scopes_.emplace_back();
        if (u.params) for (auto& p : *u.params) declare(p.name, p.typeAnnot, isNullable(p.typeAnnot));
        if (u.name.size() > 4 && u.name.compare(u.name.size() - 4, 4, ".set") == 0) declare("value", "", false);
        for (auto& s : *u.body) stmt(s.get());
    }
};
} // namespace

void check(const vector<unique_ptr<Stmt>>& stmts, vector<Diagnostic>& out) {
    Checker c(out);
    auto& m = const_cast<vector<unique_ptr<Stmt>>&>(stmts);
    c.collect(m);
    gsast::forEachUnit(m, [&](gsast::Unit& u) { c.unit(u); });
}
} // namespace gsnull
