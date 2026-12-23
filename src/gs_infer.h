#pragma once
// Runs the Typer on the program BEFORE monomorphization (it understands generic types) to fill in what was left out:
// generic call arguments `f(5)` -> `f<int>(5)`, and tuple literals `(a, 2)` -> `new Tuple2<int,int>(a, 2)`.
#include "gs_ast.h"
#include "gs_ast_clone.h"
#include "gs_typer.h"
#include <deque>

inline void gsInferTypes(vector<unique_ptr<Stmt>>& user, std::deque<vector<unique_ptr<Stmt>>>& units) {
    Typer ty; ty.infer = true;
    for (auto& u : units) ty.addUnit(u);
    ty.run(user);
    AstCloner cl;
    std::set<string> generic;
    for (auto& s : user) if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) if (!c->typeParams.empty()) generic.insert(c->name);
    cl.exprHook = [&generic, &ty](const Expr* e, const AstCloner& c) -> unique_ptr<Expr> {
        if (auto* n = dynamic_cast<const NewExpr*>(e)) if (n->typeArgs.empty() && generic.count(n->typeName))
            throw runtime_error("line " + to_string(n->line) + ": cannot infer the type arguments of 'new " + n->typeName.substr(0, n->typeName.find("__")) + "(..)'; write them or declare the variable's type");
        if (auto* k = dynamic_cast<const CallExpr*>(e)) if (auto* f = dynamic_cast<const FieldExpr*>(k->callee.get())) {
            string ext = k->target ? ty.extensionName(k->target) : string();
            if (!ext.empty()) {                                  // recv.m(a) -> zz_ext_T_m(recv, a)
                auto v = make_unique<VarExpr>(); v->line = k->line; v->col = k->col; v->name = ext;
                auto n = make_unique<CallExpr>(); n->line = k->line; n->col = k->col; n->callee = std::move(v);
                n->args.push_back(c.expr(f->obj.get()));
                for (auto& a : k->args) n->args.push_back(c.expr(a.get()));
                if (!k->argNames.empty()) { n->argNames = k->argNames; n->argNames.insert(n->argNames.begin(), ""); }
                return n;
            }
        }
        auto* t = dynamic_cast<const TupleLitExpr*>(e); if (!t) return nullptr;
        auto n = make_unique<NewExpr>(); n->line = t->line; n->typeName = "Tuple" + to_string(t->elems.size());
        for (size_t i = 0; i < t->elems.size(); ++i) {
            if (i >= t->elemTypes.size() || t->elemTypes[i] == "?" || t->elemTypes[i] == "null")
                throw runtime_error("line " + to_string(t->line) + ": cannot infer the type of tuple element " + to_string(i) + "; declare the tuple type");
            n->typeArgs.push_back(gsSourceType(t->elemTypes[i])); n->args.push_back(c.expr(t->elems[i].get()));
        }
        return n;
    };
    user = cl.stmts(user);
    gsLowerExtensions(user);          // fresh nodes: annotations of this run are not carried over
}
