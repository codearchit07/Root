#pragma once
// Variadic generics (`<T...>`), expanded on the token stream before parsing: each pack length that a program uses
// becomes an ordinary template, so the parser, monomorphizer and VM need to know nothing about packs.
//   class C<T...> { T... Item; }     fn f<H, T...>(H head, T... rest)
//   x...  (inside a list: one entry per element; otherwise the statement or member is repeated)
//   sizeof...(T)     for (x in args) { .. }   (unrolled, one block per element)
#include "gs_types.h"
#include <map>
#include <set>
#include <functional>

class Variadics {
    using Toks = vector<Token>;
    struct Tmpl { string name; size_t from, to; bool isClass; int fixedTypes{0}, fixedParams{0}; size_t unit{0}; std::set<string> valuePacks, memberPacks; string typePack; std::set<int> arities, done; };
    vector<Toks> units_;
    size_t cur_{0};
    vector<Tmpl> tmpls_;
    bool tupleStyle_;                                        // prelude classes are named Tuple2, Tuple3; user ones C__2

    static bool is(const Toks& t, size_t i, const char* s) { return i < t.size() && t[i].lexeme == s; }
    static bool dots(const Toks& t, size_t i) { return i + 1 < t.size() && t[i].type == TT::DotDot && t[i + 1].type == TT::Dot; }
    static bool open(const Token& k) { return k.lexeme == "(" || k.lexeme == "[" || k.lexeme == "{"; }
    static bool close(const Token& k) { return k.lexeme == ")" || k.lexeme == "]" || k.lexeme == "}"; }
    static Token tok(const Token& like, TT type, const string& lex) { Token k = like; k.type = type; k.lexeme = lex; k.isCharLiteral = false; k.isFloatLiteral = false; return k; }
    static size_t matching(const Toks& t, size_t i) {
        int d = 0;
        for (; i < t.size(); ++i) { if (open(t[i])) ++d; else if (close(t[i]) && --d == 0) return i; }
        throw runtime_error("variadic template: unbalanced brackets");
    }
    static size_t angleEnd(const Toks& t, size_t i) {        // t[i] == "<": the matching ">" if this is a type list, else 0
        int d = 0;
        for (; i < t.size(); ++i) {
            const string& s = t[i].lexeme;
            if (s == "<") ++d;
            else if (s == ">") { if (--d == 0) return i; }
            else if (!(s == "," || s == "." || s == ".." || s == "[" || s == "]" || s == "(" || s == ")" || (!s.empty() && (isalpha((unsigned char)s[0]) || s[0] == '_')))) return 0;
        }
        return 0;
    }
    static vector<Toks> split(const Toks& t, size_t a, size_t b) {   // top-level comma separated items of [a, b)
        vector<Toks> out; Toks cur; int d = 0;
        for (size_t i = a; i < b; ++i) {
            const string& s = t[i].lexeme;
            if (open(t[i]) || s == "<") ++d; else if (close(t[i]) || s == ">") --d;
            if (s == "," && d == 0) { out.push_back(cur); cur.clear(); } else cur.push_back(t[i]);
        }
        if (!cur.empty()) out.push_back(cur);
        return out;
    }
    static bool hasDots(const Toks& t) { for (size_t i = 0; i < t.size(); ++i) if (dots(t, i)) return true; return false; }
    static Toks element(const Tmpl& m, const Toks& t, int i) {      // the i-th copy of an expansion
        Toks out;
        for (size_t k = 0; k < t.size(); ++k) {
            if (dots(t, k)) { ++k; continue; }
            Token c = t[k];
            if (c.lexeme == m.typePack || m.valuePacks.count(c.lexeme)) c.lexeme += "__" + to_string(i);
            else if (m.memberPacks.count(c.lexeme)) c.lexeme += to_string(i);
            out.push_back(c);
        }
        return out;
    }
    static bool isFoldOp(const string& s) { return s == "+" || s == "-" || s == "*" || s == "/" || s == "&&" || s == "||" || s == "&" || s == "|" || s == "^"; }
    static bool usesPack(const Tmpl& m, const Toks& t) { for (auto& k : t) if (m.valuePacks.count(k.lexeme) || m.memberPacks.count(k.lexeme)) return true; return false; }
    // C++ folds: (E op ...)  (... op E)  (init op ... op E)  (E op ... op init)
    static bool fold(const Tmpl& m, const Toks& t, size_t a, size_t b, int n, Toks& out) {
        int d = 0; size_t at = 0; bool found = false;
        for (size_t i = a; i + 1 < b && !found; ++i) {
            if (open(t[i])) ++d; else if (close(t[i])) --d;
            else if (d == 0 && dots(t, i) && ((i > a && isFoldOp(t[i - 1].lexeme)) || (i + 2 < b && isFoldOp(t[i + 2].lexeme)))) { at = i; found = true; }
        }
        if (!found) return false;
        bool before = at > a && isFoldOp(t[at - 1].lexeme), after = at + 2 < b && isFoldOp(t[at + 2].lexeme);
        const Token op = before ? t[at - 1] : t[at + 2];
        Toks left = before ? lists(m, Toks(t.begin() + a, t.begin() + at - 1), n) : Toks();
        Toks right = after ? lists(m, Toks(t.begin() + at + 3, t.begin() + b), n) : Toks();
        bool packLeft = before && (!after || usesPack(m, left));          // right fold when the pack is on the left
        const Toks& pat = packLeft ? left : right;
        if (!usesPack(m, pat)) throw runtime_error("line " + to_string(t[at].line) + ": a fold needs a parameter pack");
        Toks init = before && after ? (packLeft ? right : left) : Toks();
        const Token lp = tok(op, TT::LParen, "("), rp = tok(op, TT::RParen, ")");
        auto wrap = [&](const Toks& x) { Toks r{ lp }; r.insert(r.end(), x.begin(), x.end()); r.push_back(rp); return r; };
        auto join = [&](const Toks& x, const Toks& y) { Toks r = x; r.push_back(op); r.insert(r.end(), y.begin(), y.end()); return wrap(r); };
        vector<Toks> el; for (int k = 0; k < n; ++k) el.push_back(wrap(element(m, pat, k)));
        Toks acc = init.empty() ? Toks() : wrap(init);
        if (packLeft) for (int k = n - 1; k >= 0; --k) acc = acc.empty() ? el[(size_t)k] : join(el[(size_t)k], acc);
        else for (int k = 0; k < n; ++k) acc = acc.empty() ? el[(size_t)k] : join(acc, el[(size_t)k]);
        if (acc.empty()) {
            if (op.lexeme == "&&") acc = { tok(op, TT::KwTrue, "true") };
            else if (op.lexeme == "||") acc = { tok(op, TT::KwFalse, "false") };
            else throw runtime_error("line " + to_string(t[at].line) + ": '" + op.lexeme + "' fold over an empty pack needs an initial value");
        }
        out = wrap(acc);
        return true;
    }
    // lists: expand the entries that carry `...`
    static Toks lists(const Tmpl& m, const Toks& t, int n) {
        Toks out;
        for (size_t i = 0; i < t.size(); ++i) {
            bool angle = t[i].lexeme == "<" && angleEnd(t, i);
            if (!(t[i].lexeme == "(" || t[i].lexeme == "[" || angle)) { out.push_back(t[i]); continue; }
            size_t e = angle ? angleEnd(t, i) : matching(t, i);
            if (t[i].lexeme == "(") { Toks f; if (fold(m, t, i + 1, e, n, f)) { out.insert(out.end(), f.begin(), f.end()); i = e; continue; } }
            Toks items; bool any = false;
            for (auto& raw : split(t, i + 1, e)) {
                Toks it = lists(m, raw, n);
                vector<Toks> copies;
                if (hasDots(it)) for (int k = 0; k < n; ++k) copies.push_back(element(m, it, k)); else copies.push_back(it);
                for (auto& c : copies) { if (any) items.push_back(tok(t[i], TT::Comma, ",")); items.insert(items.end(), c.begin(), c.end()); any = true; }
            }
            if (!(angle && items.empty())) { out.push_back(t[i]); out.insert(out.end(), items.begin(), items.end()); out.push_back(t[e]); }
            i = e;
        }
        return out;
    }
    // statements / members of a brace body
    static Toks body(const Tmpl& m, const Toks& t, int n) {
        Toks out;
        for (size_t i = 0; i < t.size(); ) {
            size_t j = i, brace = 0; bool hasBrace = false; int d = 0;
            for (; j < t.size(); ++j) {
                if (t[j].lexeme == "{" && d == 0) { brace = j; hasBrace = true; j = matching(t, j); break; }
                if (open(t[j])) ++d; else if (close(t[j])) --d;
                else if (t[j].lexeme == ";" && d == 0) break;
            }
            if (j >= t.size()) j = t.size() - 1;
            Toks unit;
            if (hasBrace) {
                Toks head(t.begin() + i, t.begin() + brace);
                // `fn At...() { return this.Item...; }`: the member repeats, so its body must not expand on its own
                Toks raw(t.begin() + brace + 1, t.begin() + j);
                Toks inner = hasDots(lists(m, head, n)) ? raw : body(m, raw, n);
                // for (x in pack) { .. }  ->  one block per element
                size_t f = 0; while (f < head.size() && head[f].lexeme != "for") ++f;
                size_t in = f; while (in < head.size() && head[in].lexeme != "in") ++in;
                if (in + 1 < head.size() && m.valuePacks.count(head[in + 1].lexeme)) {
                    out.insert(out.end(), head.begin(), head.begin() + f);
                    for (int k = 0; k < n; ++k) {
                        const Token& at = head[f];
                        out.push_back(tok(at, TT::LBrace, "{"));
                        out.push_back(tok(at, TT::KwLet, "let")); out.push_back(head[in - 1]); out.push_back(tok(at, TT::Eq, "="));
                        out.push_back(tok(at, TT::Ident, head[in + 1].lexeme + "__" + to_string(k))); out.push_back(tok(at, TT::Semi, ";"));
                        out.insert(out.end(), inner.begin(), inner.end());
                        out.push_back(tok(at, TT::RBrace, "}"));
                    }
                    i = j + 1; continue;
                }
                unit = lists(m, head, n);
                bool repeat = hasDots(unit);
                unit.push_back(t[brace]); unit.insert(unit.end(), inner.begin(), inner.end()); unit.push_back(t[j]);
                if (repeat) { for (int k = 0; k < n; ++k) { Toks c = element(m, unit, k); out.insert(out.end(), c.begin(), c.end()); } i = j + 1; continue; }
            } else {
                unit = lists(m, Toks(t.begin() + i, t.begin() + j + 1), n);
                if (hasDots(unit)) { for (int k = 0; k < n; ++k) { Toks c = element(m, unit, k); out.insert(out.end(), c.begin(), c.end()); } i = j + 1; continue; }
            }
            out.insert(out.end(), unit.begin(), unit.end());
            i = j + 1;
        }
        return out;
    }
    string instName(const Tmpl& m, int n) const { return m.name + (tupleStyle_ ? "" : "__") + to_string(n); }

    Toks expand(const Tmpl& m, int n) const {
        const Toks& in_ = units_[m.unit];
        Toks t;
        for (size_t i = m.from; i < m.to; ++i) {
            if (in_[i].lexeme == "sizeof") {                  // sizeof...(T), or sizeof(T) / sizeof(args) naming a pack
                size_t p = dots(in_, i + 1) ? i + 3 : i + 1;
                if (is(in_, p, "(") && is(in_, p + 2, ")") && (in_[p + 1].lexeme == m.typePack || m.valuePacks.count(in_[p + 1].lexeme))) {
                    Token k = tok(in_[i], TT::Number, to_string(n)); k.number = n; t.push_back(k); i = p + 2; continue;
                }
            }
            t.push_back(in_[i]);
        }
        size_t b = 0; while (b < t.size() && t[b].lexeme != "{") ++b;
        if (b == t.size()) throw runtime_error("line " + to_string(t[0].line) + ": a variadic template needs a { } body");
        Toks out = lists(m, Toks(t.begin(), t.begin() + b), n);
        Toks inner = body(m, Toks(t.begin() + b + 1, t.end() - 1), n);
        out.push_back(t[b]); out.insert(out.end(), inner.begin(), inner.end()); out.push_back(t.back());
        if (m.isClass) for (auto& k : out) if (k.lexeme == m.name) k.lexeme = instName(m, n);     // declaration, ctors, self
        return out;
    }
    void find() {
        const Toks& in_ = units_[cur_];
        for (size_t i = 0; i + 2 < in_.size(); ++i) {
            bool cls = in_[i].lexeme == "class" || in_[i].lexeme == "struct";
            if (!(cls || in_[i].lexeme == "fn") || !is(in_, i + 2, "<")) continue;
            size_t e = angleEnd(in_, i + 2); if (!e) continue;
            auto tps = split(in_, i + 3, e);
            if (tps.empty() || !hasDots(tps.back())) continue;
            Tmpl m; m.unit = cur_; m.name = in_[i + 1].lexeme; m.isClass = cls; m.typePack = tps.back()[0].lexeme; m.fixedTypes = (int)tps.size() - 1;
            m.from = i; while (m.from > 0 && in_[m.from - 1].lexeme != ";" && in_[m.from - 1].lexeme != "}" && in_[m.from - 1].lexeme != "{") --m.from;
            size_t b = e; while (b < in_.size() && in_[b].lexeme != "{") ++b;
            if (b == in_.size()) continue;
            m.to = matching(in_, b) + 1;
            for (size_t k = e; k + 2 < m.to; ++k) {
                if (in_[k].lexeme == m.typePack && dots(in_, k + 1) && k + 3 < m.to && in_[k + 3].type == TT::Ident) m.valuePacks.insert(in_[k + 3].lexeme);
                if (in_[k + 1].lexeme == ":" && is(in_, k + 2, m.typePack.c_str()) && dots(in_, k + 3)) m.valuePacks.insert(in_[k].lexeme);
                if (in_[k].lexeme == "fn" && dots(in_, k + 2)) m.memberPacks.insert(in_[k + 1].lexeme);
            }
            if (cls)                                           // `T... Item;` declares Item0, Item1, ..  (ctor params stay a__i)
                for (size_t k = b; k + 4 < m.to; ++k)
                    if (in_[k].lexeme == m.typePack && dots(in_, k + 1) && in_[k + 4].lexeme == ";") { m.memberPacks.insert(in_[k + 3].lexeme); m.valuePacks.erase(in_[k + 3].lexeme); }
            if (!cls) {
                size_t p = e + 1;
                if (is(in_, p, "(")) for (auto& it : split(in_, p + 1, matching(in_, p))) if (!hasDots(it)) ++m.fixedParams;
            }
            if (cls)                                           // fixed constructor parameters, for `new C(a, b)`
                for (size_t k = b; k + 1 < m.to; ++k)
                    if (in_[k].lexeme == m.name && in_[k + 1].lexeme == "(" && in_[k - 1].lexeme != "new") {
                        for (auto& it : split(in_, k + 2, matching(in_, k + 1))) if (!hasDots(it)) ++m.fixedParams;
                        break;
                    }
            tmpls_.push_back(m);
            i = m.to - 1;
        }
    }
    void addArity(Tmpl& m, int n, const Token& at) {
        if (n < 0) return;
        if (n > 32) throw runtime_error("line " + to_string(at.line) + ": '" + m.name + "' expands to more than 32 pack elements");
        m.arities.insert(n);
    }
    // record the pack lengths used in `t` and give class uses their instance name
    void scan(Toks& t) {
        for (size_t i = 0; i < t.size(); ++i) {
            if (t[i].type != TT::Ident || (i && (t[i - 1].lexeme == "fn" || t[i - 1].lexeme == "class"))) continue;
            for (auto& m : tmpls_) {
                if (t[i].lexeme != m.name) continue;
                size_t e = is(t, i + 1, "<") ? angleEnd(t, i + 1) : 0;
                if (e) {
                    int n = (int)split(t, i + 2, e).size() - m.fixedTypes;
                    addArity(m, n, t[i]);
                    if (m.isClass && n >= 0) t[i].lexeme = instName(m, n);
                } else if (m.isClass && i && t[i - 1].lexeme == "new" && is(t, i + 1, "(")) {     // new C(a, b): types are inferred later
                    int n = (int)split(t, i + 2, matching(t, i + 1)).size() - m.fixedParams;
                    addArity(m, n, t[i]);
                    if (n >= 0) t[i].lexeme = instName(m, n);
                } else if (!m.isClass && is(t, i + 1, "(")) addArity(m, (int)split(t, i + 2, matching(t, i + 1)).size() - m.fixedParams, t[i]);
            }
        }
    }
public:
    Variadics(vector<Toks> units, bool tupleStyle = false) : units_(std::move(units)), tupleStyle_(tupleStyle) { for (cur_ = 0; cur_ < units_.size(); ++cur_) find(); }
    Variadics(Toks in, bool tupleStyle = false) : Variadics(vector<Toks>{ std::move(in) }, tupleStyle) {}

    // Expands all units together. Copies of a template declared in another file move into unit 0 (the program), so
    // the later passes treat them like local templates; `moved` collects their identifiers for library selection.
    // `forced`: pack lengths needed although no token mentions them (tuple syntax).
    vector<Toks> runAll(const std::set<int>& forced = {}, string* moved = nullptr) {
        if (tmpls_.empty()) return units_;
        vector<Toks> rest(units_.size());
        vector<size_t> pos(units_.size(), 0);
        vector<vector<size_t>> cut(tmpls_.size());
        vector<size_t> where(tmpls_.size());                       // position of each removed template inside rest[unit]
        for (size_t x = 0; x < tmpls_.size(); ++x) {
            Tmpl& m = tmpls_[x]; size_t u = m.unit;
            rest[u].insert(rest[u].end(), units_[u].begin() + pos[u], units_[u].begin() + m.from);
            where[x] = rest[u].size(); pos[u] = m.to;
            for (int n : forced) m.arities.insert(n);
        }
        for (size_t u = 0; u < units_.size(); ++u) rest[u].insert(rest[u].end(), units_[u].begin() + pos[u], units_[u].end());
        for (auto& r : rest) scan(r);
        std::map<std::pair<size_t, int>, Toks> made;
        for (bool more = true; more; ) {                      // a copy may use further lengths (recursion on `rest...`)
            more = false;
            for (size_t x = 0; x < tmpls_.size(); ++x)
                for (int n : std::set<int>(tmpls_[x].arities))
                    if (!made.count({ x, n })) { Toks c = expand(tmpls_[x], n); scan(c); made[{ x, n }] = std::move(c); more = true; }
        }
        for (size_t x = tmpls_.size(); x-- > 0; ) {             // back to front keeps the positions valid
            if (tmpls_[x].unit != 0) continue;
            Toks all; for (auto& kv : made) if (kv.first.first == x) all.insert(all.end(), kv.second.begin(), kv.second.end());
            rest[0].insert(rest[0].begin() + where[x], all.begin(), all.end());
        }
        for (auto& kv : made) if (tmpls_[kv.first.first].unit != 0) {
            auto at = rest[0].end(); if (!rest[0].empty() && rest[0].back().type == TT::End) --at;
            rest[0].insert(at, kv.second.begin(), kv.second.end());
            if (moved) for (auto& k : kv.second) *moved += k.lexeme + " ";
        }
        // a module declaration that uses a variadic template is compiled with the program too, so its calls are instantiated
        for (size_t u = 1; u < rest.size(); ++u) {
            Toks keep, &t = rest[u];
            for (size_t i = 0; i < t.size(); ) {
                size_t j = i; int d = 0;
                for (; j < t.size(); ++j) {
                    if (t[j].lexeme == "{" && d == 0) { j = matching(t, j); break; }
                    if (open(t[j])) ++d; else if (close(t[j])) --d; else if (t[j].lexeme == ";" && d == 0) break;
                }
                if (j >= t.size()) j = t.size() - 1;
                bool uses = false;
                for (size_t k = i; k + 1 <= j && !uses; ++k)
                    for (auto& m : tmpls_) if (t[k].type == TT::Ident && (t[k].lexeme == m.name || (m.isClass && t[k].lexeme.compare(0, m.name.size() + 2, m.name + "__") == 0))
                                               && t[i].lexeme != "package" && t[i].lexeme != "import") { uses = true; break; }
                if (uses) {
                    auto at = rest[0].end(); if (!rest[0].empty() && rest[0].back().type == TT::End) --at;
                    rest[0].insert(at, t.begin() + i, t.begin() + j + 1);
                    if (moved) for (size_t k = i; k <= j; ++k) *moved += t[k].lexeme + " ";
                } else keep.insert(keep.end(), t.begin() + i, t.begin() + j + 1);
                i = j + 1;
            }
            t = std::move(keep);
        }
        return rest;
    }
    Toks run(const std::set<int>& forced = {}) { return runAll(forced)[0]; }
};
