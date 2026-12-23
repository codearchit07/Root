#pragma once
// Chooses the library classes/functions (from imported module sources) that a program actually uses, so the typed
// backend compiles only those. Name-based and conservative: a top-level library declaration is selected when its name
// occurs as an identifier in the program or in an already selected declaration (transitive closure).
#include "gs_lexer.h"
#include "gs_ast.h"
#include <deque>
#include <set>
#include <map>

inline vector<const Stmt*> gsSelectLibrary(const std::string& userSrc, std::deque<vector<unique_ptr<Stmt>>>& units,
                                            const std::deque<std::string>& srcs) {
    auto identsOf = [](const std::string& text) {
        std::set<std::string> ids;
        Lexer lx(text); for (auto& tk : lx.tokenize()) if (!tk.lexeme.empty() && (isalpha((unsigned char)tk.lexeme[0]) || tk.lexeme[0] == '_')) ids.insert(tk.lexeme);
        return ids;
    };
    auto declName = [](const Stmt* s) -> std::string {
        if (auto* c = dynamic_cast<const ClassDeclStmt*>(s)) return c->name;
        if (auto* i = dynamic_cast<const InterfaceDeclStmt*>(s)) return i->name;
        if (auto* e = dynamic_cast<const EnumDeclStmt*>(s)) return e->name;
        if (auto* d = dynamic_cast<const DelegateDeclStmt*>(s)) return d->name;
        if (auto* f = dynamic_cast<const FuncStmt*>(s)) return f->name;
        return "";
    };
    struct Item { const Stmt* s; std::string name; std::set<std::string> ids; bool taken{false}; bool emit{true}; };
    vector<Item> items;
    for (size_t u = 0; u < units.size() && u < srcs.size(); ++u) {
        std::vector<std::string> lines; { std::stringstream ss(srcs[u]); std::string l; while (std::getline(ss, l)) lines.push_back(l); }
        auto& st = units[u];
        for (size_t i = 0; i < st.size(); ++i) {
            std::string n = declName(st[i].get()); if (n.empty()) continue;
            int from = std::max(1, st[i]->line), to = (i + 1 < st.size()) ? st[i + 1]->line - 1 : (int)lines.size();
            std::string text; for (int k = from; k <= to && k <= (int)lines.size(); ++k) { text += lines[(size_t)k - 1]; text += '\n'; }
            bool gen = false;
            if (auto* c = dynamic_cast<const ClassDeclStmt*>(st[i].get())) gen = !c->typeParams.empty();
            else if (auto* ii = dynamic_cast<const InterfaceDeclStmt*>(st[i].get())) gen = !ii->typeParams.empty();
            else if (auto* f = dynamic_cast<const FuncStmt*>(st[i].get())) gen = !f->typeParams.empty();
            items.push_back({ st[i].get(), n, identsOf(text), false, !gen });
        }
    }
    std::set<std::string> need = identsOf(userSrc);
    vector<const Stmt*> out; bool changed = true;
    while (changed) {
        changed = false;
        for (auto& it : items) if (!it.taken && need.count(it.name)) { it.taken = true; changed = true; if (it.emit) out.push_back(it.s); need.insert(it.ids.begin(), it.ids.end()); }
    }
    return out;
}
