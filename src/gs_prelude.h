#pragma once
// The prelude: G# sources in module/prelude that are added to a program only when it uses them.
#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_ast_clone.h"
#include "gs_variadic.h"
#include <set>

inline vector<unique_ptr<Stmt>> gsParsePrelude(const string& moduleDir, const string& file, const std::set<int>& packs = {}) {
    string path = moduleDir + "/prelude/" + file;
    std::ifstream f(path);
    if (!f) throw runtime_error("cannot open the prelude file " + path);
    std::stringstream ss; ss << f.rdbuf();
    Lexer lex(ss.str()); auto toks = lex.tokenize();
    Parser p(Variadics(std::move(toks), true).run(packs));
    return p.parseProgram();
}

inline void gsAddPrelude(const string& moduleDir, const string& userSrc, vector<unique_ptr<Stmt>>& stmts) {
    auto className = [](const Stmt* s) { auto* c = dynamic_cast<const ClassDeclStmt*>(s); return c ? c->name : string(); };

    if (!gsTupleEmitted().empty()) {                                    // only the lengths that are used
        std::set<int> packs; for (auto& kv : gsTupleEmitted()) packs.insert(kv.first);
        for (auto& s : gsParsePrelude(moduleDir, "Tuple.gs", packs)) stmts.push_back(std::move(s));
    }

    bool ownMath = false;
    for (auto& s : stmts) ownMath = ownMath || className(s.get()) == "Math";
    if (ownMath || userSrc.find("Math.") == string::npos) return;
    static const std::set<string> inGs = { "Min", "Max", "Abs", "Sign", "Clamp", "ToRadians", "ToDegrees", "PI", "E" };
    bool used = false;
    AstCloner cl;
    cl.exprHook = [&used](const Expr* e, const AstCloner&) -> unique_ptr<Expr> {
        auto* f = dynamic_cast<const FieldExpr*>(e);
        auto* o = f ? dynamic_cast<const VarExpr*>(f->obj.get()) : nullptr;
        if (!o || o->name != "Math" || !inGs.count(f->field)) return nullptr;
        used = true;
        auto v = make_unique<VarExpr>(); v->line = o->line; v->col = o->col; v->name = "Math__";
        auto n = make_unique<FieldExpr>(); n->line = f->line; n->col = f->col; n->nameCol = f->nameCol; n->field = f->field; n->obj = std::move(v);
        return n;
    };
    auto rewritten = cl.stmts(stmts);
    if (!used) return;
    stmts = std::move(rewritten);
    for (auto& s : gsParsePrelude(moduleDir, "Math.gs")) stmts.push_back(std::move(s));
}

// Natives: rewrites Result-returning declarations, turns System.load(x) into NativeLib.Load(x), adds NativeLib.
inline void gsAddNatives(const string& moduleDir, const string& userSrc, vector<unique_ptr<Stmt>>& stmts) {
    if (userSrc.find("native ") == string::npos && userSrc.find("System.load") == string::npos) return;
    AstCloner cl;
    cl.exprHook = [](const Expr* e, const AstCloner&) -> unique_ptr<Expr> {
        auto* f = dynamic_cast<const FieldExpr*>(e);
        auto* o = f ? dynamic_cast<const VarExpr*>(f->obj.get()) : nullptr;
        if (!o || o->name != "System" || f->field != "load") return nullptr;
        auto v = make_unique<VarExpr>(); v->line = o->line; v->col = o->col; v->name = "NativeLib";
        auto n = make_unique<FieldExpr>(); n->line = f->line; n->col = f->col; n->field = "Load"; n->obj = std::move(v); return n;
    };
    stmts = cl.stmts(stmts);
    for (auto& s : gsParsePrelude(moduleDir, "Native.gs")) stmts.push_back(std::move(s));
    for (auto& s : stmts) {
        auto* c = dynamic_cast<ClassDeclStmt*>(s.get()); if (!c) continue;
        for (size_t i = 0; i < c->members.size(); ++i) {
            const FuncStmt* f = c->members[i].method.get();
            if (!f || !f->isNative || f->returnType.compare(0, 6, "Result") != 0 || f->returnTypeArgs.empty()) continue;
            Lexer lex(gsResultNative(c->name, *f, f->returnTypeArgs[0])); auto toks = lex.tokenize(); Parser p(toks);
            auto parsed = p.parseProgram();
            auto* t = static_cast<ClassDeclStmt*>(parsed[0].get());
            c->members[i] = std::move(t->members[1]);
            c->members.push_back(std::move(t->members[0]));      // the raw native (its return type is not Result)
        }
    }
}
