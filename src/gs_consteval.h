#pragma once
// Compile-time evaluation, run after generic instantiation and before typing:
//   constexpr fn / constexpr variables, `if constexpr`, static_assert, type traits.
// Everything is folded here; the typer, code generator and VM never see it.
#include "gs_ast.h"
#include "gs_ast_clone.h"
#include "gs_typeref.h"
#include <cmath>
#include <map>
#include <set>

class ConstEval {
    struct Val { char k{'v'}; int64_t i{0}; double d{0}; string s; int w{32}; bool us{false}; };   // k: i int, d double, b bool, c char, s String, v nothing
    using Env = vector<std::map<string, Val>>;
    enum class Flow { Next, Return, Break, Continue };

    std::map<string, const FuncStmt*> fns_;                 // constexpr functions
    std::map<string, const ClassDeclStmt*> classes_;
    Env scope_;                                             // constexpr constants visible while rewriting
    std::map<string, Val> members_;                         // "Class.NAME" constexpr fields
    string cls_;                                            // class whose code is being evaluated
    int steps_ = 0, depth_ = 0;

    [[noreturn]] static void fail(int line, const string& m) { throw runtime_error("line " + to_string(line) + ": compile-time evaluation: " + m); }
    static Val I(int64_t v, int w = 32, bool us = false) {           // integers wrap as at run time
        Val x; x.k = 'i'; x.w = w; x.us = us;
        x.i = w == 64 ? v : us ? (int64_t)(uint32_t)(uint64_t)v : (int64_t)(int32_t)(uint32_t)(uint64_t)v;
        return x;
    }
    static Val D(double v) { Val x; x.k = 'd'; x.d = v; return x; }
    static Val B(bool v) { Val x; x.k = 'b'; x.i = v; return x; }
    static double num(const Val& v) { return v.k == 'd' ? v.d : v.us ? (double)(uint64_t)v.i : (double)v.i; }
    static bool truth(const Val& v, int line) { if (v.k != 'b') fail(line, "condition must be a bool"); return v.i != 0; }
    static string text(const Val& v, int line) {
        if (v.k == 's') return v.s;
        if (v.k == 'i') return v.us ? to_string((uint64_t)v.i) : to_string(v.i);
        if (v.k == 'c') return string(1, (char)v.i);
        if (v.k == 'b') return v.i ? "true" : "false";
        fail(line, "this value cannot be joined to a String at compile time");
    }
    static Val convert(const Val& v, const string& type, int line) {
        if (type.empty() || type == "auto") return v;
        string t = gsSourceType(type);
        if (v.k == 'i' || v.k == 'c') {
            if (t == "int" || t == "int32") return I(v.i);
            if (t == "uint" || t == "uint32") return I(v.i, 32, true);
            if (t == "long" || t == "int64") return I(v.i, 64);
            if (t == "ulong" || t == "uint64") return I(v.i, 64, true);
        }
        if (t == "double" && (v.k == 'd' || v.k == 'i')) return D(num(v));
        if ((t == "bool" && v.k == 'b') || (t == "char" && v.k == 'c') || (t == "String" && v.k == 's')) return v;
        fail(line, "constexpr values can be int, uint, long, ulong, double, bool, char or String (got '" + type + "')");
    }
    static Val* find(Env& env, const string& n) {
        for (size_t i = env.size(); i-- > 0; ) { auto it = env[i].find(n); if (it != env[i].end()) return &it->second; }
        return nullptr;
    }

    // ---- type traits ----------------------------------------------------------------------------------------
    bool derives(const string& d, const string& b, int depth = 0) const {
        if (d == b) return true;
        auto it = classes_.find(d); if (it == classes_.end() || depth > 16) return false;
        for (auto& x : it->second->baseList) if (derives(TypeRef::parse(x).base, b, depth + 1)) return true;
        return false;
    }
    bool hasMethod(const string& c, const string& m, int depth = 0) const {
        auto it = classes_.find(c); if (it == classes_.end() || depth > 16) return false;
        for (auto& mem : it->second->members) if (mem.method && mem.method->name == m) return true;
        for (auto& x : it->second->baseList) if (hasMethod(TypeRef::parse(x).base, m, depth + 1)) return true;
        return false;
    }
    static bool isTrait(const string& n) { return n == "is_same" || n == "is_integral" || n == "is_floating" || n == "is_class" || n == "is_base_of" || n == "has_method"; }
    Val trait(const string& n, const CallExpr* c, Env& env) {
        vector<string> t; for (auto& a : c->typeArgs) t.push_back(gsSourceType(a));
        size_t want = (n == "is_same" || n == "is_base_of") ? 2 : 1;
        if (t.size() != want) fail(c->line, n + " takes " + to_string(want) + " type argument(s)");
        if (n == "is_same") return B(t[0] == t[1]);
        if (n == "is_base_of") return B(derives(t[1], t[0]));
        if (n == "is_class") return B(classes_.count(t[0]) > 0);
        if (n == "is_floating") return B(t[0] == "float" || t[0] == "double");
        if (n == "has_method") {
            if (c->args.size() != 1) fail(c->line, "has_method<T>(\"name\") takes the method name");
            return B(hasMethod(t[0], text(eval(c->args[0].get(), env), c->line)));
        }
        static const std::set<string> ints = { "int", "long", "short", "byte", "uint", "ulong", "ushort", "ubyte", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64" };
        return B(ints.count(t[0]) > 0);
    }

    // ---- interpreter ----------------------------------------------------------------------------------------
    Val binary(TT op, const Val& a, const Val& b, int line) {
        if (op == TT::Plus && (a.k == 's' || b.k == 's')) { Val r; r.k = 's'; r.s = text(a, line) + text(b, line); return r; }
        if (op == TT::EqEq || op == TT::BangEq) {
            bool eq = a.k == 's' || b.k == 's' ? a.k == b.k && a.s == b.s : a.k == 'd' || b.k == 'd' ? num(a) == num(b) : a.i == b.i;
            return B(op == TT::EqEq ? eq : !eq);
        }
        if (a.k == 's' || b.k == 's' || a.k == 'v' || b.k == 'v') fail(line, "operator not supported on these values");
        if (op == TT::Lt) return B(a.k == 'i' && b.k == 'i' && !a.us && !b.us ? a.i < b.i : num(a) < num(b));
        if (op == TT::Le) return B(a.k == 'i' && b.k == 'i' && !a.us && !b.us ? a.i <= b.i : num(a) <= num(b));
        if (op == TT::Gt) return B(a.k == 'i' && b.k == 'i' && !a.us && !b.us ? a.i > b.i : num(a) > num(b));
        if (op == TT::Ge) return B(a.k == 'i' && b.k == 'i' && !a.us && !b.us ? a.i >= b.i : num(a) >= num(b));
        if (a.k == 'd' || b.k == 'd') {
            double x = num(a), y = num(b);
            if (op == TT::Plus) return D(x + y);
            if (op == TT::Minus) return D(x - y);
            if (op == TT::Star) return D(x * y);
            if (op == TT::Slash) return D(x / y);
            fail(line, "operator not supported on double");
        }
        const bool shift = op == TT::ShiftL || op == TT::ShiftR || op == TT::UShiftR;
        const int w = shift ? a.w : std::max(a.w, b.w);
        const bool us = shift ? a.us : (a.w == w && a.us) || (b.w == w && b.us);
        const int64_t x = a.i, y = b.i;
        const uint64_t ux = (uint64_t)x, uy = (uint64_t)y;
        if (!shift && us) {                                   // unsigned compare / divide
            if (op == TT::Slash) { if (!y) fail(line, "division by zero"); return I((int64_t)(ux / uy), w, us); }
            if (op == TT::Percent) { if (!y) fail(line, "division by zero"); return I((int64_t)(ux % uy), w, us); }
        }
        switch (op) {
            case TT::Plus: return I((int64_t)(ux + uy), w, us);
            case TT::Minus: return I((int64_t)(ux - uy), w, us);
            case TT::Star: return I((int64_t)(ux * uy), w, us);
            case TT::Slash: if (!y) fail(line, "division by zero"); return I(y == -1 ? (int64_t)(0 - ux) : x / y, w, us);
            case TT::Percent: if (!y) fail(line, "division by zero"); return I(y == -1 ? 0 : x % y, w, us);
            case TT::Ampersand: return I(x & y, w, us);
            case TT::Pipe: return I(x | y, w, us);
            case TT::Caret: return I(x ^ y, w, us);
            case TT::ShiftL: return I((int64_t)(ux << (y & (w - 1))), w, us);
            case TT::ShiftR: return I(us ? (int64_t)(ux >> (y & (w - 1))) : x >> (y & (w - 1)), w, us);
            case TT::UShiftR: return I((int64_t)((w == 32 ? (uint64_t)(uint32_t)ux : ux) >> (y & (w - 1))), w, us);
            default: fail(line, "operator not supported");
        }
    }
    Val eval(const Expr* e, Env& env) {
        if (++steps_ > 2000000) fail(e->line, "step limit reached (endless loop or recursion?)");
        if (auto* n = dynamic_cast<const NumExpr*>(e)) {
            if (n->isChar) { Val x; x.k = 'c'; x.i = (int64_t)n->v; return x; }
            if (n->isFloatLiteral) return D(n->v);
            if (!n->wide.empty()) return I(n->exact, n->wide == "u32" ? 32 : 64, n->wide[0] == 'u');
            if (n->v > 9007199254740992.0 || n->v < -9007199254740992.0) fail(e->line, "integer literal is too large to be read exactly");
            if (n->v > 2147483647.0 || n->v < -2147483648.0) return I((int64_t)n->v, 64);
            return I((int64_t)n->v);
        }
        if (auto* b = dynamic_cast<const BoolExpr*>(e)) return B(b->v);
        if (auto* s = dynamic_cast<const StrExpr*>(e)) { Val x; x.k = 's'; x.s = s->v; return x; }
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) if (auto* o = dynamic_cast<const VarExpr*>(f->obj.get())) { auto it = members_.find(o->name + "." + f->field); if (it != members_.end()) return it->second; }
        if (auto* v = dynamic_cast<const VarExpr*>(e)) { if (Val* p = find(env, v->name)) return *p; auto it = members_.find(cls_ + "." + v->name); if (it != members_.end()) return it->second; fail(e->line, "'" + v->name + "' is not a compile-time constant"); }
        if (auto* z = dynamic_cast<const SizeofExpr*>(e)) {
            string t = gsSourceType(z->typeName);
            if (t == "bool" || t == "byte" || t == "ubyte" || t == "int8" || t == "uint8") return I(1);
            if (t == "char" || t == "short" || t == "ushort" || t == "int16" || t == "uint16") return I(2);
            if (t == "int" || t == "uint" || t == "float") return I(4);
            return I(8);
        }
        if (auto* u = dynamic_cast<const UnaryExpr*>(e)) {
            Val v = eval(u->right.get(), env);
            if (u->op == TT::Bang) return B(!truth(v, e->line));
            if (u->op == TT::Minus) return v.k == 'd' ? D(-v.d) : I((int64_t)(0 - (uint64_t)v.i), v.w, v.us);
            if (u->op == TT::Tilde) return I(~v.i, v.w, v.us);
            if (u->op != TT::PlusPlus && u->op != TT::MinusMinus) fail(e->line, "unary operator not supported");
            auto* t = dynamic_cast<const VarExpr*>(u->right.get()); Val* p = t ? find(env, t->name) : nullptr;
            if (!p) fail(e->line, "++/-- needs a local variable");
            return *p = binary(u->op == TT::PlusPlus ? TT::Plus : TT::Minus, v, I(1), e->line);
        }
        if (auto* p = dynamic_cast<const PostfixExpr*>(e)) {
            auto* t = dynamic_cast<const VarExpr*>(p->target.get()); Val* v = t ? find(env, t->name) : nullptr;
            if (!v) fail(e->line, "++/-- needs a local variable");
            Val old = *v; *v = binary(p->op == TT::PlusPlus ? TT::Plus : TT::Minus, old, I(1), e->line); return old;
        }
        if (auto* b = dynamic_cast<const BinaryExpr*>(e)) {
            Val l = eval(b->l.get(), env);
            if (b->op == TT::AndAnd) return B(truth(l, e->line) && truth(eval(b->r.get(), env), e->line));
            if (b->op == TT::OrOr) return B(truth(l, e->line) || truth(eval(b->r.get(), env), e->line));
            Val r = eval(b->r.get(), env);
            return binary(b->op, l, r, e->line);
        }
        if (auto* t = dynamic_cast<const TernaryExpr*>(e)) return eval(truth(eval(t->cond.get(), env), e->line) ? t->thenExpr.get() : t->elseExpr.get(), env);
        if (auto* a = dynamic_cast<const AssignExpr*>(e)) {
            auto* t = dynamic_cast<const VarExpr*>(a->target.get()); Val* p = t ? find(env, t->name) : nullptr;
            if (!p) fail(e->line, "only local variables can be assigned at compile time");
            Val r = eval(a->val.get(), env);
            if (a->op != TT::Eq) {
                TT op = a->op == TT::PlusEq ? TT::Plus : a->op == TT::MinusEq ? TT::Minus : a->op == TT::StarEq ? TT::Star : a->op == TT::SlashEq ? TT::Slash : TT::Percent;
                r = binary(op, *p, r, e->line);
            }
            if (p->k == 'd' && r.k == 'i') r = D(num(r));
            if (p->k != r.k) fail(e->line, "assignment changes the type of the variable");
            return *p = r;
        }
        if (auto* c = dynamic_cast<const CallExpr*>(e)) {
            auto* v = dynamic_cast<const VarExpr*>(c->callee.get());
            if (v && isTrait(v->name)) return trait(v->name, c, env);
            auto it = fns_.end();
            string owner = cls_;
            if (v) { it = fns_.find(cls_ + "." + v->name); if (it == fns_.end()) { it = fns_.find(v->name); owner.clear(); } }
            else if (auto* f = dynamic_cast<const FieldExpr*>(c->callee.get())) if (auto* o = dynamic_cast<const VarExpr*>(f->obj.get())) { it = fns_.find(o->name + "." + f->field); owner = o->name; }
            if (it == fns_.end()) fail(e->line, "only `constexpr fn` functions can be called at compile time");
            return call(it->second, c, env, owner);
        }
        fail(e->line, "expression not supported at compile time");
    }
    Val call(const FuncStmt* f, const CallExpr* c, Env& env, const string& owner) {
        if (c->args.size() != f->params.size()) fail(c->line, f->name + " takes " + to_string(f->params.size()) + " argument(s)");
        Env inner(1);
        for (size_t i = 0; i < c->args.size(); ++i) inner[0][f->params[i].name] = convert(eval(c->args[i].get(), env), f->params[i].typeAnnot, c->line);
        if (++depth_ > 500) fail(c->line, "recursion too deep");
        Val ret; const string saved = cls_; cls_ = owner;
        for (auto& s : f->body) if (exec(s.get(), inner, ret) == Flow::Return) { --depth_; cls_ = saved; return convert(ret, f->returnType, c->line); }
        fail(c->line, f->name + " ended without returning a value");
    }
    Flow exec(const Stmt* s, Env& env, Val& ret) {
        if (!s) return Flow::Next;
        if (++steps_ > 2000000) fail(s->line, "step limit reached (endless loop or recursion?)");
        if (auto* v = dynamic_cast<const VarStmt*>(s)) { env.back()[v->name] = convert(eval(v->init.get(), env), v->typeAnnot, s->line); return Flow::Next; }
        if (auto* x = dynamic_cast<const ExprStmt*>(s)) { eval(x->expr.get(), env); return Flow::Next; }
        if (auto* r = dynamic_cast<const ReturnStmt*>(s)) { if (!r->val) fail(s->line, "return needs a value"); ret = eval(r->val.get(), env); return Flow::Return; }
        if (dynamic_cast<const BreakStmt*>(s)) return Flow::Break;
        if (dynamic_cast<const ContinueStmt*>(s)) return Flow::Continue;
        if (auto* b = dynamic_cast<const BlockStmt*>(s)) {
            env.emplace_back(); Flow fl = Flow::Next;
            for (auto& x : b->body) if ((fl = exec(x.get(), env, ret)) != Flow::Next) break;
            env.pop_back(); return fl;
        }
        if (auto* i = dynamic_cast<const IfStmt*>(s)) return exec(truth(eval(i->cond.get(), env), s->line) ? i->then_.get() : i->else_.get(), env, ret);
        if (auto* w = dynamic_cast<const WhileStmt*>(s)) {
            while (truth(eval(w->cond.get(), env), s->line)) { Flow fl = exec(w->body.get(), env, ret); if (fl == Flow::Return) return fl; if (fl == Flow::Break) break; }
            return Flow::Next;
        }
        if (auto* f = dynamic_cast<const ForStmt*>(s)) {
            env.emplace_back(); exec(f->init.get(), env, ret); Flow out = Flow::Next;
            while (!f->cond || truth(eval(f->cond.get(), env), s->line)) {
                Flow fl = exec(f->body.get(), env, ret);
                if (fl == Flow::Return) { out = fl; break; }
                if (fl == Flow::Break) break;
                if (f->incr) eval(f->incr.get(), env);
            }
            env.pop_back(); return out;
        }
        fail(s->line, "statement not supported at compile time");
    }

    // ---- rewriting the program ------------------------------------------------------------------------------
    static unique_ptr<Expr> literal(const Val& v) {
        if (v.k == 'b') { auto n = make_unique<BoolExpr>(); n->v = v.i != 0; return n; }
        if (v.k == 's') { auto n = make_unique<StrExpr>(); n->v = v.s; return n; }
        auto n = make_unique<NumExpr>(); n->v = num(v);
        if (v.k == 'i' && (v.w == 64 || v.us)) { n->wide = v.w == 32 ? "u32" : v.us ? "u64" : "i64"; n->exact = v.i; } n->isFloatLiteral = v.k == 'd'; n->isChar = v.k == 'c'; return n;
    }
    static unique_ptr<Stmt> nothing() { auto b = make_unique<BlockStmt>(); b->splice = true; return b; }
    AstCloner cloner() {
        AstCloner c;
        c.exprHook = [this](const Expr* e, const AstCloner&) -> unique_ptr<Expr> {
            if (auto* v = dynamic_cast<const VarExpr*>(e)) { Val* p = find(scope_, v->name); return p && p->k != 'v' ? literal(*p) : nullptr; }
            if (auto* f = dynamic_cast<const FieldExpr*>(e)) if (auto* o = dynamic_cast<const VarExpr*>(f->obj.get())) { auto it = members_.find(o->name + "." + f->field); if (it != members_.end()) return literal(it->second); }
            if (auto* k = dynamic_cast<const CallExpr*>(e)) if (auto* v = dynamic_cast<const VarExpr*>(k->callee.get()))
                if (isTrait(v->name)) return literal(trait(v->name, k, scope_));
            const Expr* target = nullptr;
            if (auto* a = dynamic_cast<const AssignExpr*>(e)) target = a->target.get();
            else if (auto* p = dynamic_cast<const PostfixExpr*>(e)) target = p->target.get();
            if (auto* v = dynamic_cast<const VarExpr*>(target)) { Val* p = find(scope_, v->name); if (p && p->k != 'v') fail(e->line, "cannot assign to the constexpr '" + v->name + "'"); }
            return nullptr;
        };
        c.stmtHook = [this](const Stmt* s, const AstCloner& cl) -> unique_ptr<Stmt> {
            if (auto* b = dynamic_cast<const BlockStmt*>(s)) {
                auto n = make_unique<BlockStmt>(); n->splice = b->splice;
                if (!b->splice) scope_.emplace_back();
                n->body = cl.stmts(b->body);
                if (!b->splice) scope_.pop_back();
                return n;
            }
            if (auto* v = dynamic_cast<const VarStmt*>(s)) {
                if (v->isConstexpr) { scope_.back()[v->name] = convert(eval(v->init.get(), scope_), v->typeAnnot, s->line); return nothing(); }
                if (find(scope_, v->name)) scope_.back()[v->name] = Val{};        // an ordinary variable hides the constant
                return nullptr;
            }
            if (auto* i = dynamic_cast<const IfStmt*>(s)) {
                if (!i->isConstexpr) return nullptr;
                const Stmt* taken = truth(eval(i->cond.get(), scope_), s->line) ? i->then_.get() : i->else_.get();
                auto n = make_unique<BlockStmt>();                                  // the other branch is dropped unchecked
                if (taken) n->body.push_back(cl.stmt(taken));
                return n;
            }
            if (auto* x = dynamic_cast<const ExprStmt*>(s))
                if (auto* k = dynamic_cast<const CallExpr*>(x->expr.get()))
                    if (auto* v = dynamic_cast<const VarExpr*>(k->callee.get())) if (v->name == "static_assert") {
                        if (k->args.empty() || k->args.size() > 2) fail(s->line, "static_assert(condition, \"message\")");
                        if (!truth(eval(k->args[0].get(), scope_), s->line))
                            fail(k->line, "static_assert failed" + (k->args.size() == 2 ? ": " + text(eval(k->args[1].get(), scope_), s->line) : string()));
                        return nothing();
                    }
            return nullptr;
        };
        return c;
    }
    void collect(const vector<unique_ptr<Stmt>>& v) {
        for (auto& s : v) {
            if (auto* f = dynamic_cast<const FuncStmt*>(s.get())) { if (f->isConstexpr) fns_[f->name] = f; }
            else if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) {
                classes_[c->name] = c;
                for (auto& m : c->members) if (m.method && m.method->isConstexpr) fns_[c->name + "." + m.method->name] = m.method.get();
            }
        }
    }
    // A top-level constant is substituted by name, so a parameter or field must not reuse it.
    void checkNames(const vector<unique_ptr<Stmt>>& v) {
        auto check = [&](const string& n, int line) { if (find(scope_, n)) fail(line, "'" + n + "' is already a constexpr constant; rename it"); };
        for (auto& s : v) {
            if (auto* f = dynamic_cast<const FuncStmt*>(s.get())) for (auto& p : f->params) check(p.name, f->line);
            if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) {
                for (auto& m : c->members) { if (m.kind == ClassMember::Kind::Field) check(m.fieldName, c->line); if (m.method) for (auto& p : m.method->params) check(p.name, m.method->line); }
                for (auto& k : c->ctors) for (auto& p : k.params) check(p.name, c->line);
            }
        }
    }
public:
    static bool needed(const string& src) {
        for (const char* k : { "constexpr", "static_assert", "is_same", "is_integral", "is_floating", "is_class", "is_base_of", "has_method" })
            if (src.find(k) != string::npos) return true;
        return false;
    }
    void run(vector<unique_ptr<Stmt>>& user, vector<unique_ptr<Stmt>>& lib) {
        // generic method templates are never compiled (their instances are), so do not evaluate inside them
        for (auto* prog : { &user, &lib })
            for (auto& s : *prog) if (auto* c = dynamic_cast<ClassDeclStmt*>(s.get()))
                for (size_t i = c->members.size(); i-- > 0; )
                    if (c->members[i].method && !c->members[i].method->typeParams.empty()) c->members.erase(c->members.begin() + (long)i);
        collect(user); collect(lib);
        scope_.assign(1, {});
        AstCloner c = cloner();
        // top-level constants and static_asserts first (in source order), so every function sees them
        // class constants, in source order; the field keeps its value as a literal
        for (auto* prog : { &user, &lib })
            for (auto& s : *prog) if (auto* k = dynamic_cast<ClassDeclStmt*>(s.get())) {
                cls_ = k->name;
                for (auto& m : k->members) if (m.isConstexpr) {
                    if (!m.fieldInit) fail(k->line, "constexpr " + m.fieldName + " needs a value");
                    Val v = convert(eval(m.fieldInit.get(), scope_), m.fieldType, k->line);
                    members_[k->name + "." + m.fieldName] = v; m.fieldInit = literal(v);
                }
                cls_.clear();
            }
        vector<unique_ptr<Stmt>> rest;
        for (auto& s : user) {
            if (dynamic_cast<const VarStmt*>(s.get()) || dynamic_cast<const ExprStmt*>(s.get())) { c.stmt(s.get()); continue; }
            rest.push_back(std::move(s));
        }
        checkNames(rest);
        // the old trees stay alive until both programs are rewritten: fns_/classes_ point into them
        auto rewrite = [&](const vector<unique_ptr<Stmt>>& v) {
            vector<unique_ptr<Stmt>> r;
            for (auto& s : v) {
                auto* k = dynamic_cast<const ClassDeclStmt*>(s.get());
                scope_.emplace_back(); cls_ = k ? k->name : string();
                if (k) for (auto& m : k->members) if (m.isConstexpr) scope_.back()[m.fieldName] = members_[k->name + "." + m.fieldName];
                r.push_back(c.stmt(s.get()));
                scope_.pop_back(); cls_.clear();
            }
            return r;
        };
        auto a = rewrite(rest); auto b = rewrite(lib);
        user = std::move(a); lib = std::move(b);
    }
};
