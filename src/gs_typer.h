#pragma once
// Typer: gives every expression a precise canonical type (Expr::ty) after monomorphization.
//   primitives : i8 i16 i32 i64 u8 u16 u32 u64 f32 f64 bool char      (aliases int/long/float/double/byte/... folded)
//   references : String, ClassName, Erased<Generic,Args>, T[], T*      void, null, "?" (not resolved)
// The register VM picks typed opcodes (Add_i32, ...) and register classes from these strings.
#include "gs_ast.h"
#include "gs_lower.h"
#include "gs_typeref.h"
#include <unordered_map>
#include <unordered_set>
#include <map>

// enum names (registered while the Typer collects declarations): an enum value is an i32 in the typed backend
inline std::unordered_set<std::string>& gsEnumNames() { static std::unordered_set<std::string> s; return s; }

class Typer {
public:
    struct Diag { int line; string msg; };
    vector<Diag> diags;
    map<string, int> unresolved;      // node kind -> count of '?' results (coverage probe)
    int total = 0, typed = 0;

    // ---------------------------------------------------------------- canonical types
    static string canonPrim(const string& n) {
        static const unordered_map<string, string> m = {
            {"int","i32"},{"int32","i32"},{"long","i64"},{"int64","i64"},{"byte","i8"},{"int8","i8"},{"short","i16"},{"int16","i16"},
            {"uint","u32"},{"uint32","u32"},{"uint8","u8"},{"uint16","u16"},{"uint64","u64"},
            {"float","f32"},{"float32","f32"},{"double","f64"},{"float64","f64"},{"boolean","bool"},{"bool","bool"}};
        auto it = m.find(n); if (it == m.end() && gsEnumNames().count(n)) return "i32";
        return it == m.end() ? n : it->second;
    }
    static string canon(const string& t) {
        if (t.empty()) return t;
        TypeRef r = TypeRef::parse(t);
        r.base = canonPrim(r.base);
        for (auto& a : r.args) a = canon(a);
        return r.str();
    }
    static string typeStr(const string& name, const vector<string>& args) {
        TypeRef r = TypeRef::parse(name); r.args = args; return canon(r.str());
    }
    static bool isInt(const string& t)   { return t=="i8"||t=="i16"||t=="i32"||t=="i64"||t=="u8"||t=="u16"||t=="u32"||t=="u64"||t=="char"; }
    static bool isFloat(const string& t) { return t=="f32"||t=="f64"; }
    static bool isNum(const string& t)   { return isInt(t) || isFloat(t); }
    static bool isUnsigned(const string& t){ return t=="u8"||t=="u16"||t=="u32"||t=="u64"||t=="char"; }
    static int  bits(const string& t) {
        if (t=="i8"||t=="u8") return 8; if (t=="i16"||t=="u16"||t=="char") return 16;
        if (t=="i32"||t=="u32"||t=="f32") return 32; return 64;
    }
    // binary numeric promotion (C#-style): f64 > f32 > 64-bit > u32 mixed with signed -> i64 > everything else i32
    static string promote(const string& a, const string& b) {
        if (!isNum(a) || !isNum(b)) return "?";
        if (a=="f64"||b=="f64") return "f64";
        if (a=="f32"||b=="f32") return "f32";
        if (a=="u64"||b=="u64") return (a=="u64"&&b=="u64") || (isUnsigned(a)&&isUnsigned(b)) ? "u64" : "?";   // u64 with a signed type: no implicit common type
        if (a=="i64"||b=="i64") return "i64";
        if (a=="u32"||b=="u32") return (isUnsigned(a)&&isUnsigned(b)) ? "u32" : "i64";
        return "i32";
    }
    static string unaryPromote(const string& a) {
        if (!isNum(a)) return "?";
        if (isFloat(a) || a=="i64" || a=="u64" || a=="u32") return a;
        return "i32";
    }

    // ---------------------------------------------------------------- declarations
    Typer() {}
    string extensionName(const FuncStmt* f) const { auto it = extNames_.find(f); return it == extNames_.end() ? string() : it->second; }
    bool infer = false;   // pre-monomorphization run: fill in omitted generic arguments
    void runExtra(const Stmt* s) { stmt(s); }
    void addUnit(const vector<unique_ptr<Stmt>>& u) { for (auto& s : u) declare(s.get()); }

    void run(vector<unique_ptr<Stmt>>& program) {
        for (auto& s : program) declare(s.get());
        for (auto& s : program) stmt(s.get());
    }

private:
    struct Sig { const vector<FuncStmt::Param>* params{nullptr}; string rt; vector<string> rta; const vector<string>* tps{nullptr}; const FuncStmt* decl{nullptr}; };
    static Sig sigOf(const FuncStmt* f) { return { &f->params, f->returnType, f->returnTypeArgs, &f->typeParams, f }; }
    struct Fn { Sig f; bool isStatic; };
    struct ClassInfo {
        string name; vector<string> typeParams; vector<string> bases; bool isIface{false};
        unordered_map<string, pair<string,bool>> fields;      // name -> (canonical type, isStatic)
        unordered_map<string, vector<Fn>> methods;
    };
    unordered_map<string, ClassInfo> classes_;
    unordered_map<string, const ClassDeclStmt*> genericDecls_;   // generic classes, for `new C(args)`
    unordered_map<string, vector<Fn>> funcs_;                 // top-level functions
    unordered_map<const FuncStmt*, string> extNames_;          // extension method -> the function it is lowered to
    unordered_map<string, ClassInfo> extensions_;             // canonical target type -> extension methods
    unordered_set<string> enums_;
    unordered_map<string, string> delegates_;
    struct DSig { string ret; vector<string> ps; };
    unordered_map<string, DSig> dsig_;                          // delegate name -> signature (types of lambda parameters come from here)
    string varExpect_;                                           // expected data-enum type for the variant call about to be typed: `Ok(5)` has no type of its own
    void expectVariant(const Expr* v, const string& t) { if (infer) if (auto* n = dynamic_cast<const NewExpr*>(v)) if (n->typeArgs.empty()) {   // C<..> x = new C(..)
            TypeRef r = TypeRef::parse(t); if (r.base == n->typeName && !r.args.empty()) { vector<string> a; for (auto& s : r.args) a.push_back(gsSourceType(s)); const_cast<NewExpr*>(n)->typeArgs = a; } }
        if (auto* c = dynamic_cast<const CallExpr*>(v)) if (auto* ve = dynamic_cast<const VarExpr*>(c->callee.get())) if (gsVariantOwners().count(ve->name)) varExpect_ = t; }
    string lamExpect_;                                           // delegate type expected by the lambda about to be typed

    string curClass_; string curRet_; vector<unordered_map<string,string>> scopes_;

    void declare(const Stmt* s) {
        if (auto* c = dynamic_cast<const ClassDeclStmt*>(s)) {
            ClassInfo ci; ci.name = c->name; ci.typeParams = c->typeParams;
            for (auto& b : c->baseList) ci.bases.push_back(canon(b));
            for (auto& m : c->members) {
                if (m.kind == ClassMember::Kind::Field) ci.fields[m.fieldName] = { typeStr(m.fieldType, m.fieldTypeArgs), m.isStatic };
                else if (m.kind == ClassMember::Kind::Property && m.property) ci.fields[m.property->name] = { canon(m.property->typeName), m.isStatic };
                else if (m.method) ci.methods[m.method->name].push_back({ sigOf(m.method.get()), m.isStatic });
            }
            classes_[c->name] = std::move(ci);
            if (!c->typeParams.empty()) genericDecls_[c->name] = c;
        } else if (auto* i = dynamic_cast<const InterfaceDeclStmt*>(s)) {
            ClassInfo ci; ci.name = i->name; ci.typeParams = i->typeParams; ci.isIface = true;
            for (auto& b : i->baseInterfaces) ci.bases.push_back(canon(b));
            classes_[i->name] = std::move(ci);
            ifaceDecls_[i->name] = i;
        } else if (auto* st = dynamic_cast<const StructDeclStmt*>(s)) {
            ClassInfo ci; ci.name = st->name;
            for (auto& f : st->fields) ci.fields[f.name] = { canon(f.typeName), false };
            classes_[st->name] = std::move(ci);
        } else if (auto* e = dynamic_cast<const EnumDeclStmt*>(s)) { enums_.insert(e->name); gsEnumNames().insert(e->name); }
        else if (auto* d = dynamic_cast<const DelegateDeclStmt*>(s)) { delegates_[d->name] = canon(d->returnType); DSig sg; sg.ret = canon(d->returnType); if (sg.ret.empty()) sg.ret = "void"; for (auto& p : d->params) sg.ps.push_back(typeStr(p.typeAnnot, p.typeArgs)); dsig_[d->name] = sg; }
        else if (auto* f = dynamic_cast<const FuncStmt*>(s)) { funcs_[f->name].push_back({ sigOf(f), true }); }
        else if (auto* x = dynamic_cast<const ExtensionStmt*>(s)) {
            auto& ci = extensions_[canon(x->targetType)];
            for (auto& m : x->methods) if (m.method) {
                ci.methods[m.method->name].push_back({ sigOf(m.method.get()), false });
                extNames_[m.method.get()] = gsExtName(x->targetType, m.method->name);
            }
        }
    }
    unordered_map<string, const InterfaceDeclStmt*> ifaceDecls_;

    // ---------------------------------------------------------------- helpers
    void push() { scopes_.emplace_back(); }
    void pop()  { scopes_.pop_back(); }
    void bind(const string& n, const string& t) { if (!scopes_.empty()) scopes_.back()[n] = t; }
    const string* local(const string& n) const {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) { auto f = it->find(n); if (f != it->end()) return &f->second; }
        return nullptr;
    }
    string set(const Expr* e, const string& t, const char* kind) {
        e->ty = t; ++total;
        if (t == "?" || t.empty()) {
            e->ty = "?"; ++unresolved[kind];
            static const bool verbose = getenv("GS_TYPER_VERBOSE") != nullptr;
            if (verbose) {
                string what;
                if (auto* v = dynamic_cast<const VarExpr*>(e)) what = v->name;
                else if (auto* c = dynamic_cast<const CallExpr*>(e)) {
                    if (auto* cv = dynamic_cast<const VarExpr*>(c->callee.get())) what = cv->name + "()";
                    else if (auto* cf = dynamic_cast<const FieldExpr*>(c->callee.get())) what = cf->obj->ty + "." + cf->field + "()";
                } else if (auto* f = dynamic_cast<const FieldExpr*>(e)) what = f->obj->ty + "." + f->field;
                fprintf(stderr, "TYPERU %s %s\n", kind, what.c_str());
            }
        } else ++typed;
        return e->ty;
    }
    static string substT(const string& t, const unordered_map<string,string>& m) {
        if (m.empty() || t.empty()) return t;
        TypeRef r = TypeRef::parse(t);
        for (auto& a : r.args) a = substT(a, m);
        if (r.args.empty()) { auto it = m.find(r.base); if (it != m.end()) { TypeRef v = TypeRef::parse(it->second); v.suffix += r.suffix; return v.str(); } }
        return r.str();
    }
    static bool isRef(const string& t) { return !t.empty() && !isNum(t) && t != "bool" && t != "void" && t != "?"; }
    bool derivesFrom(string cls, const string& target, int depth = 0) const {
        TypeRef a = TypeRef::parse(cls), b = TypeRef::parse(target);
        if (!a.base.empty() && a.base.back() == '?') a.base.pop_back();
        if (!b.base.empty() && b.base.back() == '?') b.base.pop_back();
        if (a.str() == b.str() || a.base == b.base) return true;
        if (depth > 16) return false;
        auto it = classes_.find(a.base); if (it == classes_.end()) return false;
        for (auto& base : it->second.bases) if (derivesFrom(base, target, depth + 1)) return true;
        return false;
    }
    bool assignable(const string& to, const string& from) const {
        if (to == "?" || from == "?" || to == from) return true;
        if (to == "Object" || to == "object") return isRef(from) || from == "null";
        if (from == "null") return isRef(to) && !isNum(to);
        if (isNum(to) && isNum(from)) {                                  // implicit numeric conversions only widen
            if (to == "f64") return true;
            if (to == "f32") return from != "f64";
            if (isFloat(from)) return false;
            if (from == "char") return bits(to) >= 16 && to != "i16" && to != "u8" && to != "i8" ? true : to == "u16";
            if (isUnsigned(to) == isUnsigned(from)) return bits(to) >= bits(from);
            return !isUnsigned(to) && isUnsigned(from) && bits(to) > bits(from);
        }
        return derivesFrom(from, to);
    }
    // find a method/field through the class chain; `recv` carries the receiver's generic arguments
    const ClassInfo* findClass(string base) const { if (!base.empty() && base.back() == '?') base.pop_back(); auto it = classes_.find(base); return it == classes_.end() ? nullptr : &it->second; }
    unordered_map<string,string> genericMap(const ClassInfo& ci, const TypeRef& recv) const {
        unordered_map<string,string> m;
        for (size_t i = 0; i < ci.typeParams.size() && i < recv.args.size(); ++i) m[ci.typeParams[i]] = recv.args[i];
        return m;
    }
    bool lookupField(const string& recvType, const string& name, string& out, bool* isStatic = nullptr, int depth = 0) const {
        TypeRef r = TypeRef::parse(recvType);
        const ClassInfo* ci = findClass(r.base); if (!ci || depth > 16) return false;
        auto f = ci->fields.find(name);
        if (f != ci->fields.end()) { out = substT(f->second.first, genericMap(*ci, r)); if (isStatic) *isStatic = f->second.second; return true; }
        for (auto& b : ci->bases) {
            string bt = substT(b, genericMap(*ci, r));
            if (lookupField(bt, name, out, isStatic, depth + 1)) return true;
        }
        return false;
    }
    struct Found { Sig f; unordered_map<string,string> gm; bool isStatic{false}; };
    void collectMethods(const string& recvType, const string& name, vector<Found>& out, int depth = 0) const {
        TypeRef r = TypeRef::parse(recvType);
        const ClassInfo* ci = findClass(r.base); if (!ci || depth > 16) return;
        auto m = ci->methods.find(name);
        if (m != ci->methods.end()) for (auto& fn : m->second) out.push_back({ fn.f, genericMap(*ci, r), fn.isStatic });
        auto idecl = ifaceDecls_.find(r.base);
        if (idecl != ifaceDecls_.end()) for (auto& im : idecl->second->methods) if (im.name == name)
            out.push_back({ Sig{ &im.params, im.returnType, im.returnTypeArgs, &noTps_, nullptr }, genericMap(*ci, r), false });
        for (auto& b : ci->bases) collectMethods(substT(b, genericMap(*ci, r)), name, out, depth + 1);
    }
    vector<string> noTps_;

    static void unify(const string& param, const string& arg, const vector<string>& tps, unordered_map<string,string>& bm) {
        if (arg.empty() || arg == "?" || arg == "null") return;
        TypeRef p = TypeRef::parse(param), a = TypeRef::parse(arg);
        if (!a.suffix.empty() && a.suffix.back() == '*' && (p.suffix.empty() || p.suffix.back() != '*')) a.suffix.pop_back();   // `mut &x` argument
        for (auto& tp : tps) if (p.base == tp && p.args.empty()) {
            if (a.suffix.size() >= p.suffix.size()) a.suffix.resize(a.suffix.size() - p.suffix.size());
            auto r = bm.emplace(tp, a.str());
            if (!r.second && (a.str() == "f64" || a.str() == "float64") && (r.first->second == "i32" || r.first->second == "int")) r.first->second = a.str();   // Min(1, 2.5)
            return;
        }
        for (size_t i = 0; i < p.args.size() && i < a.args.size(); ++i) unify(p.args[i], a.args[i], tps, bm);
    }
    string paramType(const FuncStmt::Param& p, const unordered_map<string,string>& gm) const { return substT(typeStr(p.typeAnnot, p.typeArgs), gm); }
    string retType(const Sig& f, const unordered_map<string,string>& gm, const vector<string>& argTypes) const {
        string r = substT(typeStr(f.rt, f.rta), gm);
        if (f.tps && !f.tps->empty()) {                                    // generic method: bind T from the arguments
            unordered_map<string,string> bm;
            for (size_t i = 0; i < f.params->size() && i < argTypes.size(); ++i)
                unify(typeStr((*f.params)[i].typeAnnot, (*f.params)[i].typeArgs), argTypes[i], *f.tps, bm);
            r = substT(r, bm);
            for (auto& tp : *f.tps) if (TypeRef::parse(r).base == tp) return "?";
        }
        return r.empty() ? "void" : r;
    }
    string resolveCall(vector<Found>& cands, const vector<string>& argTypes, size_t nargs, const CallExpr* site = nullptr) const {
        const Found* best = nullptr;
        for (int pass = 0; pass < 2 && !best; ++pass)
            for (auto& c : cands) {
                size_t np = c.f.params->size(), req = 0;
                for (auto& p : *c.f.params) if (!p.defaultExpr) ++req;
                if (nargs < req || nargs > np) continue;
                bool ok = true;
                if (pass == 0) for (size_t i = 0; i < nargs && ok; ++i) ok = assignable(paramType((*c.f.params)[i], c.gm), argTypes[i]);
                if (ok) { best = &c; break; }
            }
        if (!best) return "?";
        if (site) site->target = best->f.decl;
        return retType(best->f, best->gm, argTypes);
    }
    string iterElem(const string& t) const {
        TypeRef r = TypeRef::parse(t);
        if (r.suffix.size() >= 2 && r.suffix.compare(r.suffix.size() - 2, 2, "[]") == 0) { r.suffix.resize(r.suffix.size() - 2); return r.str(); }
        if (t == "String") return "char";
        vector<Found> c; collectMethods(t, "Next", c);                    // Iterable<T>: element = Next()'s return type, via Iterator()
        vector<Found> it; collectMethods(t, "Iterator", it);
        if (!it.empty()) { vector<string> none; string iterT = retType(it[0].f, it[0].gm, none);
            vector<Found> nx; collectMethods(iterT, "Next", nx);
            if (!nx.empty()) return retType(nx[0].f, nx[0].gm, none); }
        return "?";
    }

public:
    // ---------------------------------------------------------------- expressions
    string expr(const Expr* e) {
        if (!e) return "";
        if (auto* x = dynamic_cast<const NumExpr*>(e)) {
            if (!x->wide.empty()) return set(e, x->wide, "Num");
            if (x->isChar) return set(e, "char", "Num");
            if (x->isFloatLiteral || x->v != (double)(int64_t)x->v) return set(e, "f64", "Num");
            int64_t v = (int64_t)x->v; return set(e, (v >= INT32_MIN && v <= INT32_MAX) ? "i32" : "i64", "Num");
        }
        if (dynamic_cast<const StrExpr*>(e) || dynamic_cast<const RawStrExpr*>(e)) return set(e, "String", "Str");
        if (dynamic_cast<const SizeofExpr*>(e)) return set(e, "i32", "Sizeof");
        if (dynamic_cast<const BoolExpr*>(e))   return set(e, "bool", "Bool");
        if (dynamic_cast<const NullExpr*>(e) || dynamic_cast<const NullptrExpr*>(e)) return set(e, "null", "Null");
        if (dynamic_cast<const CStringExpr*>(e)) return set(e, "cstring", "CStr");
        if (dynamic_cast<const ThisExpr*>(e))   return set(e, curClass_.empty() ? "?" : curClass_, "This");
        if (auto* x = dynamic_cast<const VarExpr*>(e)) {
            if (auto* l = local(x->name)) return set(e, *l, "Var");
            string ft; if (!curClass_.empty() && lookupField(curClass_, x->name, ft)) return set(e, ft, "Var");
            if (classes_.count(x->name) || x->name == "Math" || x->name == "System" || x->name == "system") return set(e, "class:" + x->name, "Var");
            if (enums_.count(x->name))   return set(e, "enum:" + x->name, "Var");
            return set(e, "?", "Var");
        }
        if (auto* x = dynamic_cast<const UnaryExpr*>(e)) {
            string t = expr(x->right.get());
            if (x->op == TT::Bang) return set(e, "bool", "Unary");
            if (x->op == TT::Minus || x->op == TT::Plus || x->op == TT::Tilde) return set(e, unaryPromote(t), "Unary");
            return set(e, t, "Unary");                                    // ++x / --x
        }
        if (auto* x = dynamic_cast<const BinaryExpr*>(e)) return binary(x);
        if (auto* x = dynamic_cast<const AssignExpr*>(e)) { string t = expr(x->target.get()); if (dynamic_cast<const LambdaExpr*>(x->val.get())) lamExpect_ = t; expectVariant(x->val.get(), t); expr(x->val.get()); return set(e, t, "Assign"); }
        if (auto* x = dynamic_cast<const PostfixExpr*>(e)) return set(e, expr(x->target.get()), "Postfix");
        if (auto* x = dynamic_cast<const TernaryExpr*>(e)) {
            expr(x->cond.get()); string a = expr(x->thenExpr.get()), b = expr(x->elseExpr.get());
            if (a == b) return set(e, a, "Ternary");
            if (isNum(a) && isNum(b)) return set(e, promote(a, b), "Ternary");
            if (a == "null") return set(e, b, "Ternary");
            if (b == "null") return set(e, a, "Ternary");
            return set(e, a, "Ternary");
        }
        if (auto* x = dynamic_cast<const CallExpr*>(e)) return call(x);
        if (auto* x = dynamic_cast<const FieldExpr*>(e)) return field(x);
        if (auto* x = dynamic_cast<const NullCoalesceExpr*>(e)) {
            string c = expr(x->chain.get()); if (x->fallbackExpr) expr(x->fallbackExpr.get());
            push(); for (auto& s : x->fallbackBlock) stmt(s.get()); pop();
            return set(e, c, "Coalesce");
        }
        if (auto* x = dynamic_cast<const IndexExpr*>(e)) {
            string a = expr(x->arr.get()); expr(x->idx.get());
            if (gsIsTupleType(a) && a.find('[') == string::npos) {          // t[1] == t.At1(): the index must be a constant
                auto* n = dynamic_cast<const NumExpr*>(x->idx.get());
                if (n && !n->isFloatLiteral && !n->isChar && n->v >= 0 && n->v < a[5] - '0') {
                    vector<Found> g; collectMethods(a, "At" + to_string((int)n->v), g);
                    if (!g.empty()) { x->tupleItem = (int)n->v; x->getter = g[0].f.decl; return set(e, retType(g[0].f, g[0].gm, {}), "Index"); }
                }
                return set(e, "?", "Index");
            }
            if (a == "String") return set(e, "char", "Index");
            TypeRef r = TypeRef::parse(a);
            if (r.suffix.size() >= 2 && r.suffix.compare(r.suffix.size() - 2, 2, "[]") == 0) { r.suffix.resize(r.suffix.size() - 2); return set(e, r.str(), "Index"); }
            vector<Found> g; collectMethods(a, "Get", g);                 // List<T>[i] -> Get(i)
            if (!g.empty()) { x->getter = g[0].f.decl; vector<Found> st; collectMethods(a, "Set", st); if (!st.empty()) x->setter = st[0].f.decl; return set(e, retType(g[0].f, g[0].gm, {}), "Index"); }
            return set(e, "?", "Index");
        }
        if (auto* x = dynamic_cast<const ArrLitExpr*>(e)) {
            string el = "?"; for (auto& v : x->elems) { string t = expr(v.get()); el = (el == "?") ? t : (isNum(el) && isNum(t) ? promote(el, t) : el); }
            return set(e, el == "?" ? "?" : el + "[]", "ArrLit");
        }
        if (auto* x = dynamic_cast<const TupleLitExpr*>(e)) {
            TypeRef r; r.base = "Tuple" + to_string(x->elems.size()); x->elemTypes.clear();
            for (auto& v : x->elems) { string t = expr(v.get()); r.args.push_back(t); x->elemTypes.push_back(t); }
            return set(e, r.str(), "TupleLit");
        }
        if (auto* x = dynamic_cast<const DictLitExpr*>(e)) {
            string k = "?", v = "?"; for (auto& q : x->keys) { string t = expr(q.get()); if (k == "?") k = t; } for (auto& q : x->values) { string t = expr(q.get()); if (v == "?") v = t; }
            return set(e, (k == "?" || v == "?") ? "?" : "Dictionary<" + k + "," + v + ">", "DictLit");
        }
        if (auto* x = dynamic_cast<const NewExpr*>(e)) {
            vector<string> at; for (auto& a : x->args) at.push_back(expr(a.get()));
            auto cd = infer && x->typeArgs.empty() ? genericDecls_.find(x->typeName) : genericDecls_.end();
            if (cd != genericDecls_.end()) for (auto& k : cd->second->ctors) {
                if (k.params.size() != at.size()) continue;
                unordered_map<string,string> bm;
                for (size_t i = 0; i < at.size(); ++i) unify(typeStr(k.params[i].typeAnnot, k.params[i].typeArgs), at[i], cd->second->typeParams, bm);
                vector<string> targs;
                for (auto& tp : cd->second->typeParams) { auto it = bm.find(tp); if (it != bm.end()) targs.push_back(gsSourceType(it->second)); }
                if (targs.size() == cd->second->typeParams.size()) { const_cast<NewExpr*>(x)->typeArgs = targs; break; }
            }
            return set(e, typeStr(x->typeName, x->typeArgs), "New");
        }
        if (auto* x = dynamic_cast<const NewArrayExpr*>(e)) { expr(x->size.get()); return set(e, typeStr(x->elemType, x->elemTypeArgs) + "[]", "NewArray"); }
        if (auto* x = dynamic_cast<const StructLitExpr*>(e)) { for (auto& v : x->values) expr(v.get()); return set(e, canon(x->typeName), "StructLit"); }
        if (auto* x = dynamic_cast<const IntrinsicExpr*>(e)) { for (auto& v : x->args) expr(v.get()); return set(e, "?", "Intrinsic"); }
        if (auto* x = dynamic_cast<const AddrOfExpr*>(e)) { string t = expr(x->operand.get()); return set(e, t == "?" ? "?" : t + "*", "AddrOf"); }
        if (dynamic_cast<const RegValueExpr*>(e)) return set(e, "?", "RegValue");
        if (auto* x = dynamic_cast<const DerefExpr*>(e)) {
            string t = expr(x->operand.get()); if (!t.empty() && t.back() == '*') t.pop_back(); else t = "?";
            return set(e, t, "Deref");
        }
        if (auto* x = dynamic_cast<const CastExpr*>(e))      { expr(x->operand.get()); return set(e, canon(x->targetType), "Cast"); }
        if (auto* x = dynamic_cast<const AngleCastExpr*>(e)) { expr(x->operand.get()); return set(e, canon(x->targetType), "Cast"); }
        if (auto* x = dynamic_cast<const AsExpr*>(e))        { expr(x->operand.get()); return set(e, canon(x->targetType), "As"); }
        if (dynamic_cast<const SizeofExpr*>(e)) return set(e, "i32", "Sizeof");
        if (auto* x = dynamic_cast<const NullAssertExpr*>(e)) return set(e, expr(x->operand.get()), "NullAssert");
        if (auto* x = dynamic_cast<const AwaitExpr*>(e)) { expr(x->operand.get()); return set(e, "?", "Await"); }
        if (dynamic_cast<const NamespacedExpr*>(e)) return set(e, "?", "Namespaced");
        if (auto* x = dynamic_cast<const LambdaExpr*>(e)) {
            string want = lamExpect_; lamExpect_.clear();
            auto ds = dsig_.find(want);
            push();
            for (size_t i = 0; i < x->params.size(); ++i) {
                auto& p = x->params[i];
                bind(p.name, !p.typeAnnot.empty() ? typeStr(p.typeAnnot, p.typeArgs) : (ds != dsig_.end() && i < ds->second.ps.size() ? ds->second.ps[i] : string("?")));
            }
            string savedRet = curRet_; if (ds != dsig_.end()) curRet_ = ds->second.ret;
            if (x->exprBody) expr(x->exprBody.get());
            for (auto& s : x->blockBody) stmt(s.get());
            curRet_ = savedRet;
            pop(); return set(e, ds != dsig_.end() ? want : string("Callable"), "Lambda");
        }
        return set(e, "?", "Other");
    }

private:
    string binary(const BinaryExpr* x) {
        string l = expr(x->l.get()), r = expr(x->r.get());
        if (x->op == TT::KwIn && findClass(TypeRef::parse(r).base)) {                 // `x in obj` = obj.Contains(x)
            vector<Found> st; collectMethods(r, "Contains", st);
            if (!st.empty()) x->contains = st[0].f.decl;
        }
        switch (x->op) {
            case TT::EqEq: case TT::BangEq: case TT::Lt: case TT::Le: case TT::Gt: case TT::Ge:
            case TT::AndAnd: case TT::OrOr: case TT::KwIn: return set(x, "bool", "Binary");
            case TT::Plus: if (l == "String" || r == "String") return set(x, "String", "Binary"); break;
            default: break;
        }
        if (isNum(l) && isNum(r)) {
            if (x->op == TT::ShiftL || x->op == TT::ShiftR || x->op == TT::UShiftR) return set(x, unaryPromote(l), "Binary");
            return set(x, promote(l, r), "Binary");
        }
        if (l == "bool" && r == "bool") return set(x, "bool", "Binary");   // & | ^ on bools
        static const std::map<TT, const char*> opName = { {TT::Plus,"operator+"},{TT::Minus,"operator-"},{TT::Star,"operator*"},{TT::Slash,"operator/"},{TT::Percent,"operator%"} };
        auto on = opName.find(x->op);
        if (on != opName.end()) {                                           // user-defined operator on a class/struct
            vector<Found> c; collectMethods(l, on->second, c);
            if (!c.empty()) return set(x, resolveCall(c, { r }, 1), "Binary");
        }
        return set(x, "?", "Binary");
    }

    string field(const FieldExpr* x) {
        string o = expr(x->obj.get());
        if (o == "class:system" && (x->field == "stdout" || x->field == "stderr" || x->field == "stdin")) return set(x, "Stream", "Field");   // the system package
        if (o.compare(0, 6, "class:") == 0) {                                // Static member / nested access
            string ft; bool st = false;
            if (lookupField(o.substr(6), x->field, ft, &st)) return set(x, ft, "Field");
            return set(x, "?", "Field");
        }
        if (o.compare(0, 5, "enum:") == 0) return set(x, "i32", "Field");
        if ((o == "String" || (o.size() > 2 && o.compare(o.size() - 2, 2, "[]") == 0)) && (x->field == "Length" || x->field == "length" || x->field == "Size"))
            return set(x, "i32", "Field");
        string ft;
        if (lookupField(o, x->field, ft)) return set(x, ft, "Field");
        return set(x, "?", "Field");
    }

    string call(const CallExpr* x) {
        string vx = varExpect_; varExpect_.clear();
        vector<string> at; for (auto& a : x->args) at.push_back(expr(a.get()));
        vector<Found> cands; string recv;
        if (auto* fe = dynamic_cast<const FieldExpr*>(x->callee.get())) {
            recv = expr(fe->obj.get());
            fe->ty = "Callable";
            string cls = recv.compare(0, 6, "class:") == 0 ? recv.substr(6) : recv;
            { string ft; if (lookupField(cls, fe->field, ft)) { auto d = dsig_.find(ft); if (d != dsig_.end()) return set(x, d->second.ret, "Call"); } }   // delegate-typed field
            collectMethods(cls, fe->field, cands);
            auto ext = extensions_.find(cls);
            if (ext != extensions_.end()) { auto m = ext->second.methods.find(fe->field); if (m != ext->second.methods.end()) for (auto& fn : m->second) cands.push_back({ fn.f, {}, false }); }
            if (cands.empty() && (cls == "Math" || cls == "System")) return set(x, builtinRet(cls, fe->field), "Call");
            if (cands.empty() && (cls == "String" || cls == "cstring")) return set(x, stringMethod(fe->field), "Call");
            if (cands.empty() && cls.size() > 2 && cls.compare(cls.size() - 2, 2, "[]") == 0)
                return set(x, (fe->field == "Length" || fe->field == "Size") ? "i32" : "?", "Call");
        } else if (auto* ve = dynamic_cast<const VarExpr*>(x->callee.get())) {
            ve->ty = "Callable";
            if (const string* lt = local(ve->name)) { auto d = dsig_.find(*lt); if (d != dsig_.end()) return set(x, d->second.ret, "Call"); }    // call through a delegate variable
            else { string ft; if (!curClass_.empty() && lookupField(curClass_, ve->name, ft)) { auto d = dsig_.find(ft); if (d != dsig_.end()) return set(x, d->second.ret, "Call"); } }
            if (!curClass_.empty()) collectMethods(curClass_, ve->name, cands);
            if (cands.empty()) { auto f = funcs_.find(ve->name); if (f != funcs_.end()) for (auto& fn : f->second) cands.push_back({ fn.f, {}, true }); }
            if (cands.empty() && !vx.empty() && gsVariantOwners().count(ve->name)) collectMethods(vx, ve->name, cands);      // Ok(5) typed by the expected Result_int_String
            if (cands.empty()) { string b = builtinRet("System", ve->name); if (b != "?") return set(x, b, "Call"); }
        } else if (auto* ns = dynamic_cast<const NamespacedExpr*>(x->callee.get())) {
            ns->ty = "Callable"; return set(x, builtinRet(ns->ns, ns->member), "Call");
        } else { expr(x->callee.get()); return set(x, "?", "Call"); }
        if (cands.empty()) return set(x, "?", "Call");
        string rr = resolveCall(cands, at, at.size(), x);
        if (infer && x->target && x->typeArgs.empty() && !x->target->typeParams.empty()) {       // f(5) == f<int>(5)
            const auto& tps = x->target->typeParams; unordered_map<string,string> bm; vector<string> targs;
            for (size_t i = 0; i < at.size() && i < x->target->params.size(); ++i)
                unify(typeStr(x->target->params[i].typeAnnot, x->target->params[i].typeArgs), at[i], tps, bm);
            for (auto& tp : tps) if (bm.count(tp)) targs.push_back(gsSourceType(bm[tp]));
            if (targs.size() != tps.size()) throw runtime_error("line " + to_string(x->line) + ": cannot infer the type arguments of '" + x->target->name + "'; write them: " + x->target->name + "<..>(..)");
            const_cast<CallExpr*>(x)->typeArgs = targs;
        }
        if (x->target)                                                    // lambda arguments get their parameter types from the chosen overload's delegate type
            for (size_t i = 0; i < x->args.size() && i < x->target->params.size(); ++i)
                { string pt = typeStr(x->target->params[i].typeAnnot, x->target->params[i].typeArgs);
                    if (dynamic_cast<const LambdaExpr*>(x->args[i].get())) { lamExpect_ = pt; expr(x->args[i].get()); }
                    else { expectVariant(x->args[i].get(), pt); if (!varExpect_.empty()) expr(x->args[i].get()); } }
        return set(x, rr, "Call");
    }
    // Builtins implemented inside the VM (no G# source): ns/class, member -> result type ("" = same as first numeric arg)
    static string builtinRet(const string& cls, const string& m) {
        if (cls == "System" || cls.empty()) {
            if (m == "print" || m == "panic" || m == "Exit" || m == "Sleep") return "void";
            if (m == "Input") return "String";
            if (m == "TimeMilli" || m == "TimeMicro" || m == "TimeNano") return "i64";
            if (m == "str") return "String";
            if (m == "hash") return "i32";
            if (m == "ToInt") return "i32";
            if (m == "__gs_is_instance_of") return "bool";
        }
        if (cls == "Math") {
            if (m == "PI" || m == "E") return "f64";
            return "f64";            // the VM's Math.* natives all return double today
        }
        return "?";
    }
    static string stringMethod(const string& n) {
        static const unordered_map<string,string> m = {
            {"Length","i32"},{"Size","i32"},{"IndexOf","i32"},{"LastIndexOf","i32"},{"CompareTo","i32"},{"Contains","bool"},
            {"StartsWith","bool"},{"EndsWith","bool"},{"Equals","bool"},{"IsEmpty","bool"},{"Substring","String"},{"ToUpper","String"},
            {"ToLower","String"},{"Trim","String"},{"Replace","String"},{"CharAt","char"},
            {"TrimStart","String"},{"TrimEnd","String"},{"IsBlank","bool"},{"Repeat","String"},{"Reverse","String"},{"Count","i32"},{"PadLeft","String"},{"PadRight","String"},
            {"Capitalize","String"},{"EqualsIgnoreCase","bool"},{"substringRange","String"},{"ReplaceFirst","String"},{"Insert","String"},{"Remove","String"},
            {"Split","String[]"},{"ToChars","char[]"},{"toChars","char[]"},{"ToInt","i32"},{"ToLong","i64"},{"ToFloat","f32"},{"ToDouble","f64"},{"ToBool","bool"},{"ToString","String"} };
        auto it = m.find(n); return it == m.end() ? "?" : it->second;
    }

    // ---------------------------------------------------------------- statements
    void body(const vector<unique_ptr<Stmt>>& b) { for (auto& s : b) stmt(s.get()); }
    void function(const FuncStmt* f, const string& cls) {
        string savedC = curClass_, savedR = curRet_; curClass_ = cls; curRet_ = typeStr(f->returnType, f->returnTypeArgs);
        push();
        for (auto& p : f->params) { bind(p.name, typeStr(p.typeAnnot, p.typeArgs)); if (p.defaultExpr) expr(p.defaultExpr.get()); }
        body(f->body);
        pop(); curClass_ = savedC; curRet_ = savedR;
    }
public:
    void stmt(const Stmt* s) {
        if (!s) return;
        if (auto* x = dynamic_cast<const ExprStmt*>(s))  { expr(x->expr.get()); return; }
        if (auto* x = dynamic_cast<const VarStmt*>(s)) {
            string t = typeStr(x->typeAnnot, x->typeArgs);
            if (x->init && dynamic_cast<const LambdaExpr*>(x->init.get())) lamExpect_ = t;
            if (x->init) expectVariant(x->init.get(), t);
            string it = x->init ? expr(x->init.get()) : "";
            if (t.empty() || t == "auto" || t == "var") t = it.empty() ? "?" : it;
            if (x->name.compare(0, 4, "zz_d") == 0 && it != "?") {                               // destructuring temporary: zz_d<arity>_<n>
                string len = x->name.substr(4, x->name.find('_', 4) - 4), want = "Tuple" + len;
                if (it.compare(0, want.size(), want) != 0) throw runtime_error("line " + to_string(x->line) + ": destructuring needs a tuple of " + len + " elements, found " + it);
            }
            bind(x->name, t); return;
        }
        if (auto* x = dynamic_cast<const BlockStmt*>(s)) { push(); body(x->body); pop(); return; }
        if (auto* x = dynamic_cast<const IfStmt*>(s))    { expr(x->cond.get()); push(); stmt(x->then_.get()); pop(); push(); stmt(x->else_.get()); pop(); return; }
        if (auto* x = dynamic_cast<const WhileStmt*>(s)) { expr(x->cond.get()); push(); stmt(x->body.get()); pop(); return; }
        if (auto* x = dynamic_cast<const ForStmt*>(s))   { push(); stmt(x->init.get()); expr(x->cond.get()); expr(x->incr.get()); stmt(x->body.get()); pop(); return; }
        if (auto* x = dynamic_cast<const ReturnStmt*>(s)) { if (x->val && dynamic_cast<const LambdaExpr*>(x->val.get())) lamExpect_ = curRet_; if (x->val) expectVariant(x->val.get(), curRet_); expr(x->val.get()); return; }
        if (auto* x = dynamic_cast<const YieldStmt*>(s))  { expr(x->val.get()); return; }
        if (auto* x = dynamic_cast<const PrintStmt*>(s))  { expr(x->val.get()); return; }
        if (auto* x = dynamic_cast<const ScopeExitStmt*>(s)) { stmt(x->body.get()); stmt(x->onExit.get()); return; }
        if (auto* x = dynamic_cast<const ForRangeStmt*>(s)) {
            string a = expr(x->start.get()); expr(x->end.get()); expr(x->step.get());
            push(); bind(x->var, x->varType.empty() ? (a == "?" ? "i32" : a) : canon(x->varType)); stmt(x->body.get()); pop(); return;
        }
        if (auto* x = dynamic_cast<const ForEachStmt*>(s)) {
            string it = expr(x->iterable.get());
            push(); bind(x->var, x->varType.empty() || x->varType == "auto" ? iterElem(it) : canon(x->varType)); stmt(x->body.get()); pop();
            if (x->viaIterator && it.find("[]") == string::npos && it != "String") stmt(x->viaIterator.get());          // class iterables: typed through the iterator form
            return;
        }
        if (auto* x = dynamic_cast<const FuncStmt*>(s))  { function(x, ""); return; }
        if (auto* c = dynamic_cast<const ClassDeclStmt*>(s)) {
            string saved = curClass_; curClass_ = c->name;
            for (auto& m : c->members) {
                if (m.kind == ClassMember::Kind::Field && m.fieldInit) { push(); expr(m.fieldInit.get()); pop(); }
                if (m.method) function(m.method.get(), c->name);
                if (m.property) { push(); bind("value", canon(m.property->typeName)); body(m.property->getBody); body(m.property->setBody); if (m.property->initializer) expr(m.property->initializer.get()); pop(); }
            }
            for (auto& k : c->ctors) { push(); for (auto& p : k.params) { bind(p.name, typeStr(p.typeAnnot, p.typeArgs)); if (p.defaultExpr) expr(p.defaultExpr.get()); } for (auto& a : k.baseArgs) expr(a.get()); body(k.body); pop(); }
            if (c->dtor) { push(); body(c->dtor->body); pop(); }
            push(); body(c->staticInitStmts); pop();
            curClass_ = saved; return;
        }
        if (auto* x = dynamic_cast<const ExtensionStmt*>(s)) {
            for (auto& m : x->methods) if (m.method) { push(); bind("this", canon(x->targetType)); function(m.method.get(), canon(x->targetType)); pop(); }
            return;
        }
    }
};
