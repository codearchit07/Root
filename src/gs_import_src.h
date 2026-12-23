#pragma once
// Parses the SOURCE of every package a unit imports (transitively), so the monomorphizer can read library generic
// templates (List<T>, Dictionary<K,V>, ...). The units are only read; sema/codegen still see the original imports.
#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_packages.h"
#include <deque>
#include <set>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdlib>

// The names in the `import a.b;` lines of a token stream.
inline vector<string> gsImportsOf(const vector<Token>& t) {
    vector<string> out;
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        if (t[i].type != TT::KwImport && t[i].type != TT::KwPackage) continue;     // a package also sees its siblings
        string ns; size_t j = i + 1;
        for (; j < t.size() && t[j].type != TT::Semi; ++j) ns += t[j].lexeme;
        out.push_back(ns); i = j;
    }
    return out;
}
// Only reads and tokenizes: variadic templates are expanded over all files together before anything is parsed.
inline void gsCollectImportedUnits(const vector<Token>& root, const string& moduleDir, const string& projectRoot,
                                   const string& selfPath, vector<vector<Token>>& out, std::deque<string>& srcs) {
    std::set<string> seen;
    { char* rp = realpath(selfPath.c_str(), nullptr); seen.insert(rp ? rp : selfPath); free(rp); }
    std::function<void(const vector<Token>&)> gather;
    auto addFile = [&](const string& full) {
        char* rp = realpath(full.c_str(), nullptr); string key = rp ? rp : full; free(rp);
        if (!seen.insert(key).second) return;
        std::ifstream mf(full); std::stringstream mss; mss << mf.rdbuf();
        srcs.push_back(mss.str());
        Lexer mlex(mss.str()); auto mtoks = mlex.tokenize();
        out.push_back(mtoks);
        gather(mtoks);
    };
    auto importPackage = [&](const string& ns) {
        string rel = ns; for (auto& ch : rel) if (ch == '.') ch = '/';
        for (const string& r : {moduleDir, projectRoot}) {
            string dirPath = r + "/" + rel;
            DIR* d = opendir(dirPath.c_str());
            if (!d) continue;
            vector<string> files;
            while (auto* ent = readdir(d)) {
                string fn = ent->d_name;
                if (fn.size() > 3 && fn.compare(fn.size() - 3, 3, ".gs") == 0) files.push_back(fn);
            }
            closedir(d);
            sort(files.begin(), files.end());
            for (auto& fn : files) addFile(dirPath + "/" + fn);
        }
        for (auto& e : gspkg::filesOf(projectRoot, moduleDir, ns)) addFile(e.path);
    };
    gather = [&](const vector<Token>& unit) { for (auto& ns : gsImportsOf(unit)) importPackage(ns); };
    gather(root);
}
