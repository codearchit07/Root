#pragma once
// Monomorphization: every distinct instantiation of a generic class / interface (Box<int>, Box<List<int>>) becomes its own
// ordinary declaration (Box_int, Box_List_int) produced by AST substitution (AstCloner with a T -> argument rewrite).
// Use sites are rewritten to the mangled name with no type arguments, and the generic templates are dropped, so no
// type parameter ever reaches sema / the typer / codegen.
// Not covered yet (needs the typer): generic *methods* (`T Id<T>(T v)`) and constraint checking; they pass through unchanged.
#include "gs_ast_clone.h"
#include "gs_mono_reg.h"
#include <deque>
#include <unordered_map>
#include <set>

class Monomorphizer {
public:
    // Templates may come from several sources (the program, imported package sources). They are only read.
    // A template with native members (Dictionary's natives, ...) is not instantiated yet: the VM binds natives by class
    // name, so it stays an erased generic until typed natives exist.
    static bool usesNative(const ClassDeclStmt& c) {
        if (c.isNative) return true;
        for (auto& m : c.members) if (m.isNative || (m.method && m.method->isNative)) return true;
        for (auto& k : c.ctors) if (k.isNative) return true;
        return false;
    }
    void addTemplates(const vector<unique_ptr<Stmt>>& stmts) {
        for (auto& s : stmts) {
            if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) bases_[c->name] = c->baseList;
            if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) { if (!c->typeParams.empty() && !usesNative(*c)) classes_[c->name] = c; }
            else if (auto* i = dynamic_cast<const InterfaceDeclStmt*>(s.get())) { if (!i->typeParams.empty()) ifaces_[i->name] = i; }
        }
    }

    // Rewrites `stmts` in place: generic templates removed, instantiations appended, use sites mangled.
    void run(vector<unique_ptr<Stmt>>& stmts) {
        addTemplates(stmts);                            // the program's own templates win over same-named library ones
        if (classes_.empty() && ifaces_.empty()) return;
        vector<unique_ptr<Stmt>> out;
        AstCloner useSite([this](TypeRef& r) { rewriteUse(r); });
        for (auto& s : stmts) {
            if (isTemplate(s.get())) continue;
            out.push_back(useSite.stmt(s.get()));
        }
        while (!queue_.empty()) {                       // instantiate transitively (an instance may name further instances)
            Inst in = queue_.front(); queue_.pop_front();
            out.push_back(instantiate(in));
        }
        stmts = std::move(out);
    }

    static string mangleArg(const string& canon) {      // List<int>[] -> List_int_Arr
        string r;
        for (size_t i = 0; i < canon.size(); ++i) {
            char c = canon[i];
            if (c == '<' || c == ',') r += '_';
            else if (c == '>') {}
            else if (c == '*') r += "Ptr";
            else if (c == '[' && i + 1 < canon.size() && canon[i + 1] == ']') { r += "_Arr"; ++i; }
            else if (c == '$' || c == '.') r += '_';
            else r += c;
        }
        return r;
    }
    static string mangle(const string& base, const vector<string>& args) {
        string r = base; for (auto& a : args) r += "_" + mangleArg(a); return r;
    }

private:
    struct Inst { string tmpl; vector<string> args; string name; bool isIface; };
    unordered_map<string, const ClassDeclStmt*> classes_;
    unordered_map<string, const InterfaceDeclStmt*> ifaces_;
    set<string> requested_;
    unordered_map<string, vector<string>> bases_;   // class -> base class / interfaces, for `where` constraints

    bool satisfies(const string& type, const string& want, int depth = 0) const {
        if (type == want) return true;
        auto it = bases_.find(type); if (it == bases_.end() || depth > 16) return false;
        for (auto& b : it->second) if (satisfies(TypeRef::parse(b).base, want, depth + 1)) return true;
        return false;
    }
    // `class C<T> where T : I` is checked here, at compile time; nothing of it reaches the VM.
    void checkConstraints(const Inst& in) {
        if (in.isIface) return;
        const ClassDeclStmt& c = *classes_.at(in.tmpl);
        for (size_t i = 0; i < c.typeConstraints.size() && i < in.args.size(); ++i) {
            const string& want = c.typeConstraints[i];
            if (want.empty() || want == "new()") continue;
            if (!satisfies(TypeRef::parse(in.args[i]).base, TypeRef::parse(want).base))
                throw runtime_error("type '" + in.args[i] + "' does not satisfy 'where " + c.typeParams[i] + " : " + want + "' of " + in.tmpl);
        }
    }
    deque<Inst> queue_;

    bool isTemplate(const Stmt* s) const {
        if (auto* c = dynamic_cast<const ClassDeclStmt*>(s)) return !c->typeParams.empty() && classes_.count(c->name) && classes_.at(c->name) == c;
        if (auto* i = dynamic_cast<const InterfaceDeclStmt*>(s)) return !i->typeParams.empty();
        return false;
    }
    size_t arity(const string& n, bool& isIface) const {
        auto c = classes_.find(n); if (c != classes_.end()) { isIface = false; return c->second->typeParams.size(); }
        auto i = ifaces_.find(n);  if (i != ifaces_.end()) { isIface = true;  return i->second->typeParams.size(); }
        return 0;
    }

    // Use-site rewrite: Box<int> -> Box_int (arguments rewritten first, so nesting resolves inside-out).
    void rewriteUse(TypeRef& r) {
        if (r.args.empty()) return;
        for (auto& a : r.args) { TypeRef t = TypeRef::parse(gsSourceType(a)); rewriteUse(t); a = t.str(); }
        bool isIface = false; size_t n = arity(r.base, isIface);
        if (n == 0 || n != r.args.size()) return;      // not a (matching) template: leave for sema to judge
        string name = mangle(r.base, r.args);
        if (requested_.insert(name).second) { queue_.push_back({r.base, r.args, name, isIface}); gsMonoInstances()[r.base].insert(name); }
        r.base = name; r.args.clear();
    }

    unique_ptr<Stmt> instantiate(const Inst& in) {
        checkConstraints(in);
        const vector<string>& params = in.isIface ? ifaces_.at(in.tmpl)->typeParams : classes_.at(in.tmpl)->typeParams;
        // T -> argument (already mangled/canonical), then the result goes through the normal use-site rewrite
        std::function<void(TypeRef&)> subst = [&](TypeRef& r) {
            for (auto& a : r.args) { TypeRef t = TypeRef::parse(a); subst(t); a = t.str(); }   // List<T> -> List<int>
            if (r.args.empty())
                for (size_t i = 0; i < params.size(); ++i)
                    if (r.base == params[i]) { TypeRef a = TypeRef::parse(in.args[i]); r.base = a.base; r.args = a.args; r.suffix = a.suffix + r.suffix; break; }
        };
        AstCloner c([this, &subst](TypeRef& r) { subst(r); rewriteUse(r); });
        if (!in.isIface) {
            auto cd = c.classDecl(*classes_.at(in.tmpl));
            bases_[in.name] = classes_.at(in.tmpl)->baseList;
            cd->name = in.name; cd->typeParams.clear(); cd->typeConstraints.clear();
            return cd;
        }
        auto id = c.stmt(ifaces_.at(in.tmpl));
        auto* ip = static_cast<InterfaceDeclStmt*>(id.get());
        ip->name = in.name; ip->typeParams.clear();
        return id;
    }
};
