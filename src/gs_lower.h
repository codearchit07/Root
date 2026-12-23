#pragma once
// Source-level lowerings, done on the program before monomorphization: later passes and the VM never see them.
#include "gs_ast.h"
#include "gs_ast_clone.h"
#include <set>

inline string gsExtName(const string& type, const string& method) {
    string n = "zz_ext_";
    for (char c : type) n += isalnum((unsigned char)c) ? c : '_';
    return n + "_" + method;
}

// `new Cell[n]` (Cell a class with a constructor that needs no arguments) -> `zz_array<Cell>(n)`, a G# generic that
// constructs every element, so an object array never has unset entries.
inline void gsDefaultObjects(vector<unique_ptr<Stmt>>& stmts, const vector<unique_ptr<Stmt>>& helper) {
    std::set<string> make;
    for (auto& s : stmts) if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) {
        if (c->isStaticClass || c->isAbstract || c->isNative) continue;
        for (auto& k : c->ctors) {
            bool all = true; for (auto& p : k.params) all = all && p.defaultExpr != nullptr;
            if (all) make.insert(c->name);
        }
    }
    if (make.empty()) return;
    bool used = false;
    AstCloner cl;
    cl.exprHook = [&](const Expr* e, const AstCloner& c) -> unique_ptr<Expr> {
        auto* a = dynamic_cast<const NewArrayExpr*>(e);
        if (!a || !make.count(a->elemType) || !a->size) return nullptr;
        used = true;
        auto f = make_unique<VarExpr>(); f->line = a->line; f->col = a->col; f->name = "zz_array";
        auto call = make_unique<CallExpr>(); call->line = a->line; call->col = a->col; call->callee = std::move(f);
        string t = a->elemType;
        for (size_t i = 0; i < a->elemTypeArgs.size(); ++i) t += (i ? ", " : "<") + a->elemTypeArgs[i];
        if (!a->elemTypeArgs.empty()) t += ">";
        call->typeArgs.push_back(t); call->args.push_back(c.expr(a->size.get()));
        return call;
    };
    auto out = cl.stmts(stmts);
    if (!used) return;
    stmts = std::move(out);
    AstCloner copy;
    for (auto& s : helper) stmts.push_back(copy.stmt(s.get()));
}

// `extension T { fn m(..) }` -> one plain function per method with the receiver as first parameter.
inline void gsLowerExtensions(vector<unique_ptr<Stmt>>& stmts) {
    vector<unique_ptr<Stmt>> out;
    for (auto& s : stmts) {
        auto* x = dynamic_cast<const ExtensionStmt*>(s.get());
        if (!x) { out.push_back(std::move(s)); continue; }
        for (auto& m : x->methods) {
            if (!m.method) continue;
            AstCloner cl;
            cl.exprHook = [](const Expr* e, const AstCloner&) -> unique_ptr<Expr> {
                if (!dynamic_cast<const ThisExpr*>(e)) return nullptr;
                auto v = make_unique<VarExpr>(); v->line = e->line; v->col = e->col; v->name = "zz_self"; return v;
            };
            auto f = cl.func(*m.method);
            f->name = gsExtName(x->targetType, m.method->name);
            FuncStmt::Param self; self.name = "zz_self"; self.typeAnnot = x->targetType;
            f->params.insert(f->params.begin(), std::move(self));
            out.push_back(std::move(f));
        }
    }
    stmts = std::move(out);
}

// `native fn F(..) -> Result<T, String>` = a raw native returning T plus a G# wrapper that builds Ok / Err.
// Returns the G# source of the two members.
inline string gsResultNative(const string& cls, const FuncStmt& f, const string& okType) {
    string params, args;
    for (auto& p : f.params) {
        string t = p.typeAnnot;
        if (!p.typeArgs.empty()) { t += "<"; for (size_t i = 0; i < p.typeArgs.size(); ++i) t += (i ? ", " : "") + p.typeArgs[i]; t += ">"; }
        params += (params.empty() ? "" : ", ") + string(p.isMutRef ? "mut &" : "") + p.name + ": " + t;
        args += (args.empty() ? "" : ", ") + string(p.isMutRef ? "mut &" : "") + p.name;
    }
    return "public static class zz_tmp {\n"
           "  public static native fn zz_raw_" + f.name + "(" + params + ") -> " + okType + ";\n"
           "  public static fn " + f.name + "(" + params + ") -> Result<" + okType + ", String> {\n"
           "    " + okType + " zz_v = " + cls + ".zz_raw_" + f.name + "(" + args + ");\n"
           "    if (NativeLib.Failed()) { return Err(NativeLib.Error()); }\n"
           "    return Ok(zz_v);\n  }\n}\n";
}
