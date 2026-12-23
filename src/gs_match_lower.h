#pragma once
// Lowers `match` (MatchExpr) to plain statements before mono/typer/sema see the program.
//   match s { Ok(v) => e1, Err(x) => e2 }   in   `match ...;`  /  `T r = match ...;`  /  `return match ...;`  /  `r = match ...;`
// becomes   { let m = s; if (m.zz_tag == 0) { let v = m.zz_Ok0; <sink e1> } else { let x = m.zz_Err0; <sink e2> } }
// where the sink is: an expression statement / an assignment to r / a return. Data enums are tagged classes (see the parser).
#include "gs_ast.h"
#include "gs_ast_clone.h"
#include "gs_typeref.h"
#include <set>

class MatchLowerer {
    int counter_{0};
    using Sink = std::function<unique_ptr<Stmt>(unique_ptr<Expr>, int)>;
    [[noreturn]] static void err(int line, const string& m) { throw runtime_error("line " + to_string(line) + ": " + m); }

    template <class T> static unique_ptr<T> mk(int line) { auto p = make_unique<T>(); p->line = line; return p; }
    static unique_ptr<Expr> var(const string& n, int line) { auto v = mk<VarExpr>(line); v->name = n; return v; }
    static unique_ptr<Expr> fld(const string& o, const string& f, int line) { auto e = mk<FieldExpr>(line); e->obj = var(o, line); e->field = f; return e; }

    unique_ptr<Stmt> lowerMatch(const MatchExpr* m, const AstCloner& c, const Sink& sink) {
        int ln = m->line; string tmp = "zz_m" + to_string(counter_++);
        // which enum?
        string en;
        for (auto& a : m->arms) {
            if (a.wildcard) continue;
            string e = a.enumName;
            if (e.empty()) {
                auto it = gsVariantOwners().find(a.variant);
                if (it == gsVariantOwners().end()) err(a.line, "unknown variant '" + a.variant + "' in match");
                if (it->second.size() != 1) err(a.line, "variant '" + a.variant + "' belongs to several enums; write Enum." + a.variant + "(...)");
                e = it->second[0];
            }
            if (!gsDataEnums().count(e)) err(a.line, "'" + e + "' is not a data enum");
            if (en.empty()) en = e; else if (en != e) err(a.line, "match arms mix the enums " + en + " and " + e);
        }
        if (en.empty()) err(ln, "match needs at least one variant pattern");
        const GsDataEnum& de = gsDataEnums()[en];
        std::set<string> covered; bool wild = false;
        for (auto& a : m->arms) {
            if (wild) err(a.line, "unreachable match arm after `_`");
            if (a.wildcard) { wild = true; continue; }
            if (!covered.insert(a.variant).second) err(a.line, "variant '" + a.variant + "' is matched twice");
        }
        if (!wild) {
            for (auto& v : de.variants) if (!covered.count(v.name)) err(ln, "match is not exhaustive: missing " + v.name + " (add an arm or `_`)");
            for (auto& a : m->arms) { bool ok = false; for (auto& v : de.variants) ok |= v.name == a.variant; if (!ok) err(a.line, "'" + en + "' has no variant '" + a.variant + "'"); }
        }
        auto blk = mk<BlockStmt>(ln);
        auto subj = mk<VarStmt>(ln); subj->name = tmp; subj->init = c.expr(m->subject.get()); blk->body.push_back(std::move(subj));
        unique_ptr<Stmt> chain;                                      // built from the last arm backwards
        for (size_t ai = m->arms.size(); ai-- > 0; ) {
            auto& a = m->arms[ai];
            auto body = mk<BlockStmt>(a.line);
            int idx = -1; int payload = 0;
            if (!a.wildcard) {
                for (size_t k = 0; k < de.variants.size(); ++k) if (de.variants[k].name == a.variant) { idx = (int)k; payload = de.variants[k].payload; }
                if ((int)a.binds.size() != payload) err(a.line, "variant '" + a.variant + "' carries " + to_string(payload) + " value(s), the pattern binds " + to_string((int)a.binds.size()));
                for (int k = 0; k < payload; ++k) {
                    if (a.binds[(size_t)k] == "_") continue;
                    auto b = mk<VarStmt>(a.line); b->name = a.binds[(size_t)k]; b->init = fld(tmp, "zz_" + a.variant + to_string(k), a.line);
                    body->body.push_back(std::move(b));
                }
            }
            if (a.isBlock) { auto inner = c.stmts(a.block); for (auto& s : inner) body->body.push_back(std::move(s)); }
            else if (auto* nested = dynamic_cast<const MatchExpr*>(a.value.get())) body->body.push_back(lowerMatch(nested, c, sink));
            else body->body.push_back(sink(c.expr(a.value.get()), a.line));
            bool unconditional = a.wildcard || (!wild && ai + 1 == m->arms.size());     // the last arm of an exhaustive match needs no test
            if (unconditional && !chain) chain = std::move(body);
            else if (a.wildcard) chain = std::move(body);                                // (unreachable by the check above)
            else {
                auto iff = mk<IfStmt>(a.line); auto cond = mk<BinaryExpr>(a.line); cond->op = TT::EqEq; cond->l = fld(tmp, "zz_tag", a.line);
                auto num = mk<NumExpr>(a.line); num->v = idx; cond->r = std::move(num);
                iff->cond = std::move(cond); iff->then_ = std::move(body); iff->else_ = std::move(chain); chain = std::move(iff);
            }
        }
        blk->body.push_back(std::move(chain));
        return blk;
    }

public:
    // Returns a copy of `in` with every match lowered.
    vector<unique_ptr<Stmt>> lower(const vector<unique_ptr<Stmt>>& in) {
        AstCloner cl;
        // `Result.Ok(x)` -> `Ok(x)` (the expected type picks T, E); `Color.Empty` -> `Color.Empty()`
        cl.exprHook = [](const Expr* e, const AstCloner& c) -> unique_ptr<Expr> {
            auto* call = dynamic_cast<const CallExpr*>(e);
            auto* f = dynamic_cast<const FieldExpr*>(call ? call->callee.get() : e);
            auto* o = f ? dynamic_cast<const VarExpr*>(f->obj.get()) : nullptr;
            if (!o) return nullptr;
            auto it = gsDataEnums().find(o->name); if (it == gsDataEnums().end()) return nullptr;
            for (auto& v : it->second.variants) {
                if (v.name != f->field || (!call && v.payload != 0)) continue;
                auto n = mk<CallExpr>(e->line);
                if (call) { n->args = c.exprs(call->args); n->argNames = call->argNames; }
                if (it->second.generic) n->callee = var(v.name, e->line);
                else { auto nf = mk<FieldExpr>(e->line); nf->obj = var(o->name, e->line); nf->field = v.name; n->callee = std::move(nf); }
                return n;
            }
            return nullptr;
        };
        cl.stmtHook = [this](const Stmt* s, const AstCloner& c) -> unique_ptr<Stmt> {
            if (auto* es = dynamic_cast<const ExprStmt*>(s)) {
                if (auto* m = dynamic_cast<const MatchExpr*>(es->expr.get()))
                    return lowerMatch(m, c, [](unique_ptr<Expr> v, int ln) { auto st = mk<ExprStmt>(ln); st->expr = std::move(v); return unique_ptr<Stmt>(std::move(st)); });
                if (auto* as = dynamic_cast<const AssignExpr*>(es->expr.get()))
                    if (as->op == TT::Eq) if (auto* m = dynamic_cast<const MatchExpr*>(as->val.get())) {
                        const Expr* target = as->target.get();
                        return lowerMatch(m, c, [&c, target](unique_ptr<Expr> v, int ln) {
                            auto a = mk<AssignExpr>(ln); a->op = TT::Eq; a->target = c.expr(target); a->val = std::move(v);
                            auto st = mk<ExprStmt>(ln); st->expr = std::move(a); return unique_ptr<Stmt>(std::move(st)); });
                    }
            } else if (auto* vs = dynamic_cast<const VarStmt*>(s)) {
                if (auto* lit = dynamic_cast<const ArrLitExpr*>(vs->init.get()))             // List<T> x = [a, b];  ==>  List<T> x = new List<T>(); x.Add(a); x.Add(b);
                    if ((vs->typeAnnot == "List" || vs->typeAnnot == "HashSet") && !vs->typeArgs.empty()) {
                        auto out = mk<BlockStmt>(vs->line); out->splice = true;
                        auto decl = mk<VarStmt>(vs->line); decl->name = vs->name; decl->typeAnnot = vs->typeAnnot; decl->typeArgs = vs->typeArgs; decl->isConst = vs->isConst;
                        auto ne = mk<NewExpr>(vs->line); ne->typeName = vs->typeAnnot; ne->typeArgs = vs->typeArgs; decl->init = std::move(ne);
                        out->body.push_back(std::move(decl));
                        for (auto& el : lit->elems) {
                            auto call = mk<CallExpr>(vs->line); auto f = mk<FieldExpr>(vs->line); f->obj = var(vs->name, vs->line); f->field = "Add";
                            call->callee = std::move(f); call->args.push_back(c.expr(el.get()));
                            auto st = mk<ExprStmt>(vs->line); st->expr = std::move(call); out->body.push_back(std::move(st));
                        }
                        return out;
                    }
                if (auto* dl = dynamic_cast<const DictLitExpr*>(vs->init.get())) {          // Dictionary<K,V> d = {k: v, ...};  (also `let d = {"a": 1}`)
                    string tn = vs->typeAnnot; vector<string> ta = vs->typeArgs;
                    auto litType = [](const Expr* e) -> string {
                        if (dynamic_cast<const StrExpr*>(e)) return "String";
                        if (dynamic_cast<const BoolExpr*>(e)) return "bool";
                        if (auto* n = dynamic_cast<const NumExpr*>(e)) return n->isChar ? "char" : (n->isFloatLiteral ? "double" : "int");
                        return "";
                    };
                    if (tn.empty()) {
                        if (dl->keys.empty()) err(vs->line, "annotate the type of '" + vs->name + "': an empty dictionary literal has no types");
                        string kt = litType(dl->keys[0].get()), vt = litType(dl->values[0].get());
                        if (kt.empty() || vt.empty()) err(vs->line, "annotate the type of '" + vs->name + "' (e.g. Dictionary<String, int>): its key/value types cannot be read from the literal");
                        tn = "Dictionary"; ta = { kt, vt };
                    }
                    if ((tn == "Dictionary" || tn == "HashMap") && ta.size() == 2) {
                        auto out = mk<BlockStmt>(vs->line); out->splice = true;
                        auto decl = mk<VarStmt>(vs->line); decl->name = vs->name; decl->typeAnnot = tn; decl->typeArgs = ta; decl->isConst = vs->isConst;
                        auto ne = mk<NewExpr>(vs->line); ne->typeName = tn; ne->typeArgs = ta; decl->init = std::move(ne);
                        out->body.push_back(std::move(decl));
                        for (size_t i = 0; i < dl->keys.size(); ++i) {
                            auto call = mk<CallExpr>(vs->line); auto f = mk<FieldExpr>(vs->line); f->obj = var(vs->name, vs->line); f->field = "Put";
                            call->callee = std::move(f); call->args.push_back(c.expr(dl->keys[i].get())); call->args.push_back(c.expr(dl->values[i].get()));
                            auto st = mk<ExprStmt>(vs->line); st->expr = std::move(call); out->body.push_back(std::move(st));
                        }
                        return out;
                    }
                }
                if (auto* m = dynamic_cast<const MatchExpr*>(vs->init.get())) {
                    if (vs->typeAnnot.empty()) err(vs->line, "annotate the type of '" + vs->name + "': a match result cannot be inferred");
                    auto out = mk<BlockStmt>(vs->line); out->splice = true;
                    auto decl = mk<VarStmt>(vs->line); decl->name = vs->name; decl->typeAnnot = vs->typeAnnot; decl->typeArgs = vs->typeArgs;
                    decl->isConst = false; decl->hasInit = false; decl->init = make_unique<NullExpr>();
                    out->body.push_back(std::move(decl));
                    string name = vs->name;
                    out->body.push_back(lowerMatch(m, c, [name](unique_ptr<Expr> v, int ln) {
                        auto a = mk<AssignExpr>(ln); a->op = TT::Eq; a->target = var(name, ln); a->val = std::move(v);
                        auto st = mk<ExprStmt>(ln); st->expr = std::move(a); return unique_ptr<Stmt>(std::move(st)); }));
                    return out;
                }
            } else if (auto* fe = dynamic_cast<const ForEachStmt*>(s)) {             // for (T v in collection): keep the array form, add the iterator form
                int ln = fe->line; string it = "zz_it" + to_string(counter_++);
                auto out = mk<ForEachStmt>(ln); out->var = fe->var; out->varType = fe->varType;
                out->iterable = c.expr(fe->iterable.get()); out->body = c.stmt(fe->body.get());
                auto blk = mk<BlockStmt>(ln);
                auto itv = mk<VarStmt>(ln); itv->name = it;
                { auto call = mk<CallExpr>(ln); auto f = mk<FieldExpr>(ln); f->obj = c.expr(fe->iterable.get()); f->field = "Iterator"; call->callee = std::move(f); itv->init = std::move(call); }
                blk->body.push_back(std::move(itv));
                auto wh = mk<WhileStmt>(ln);
                { auto call = mk<CallExpr>(ln); auto f = mk<FieldExpr>(ln); f->obj = var(it, ln); f->field = "HasNext"; call->callee = std::move(f); wh->cond = std::move(call); }
                auto body = mk<BlockStmt>(ln);
                auto nv = mk<VarStmt>(ln); nv->name = fe->var;
                if (!fe->varType.empty() && fe->varType != "auto" && fe->varType != "var") { TypeRef vt = TypeRef::parse(fe->varType); nv->typeAnnot = vt.base + vt.suffix; nv->typeArgs = vt.args; }
                { auto call = mk<CallExpr>(ln); auto f = mk<FieldExpr>(ln); f->obj = var(it, ln); f->field = "Next"; call->callee = std::move(f); nv->init = std::move(call); }
                body->body.push_back(std::move(nv)); body->body.push_back(c.stmt(fe->body.get()));
                wh->body = std::move(body); blk->body.push_back(std::move(wh));
                out->viaIterator = std::move(blk);
                return out;
            } else if (auto* rs = dynamic_cast<const ReturnStmt*>(s)) {
                if (auto* m = dynamic_cast<const MatchExpr*>(rs->val.get()))
                    return lowerMatch(m, c, [](unique_ptr<Expr> v, int ln) { auto r = mk<ReturnStmt>(ln); r->val = std::move(v); return unique_ptr<Stmt>(std::move(r)); });
            }
            return nullptr;
        };
        return cl.stmts(in);
    }
};
