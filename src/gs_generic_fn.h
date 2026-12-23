#pragma once
// Explicit generic function / static method instantiation (before monomorphization of classes):
//     fn first<T>(T[] a) -> T { ... }      first<int>(xs)       Util.Identity<String>("a")
// Every call with explicit type arguments gets its own copy of the template (`first_int`, `Identity_String`) with the type
// parameter replaced everywhere; the call is rewritten to the copy. Inference (calls without `<...>`) is not done here.
#include "gs_ast.h"
#include "gs_ast_clone.h"
#include "gs_mono_reg.h"
#include "gs_typeref.h"
#include <deque>
#include <set>

class GenericFnPass {
    struct Tmpl { const FuncStmt* f{nullptr}; ClassDeclStmt* cls{nullptr}; size_t memIdx{0}; vector<unique_ptr<Stmt>>* top{nullptr}; size_t nparams{0}; };
    std::multimap<string, Tmpl> top_;                 // "name" or "Class.name" -> templates
    std::set<string> done_;
    struct Req { Tmpl t; string name; vector<string> args; string key; };
    std::deque<Req> pending_;
    vector<unique_ptr<Stmt>>* userTop_{nullptr};
    std::set<string> tpNames_;                        // every template type parameter name (T, U ...)
    vector<string> curParams_, curArgs_;              // substitution active while an instance is being cloned
    bool late_{false}, deferred_{false};              // calls on a class type parameter wait for monomorphization
    std::map<string, vector<string>> bases_;          // class -> base class / interfaces, for `where`
    std::vector<unique_ptr<Stmt>> stash_;             // top-level templates kept for the late pass

    bool satisfies(const string& type, const string& want, int depth = 0) const {
        if (type == want) return true;
        auto it = bases_.find(type); if (it == bases_.end() || depth > 16) return false;
        for (auto& b : it->second) if (satisfies(TypeRef::parse(b).base, want, depth + 1)) return true;
        return false;
    }
    void checkWhere(const FuncStmt& f, const vector<string>& args) const {
        for (size_t i = 0; i < f.typeConstraints.size() && i < args.size(); ++i)
            if (!f.typeConstraints[i].empty() && !satisfies(TypeRef::parse(args[i]).base, TypeRef::parse(f.typeConstraints[i]).base))
                throw runtime_error("type '" + args[i] + "' does not satisfy 'where " + f.typeParams[i] + " : " + f.typeConstraints[i] + "' of " + f.name);
    }

    void substArg(TypeRef& r) const {
        for (auto& a : r.args) { TypeRef x = TypeRef::parse(a); substArg(x); a = x.str(); }
        if (r.args.empty()) for (size_t i = 0; i < curParams_.size(); ++i)
            if (r.base == curParams_[i]) { TypeRef a = TypeRef::parse(curArgs_[i]); r.base = a.base; r.args = a.args; r.suffix = a.suffix + r.suffix; break; }
    }
    static string mangle(const string& s) { string r; for (char c : s) r += (isalnum((unsigned char)c) || c == '_') ? c : '_'; return r; }
    static string mangledName(const string& name, const vector<string>& args) { string r = name; for (auto& a : args) r += "_" + mangle(a); return r; }

    const Tmpl* find(const string& key, size_t ntp, size_t nargs) const {
        auto r = top_.equal_range(key);
        for (auto it = r.first; it != r.second; ++it)
            if (it->second.f->typeParams.size() == ntp && nargs <= it->second.f->params.size()) return &it->second;
        return nullptr;
    }
    unique_ptr<Expr> rewriteCall(const Expr* e, const AstCloner& c) {
        auto* call = dynamic_cast<const CallExpr*>(e);
        if (!call || call->typeArgs.empty()) return nullptr;
        vector<string> targs = call->typeArgs;
        for (auto& a : targs) { TypeRef r = TypeRef::parse(a); substArg(r); a = r.str(); }
        if (curParams_.empty()) for (auto& a : targs) if (tpNames_.count(TypeRef::parse(a).base)) { deferred_ = true; return nullptr; }   // inside a template body: wait for the instance
        string key, name; const Expr* recv = nullptr;
        if (auto* v = dynamic_cast<const VarExpr*>(call->callee.get())) { key = v->name; name = v->name; }
        else if (auto* f = dynamic_cast<const FieldExpr*>(call->callee.get()))
            if (auto* ov = dynamic_cast<const VarExpr*>(f->obj.get())) { key = ov->name + "." + f->field; name = f->field; recv = f->obj.get(); }
        if (key.empty()) {                                   // this.M(), a.b.M(), f().M()
            auto* f = dynamic_cast<const FieldExpr*>(call->callee.get());
            if (!f) return nullptr;
            name = f->field; key = "." + name; recv = f->obj.get();
        }
        const Tmpl* t = find(key, targs.size(), call->args.size());
        string mn = mangledName(name, targs);
        if (t) {
            checkWhere(*t->f, targs);
            string full = key.substr(0, key.size() - name.size()) + mn;
            gsGenericInstances().insert(full);
            if (done_.insert(full).second) pending_.push_back({ *t, mn, targs, key });
        } else {
            // obj.M<..>() / M<..>() inside a class: the receiver type is unknown here, so every class with a generic
            // instance method of this name gets the instance (virtual overrides then line up by name).
            if (auto* f = dynamic_cast<const FieldExpr*>(call->callee.get())) recv = f->obj.get();
            bool found = false;
            for (auto& kv : top_) {
                const Tmpl& m = kv.second;
                if (!m.cls || m.cls->members[m.memIdx].isStatic || m.f->name != name || m.f->typeParams.size() != targs.size()) continue;
                found = true;
                checkWhere(*m.f, targs);
                if (done_.insert(m.cls->name + "." + mn).second) pending_.push_back({ m, mn, targs, kv.first });
            }
            if (!found) return nullptr;
        }
        auto n = make_unique<CallExpr>(); n->argNames = call->argNames; n->args = c.exprs(call->args);
        if (recv) { auto f = make_unique<FieldExpr>(); f->obj = c.expr(recv); f->field = mn; f->line = call->line; n->callee = std::move(f); }
        else { auto v = make_unique<VarExpr>(); v->name = mn; v->line = call->line; n->callee = std::move(v); }
        return n;
    }
    AstCloner makeCloner(const Tmpl* t, const vector<string>* args) {
        AstCloner::Rewrite rw = nullptr;
        if (t) {
            const vector<string> params = t->f->typeParams, targs = *args;
            auto sp = std::make_shared<std::function<void(TypeRef&)>>();
            std::weak_ptr<std::function<void(TypeRef&)>> wp = sp;
            *sp = [params, targs, wp](TypeRef& r) {
                auto self = wp.lock();
                for (auto& a : r.args) { TypeRef x = TypeRef::parse(a); (*self)(x); a = x.str(); }
                if (r.args.empty()) for (size_t i = 0; i < params.size(); ++i)
                    if (r.base == params[i]) { TypeRef a = TypeRef::parse(targs[i]); r.base = a.base; r.args = a.args; r.suffix = a.suffix + r.suffix; break; }
            };
            rw = [sp](TypeRef& r) { (*sp)(r); };
        }
        AstCloner c(rw);
        c.exprHook = [this](const Expr* e, const AstCloner& cl) { return rewriteCall(e, cl); };
        return c;
    }
public:
    static bool mentionsExplicitGenericCall(const string& src) {          // cheap textual pre-check: name<...>(
        for (size_t i = 0; i + 1 < src.size(); ++i) if (src[i] == '>' && src[i + 1] == '(') {
            size_t j = i; while (j > 0 && src[j] != '<' && src[j] != '\n' && src[j] != ';' && src[j] != '(' && src[j] != ')') --j;
            if (src[j] == '<' && j > 0 && (isalnum((unsigned char)src[j - 1]) || src[j - 1] == '_')) return true;
        }
        return false;
    }
    // Rewrites `user` in place and adds the instances; templates come from `user` and the library units.
    void run(vector<unique_ptr<Stmt>>& user, std::deque<vector<unique_ptr<Stmt>>>& units) {
        userTop_ = &user;
        auto scan = [&](vector<unique_ptr<Stmt>>& v) {
            for (auto& s : v) {
                if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) { bases_[c->name] = c->baseList; for (auto& tp : c->typeParams) tpNames_.insert(tp); }
                if (auto* f = dynamic_cast<const FuncStmt*>(s.get())) { if (!f->typeParams.empty()) top_.insert({ f->name, { f, nullptr, 0, &v, f->params.size() } }); }
                else if (auto* c = dynamic_cast<ClassDeclStmt*>(s.get()))
                    for (size_t mi = 0; mi < c->members.size(); ++mi) { auto& m = c->members[mi];
                        if (m.kind == ClassMember::Kind::Method && m.method && !m.method->typeParams.empty())
                            top_.insert({ c->name + "." + m.method->name, { m.method.get(), c, mi, &v, m.method->params.size() } }); }
            }
        };
        scan(user); for (auto& u : units) scan(u);
        if (top_.empty()) return;
        for (auto& kv : top_) for (auto& tp : kv.second.f->typeParams) tpNames_.insert(tp);
        { AstCloner c = makeCloner(nullptr, nullptr); user = c.stmts(user); }
        // class templates declared in the (re-cloned) user program must be found again for their static methods: rescan
        top_.clear(); scan(user); for (auto& u : units) scan(u);
        { // the rewrite above already queued requests against the old templates; rebind them to the fresh ones
            std::deque<Req> fresh;
            for (auto& r : pending_) {
                const Tmpl* t = find(r.key, r.args.size(), r.t.nparams);
                if (t) fresh.push_back({ *t, r.name, r.args, r.key });
            }
            pending_ = std::move(fresh);
        }
        while (!pending_.empty()) {
            Req r = pending_.front(); pending_.pop_front();
            curParams_ = r.t.f->typeParams; curArgs_ = r.args;
            AstCloner c = makeCloner(&r.t, &r.args);
            if (r.t.cls) {
                ClassMember m = c.member(r.t.cls->members[r.t.memIdx]);
                m.method->name = r.name; m.method->typeParams.clear();
                r.t.cls->members.push_back(std::move(m));
            } else {
                auto fn = c.func(*r.t.f); fn->name = r.name; fn->typeParams.clear();
                r.t.top->push_back(std::move(fn));
            }
            curParams_.clear(); curArgs_.clear();
        }
        for (auto& s : user)                                  // static method templates: instances exist now
            if (auto* c = dynamic_cast<ClassDeclStmt*>(s.get()))
                for (size_t i = c->members.size(); i-- > 0; ) { auto& m = c->members[i];
                    if (m.kind == ClassMember::Kind::Method && m.method && !m.method->typeParams.empty()) c->members.erase(c->members.begin() + (long)i); }
        // the top-level templates themselves are not compiled or analysed any more (only their instances are)
        for (size_t i = user.size(); i-- > 0; )
            if (auto* f = dynamic_cast<const FuncStmt*>(user[i].get())) if (!f->typeParams.empty()) { stash_.push_back(std::move(user[i])); user.erase(user.begin() + (long)i); }
    }
    bool deferred() const { return deferred_; }
    // After monomorphization the type parameters of generic classes are concrete: resolve the calls that waited.
    // Returns the new functions (the caller monomorphizes them).
    vector<unique_ptr<Stmt>> resolveLate(vector<unique_ptr<Stmt>>& user) {
        top_.clear(); tpNames_.clear();
        for (auto& s : stash_) { auto* f = static_cast<const FuncStmt*>(s.get()); top_.insert({ f->name, { f, nullptr, 0, &stash_, f->params.size() } }); }
        { AstCloner c = makeCloner(nullptr, nullptr); user = c.stmts(user); }
        vector<unique_ptr<Stmt>> made;
        while (!pending_.empty()) {
            Req r = pending_.front(); pending_.pop_front();
            curParams_ = r.t.f->typeParams; curArgs_ = r.args;
            AstCloner c = makeCloner(&r.t, &r.args);
            auto fn = c.func(*r.t.f); fn->name = r.name; fn->typeParams.clear();
            made.push_back(std::move(fn));
            curParams_.clear(); curArgs_.clear();
        }
        return made;
    }
};
