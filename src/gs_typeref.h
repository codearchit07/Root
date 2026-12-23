#pragma once
// Canonical type strings used by the AST: Name<Arg,Arg<..>>  followed by optional suffix of '*' then "[]" repeats.
// (The parser stores nested generic arguments in this form; see Parser::parseTypeArgList.)
#include "gs_types.h"

struct TypeRef {
    string base;            // simple/qualified name, no args, no suffix
    vector<string> args;    // canonical strings
    string suffix;          // "*"... then "[]"...

    static TypeRef parse(const string& s) {
        TypeRef t; size_t n = s.size(), i = 0;
        while (i < n && s[i] != '<' && s[i] != '*' && !(s[i] == '[' && i + 1 < n && s[i + 1] == ']')) ++i;
        t.base = s.substr(0, i);
        if (i < n && s[i] == '<') {
            int depth = 1; size_t start = ++i;
            for (; i < n && depth > 0; ++i) {
                if (s[i] == '<') ++depth;
                else if (s[i] == '>') { if (--depth == 0) break; }
                else if (s[i] == ',' && depth == 1) { t.args.push_back(s.substr(start, i - start)); start = i + 1; }
            }
            t.args.push_back(s.substr(start, i - start));
            if (i < n) ++i;                       // past '>'
        }
        t.suffix = s.substr(i);
        return t;
    }
    string str() const {
        string r = base;
        if (!args.empty()) { r += '<'; for (size_t i = 0; i < args.size(); ++i) r += (i ? "," : "") + args[i]; r += '>'; }
        return r + suffix;
    }
};

// The spelling the parser uses for primitives, so `int32`, `i32` and `int` name the same generic instance.
inline string gsSourceType(const string& s) {
    static const map<string, string> m = {{"i32","int"},{"int32","int"},{"i64","long"},{"int64","long"},{"i8","byte"},{"i16","short"},{"int16","short"},
        {"u32","uint"},{"uint32","uint"},{"u8","uint8"},{"u16","uint16"},{"u64","uint64"},{"f32","float"},{"float32","float"},{"f64","float64"},{"double","float64"},{"boolean","bool"}};
    TypeRef r = TypeRef::parse(s);
    auto it = m.find(r.base); if (it != m.end()) r.base = it->second;
    for (auto& a : r.args) a = gsSourceType(a);
    return r.str();
}
