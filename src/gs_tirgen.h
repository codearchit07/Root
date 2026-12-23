#pragma once
// Typed IR generator (new backend). Walks the monomorphized, typed AST (Expr::ty from the Typer, CallExpr::target) and emits
// TInstr with typed opcodes. No runtime type tests are ever needed: every operand's type is known here, so the opcode
// (Add_i32, Lt_f64, Conv_i32_i64, ...) is chosen at compile time and implicit conversions are explicit Conv ops.
//
// Register allocation: each bank is a stack. Locals take the next index of their bank when declared and are released when
// their block ends; expression temporaries live above the locals and are released when the expression/statement is done.
// That reuses registers aggressively and keeps counts minimal (TFunc::info). A bank needing more than VM_MAX_REGS registers
// is reported as an error (spilling to the frame stack is a planned extension).
//
// Supported so far: static methods with primitive parameters/locals/returns; arithmetic, comparison, logic, bit ops, shifts,
// casts, ternary, compound assignment, ++/--, if/while/for/for-range, break/continue, static calls, Print/Println.
#include "gs_ast.h"
#include "gs_ast_walk.h"
#include "gs_tir.h"
#include "gs_typer.h"
#include <array>
#include <set>
#include <cstring>
#include <functional>
#include <deque>
#include <tuple>
#include <unordered_map>

class TirGen {
public:
    TProgram compile(const vector<unique_ptr<Stmt>>& userStmts, const vector<const Stmt*>& libStmts = {}) {
        vector<const Stmt*> stmts; for (auto& s : userStmts) stmts.push_back(s.get()); for (auto* s : libStmts) stmts.push_back(s);
        for (const Stmt* s : stmts) if (auto* dd = dynamic_cast<const DelegateDeclStmt*>(s)) {
            DSig sg; sg.ret = dd->returnType.empty() ? string("void") : Typer::typeStr(dd->returnType, {});
            for (auto& p : dd->params) sg.ps.push_back(Typer::typeStr(p.typeAnnot, p.typeArgs));
            dsig_[dd->name] = sg; gsClassNames().insert(dd->name);
        }
        for (const Stmt* s : stmts) if (auto* en = dynamic_cast<const EnumDeclStmt*>(s)) {
            int64_t next = 0;
            for (auto& e : en->enumerators) { int64_t v = e.hasValue ? e.value : next; enumVals_[en->name][e.name] = v; next = v + 1; }
        }
        for (const Stmt* s : stmts) if (auto* i = dynamic_cast<const InterfaceDeclStmt*>(s)) if (i->typeParams.empty()) {
            idecl_[i->name] = i; gsClassNames().insert(i->name);
            for (auto& m : i->methods) ikey_.emplace(imkey(m), (int)ikey_.size());
        }
        for (const Stmt* s : stmts) declareClass(s);
        for (auto& c : cls_) layout(c);
        for (const Stmt* s : stmts) collect(s);
        for (auto& [fd, idx] : order_) compileFunc(fd, idx, fowner_.count(fd) ? fowner_[fd] : nullptr);
        for (auto* c : cctorOrder_) compileCctor(*c);
        for (auto& [c, k, idx] : ctorOrder_) compileCtor(*c, k, idx);
        for (auto& c : cls_) {
            TClass tc; tc.name = c.name; tc.base = c.base; tc.fieldKinds = c.kinds; tc.cctor = c.cctor;
            for (auto& [key, slot] : c.vslot) { auto ik = ikey_.find(key); if (ik != ikey_.end() && c.vt[(size_t)slot]) { auto f = fidx_.find(c.vt[(size_t)slot]); if (f != fidx_.end()) tc.itab.push_back({ ik->second, f->second }); } }
            std::sort(tc.itab.begin(), tc.itab.end());
            for (auto* m : c.vt) { auto f = m ? fidx_.find(m) : fidx_.end(); tc.vtable.push_back(f == fidx_.end() ? -1 : f->second); }
            prog_.classes.push_back(std::move(tc));
        }
        if (prog_.entry < 0) throw runtime_error("TirGen: no entry point (static Main)");
        return std::move(prog_);
    }

private:
    struct V { Bank b{Bank::None}; int reg{0}; string type; bool temp{false}; };
    struct Local { Bank b; int reg; string type; };
    struct Label { int pos{-1}; vector<int> fixups; };
    struct Loop { int brk, cont; };

    // user classes: flattened instance-field layout (base fields first) and vtable (slots shared with the base class)
    struct CInfo {
        const ClassDeclStmt* d{nullptr}; string name; int idx{0}; int base{-1}; bool laid{false}; bool isValue{false};
        vector<string> ftypes, kinds; unordered_map<string, int> fidx;
        vector<const FuncStmt*> vt; unordered_map<string, int> vslot;
        vector<const CtorDecl*> ctors; int defFn{-1};
        unordered_map<string, int> sf;            // own static fields: name -> global static index
        unordered_map<string, void*> props;       // own properties (PInfo*)
        bool hasInit{false}; int cctor{-1};       // own static initializer present / its function
    };
    vector<string> sfType_;                       // type of each global static
    unordered_map<const FuncStmt*, CInfo*> sowner_;   // static method -> its class
    CInfo* curOwner_{nullptr};
                    // class whose code is being generated (instance, static or cctor)
    std::deque<CInfo> cls_;
    unordered_map<string, int> cidx_;
    unordered_map<const FuncStmt*, int> mslot_;          // instance method -> vtable slot
    unordered_map<const FuncStmt*, CInfo*> fowner_;      // instance method -> its class
    unordered_map<const CtorDecl*, int> ctorFn_;
    vector<tuple<CInfo*, const CtorDecl*, int>> ctorOrder_;
    vector<CInfo*> cctorOrder_;
    unordered_map<string, const InterfaceDeclStmt*> idecl_;   // non-generic interfaces
    unordered_map<string, int> ikey_;
    struct PInfo { struct CInfo* owner{nullptr}; const PropertyDecl* p{nullptr}; string type; bool isStatic{false}; const FuncStmt* getF{nullptr}; const FuncStmt* setF{nullptr}; bool autoP{false}; };
    deque<PInfo> props_;
    deque<FuncStmt> synth_;                                         // synthetic accessor methods get_X / set_X
    unordered_map<const FuncStmt*, pair<PInfo*, bool>> acc_;        // accessor -> (property, isGetter)
    unordered_map<string, unordered_map<string, int64_t>> enumVals_;                         // interface method signature key -> dispatch id
    CInfo* curCls_{nullptr};
    TProgram prog_;
    unordered_map<const FuncStmt*, int> fidx_;
    vector<pair<const FuncStmt*, int>> order_;

    // per-function state
    TFunc* F_{nullptr};
    const FuncStmt* fd_{nullptr};
    using Mark = array<int, kBanks + 1>;                 // [0..7] registers per physical bank, [8] Value slots in use
    Mark cur_{}, max_{};
    vector<unordered_map<string, Local>> scopes_;
    vector<Label> labels_;
    vector<Loop> loops_;
    string retType_;
    struct DSig { string ret; vector<string> ps; };
    unordered_map<string, DSig> dsig_;                    // delegate types: name -> signature
    mutable bool capturing_{false};                       // first lambda pass: find which enclosing locals the body uses
    mutable vector<string> capNames_;
    mutable unordered_map<string, Local> capDummy_;
    vector<unordered_map<string, Local>> outerScopes_;
    int lamCounter_{0};
    bool discard_{false};                               // set by an expression statement: the value of ++ / = is not used

    [[noreturn]] void unsupported(const string& what, int line) {
        throw runtime_error("TirGen: unsupported in the typed backend: " + what + " (line " + to_string(line) + ")");
    }

    // ------------------------------------------------------------------ discovery
    static string imkey(const InterfaceDeclStmt::Method& m) {
        string k = m.name + "(";
        for (auto& p : m.params) k += Typer::typeStr(p.typeAnnot, p.typeArgs) + ",";
        return k + ")";
    }
    // find the interface method (searching base interfaces) that best matches a call
    const InterfaceDeclStmt::Method* findIMethod(const string& iface, const CallExpr* x, int depth = 0) {
        auto it = idecl_.find(iface); if (it == idecl_.end() || depth > 16) return nullptr;
        const InterfaceDeclStmt::Method* best = nullptr; int bs = -1;
        for (auto& m : it->second->methods) {
            if (m.name != (dynamic_cast<const FieldExpr*>(x->callee.get()) ? static_cast<const FieldExpr*>(x->callee.get())->field : string()) || m.params.size() != x->args.size()) continue;
            int sc = 0; bool ok = true;
            for (size_t i = 0; i < x->args.size() && ok; ++i) {
                string pt = Typer::typeStr(m.params[i].typeAnnot, m.params[i].typeArgs), at = x->args[i]->ty;
                if (pt == at) sc += 3; else if (numeric(pt) && numeric(at)) sc += 1; else if (bankOf(pt) == Bank::Ref && bankOf(at) == Bank::Ref) sc += 1; else ok = false;
            }
            if (ok && sc > bs) { bs = sc; best = &m; }
        }
        if (best) return best;
        for (auto& b : it->second->baseInterfaces) if (auto* r = findIMethod(b, x, depth + 1)) return r;
        return nullptr;
    }
    static string mkey(const FuncStmt* f) {
        string k = f->name + "(";
        for (auto& p : f->params) k += Typer::typeStr(p.typeAnnot, p.typeArgs) + ",";
        return k + ")";
    }
    CInfo* classOf(string t) {
        if (!t.empty() && t.back() == '?') t.pop_back();
        auto it = cidx_.find(t); return it == cidx_.end() ? nullptr : &cls_[(size_t)it->second];
    }
    void declareClass(const Stmt* s) {
        auto* c = dynamic_cast<const ClassDeclStmt*>(s);
        if (!c || !c->typeParams.empty() || c->isNative) return;
        CInfo ci; ci.isValue = c->isStruct; ci.d = c; ci.name = c->name; ci.idx = (int)cls_.size();
        cidx_[c->name] = ci.idx; gsClassNames().insert(c->name); cls_.push_back(std::move(ci));
    }
    void layout(CInfo& c) {
        if (c.laid) return; c.laid = true;
        for (auto& b : c.d->baseList) if (cidx_.count(b)) { c.base = cidx_[b]; break; }
        if (c.base < 0 && !c.d->baseClass.empty() && cidx_.count(c.d->baseClass)) c.base = cidx_[c.d->baseClass];
        if (c.base == c.idx) throw runtime_error("TirGen: class " + c.name + " inherits from itself");
        if (c.base >= 0) { CInfo& b = cls_[(size_t)c.base]; layout(b); c.ftypes = b.ftypes; c.kinds = b.kinds; c.fidx = b.fidx; c.vt = b.vt; c.vslot = b.vslot; }
        for (auto& m : c.d->members) {
            if (m.kind == ClassMember::Kind::Field && !m.isStatic) {
                string T = Typer::typeStr(m.fieldType, m.fieldTypeArgs);
                if (bankOf(T) == Bank::None) unsupported("field '" + m.fieldName + "' of type " + T, c.d->line);
                c.fidx[m.fieldName] = (int)c.ftypes.size(); c.ftypes.push_back(T);
                string k = ekind(T); CInfo* fc = classOf(T);
                c.kinds.push_back(k.empty() ? (fc && fc->isValue && T.back() != '?' ? "val" + to_string(fc->idx) : string("ref")) : k);
            } else if (m.kind == ClassMember::Kind::Field && m.isStatic) {
                string T = Typer::typeStr(m.fieldType, m.fieldTypeArgs);
                CInfo* fc = classOf(T);
                if (bankOf(T) == Bank::None || (fc && fc->isValue && T.back() != '?')) unsupported("static field '" + m.fieldName + "' of type " + T, c.d->line);
                string k = ekind(T);
                c.sf[m.fieldName] = (int)prog_.statics.size(); prog_.statics.push_back(k.empty() ? string("ref") : k); sfType_.push_back(T);
                c.hasInit = true;
            } else if (m.kind == ClassMember::Kind::Property && m.property && !m.isNative) {
                const PropertyDecl* pd = m.property.get();
                PInfo& pi = props_.emplace_back(); pi.owner = reinterpret_cast<decltype(pi.owner)>(&c); pi.p = pd; pi.isStatic = m.isStatic;
                pi.type = Typer::typeStr(pd->typeName, {});
                if (bankOf(pi.type) == Bank::None) unsupported("property '" + pd->name + "' of type " + pi.type, c.d->line);
                pi.autoP = pd->autoGet || pd->autoSet || pd->initializer || (pd->hasGet && pd->getBody.empty() && !m.isAbstract) || (pd->hasSet && pd->setBody.empty() && !m.isAbstract);
                if (pi.autoP) {                                         // hidden backing field
                    string bf = "$bf_" + pd->name; string k = ekind(pi.type);
                    if (m.isStatic) { c.sf[bf] = (int)prog_.statics.size(); prog_.statics.push_back(k.empty() ? string("ref") : k); sfType_.push_back(pi.type); c.hasInit = true; }
                    else { c.fidx[bf] = (int)c.ftypes.size(); c.ftypes.push_back(pi.type); c.kinds.push_back(k.empty() ? string("ref") : k); }
                }
                auto mk = [&](const string& nm, bool isGet) {
                    FuncStmt& f = synth_.emplace_back(); f.name = nm + pd->name; f.line = c.d->line;
                    if (isGet) f.returnType = pi.type; else { FuncStmt::Param pm; pm.name = "value"; pm.typeAnnot = pi.type; f.params.push_back(std::move(pm)); f.returnType = "void"; }
                    acc_[&f] = { &pi, isGet };
                    if (!m.isStatic) {
                        string key = mkey(&f); auto it = c.vslot.find(key); int slot;
                        if (it != c.vslot.end()) { slot = it->second; c.vt[(size_t)slot] = m.isAbstract ? nullptr : &f; }
                        else { slot = (int)c.vt.size(); c.vslot[key] = slot; c.vt.push_back(m.isAbstract ? nullptr : &f); }
                        mslot_[&f] = slot; fowner_[&f] = &c;
                    }
                    return &f;
                };
                if (pd->hasGet) pi.getF = mk("get_", true);
                if (pd->hasSet) pi.setF = mk("set_", false);
                c.props[pd->name] = &pi;
            } else if (m.method && !m.isStatic && !m.method->isNative && !m.method->isExtern) {
                string key = mkey(m.method.get()); auto it = c.vslot.find(key); int slot;
                if (it != c.vslot.end()) { slot = it->second; c.vt[(size_t)slot] = m.method->body.empty() && m.isAbstract ? nullptr : m.method.get(); }
                else { slot = (int)c.vt.size(); c.vslot[key] = slot; c.vt.push_back(m.isAbstract ? nullptr : m.method.get()); }
                mslot_[m.method.get()] = slot; fowner_[m.method.get()] = &c;
            }
        }
        c.ctors.clear(); for (auto& k : c.d->ctors) c.ctors.push_back(&k);
        if (!c.d->staticInitStmts.empty()) c.hasInit = true;
    }
    void collect(const Stmt* s) {
        if (auto* c = dynamic_cast<const ClassDeclStmt*>(s)) {
            CInfo* ci = classOf(c->name); if (ci && ci->d != c) ci = nullptr;
            for (auto& m : c->members)
                if (m.method && !m.method->isNative && !m.method->isExtern && !m.isAbstract && (m.isStatic || ci)) addFunc(m.method.get(), c->name);
            if (ci) {
                auto addCtor = [&](const CtorDecl* k) {
                    int idx = (int)prog_.funcs.size(); prog_.funcs.emplace_back(); prog_.funcs.back().name = c->name + ".ctor";
                    ctorOrder_.push_back({ ci, k, idx }); return idx;
                };
                for (auto& m : c->members) if (m.method && m.isStatic && fidx_.count(m.method.get())) sowner_[m.method.get()] = ci;
                for (auto& m : c->members) if (m.kind == ClassMember::Kind::Property && m.property && !m.isNative && !m.isAbstract) {
                    auto pit = ci->props.find(m.property->name); if (pit == ci->props.end()) continue;
                    PInfo* pi = static_cast<PInfo*>(pit->second);
                    for (const FuncStmt* f : { pi->getF, pi->setF }) if (f) { addFunc(f, c->name); if (m.isStatic) sowner_[f] = ci; }
                }
                if (ci->hasInit) { ci->cctor = (int)prog_.funcs.size(); prog_.funcs.emplace_back(); prog_.funcs.back().name = c->name + ".cctor"; cctorOrder_.push_back(ci); }
                if (ci->ctors.empty()) ci->defFn = addCtor(nullptr);
                else for (auto* k : ci->ctors) ctorFn_[k] = addCtor(k);
            }
        } else if (auto* f = dynamic_cast<const FuncStmt*>(s)) { if (!f->isNative && !f->isExtern) addFunc(f, ""); }
    }
    void addFunc(const FuncStmt* f, const string& cls) {
        if (!f->typeParams.empty()) return;                 // generic function templates are only compiled through their instances
        int idx = (int)prog_.funcs.size();
        prog_.funcs.emplace_back();
        prog_.funcs.back().name = (cls.empty() ? "" : cls + ".") + f->name;
        fidx_[f] = idx; order_.push_back({ f, idx });
        if ((f->isMain || f->name == "Main") && prog_.entry < 0) prog_.entry = idx;
    }

    // ------------------------------------------------------------------ registers
    static const char* bankName(Bank b) {
        static const char* n[] = { "i8", "u8", "i32", "u32", "i64", "u64", "f32", "f64" };
        return n[(int)b];
    }
    int alloc(Bank b) {
        int i = bi(b); int r = cur_[i]++;
        if (cur_[i] > max_[i]) max_[i] = cur_[i];
        if (cur_[i] > VM_MAX_REGS) throw runtime_error("TirGen: function '" + F_->name + "' needs more than " + to_string(VM_MAX_REGS) + " " + bankName(b) + " registers (spilling is not implemented yet)");
        return r;
    }
    Mark mark() const { return cur_; }
    void release(const Mark& m) { cur_ = m; }
    void releaseTemp(const V& v) { if (v.temp && v.reg == cur_[bi(v.b)] - 1) --cur_[bi(v.b)]; }

    int allocSlot() {
        int s = cur_[kBanks]++;
        if (cur_[kBanks] > max_[kBanks]) max_[kBanks] = cur_[kBanks];
        return s;
    }
    // A writable reference temp: a u64 register that points at a fresh Value slot of this frame.
    int allocRefTemp() { int r = alloc(Bank::Ref); int sl = allocSlot(); emit(TOp::TSlotAddr, r, 0, 0, sl); return r; }
    // Destination register for a fresh result: the caller's hint, else a new temp (references get their own slot).
    int dest(Bank b, int hint) { return hint >= 0 ? hint : (b == Bank::Ref ? allocRefTemp() : alloc(b)); }
    void emitMov(Bank b, int d, int s2) {
        if (d == s2) return;
        if (b == Bank::Ref) emit(TOp::TMovRef, d, s2); else emit(opNamed("Mov", bankName(b)), d, s2);
    }

    // ------------------------------------------------------------------ emission
    static TOp opNamed(const string& base, const string& tok) {
        static unordered_map<string, TOp> tbl = [] {
            unordered_map<string, TOp> m;
            for (int o = 1; o < (int)TOp::Count; ++o) m[gsTypedOpName((TOp)o)] = (TOp)o;
            return m;
        }();
        auto it = tbl.find(base + "_" + tok);
        if (it == tbl.end()) throw runtime_error("TirGen: no typed opcode " + base + "_" + tok);
        return it->second;
    }
    int emit(TOp op, int rd = 0, int rs1 = 0, int rs2 = 0, int32_t t = 0, int64_t imm = 0) {
        TInstr i; i.op = op; i.rd = (uint8_t)rd; i.rs1 = (uint8_t)rs1; i.rs2 = (uint8_t)rs2; i.t = t; i.imm = imm;
        F_->code.push_back(i);
        if (F_->code.size() > 200000) {                                   // a code generator bug must not hang the compiler
            string tail; for (size_t k = F_->code.size() - 12; k < F_->code.size(); ++k) tail += string(gsTypedOpName(F_->code[k].op)) + " ";
            throw runtime_error("TirGen: runaway code generation in " + F_->name + " (last ops: " + tail + ")");
        }
        return (int)F_->code.size() - 1;
    }
    int newLabel() { labels_.emplace_back(); return (int)labels_.size() - 1; }
    void place(int l) {
        labels_[l].pos = (int)F_->code.size();
        for (int at : labels_[l].fixups) F_->code[at].t = labels_[l].pos;
    }
    void jump(TOp op, int rs, int l) {
        int at = emit(op, 0, rs);
        if (labels_[l].pos >= 0) F_->code[at].t = labels_[l].pos; else labels_[l].fixups.push_back(at);
    }

    // ------------------------------------------------------------------ types / constants
    static string conv(const string& t) { return t == "bool" ? "u8" : t; }
    static bool isConvType(const string& t) {
        static const std::set<string> s = { "i8","i16","i32","i64","u8","u16","u32","u64","f32","f64","char" };
        return s.count(conv(t)) > 0;
    }
    static bool numeric(const string& t) { return Typer::isNum(t); }

    bool literal(const Expr* e, double& v) const {
        if (auto* n = dynamic_cast<const NumExpr*>(e)) { v = n->v; return n->wide.empty(); }
        if (auto* u = dynamic_cast<const UnaryExpr*>(e))
            if (u->op == TT::Minus) if (auto* n = dynamic_cast<const NumExpr*>(u->right.get())) { v = -n->v; return n->wide.empty(); }
        return false;
    }
    V emitConst(const string& T, double v, int hint) {
        Bank b = bankOf(T);
        if (b == Bank::None) unsupported("constant of type " + T, 0);
        int d = hint >= 0 ? hint : alloc(b);
        int64_t imm = 0;
        if (T == "f64") { double x = v; memcpy(&imm, &x, 8); }
        else if (T == "f32") { float x = (float)v; uint32_t bits; memcpy(&bits, &x, 4); imm = bits; }
        else {
            int64_t iv = (int64_t)v;
            if (T == "i8") iv = (int8_t)iv; else if (T == "i16") iv = (int16_t)iv; else if (T == "u8" || T == "bool") iv = (uint8_t)iv;
            else if (T == "u16" || T == "char") iv = (uint16_t)iv; else if (T == "i32") iv = (int32_t)iv; else if (T == "u32") iv = (uint32_t)iv;
            imm = iv;
        }
        emit(opNamed("Ldc", bankName(b)), d, 0, 0, 0, imm);
        return { b, d, T, hint < 0 };
    }

    // convert a value to type T (explicit Conv op); result goes to `hint` when given
    V convertTo(V v, const string& T, int hint) {
        if (v.type == T) return v;
        if (v.b == Bank::Ref && bankOf(T) == Bank::Ref) { v.type = T; return v; }       // String/array/class upcast: same reference
        if (!isConvType(v.type) || !isConvType(T)) unsupported("conversion " + v.type + " -> " + T, 0);
        string f = conv(v.type), t = conv(T);
        Bank tb = bankOf(T);
        if (f == t) { v.type = T; return v; }
        bool top = v.temp && v.reg == cur_[bi(v.b)] - 1;
        if (top && hint < 0) releaseTemp(v);
        int d = hint >= 0 ? hint : alloc(tb);
        emit(opNamed("Conv", f + "_" + t), d, v.reg);
        return { tb, d, T, hint < 0 };
    }
    V asType(const Expr* e, const string& T, int hint) {
        double lv;
        if (numeric(T) && literal(e, lv)) return emitConst(T, lv, hint);
        if (T == "bool" && dynamic_cast<const BoolExpr*>(e)) return expr(e, hint);
        if (isArrayType(T)) if (auto* al = dynamic_cast<const ArrLitExpr*>(e)) return arrLit(al, T, hint);
        if (bankOf(T) == Bank::Ref && dynamic_cast<const NullExpr*>(e)) { int d = dest(Bank::Ref, hint); emit(TOp::TLdNull, d); return { Bank::Ref, d, T, hint < 0 }; }
        if (auto* lam = dynamic_cast<const LambdaExpr*>(e)) return lambdaExpr(lam, T, hint);
        V v = expr(e, (e->ty == T) ? hint : -1);
        v = convertTo(v, T, hint);
        if (v.b == Bank::Ref && !freshObj(e)) {                         // a struct is a value: copying it makes a new object
            CInfo* sc = classOf(T);
            if (sc && sc->isValue && T.back() != '?') { int d = dest(Bank::Ref, hint); emit(TOp::TClone, d, v.reg); return { Bank::Ref, d, T, hint < 0 }; }
        }
        return v;
    }
    static bool freshObj(const Expr* e) {
        return dynamic_cast<const NewExpr*>(e) || dynamic_cast<const StructLitExpr*>(e) || dynamic_cast<const CallExpr*>(e) || dynamic_cast<const NullExpr*>(e);
    }
    // keeps a value in a temp if a later write could change it (local read by reference)
    V stable(V v, const Expr* later) {
        if (!v.temp && hasWrite(later)) { int d = dest(v.b, -1); emitMov(v.b, d, v.reg); return { v.b, d, v.type, true }; }
        return v;
    }
    bool hasWrite(const Expr* e) const {
        bool w = false;
        gsast::ExprFn fe; gsast::StmtFn fs = [](unique_ptr<Stmt>&) {};
        fe = [&](unique_ptr<Expr>& p) {
            Expr* x = p.get();
            if (dynamic_cast<AssignExpr*>(x) || dynamic_cast<PostfixExpr*>(x)) w = true;
            if (auto* u = dynamic_cast<UnaryExpr*>(x)) if (u->op == TT::PlusPlus || u->op == TT::MinusMinus) w = true;
            gsast::children(x, fe, fs);
        };
        unique_ptr<Expr> top;                                   // walk e itself without taking ownership
        Expr* root = const_cast<Expr*>(e);
        if (dynamic_cast<AssignExpr*>(root) || dynamic_cast<PostfixExpr*>(root)) w = true;
        if (auto* u = dynamic_cast<UnaryExpr*>(root)) if (u->op == TT::PlusPlus || u->op == TT::MinusMinus) w = true;
        gsast::children(root, fe, fs);
        return w;
    }

    // ------------------------------------------------------------------ expressions
    V expr(const Expr* e, int hint = -1) {
        if (!e) unsupported("empty expression", 0);
        const bool disc = discard_; discard_ = false;      // only the outermost expression of a statement may drop its value
        if (auto* x = dynamic_cast<const NumExpr*>(e)) if (!x->wide.empty()) {      // exact 64-bit constant
            V w = emitConst(x->wide, 0, hint); F_->code.back().imm = x->exact; return w;
        }
        if (auto* x = dynamic_cast<const NumExpr*>(e)) return emitConst(x->ty.empty() || x->ty == "?" ? "i32" : x->ty, x->v, hint);
        if (auto* x = dynamic_cast<const BoolExpr*>(e)) return emitConst("bool", x->v ? 1 : 0, hint);
        if (auto* sz = dynamic_cast<const SizeofExpr*>(e)) {            // sizeof(T): a compile-time constant (old layout rules)
            size_t size = 0, al = 1;
            if (!sizeAlign(Typer::canon(sz->typeName), size, al, 0)) unsupported("sizeof of unknown or unsized type '" + sz->typeName + "'", e->line);
            return emitConst("i32", (int64_t)size, hint);
        }
        const string* strLit = nullptr;
        if (auto* a = dynamic_cast<const StrExpr*>(e)) strLit = &a->v; else if (auto* b = dynamic_cast<const RawStrExpr*>(e)) strLit = &b->v;
        if (strLit) {                                                   // pooled literal: a read-only pointer, no slot needed
            prog_.strings.push_back(*strLit);
            int sidx = (int)prog_.strings.size() - 1;
            if (hint >= 0) { int t = alloc(Bank::Ref); emit(TOp::TLdStr, t, 0, 0, sidx); emitMov(Bank::Ref, hint, t); --cur_[bi(Bank::Ref)]; return { Bank::Ref, hint, "String", false }; }
            int d = alloc(Bank::Ref);
            emit(TOp::TLdStr, d, 0, 0, sidx);
            return { Bank::Ref, d, "String", true };
        }
        if (auto* x = dynamic_cast<const FieldExpr*>(e)) {
            if (x->obj->ty == "String" && (x->field == "Length" || x->field == "Size")) return strLen(x->obj.get(), hint);
            if (isArrayType(x->obj->ty) && (x->field == "Length" || x->field == "Size")) return arrLen(x->obj.get(), hint);
            if (x->obj->ty == "class:system") {                                   // the system package
                int fd = x->field == "stdin" ? 0 : x->field == "stdout" ? 1 : x->field == "stderr" ? 2 : -1;
                if (fd < 0) unsupported("system." + x->field, x->line);
                V c = emitConst("i32", fd, hint); c.type = "Stream"; return c;
            }
            FPlace fp = fieldPlace(x); if (fp.ok) return loadField(fp, hint);
            if (x->obj->ty.compare(0, 5, "enum:") == 0) {
                auto en = enumVals_.find(x->obj->ty.substr(5));
                if (en != enumVals_.end()) { auto ev = en->second.find(x->field); if (ev != en->second.end()) return emitConst("i32", (double)ev->second, hint); }
            }
            unsupported("field access '" + x->field + "' on " + x->obj->ty, x->line);
        }
        if (auto* x = dynamic_cast<const IndexExpr*>(e)) {
            if (isArrayType(x->arr->ty)) return loadElem(x, hint);
            if (gsIsTupleType(x->arr->ty)) {
                auto ms = x->tupleItem >= 0 ? mslot_.find(x->getter) : mslot_.end();
                if (ms == mslot_.end()) unsupported("a tuple index must be a constant smaller than the tuple size", x->line);
                return methodCallG(x->getter, x->arr.get(), false, {}, ms->second, hint, x->line);
            }
            if (x->getter) { auto ms = mslot_.find(x->getter); if (ms != mslot_.end()) return methodCallG(x->getter, x->arr.get(), false, { x->idx.get() }, ms->second, hint, x->line); }
            if (x->arr->ty != "String") unsupported("indexing a " + x->arr->ty, x->line);
            auto m = mark();
            V a = stable(expr(x->arr.get()), x->idx.get());
            V i = asType(x->idx.get(), "i32", -1);
            release(m); int d = hint >= 0 ? hint : alloc(Bank::U32);
            emit(TOp::TStrAt, d, a.reg, i.reg);
            return { Bank::U32, d, "char", hint < 0 };
        }
        if (auto* x = dynamic_cast<const VarExpr*>(e)) {
            for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
                auto f = it->find(x->name);
                if (f != it->end()) {
                    if (isInd(f->second)) {                                    // primitive `mut &T` parameter: read through the pointer
                        Bank vb = bankOf(f->second.type); int d = hint >= 0 ? hint : alloc(vb);
                        emit(opNamed("LdRef", ekind(f->second.type)), d, f->second.reg);
                        return { vb, d, f->second.type, hint < 0 };
                    }
                    V v{ f->second.b, f->second.reg, f->second.type, false };
                    if (hint >= 0 && hint != v.reg) { emitMov(v.b, hint, v.reg); return { v.b, hint, v.type, false }; }
                    return v;
                }
            }
            if (const Local* cl = captureLocal(x->name)) {                        // lambda discovery pass: remember the capture, emit a placeholder
                Bank vb = isInd(*cl) ? bankOf(cl->type) : cl->b; int d = hint >= 0 ? hint : alloc(vb);
                return { vb, d, cl->type, hint < 0 };
            }
            FPlace fp = fieldPlace(x); if (fp.ok) return loadField(fp, hint);
            unsupported("name '" + x->name + "' (statics are not supported yet)", x->line);
        }
        if (auto* ad = dynamic_cast<const AddrOfExpr*>(e)) return expr(ad->operand.get(), hint);      // `&x` / `mut &x` argument: the value (mut: copied back after the call)
        if (dynamic_cast<const ThisExpr*>(e)) { V t = thisV(); if (hint >= 0 && hint != t.reg) { emitMov(Bank::Ref, hint, t.reg); return { Bank::Ref, hint, t.type, false }; } return t; }
        if (dynamic_cast<const NullExpr*>(e)) { int d = dest(Bank::Ref, hint); emit(TOp::TLdNull, d); return { Bank::Ref, d, "null", hint < 0 }; }
        if (auto* x = dynamic_cast<const NewExpr*>(e)) return newObj(x, hint);
        if (auto* x = dynamic_cast<const StructLitExpr*>(e)) return structLit(x, hint);
        if (auto* x = dynamic_cast<const UnaryExpr*>(e)) return unary(x, hint);
        if (auto* x = dynamic_cast<const BinaryExpr*>(e)) return binary(x, hint);
        if (auto* x = dynamic_cast<const AssignExpr*>(e)) return assign(x, hint, disc);
        if (auto* x = dynamic_cast<const PostfixExpr*>(e)) return postfix(x, hint, disc);
        if (auto* x = dynamic_cast<const TernaryExpr*>(e)) return ternary(x, hint);
        if (auto* x = dynamic_cast<const ArrLitExpr*>(e)) return arrLit(x, x->ty, hint);
        if (auto* x = dynamic_cast<const NewArrayExpr*>(e)) {
            string E = Typer::typeStr(x->elemType, x->elemTypeArgs);
            checkElem(E, x->line);
            int d = dest(Bank::Ref, hint);
            auto m = mark();
            V n = asType(x->size.get(), "i32", -1);
            string k = ekind(E);
            if (E == "String") emit(TOp::TNewArrStr, d, n.reg); else if (k.empty()) emit(TOp::TNewArrRef, d, n.reg); else emit(opNamed("NewArr", k), d, n.reg);
            release(m);
            return { Bank::Ref, d, E + "[]", hint < 0 };
        }
        if (auto* x = dynamic_cast<const CastExpr*>(e)) {
            string T = Typer::canon(x->targetType);
            if (bankOf(T) == Bank::Ref && x->operand->ty != T) if (CInfo* tc = classOf(T)) if (!tc->isValue) {      // (Class)obj: checked downcast
                V v = expr(x->operand.get(), hint); if (v.b != Bank::Ref) unsupported("cast of a non-reference to " + T, x->line);
                emit(TOp::TCast, 0, v.reg, 0, tc->idx);
                return { Bank::Ref, v.reg, T, v.temp };
            }
            return asType(x->operand.get(), T, hint);       // asType converts (explicit cast semantics = Conv)
        }
        if (auto* x = dynamic_cast<const CallExpr*>(e)) return call(x, hint);
        unsupported("expression form", e->line);
    }

    V unary(const UnaryExpr* x, int hint) {
        if (x->op == TT::PlusPlus || x->op == TT::MinusMinus) return incDec(x->right.get(), x->op == TT::PlusPlus ? 1 : -1, false, hint, x->line);
        string t = x->ty;
        auto m = mark();
        if (x->op == TT::Bang) {
            V v = expr(x->right.get());
            release(m); int d = hint >= 0 ? hint : alloc(Bank::U8);
            emit(TOp::TNot, d, v.reg);
            return { Bank::U8, d, "bool", hint < 0 };
        }
        if (x->op == TT::Minus || x->op == TT::Plus || x->op == TT::Tilde) {
            if (!Typer::isNum(t) || bankOf(t) == Bank::None) unsupported("unary operator on " + t, x->line);
            V v = asType(x->right.get(), t, -1);
            if (x->op == TT::Plus) return v;
            release(m); int d = hint >= 0 ? hint : alloc(v.b);
            emit(opNamed(x->op == TT::Minus ? "Neg" : "Compl", conv(t)), d, v.reg);
            return { v.b, d, t, hint < 0 };
        }
        unsupported("unary operator", x->line);
    }

    V binary(const BinaryExpr* x, int hint) {
        if (x->op == TT::AndAnd || x->op == TT::OrOr) {
            int d = hint >= 0 ? hint : alloc(Bank::U8);
            auto m = mark();
            int end = newLabel();
            V l = expr(x->l.get(), d); if (l.reg != d) emit(TOp::Mov_u8, d, l.reg);
            jump(x->op == TT::AndAnd ? TOp::TBrFalse : TOp::TBrTrue, d, end);
            release(m);
            V r = expr(x->r.get(), d); if (r.reg != d) emit(TOp::Mov_u8, d, r.reg);
            release(m); place(end);
            return { Bank::U8, d, "bool", hint < 0 };
        }
        string lt = x->l->ty, rt = x->r->ty;
        if (x->op == TT::KwIn && x->contains)                                          // `x in obj` is obj.Contains(x)
            return methodCallG(x->contains, x->r.get(), false, { x->l.get() }, mslot_.at(x->contains), hint, x->line);
        if (x->op == TT::KwIn && isArrayType(rt)) return inArray(x, hint);              // `x in array`: linear search
        if (x->op == TT::KwIn && rt == "String") {                                    // `c in text` / `part in text`: substring test
            int d0 = hint >= 0 ? hint : -1; (void)d0;
            auto m0 = mark(); V text = expr(x->r.get()); V part = toStrV(x->l.get());
            vector<uint8_t> regs{ (uint8_t)text.reg, (uint8_t)part.reg };
            release(m0); F_->argLists.push_back(regs);
            int d = hint >= 0 ? hint : alloc(Bank::U8);
            emit(TOp::TStrM, d, 0, 0, (int)StrM::Contains, (int64_t)F_->argLists.size() - 1);
            return { Bank::U8, d, "bool", hint < 0 };
        }
        if (x->op == TT::Plus && (lt == "String" || rt == "String")) return strConcat(x, hint);
        if ((x->op == TT::EqEq || x->op == TT::BangEq) && lt == "String" && rt == "String") {
            auto m0 = mark();
            V a = stable(expr(x->l.get()), x->r.get()); V b = expr(x->r.get());
            release(m0); int d = hint >= 0 ? hint : alloc(Bank::U8);
            emit(x->op == TT::EqEq ? TOp::TStrEq : TOp::TStrNe, d, a.reg, b.reg);
            return { Bank::U8, d, "bool", hint < 0 };
        }
        if ((x->op == TT::EqEq || x->op == TT::BangEq) && !(lt == "String" && rt == "String")) {
            bool ln = dynamic_cast<const NullExpr*>(x->l.get()), rn = dynamic_cast<const NullExpr*>(x->r.get());
            bool isRef = ln || rn || (bankOf(lt) == Bank::Ref && bankOf(rt) == Bank::Ref);
            if (isRef) {
                auto m0 = mark(); int d0 = -1; (void)d0;
                if (ln || rn) {
                    V a = expr((ln ? x->r : x->l).get());
                    release(m0); int d = hint >= 0 ? hint : alloc(Bank::U8);
                    emit(TOp::TIsNull, d, a.reg); if (x->op == TT::BangEq) emit(TOp::TNot, d, d);
                    return { Bank::U8, d, "bool", hint < 0 };
                }
                V a = stable(expr(x->l.get()), x->r.get()); V b = expr(x->r.get());
                release(m0); int d = hint >= 0 ? hint : alloc(Bank::U8);
                emit(x->op == TT::EqEq ? TOp::TRefEq : TOp::TRefNe, d, a.reg, b.reg);
                return { Bank::U8, d, "bool", hint < 0 };
            }
        }
        bool cmp = x->op == TT::EqEq || x->op == TT::BangEq || x->op == TT::Lt || x->op == TT::Le || x->op == TT::Gt || x->op == TT::Ge;
        bool bit = x->op == TT::Ampersand || x->op == TT::Pipe || x->op == TT::Caret;
        bool shift = x->op == TT::ShiftL || x->op == TT::ShiftR || x->op == TT::UShiftR;
        auto m = mark();
        if (shift) {
            string T = Typer::unaryPromote(lt);
            if (T != "i32" && T != "i64" && T != "u32" && T != "u64") unsupported("shift on " + lt, x->line);
            V a = stable(asType(x->l.get(), T, -1), x->r.get());
            V c = asType(x->r.get(), "i32", -1);
            release(m); int d = hint >= 0 ? hint : alloc(bankOf(T));
            if (x->op == TT::ShiftL) emit(opNamed("Shl", T), d, a.reg, c.reg);
            else if (x->op == TT::ShiftR || T[0] == 'u') emit(opNamed("Shr", T), d, a.reg, c.reg);
            else {                                                              // >>> on a signed type: shift logically in the unsigned twin
                string U = T == "i32" ? "u32" : "u64";
                V ua = convertTo({ bankOf(T), a.reg, T, false }, U, -1);
                int ur = alloc(bankOf(U)); emit(opNamed("Shr", U), ur, ua.reg, c.reg);
                emit(opNamed("Conv", U + "_" + T), d, ur);
            }
            return { bankOf(T), d, T, hint < 0 };
        }
        string P;
        if (lt == "bool" && rt == "bool" && (cmp || bit)) P = "i32";            // bool ==, &, |, ^ : compare/compute as i32
        else P = Typer::promote(lt, rt);
        if ((P != "i32" && P != "i64" && P != "u32" && P != "u64" && P != "f32" && P != "f64") || (bit && Typer::isFloat(P)))
            unsupported("binary operator on " + lt + " and " + rt, x->line);
        V a = stable(asType(x->l.get(), P, -1), x->r.get());
        V b = asType(x->r.get(), P, -1);
        release(m);
        const char* name = nullptr;
        switch (x->op) {
            case TT::Plus: name = "Add"; break;   case TT::Minus: name = "Sub"; break;  case TT::Star: name = "Mul"; break;
            case TT::Slash: name = "Div"; break;  case TT::Percent: name = "Rem"; break;
            case TT::EqEq: name = "Eq"; break;    case TT::BangEq: name = "Ne"; break;  case TT::Lt: name = "Lt"; break;
            case TT::Le: name = "Le"; break;      case TT::Gt: name = "Gt"; break;      case TT::Ge: name = "Ge"; break;
            case TT::Ampersand: name = "BitAnd"; break; case TT::Pipe: name = "BitOr"; break; case TT::Caret: name = "Xor"; break;
            default: unsupported("binary operator", x->line);
        }
        Bank rb = cmp ? Bank::U8 : bankOf(P);
        int d = hint >= 0 ? hint : alloc(rb);
        emit(opNamed(name, P), d, a.reg, b.reg);
        string rtp = cmp ? "bool" : (bit && lt == "bool" ? "bool" : P);
        if (bit && lt == "bool") { int u = alloc(Bank::U8); emit(opNamed("Conv", "i32_u8"), u, d); V r{ Bank::U8, u, "bool", true }; (void)r; }
        return { rb, d, rtp, hint < 0 };
    }

    V ternary(const TernaryExpr* x, int hint) {
        string T = x->ty;
        if (bankOf(T) == Bank::None) unsupported("conditional of type " + T, x->line);
        int d = dest(bankOf(T), hint);
        auto m = mark();
        int elseL = newLabel(), endL = newLabel();
        V c = expr(x->cond.get()); jump(TOp::TBrFalse, c.reg, elseL); release(m);
        V a = asType(x->thenExpr.get(), T, d); if (a.reg != d) emitMov(bankOf(T), d, a.reg);
        release(m); jump(TOp::TJmp, 0, endL);
        place(elseL);
        V b = asType(x->elseExpr.get(), T, d); if (b.reg != d) emitMov(bankOf(T), d, b.reg);
        release(m); place(endL);
        return { bankOf(T), d, T, hint < 0 };
    }

    // ------------------------------------------------------------------ arrays
    static bool isArrayType(const string& t) { return t.size() > 2 && t.compare(t.size() - 2, 2, "[]") == 0; }
    static string elemOf(const string& t) { return t.substr(0, t.size() - 2); }
    // element kind token of the NewArr_/LdElem_/StElem_ families; "" = the element is a reference (String, array)
    static string ekind(const string& E) {
        static const std::set<string> k = { "i8","u8","i16","u16","i32","u32","i64","u64","f32","f64","bool","char" };
        return k.count(E) ? E : "";
    }
    void checkElem(const string& E, int line) { if (bankOf(E) == Bank::None) unsupported("array of " + E, line); }
    Bank elemBank(const string& E) const { return bankOf(E); }
    V stableAny(V v, const Expr* a, const Expr* b) {
        if (!v.temp && (hasWrite(a) || hasWrite(b))) { int d = dest(v.b, -1); emitMov(v.b, d, v.reg); return { v.b, d, v.type, true }; }
        return v;
    }
    V arrLen(const Expr* arrE, int hint) {
        auto m = mark();
        V a = expr(arrE);
        release(m); int d = hint >= 0 ? hint : alloc(Bank::I32);
        emit(TOp::TArrLen, d, a.reg);
        return { Bank::I32, d, "i32", hint < 0 };
    }
    V loadElem(const IndexExpr* x, int hint) {
        string E = elemOf(x->arr->ty); checkElem(E, x->line);
        Bank eb = elemBank(E); string k = ekind(E);
        int d = (eb == Bank::Ref) ? dest(Bank::Ref, hint) : -1;       // a reference result is allocated before the operands
        auto m = mark();
        V a = stable(expr(x->arr.get()), x->idx.get());
        V i = asType(x->idx.get(), "i32", -1);
        if (eb == Bank::Ref) { emit(TOp::TLdElemRef, d, a.reg, i.reg); release(m); return { Bank::Ref, d, E, hint < 0 }; }
        release(m); d = hint >= 0 ? hint : alloc(eb);
        emit(opNamed("LdElem", k), d, a.reg, i.reg);
        return { eb, d, E, hint < 0 };
    }
    // {a, b, c}: allocates the array and stores every element converted to the element type
    V arrLit(const ArrLitExpr* x, const string& T, int hint) {
        if (!isArrayType(T)) unsupported("array literal of type " + T, x->line);
        string E = elemOf(T); checkElem(E, x->line);
        Bank eb = elemBank(E); string k = ekind(E);
        int d = dest(Bank::Ref, hint);
        auto m = mark();
        V n = emitConst("i32", (double)x->elems.size(), -1);
        if (eb == Bank::Ref) emit(TOp::TNewArrRef, d, n.reg); else emit(opNamed("NewArr", k), d, n.reg);
        release(m);
        for (size_t j = 0; j < x->elems.size(); ++j) {
            auto m2 = mark();
            V idx = emitConst("i32", (double)j, -1);
            V v = asType(x->elems[j].get(), E, -1);
            if (eb == Bank::Ref) emit(TOp::TStElemRef, v.reg, d, idx.reg); else emit(opNamed("StElem", k), v.reg, d, idx.reg);
            release(m2);
        }
        return { Bank::Ref, d, T, hint < 0 };
    }
    // a[i] = v   /   a[i] op= v
    V assignElem(const AssignExpr* x, const IndexExpr* ix, int hint, bool disc) {
        string E = elemOf(ix->arr->ty); checkElem(E, x->line);
        Bank eb = elemBank(E); string k = ekind(E);
        int d = disc ? -1 : dest(eb, hint);                          // result copy only when the value is used
        auto m = mark();
        V a = stableAny(expr(ix->arr.get()), ix->idx.get(), x->val.get());
        V i = stableAny(asType(ix->idx.get(), "i32", -1), x->val.get(), nullptr);
        V v;
        if (x->op == TT::Eq) {
            v = asType(x->val.get(), E, -1);
        } else {
            TT bop;
            switch (x->op) {
                case TT::PlusEq: bop = TT::Plus; break;  case TT::MinusEq: bop = TT::Minus; break; case TT::StarEq: bop = TT::Star; break;
                case TT::SlashEq: bop = TT::Slash; break; case TT::PercentEq: bop = TT::Percent; break;
                default: unsupported("compound assignment operator", x->line);
            }
            int t = (eb == Bank::Ref) ? allocRefTemp() : alloc(eb);
            if (eb == Bank::Ref) emit(TOp::TLdElemRef, t, a.reg, i.reg); else emit(opNamed("LdElem", k), t, a.reg, i.reg);
            v = { eb, t, E, true };
            compound(v, bop, x->val.get(), x->line);
        }
        if (eb == Bank::Ref) emit(TOp::TStElemRef, v.reg, a.reg, i.reg); else emit(opNamed("StElem", k), v.reg, a.reg, i.reg);
        if (!disc) emitMov(eb, d, v.reg);
        release(m);
        return disc ? V{ Bank::None, 0, "void", false } : V{ eb, d, E, hint < 0 };
    }

    V strLen(const Expr* obj, int hint) {
        auto m = mark();
        V a = expr(obj);
        release(m); int d = hint >= 0 ? hint : alloc(Bank::I32);
        emit(TOp::TStrLen, d, a.reg);
        return { Bank::I32, d, "i32", hint < 0 };
    }
    // a String-typed register for any value: strings as they are, other primitives converted into a fresh slot
    V toStrV(const Expr* e) {
        if (e->ty == "String") return expr(e);
        if (dynamic_cast<const NullExpr*>(e)) { int t = allocRefTemp(); emit(TOp::TLdNull, t); return { Bank::Ref, t, "String", true }; }
        V v = expr(e);
        if (bankOf(v.type) == Bank::None || v.b == Bank::Ref) unsupported("converting " + v.type + " to a string", e->line);
        int t = allocRefTemp();
        if (v.type == "bool") emit(TOp::TToStrBool, t, v.reg);
        else if (v.type == "char") emit(TOp::TToStrChar, t, v.reg);
        else emit(opNamed("ToStr", bankName(v.b)), t, v.reg);
        return { Bank::Ref, t, "String", true };
    }
    V strConcat(const BinaryExpr* x, int hint) {
        int d = dest(Bank::Ref, hint);                      // allocated first: operand temps never alias the destination
        auto m = mark();
        V a = stable(toStrV(x->l.get()), x->r.get());
        V b = toStrV(x->r.get());
        emit(TOp::TStrCat, d, a.reg, b.reg);
        release(m);
        return { Bank::Ref, d, "String", hint < 0 };
    }

    const Local* captureLocal(const string& n) const {
        if (!capturing_) return nullptr;
        auto d = capDummy_.find(n); if (d != capDummy_.end()) return &d->second;
        for (auto it = outerScopes_.rbegin(); it != outerScopes_.rend(); ++it) {
            auto f = it->find(n);
            if (f != it->end()) { capNames_.push_back(n); Local l = f->second; l.reg = 0; capDummy_[n] = l; return &capDummy_[n]; }
        }
        return nullptr;
    }
    const Local* findLocal(const string& n) const {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) { auto f = it->find(n); if (f != it->end()) return &f->second; }
        return captureLocal(n);
    }

    // ------------------------------------------------------------------ objects
    struct FPlace { bool ok{false}; const Expr* objE{nullptr}; int idx{-1}; string type; bool st{false}; CInfo* owner{nullptr}; PInfo* prop{nullptr}; };   // st: static field (idx = global index)   // objE == nullptr: field of `this`
    V thisV() {
        const Local* L = findLocal("this"); if (!L) unsupported("'this' outside an instance method", 0);
        return { L->b, L->reg, L->type, false };
    }
    FPlace staticPlace(CInfo* c, const string& name) {
        for (; c; c = c->base >= 0 ? &cls_[(size_t)c->base] : nullptr) {
            auto it = c->sf.find(name);
            if (it != c->sf.end()) return { true, nullptr, it->second, sfType_[(size_t)it->second], true, c };
            auto pit = c->props.find(name);
            if (pit != c->props.end() && static_cast<PInfo*>(pit->second)->isStatic) return propFP(static_cast<PInfo*>(pit->second), nullptr);
        }
        return {};
    }
    FPlace propFP(PInfo* pi, const Expr* objE) { FPlace fp; fp.ok = true; fp.objE = objE; fp.type = pi->type; fp.st = pi->isStatic; fp.owner = reinterpret_cast<CInfo*>(pi->owner); fp.prop = pi; return fp; }
    FPlace propPlace(CInfo* c, const string& name, const Expr* objE) {
        for (; c; c = c->base >= 0 ? &cls_[(size_t)c->base] : nullptr) { auto it = c->props.find(name); if (it != c->props.end()) return propFP(static_cast<PInfo*>(it->second), objE); }
        return {};
    }
    V objOf(const FPlace& fp) {
        if (fp.st) { ensureInit(fp.owner); return V{ Bank::None, 0, "", false }; }
        return fp.objE ? expr(fp.objE) : thisV();
    }
    void emitPropCall(const FPlace& fp, const FuncStmt* f, int d, const V& o, const V* arg) {
        if (!f) unsupported(string("property '") + fp.prop->p->name + "' has no " + (arg ? "setter" : "getter"), 0);
        vector<uint8_t> regs; if (!fp.st) regs.push_back((uint8_t)o.reg);
        if (arg) regs.push_back((uint8_t)arg->reg);
        F_->argLists.push_back(regs);
        int64_t ai = (int64_t)F_->argLists.size() - 1;
        if (fp.st) emit(TOp::TCall, d, 0, 0, fidx_.at(f), ai); else emit(TOp::TInvokeV, d, 0, 0, mslot_.at(f), ai);
    }
    void emitLoad(const FPlace& fp, int d, const V& o) {
        if (fp.prop) { emitPropCall(fp, fp.prop->getF, d, o, nullptr); return; }
        bool ref = bankOf(fp.type) == Bank::Ref;
        if (fp.st) emit(ref ? TOp::TLdSFldRef : opNamed("LdSFld", ekind(fp.type)), d, 0, 0, fp.idx);
        else emit(ref ? TOp::TLdFldRef : opNamed("LdFld", ekind(fp.type)), d, o.reg, 0, fp.idx);
    }
    FPlace fieldPlace(const Expr* e) {
        if (auto* f = dynamic_cast<const FieldExpr*>(e)) {
            if (f->isSafeNav) return {};
            if (auto* ov = dynamic_cast<const VarExpr*>(f->obj.get()))
                if (!findLocal(ov->name) && !(curCls_ && curCls_->fidx.count(ov->name)) && !staticPlace(curOwner_, ov->name).ok && cidx_.count(ov->name))
                    return staticPlace(&cls_[(size_t)cidx_[ov->name]], f->field);
            CInfo* c = classOf(f->obj->ty); if (!c) return {};
            auto it = c->fidx.find(f->field); if (it == c->fidx.end()) return propPlace(c, f->field, f->obj.get());
            return { true, f->obj.get(), it->second, c->ftypes[(size_t)it->second] };
        }
        if (auto* v = dynamic_cast<const VarExpr*>(e)) {
            if (findLocal(v->name)) return {};
            if (!curCls_) return staticPlace(curOwner_, v->name);
            auto it = curCls_->fidx.find(v->name); if (it == curCls_->fidx.end()) { FPlace pp = propPlace(curCls_, v->name, nullptr); return pp.ok ? pp : staticPlace(curOwner_, v->name); }
            return { true, nullptr, it->second, curCls_->ftypes[(size_t)it->second] };
        }
        return {};
    }
    V loadField(const FPlace& fp, int hint) {
        Bank b = bankOf(fp.type); int d = -1;
        if (b == Bank::Ref) d = dest(Bank::Ref, hint);
        auto m = mark();
        V o = objOf(fp);
        release(m);
        if (b == Bank::Ref) { emitLoad(fp, d, o); return { b, d, fp.type, hint < 0 }; }
        d = hint >= 0 ? hint : alloc(b);
        emitLoad(fp, d, o);
        return { b, d, fp.type, hint < 0 };
    }
    void storeField(const FPlace& fp, const V& o, const V& v) {
        if (fp.prop) { emitPropCall(fp, fp.prop->setF, 0, o, &v); return; }
        if (fp.st) { emit(v.b == Bank::Ref ? TOp::TStSFldRef : opNamed("StSFld", ekind(fp.type)), v.reg, 0, 0, fp.idx); return; }
        if (v.b == Bank::Ref) emit(TOp::TStFldRef, v.reg, o.reg, 0, fp.idx);
        else emit(opNamed("StFld", ekind(fp.type)), v.reg, o.reg, 0, fp.idx);
    }
    V assignField(const AssignExpr* x, const FPlace& fp, int hint, bool disc) {
        Bank b = bankOf(fp.type);
        int d = disc ? -1 : dest(b, hint);
        auto m = mark();
        V o = objOf(fp);
        if (!fp.st) o = stable(o, x->val.get());
        if (x->op == TT::Eq) {
            V v = asType(x->val.get(), fp.type, d);
            storeField(fp, o, v);
            if (d >= 0 && v.reg != d) emitMov(b, d, v.reg);
        } else {
            TT bop;
            switch (x->op) {
                case TT::PlusEq: bop = TT::Plus; break;  case TT::MinusEq: bop = TT::Minus; break; case TT::StarEq: bop = TT::Star; break;
                case TT::SlashEq: bop = TT::Slash; break; case TT::PercentEq: bop = TT::Percent; break;
                default: unsupported("compound assignment operator", x->line);
            }
            int t = d >= 0 ? d : (b == Bank::Ref ? allocRefTemp() : alloc(b));
            emitLoad(fp, t, o);
            V cur{ b, t, fp.type, false };
            compound(cur, bop, x->val.get(), x->line);
            storeField(fp, o, cur);
        }
        release(m);
        return d >= 0 ? V{ b, d, fp.type, hint < 0 } : V{ Bank::None, 0, "void", false };
    }
    V fieldIncDec(const FPlace& fp, int delta, bool returnOld, int hint, int line) {
        Bank b = bankOf(fp.type);
        if (b == Bank::Ref) unsupported("++/-- on a reference field", line);
        int d = dest(b, hint);
        auto m = mark();
        V o = objOf(fp);
        int t = alloc(b); emitLoad(fp, t, o);
        if (returnOld) emitMov(b, d, t);
        NumExpr one; one.v = 1; one.ty = "i32";
        V cur{ b, t, fp.type, true };
        compound(cur, delta > 0 ? TT::Plus : TT::Minus, &one, line);
        storeField(fp, o, cur);
        if (!returnOld) emitMov(b, d, t);
        release(m);
        return { b, d, fp.type, hint < 0 };
    }
    // Binds call arguments to parameters: positional ones first, then `name: value` ones; a parameter left over takes its
    // default expression. Returns false (and says why) when the call does not fit the parameter list.
    static bool tryBind(const vector<FuncStmt::Param>& params, const vector<unique_ptr<Expr>>& args, const vector<string>* names,
                        vector<const Expr*>& out, string* why = nullptr) {
        out.assign(params.size(), nullptr);
        bool named = false;
        for (size_t i = 0; i < args.size(); ++i) {
            string nm = (names && i < names->size()) ? (*names)[i] : string();
            if (nm.empty()) {
                if (named) { if (why) *why = "a positional argument follows a named one"; return false; }
                if (i >= params.size()) { if (why) *why = "too many arguments"; return false; }
                out[i] = args[i].get();
            } else {
                named = true; size_t j = 0; while (j < params.size() && params[j].name != nm) ++j;
                if (j == params.size()) { if (why) *why = "no parameter named '" + nm + "'"; return false; }
                if (out[j]) { if (why) *why = "parameter '" + nm + "' is given twice"; return false; }
                out[j] = args[i].get();
            }
        }
        for (size_t j = 0; j < params.size(); ++j) if (!out[j]) {
            if (!params[j].defaultExpr) { if (why) *why = "missing argument '" + params[j].name + "'"; return false; }
            out[j] = params[j].defaultExpr.get();
        }
        return true;
    }
    vector<const Expr*> bindArgs(const vector<FuncStmt::Param>& params, const vector<unique_ptr<Expr>>& args, const vector<string>* names, int line) {
        vector<const Expr*> out; string why;
        if (!tryBind(params, args, names, out, &why)) unsupported("call does not match the parameters: " + why, line);
        return out;
    }
    // overload by arity (defaults and named arguments allowed), then by how well the argument types match
    const CtorDecl* pickCtor(CInfo& c, const vector<unique_ptr<Expr>>& args, int line, const vector<string>* names = nullptr) {
        const CtorDecl* best = nullptr; int bs = -1;
        for (auto* k : c.ctors) {
            vector<const Expr*> bound; if (!tryBind(k->params, args, names, bound)) continue;
            int sc = 0; bool ok = true;
            for (size_t i = 0; i < args.size() && ok; ++i) {
                string nm = (names && i < names->size()) ? (*names)[i] : string(); size_t pi = i;
                if (!nm.empty()) { pi = 0; while (pi < k->params.size() && k->params[pi].name != nm) ++pi; }
                string pt = Typer::typeStr(k->params[pi].typeAnnot, k->params[pi].typeArgs), at = args[i]->ty;
                if (pt == at) sc += 3; else if (numeric(pt) && numeric(at)) sc += 1;
                else if (bankOf(pt) == Bank::Ref && (dynamic_cast<const NullExpr*>(args[i].get()) || bankOf(at) == Bank::Ref)) sc += 1;
                else ok = false;
            }
            if (ok && sc > bs) { bs = sc; best = k; }
        }
        if (!best && !(c.ctors.empty() && args.empty())) unsupported("no matching constructor of " + c.name + " (default/named arguments are not supported)", line);
        return best;
    }
    void emitCtorCall(CInfo& c, const CtorDecl* k, int objReg, const vector<unique_ptr<Expr>>& args, const vector<string>* names = nullptr) {
        if (k) for (auto& p : k->params) if (p.isMutRef) unsupported("`mut &` parameter in a constructor", k->line);
        int fn = k ? ctorFn_.at(k) : c.defFn;
        vector<uint8_t> regs{ (uint8_t)objReg };
        auto m = mark();
        vector<const Expr*> bound; if (k) bound = bindArgs(k->params, args, names, k->line);
        for (size_t i = 0; k && i < bound.size(); ++i) {
            V a = asType(bound[i], Typer::typeStr(k->params[i].typeAnnot, k->params[i].typeArgs), -1);
            regs.push_back((uint8_t)a.reg);
        }
        release(m);
        F_->argLists.push_back(regs);
        emit(TOp::TInvoke, 0, 0, 0, fn, (int64_t)F_->argLists.size() - 1);      // constructors are invoked on the new object
    }
    V newObj(const NewExpr* x, int hint) {
        CInfo* c = classOf(x->ty); if (!c) unsupported("new " + x->ty, x->line);
        const CtorDecl* k = pickCtor(*c, x->args, x->line, &x->argNames);
        ensureInit(c);
        int d = allocRefTemp();                       // always a fresh object register: the arguments may read the variable assigned to
        emit(TOp::TNewObj, d, 0, 0, c->idx);
        emitCtorCall(*c, k, d, x->args, &x->argNames);
        if (hint >= 0) { emitMov(Bank::Ref, hint, d); return { Bank::Ref, hint, c->name, false }; }
        return { Bank::Ref, d, c->name, true };
    }
    V structLit(const StructLitExpr* x, int hint) {
        CInfo* c = classOf(x->ty); if (!c) unsupported("struct literal of " + x->ty, x->line);
        int d = allocRefTemp();
        emit(TOp::TNewObj, d, 0, 0, c->idx);
        bool viaCtor = false; const CtorDecl* k = nullptr;
        bool named = false; for (auto& fnm : x->fieldNames) if (!fnm.empty()) named = true;
        for (auto* kk : c->ctors) if (kk->params.size() == x->values.size() && !named) { viaCtor = true; break; }
        if (viaCtor) { k = pickCtor(*c, x->values, x->line); emitCtorCall(*c, k, d, x->values); }
        else {
            static const vector<unique_ptr<Expr>> none;
            emitCtorCall(*c, c->ctors.empty() ? nullptr : pickCtor(*c, none, x->line), d, none);
            for (size_t i = 0; i < x->values.size(); ++i) {
                string fname = i < x->fieldNames.size() && !x->fieldNames[i].empty() ? x->fieldNames[i] : string();
                int idx = -1;
                if (!fname.empty()) { auto it = c->fidx.find(fname); if (it != c->fidx.end()) idx = it->second; }
                else idx = (int)i;
                if (idx < 0 || idx >= (int)c->ftypes.size()) unsupported("struct literal field", x->line);
                auto m = mark(); V v = asType(x->values[i].get(), c->ftypes[(size_t)idx], -1);
                FPlace fp{ true, nullptr, idx, c->ftypes[(size_t)idx] }; storeField(fp, V{ Bank::Ref, d, c->name, false }, v); release(m);
            }
        }
        if (hint >= 0) { emitMov(Bank::Ref, hint, d); return { Bank::Ref, hint, c->name, false }; }
        return { Bank::Ref, d, c->name, true };
    }
    // ---- String methods: name/arity -> TStrM id, result type, parameter types
    struct SM { StrM id; string ret; vector<string> ps; };
    static const SM* strMethodInfo(const string& name, size_t n) {
        static const unordered_map<string, SM> t = {
            {"Trim/0",{StrM::Trim,"String",{}}},{"TrimStart/0",{StrM::TrimStart,"String",{}}},{"TrimEnd/0",{StrM::TrimEnd,"String",{}}},
            {"ToUpper/0",{StrM::ToUpper,"String",{}}},{"ToLower/0",{StrM::ToLower,"String",{}}},{"Reverse/0",{StrM::Reverse,"String",{}}},{"Capitalize/0",{StrM::Capitalize,"String",{}}},
            {"IsBlank/0",{StrM::IsBlank,"bool",{}}},{"IsEmpty/0",{StrM::IsEmpty,"bool",{}}},
            {"Contains/1",{StrM::Contains,"bool",{"String"}}},{"StartsWith/1",{StrM::StartsWith,"bool",{"String"}}},{"EndsWith/1",{StrM::EndsWith,"bool",{"String"}}},
            {"EqualsIgnoreCase/1",{StrM::EqualsIgnoreCase,"bool",{"String"}}},{"Equals/1",{StrM::Equals,"bool",{"String"}}},{"CharAt/1",{StrM::CharAt,"char",{"i32"}}},
            {"Substring/1",{StrM::Substring1,"String",{"i32"}}},{"Substring/2",{StrM::Substring2,"String",{"i32","i32"}}},{"substringRange/2",{StrM::Substring2,"String",{"i32","i32"}}},
            {"IndexOf/1",{StrM::IndexOf1,"i32",{"String"}}},{"IndexOf/2",{StrM::IndexOf2,"i32",{"String","i32"}}},{"LastIndexOf/1",{StrM::LastIndexOf,"i32",{"String"}}},
            {"Count/1",{StrM::Count,"i32",{"String"}}},{"CompareTo/1",{StrM::CompareTo,"i32",{"String"}}},{"Repeat/1",{StrM::Repeat,"String",{"i32"}}},
            {"PadLeft/1",{StrM::PadLeft1,"String",{"i32"}}},{"PadLeft/2",{StrM::PadLeft2,"String",{"i32","String"}}},
            {"PadRight/1",{StrM::PadRight1,"String",{"i32"}}},{"PadRight/2",{StrM::PadRight2,"String",{"i32","String"}}},
            {"Replace/2",{StrM::Replace,"String",{"String","String"}}},{"ReplaceFirst/2",{StrM::ReplaceFirst,"String",{"String","String"}}},
            {"Insert/2",{StrM::Insert,"String",{"i32","String"}}},{"Remove/1",{StrM::Remove1,"String",{"i32"}}},{"Remove/2",{StrM::Remove2,"String",{"i32","i32"}}},
            {"Split/1",{StrM::Split,"String[]",{"String"}}},{"ToChars/0",{StrM::ToChars,"char[]",{}}},{"toChars/0",{StrM::ToChars,"char[]",{}}},
            {"ToInt/0",{StrM::ToInt,"i32",{}}},{"ToLong/0",{StrM::ToLong,"i64",{}}},{"ToFloat/0",{StrM::ToFloat,"f32",{}}},{"ToDouble/0",{StrM::ToDouble,"f64",{}}},{"ToBool/0",{StrM::ToBool,"bool",{}}}};
        auto it = t.find(name + "/" + to_string(n)); return it == t.end() ? nullptr : &it->second;
    }
    V strMethodCall(const CallExpr* x, const Expr* recvE, const SM& sm, int hint) {
        Bank rb = bankOf(sm.ret);
        int d = 0;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint);
        auto m = mark();
        V r = recvE->ty == "String" ? expr(recvE) : toStrV(recvE);
        for (auto& a : x->args) r = stable(r, a.get());
        vector<uint8_t> regs{ (uint8_t)r.reg };
        for (size_t i = 0; i < x->args.size(); ++i)
            regs.push_back((uint8_t)(sm.ps[i] == "String" ? toStrV(x->args[i].get()) : asType(x->args[i].get(), sm.ps[i], -1)).reg);
        release(m);
        F_->argLists.push_back(regs);
        if (rb != Bank::None && rb != Bank::Ref) d = hint >= 0 ? hint : alloc(rb);
        emit(TOp::TStrM, d, 0, 0, (int)sm.id, (int64_t)F_->argLists.size() - 1);
        return { rb, d, sm.ret, hint < 0 };
    }
    V closureCall(const CallExpr* x, const Expr* calleeE, const DSig& sg, int hint) {
        if (sg.ps.size() != x->args.size()) unsupported("call with " + to_string(x->args.size()) + " arguments of a delegate taking " + to_string(sg.ps.size()), x->line);
        Bank rb = sg.ret == "void" ? Bank::None : bankOf(sg.ret);
        if (sg.ret != "void" && rb == Bank::None) unsupported("return type " + sg.ret, x->line);
        int d = 0;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint);
        auto m = mark();
        V r = expr(calleeE);
        for (auto& a : x->args) r = stable(r, a.get());
        vector<uint8_t> regs{ (uint8_t)r.reg };
        for (size_t i = 0; i < x->args.size(); ++i) regs.push_back((uint8_t)asType(x->args[i].get(), sg.ps[i], -1).reg);
        release(m);
        F_->argLists.push_back(regs);
        if (rb != Bank::None && rb != Bank::Ref) d = hint >= 0 ? hint : alloc(rb);
        emit(TOp::TInvokeC, d, 0, 0, 0, (int64_t)F_->argLists.size() - 1);
        return { rb, d, sg.ret, rb != Bank::None && hint < 0 };
    }
    // ---- lambdas: compiled as functions whose parameter 0 is the closure object; captured locals are copied into it when the lambda is created
    void compileLambdaBody(const LambdaExpr* lam, const DSig& sg, int idx, const vector<pair<string, string>>& caps, CInfo* encCls, CInfo* encOwner) {
        vector<FuncStmt::Param> ps;
        for (size_t i = 0; i < lam->params.size(); ++i) { FuncStmt::Param p; p.name = lam->params[i].name; p.typeAnnot = sg.ps[i]; ps.push_back(std::move(p)); }
        beginFunc(idx, ps, sg.ret, nullptr, lam->line, nullptr, true);
        curCls_ = encCls; curOwner_ = encOwner;                                   // implicit this / static members still resolve inside the body
        int clo = findLocal("$clo")->reg;
        for (size_t i = 0; i < caps.size(); ++i) {
            Local l = declare(caps[i].first, caps[i].second, lam->line);
            if (l.b == Bank::Ref) emit(TOp::TLdFldRef, l.reg, clo, 0, (int)i); else emit(opNamed("LdFld", ekind(caps[i].second)), l.reg, clo, 0, (int)i);
        }
        if (lam->exprBody) {
            auto m = mark();
            if (sg.ret == "void") expr(lam->exprBody.get());
            else { V v = asType(lam->exprBody.get(), sg.ret, -1); if (v.b == Bank::Ref) emit(TOp::TRetRef, 0, v.reg); else emit(opNamed("Ret", bankName(v.b)), 0, v.reg); }
            release(m);
        } else block(lam->blockBody);
        endFunc();
    }
    V lambdaExpr(const LambdaExpr* lam, const string& T, int hint) {
        auto ds = dsig_.find(T);
        if (ds == dsig_.end()) unsupported("a lambda needs a delegate type (declared with `delegate`), got " + T, lam->line);
        const DSig sg = ds->second;
        if (lam->params.size() != sg.ps.size()) unsupported("lambda with " + to_string(lam->params.size()) + " parameters for delegate " + T, lam->line);
        int idx = (int)prog_.funcs.size(); prog_.funcs.emplace_back(); prog_.funcs.back().name = "$lambda" + to_string(lamCounter_++);
        string fname = prog_.funcs.back().name;
        auto saved = std::make_tuple(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_);
        auto restore = [&] { std::tie(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_) = std::move(saved); };
        CInfo* encCls = curCls_; CInfo* encOwner = curOwner_;
        vector<pair<string, string>> caps;
        {   // pass 1: find the captured variables
            vector<unordered_map<string, Local>> outer = outerScopes_; for (auto& sc : scopes_) outer.push_back(sc);
            auto keep = std::make_tuple(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_);
            outerScopes_ = outer; capturing_ = true; capNames_.clear(); capDummy_.clear();
            compileLambdaBody(lam, sg, idx, {}, encCls, encOwner);
            for (auto& n : capNames_) { bool dup = false; for (auto& c : caps) if (c.first == n) dup = true; if (!dup) caps.push_back({ n, capDummy_.at(n).type }); }
            std::tie(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_) = std::move(keep);
        }
        prog_.funcs[(size_t)idx] = TFunc(); prog_.funcs[(size_t)idx].name = fname;
        { // pass 2: real code, captured variables are the first locals
            auto keep = std::make_tuple(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_);
            capturing_ = false;
            compileLambdaBody(lam, sg, idx, caps, encCls, encOwner);
            std::tie(F_, fd_, curCls_, curOwner_, cur_, max_, scopes_, labels_, loops_, retType_, capturing_, capNames_, capDummy_, outerScopes_) = std::move(keep);
        }
        restore();
        int d = allocRefTemp();                                                   // the closure object, filled with the captured values
        emit(TOp::TNewClos, d, 0, 0, idx, (int64_t)caps.size());
        for (size_t i = 0; i < caps.size(); ++i) {
            const Local* L = findLocal(caps[i].first); if (!L) unsupported("captured variable '" + caps[i].first + "'", lam->line);
            Bank cb = bankOf(caps[i].second);
            if (isInd(*L)) { int t = alloc(cb); emit(opNamed("LdRef", ekind(caps[i].second)), t, L->reg); emit(opNamed("StFld", ekind(caps[i].second)), t, d, 0, (int)i); }
            else if (cb == Bank::Ref) emit(TOp::TStFldRef, L->reg, d, 0, (int)i);
            else emit(opNamed("StFld", ekind(caps[i].second)), L->reg, d, 0, (int)i);
        }
        if (hint >= 0) { emitMov(Bank::Ref, hint, d); return { Bank::Ref, hint, T, false }; }
        return { Bank::Ref, d, T, true };
    }
    V ifaceCall(const CallExpr* x, const Expr* recvE, const InterfaceDeclStmt::Method& im, int hint) {
        for (auto& p : im.params) if (p.isMutRef) unsupported("`mut &` parameter in an interface method", x->line);
        string rt = Typer::typeStr(im.returnType, im.returnTypeArgs);
        Bank rb = (rt.empty() || rt == "void") ? Bank::None : bankOf(rt);
        if (!rt.empty() && rt != "void" && rb == Bank::None) unsupported("return type " + rt, x->line);
        int d = 0;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint);
        auto m = mark();
        V r = expr(recvE);
        for (auto& a : x->args) r = stable(r, a.get());
        vector<uint8_t> regs{ (uint8_t)r.reg };
        for (size_t i = 0; i < x->args.size(); ++i)
            regs.push_back((uint8_t)asType(x->args[i].get(), Typer::typeStr(im.params[i].typeAnnot, im.params[i].typeArgs), -1).reg);
        release(m);
        F_->argLists.push_back(regs);
        if (rb != Bank::None && rb != Bank::Ref) d = hint >= 0 ? hint : alloc(rb);
        emit(TOp::TInvokeI, d, 0, 0, ikey_.at(imkey(im)), (int64_t)F_->argLists.size() - 1);
        return { rb, d, rt.empty() ? "void" : rt, rb != Bank::None && hint < 0 };
    }
    V methodCall(const CallExpr* x, int slot, int hint) {
        const Expr* recvE = nullptr; bool isBase = false;
        if (auto* f = dynamic_cast<const FieldExpr*>(x->callee.get())) {
            recvE = f->obj.get();
            if (auto* bv = dynamic_cast<const VarExpr*>(recvE)) if (bv->name == "base") isBase = true;
        }
        vector<const Expr*> av = bindArgs(x->target->params, x->args, &x->argNames, x->line);
        return methodCallG(x->target, recvE, isBase, av, slot, hint, x->line);
    }
    // natives: arguments are passed as the registers that already hold them (objects, arrays and strings by
    // reference; `mut &T` as the caller's storage cell)
    V nativeCall(const CallExpr* x, int hint) {
        const FuncStmt* f = x->target;
        string cls; bool isStatic = true;
        for (auto& ci : cls_) if (ci.d) for (auto& m : ci.d->members) if (m.method.get() == f) { cls = ci.d->name; isStatic = m.isStatic; }
        if (cls.empty()) unsupported("native function outside a class", x->line);
        if (f->params.size() != x->args.size()) unsupported("native call with default/named arguments", x->line);
        string rt = Typer::typeStr(f->returnType, f->returnTypeArgs);
        Bank rb = (rt.empty() || rt == "void") ? Bank::None : bankOf(rt);
        int d = 0;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint); else if (rb != Bank::None) d = hint >= 0 ? hint : alloc(rb);
        auto m = mark(); vector<uint8_t> regs; vector<Boxed> post; string sig;
        auto code = [&](const string& t) -> string {
            if (t == "String") return "str";
            if (t.size() > 2 && t.compare(t.size() - 2, 2, "[]") == 0) return "[" + (t.substr(0, t.size() - 2) == "String" ? string("str") : t.substr(0, t.size() - 2));
            return bankOf(t) == Bank::Ref ? "obj" : t;
        };
        if (!isStatic) {                                                          // instance native: the object is `self`
            auto* fe = dynamic_cast<const FieldExpr*>(x->callee.get());
            V self = fe ? expr(fe->obj.get()) : thisV();
            regs.push_back((uint8_t)self.reg); sig += "obj,";
        }
        for (size_t i = 0; i < x->args.size(); ++i) {
            const auto& p = f->params[i];
            string pt = Typer::typeStr(p.typeAnnot, p.typeArgs);
            bool prim = bankOf(pt) != Bank::Ref, mut = p.isMutRef && prim;
            regs.push_back((uint8_t)(p.isMutRef ? mutArg(x->args[i].get(), pt, post) : asType(x->args[i].get(), pt, -1)).reg);
            sig += (mut ? "&" : "") + code(pt) + ",";
        }
        sig += ">" + (rb == Bank::None ? string("v") : code(rt));
        const string name = cls + "." + (f->name.compare(0, 7, "zz_raw_") == 0 ? f->name.substr(7) : f->name);
        int id = -1;
        for (size_t i = 0; i < prog_.natives.size(); ++i) if (prog_.natives[i].first == name && prog_.natives[i].second == sig) id = (int)i;
        if (id < 0) { id = (int)prog_.natives.size(); prog_.natives.push_back({ name, sig }); }
        F_->argLists.push_back(regs);
        emit(TOp::TCallNative, d, 0, 0, id, (int64_t)F_->argLists.size() - 1);
        for (auto& bx : post) emit(opNamed("LdRef", bx.kind), bx.valReg, bx.cell);
        release(m);
        return { rb, d, rt.empty() ? "void" : rt, rb != Bank::None && hint < 0 };
    }
    V methodCallG(const FuncStmt* callee, const Expr* recvE, bool isBase, const vector<const Expr*>& args, int slot, int hint, int line) {
        if (callee->params.size() != args.size()) unsupported("call with default/named arguments", line);
        string rt = Typer::typeStr(callee->returnType, callee->returnTypeArgs);
        Bank rb = (rt.empty() || rt == "void") ? Bank::None : bankOf(rt);
        if (!rt.empty() && rt != "void" && rb == Bank::None) unsupported("return type " + rt, line);
        int d = 0;
        bool anyMut = false; for (auto& p : callee->params) if (p.isMutRef) anyMut = true;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint);
        else if (anyMut && rb != Bank::None) d = hint >= 0 ? hint : alloc(rb);
        auto m = mark();
        V r = (recvE && !isBase) ? expr(recvE) : thisV();
        for (auto* a : args) r = stable(r, a);
        vector<uint8_t> regs{ (uint8_t)r.reg }; vector<Boxed> post;
        for (size_t i = 0; i < args.size(); ++i) {
            string pt = Typer::typeStr(callee->params[i].typeAnnot, callee->params[i].typeArgs);
            regs.push_back((uint8_t)(callee->params[i].isMutRef ? mutArg(args[i], pt, post) : asType(args[i], pt, -1)).reg);
        }
        if (!anyMut) release(m);
        F_->argLists.push_back(regs);
        if (!anyMut && rb != Bank::None && rb != Bank::Ref) d = hint >= 0 ? hint : alloc(rb);
        if (isBase) {
            auto fi = fidx_.find(callee); if (fi == fidx_.end()) unsupported("base call of an abstract method", line);
            emit(TOp::TInvoke, d, 0, 0, fi->second, (int64_t)F_->argLists.size() - 1);      // base.M(): direct invoke
        } else emit(TOp::TInvokeV, d, 0, 0, slot, (int64_t)F_->argLists.size() - 1);
        for (auto& bx : post) emit(opNamed("LdRef", bx.kind), bx.valReg, bx.cell);
        if (anyMut) release(m);
        return { rb, d, rt.empty() ? "void" : rt, rb != Bank::None && hint < 0 };
    }

    // ------------------------------------------------------------------ mut &T references
    static bool isInd(const Local& l) { return l.b == Bank::Ref && bankOf(l.type) != Bank::Ref; }   // primitive reached through a pointer
    V assignInd(const AssignExpr* x, const Local& L, int hint, bool disc) {
        Bank b = bankOf(L.type); string k = ekind(L.type);
        int d = disc ? -1 : (hint >= 0 ? hint : alloc(b));
        auto m = mark();
        if (x->op == TT::Eq) {
            V v = asType(x->val.get(), L.type, -1);
            emit(opNamed("StRef", k), v.reg, L.reg);
            if (d >= 0) emitMov(b, d, v.reg);
        } else {
            TT bop;
            switch (x->op) {
                case TT::PlusEq: bop = TT::Plus; break;  case TT::MinusEq: bop = TT::Minus; break; case TT::StarEq: bop = TT::Star; break;
                case TT::SlashEq: bop = TT::Slash; break; case TT::PercentEq: bop = TT::Percent; break;
                default: unsupported("compound assignment operator", x->line);
            }
            int t = alloc(b); emit(opNamed("LdRef", k), t, L.reg);
            V cur{ b, t, L.type, true }; compound(cur, bop, x->val.get(), x->line);
            emit(opNamed("StRef", k), t, L.reg);
            if (d >= 0) emitMov(b, d, t);
        }
        release(m);
        return d >= 0 ? V{ b, d, L.type, hint < 0 } : V{ Bank::None, 0, "void", false };
    }
    V indIncDec(const Local& L, int delta, bool returnOld, int hint, int line) {
        Bank b = bankOf(L.type); string k = ekind(L.type);
        int d = dest(b, hint);
        auto m = mark();
        int t = alloc(b); emit(opNamed("LdRef", k), t, L.reg);
        if (returnOld) emitMov(b, d, t);
        NumExpr one; one.v = 1; one.ty = "i32";
        V cur{ b, t, L.type, true }; compound(cur, delta > 0 ? TT::Plus : TT::Minus, &one, line);
        emit(opNamed("StRef", k), t, L.reg);
        if (!returnOld) emitMov(b, d, t);
        release(m);
        return { b, d, L.type, hint < 0 };
    }
    struct Boxed { int valReg; int cell; string kind; };       // a register local lent to a callee through a temporary cell
    // The argument for a `mut &T` parameter: a register holding a pointer to the storage cell of the place.
    V mutArg(const Expr* arg, const string& T, vector<Boxed>& post) {
        const Expr* a = arg; if (auto* ad = dynamic_cast<const AddrOfExpr*>(a)) a = ad->operand.get();
        Bank b = bankOf(T);
        if (auto* v = dynamic_cast<const VarExpr*>(a)) if (const Local* L = findLocal(v->name)) {
            if (isInd(*L) || L->b == Bank::Ref) return { Bank::Ref, L->reg, T, false };     // already a cell: pass its own pointer
            for (auto& bx : post) if (bx.valReg == L->reg) return { Bank::Ref, bx.cell, T, false };   // same variable twice: one shared cell
            int cell = allocRefTemp(); string k = ekind(T);                                  // register local: lend it a cell for the call
            emit(opNamed("StRef", k), L->reg, cell);
            post.push_back({ L->reg, cell, k });
            return { Bank::Ref, cell, T, true };
        }
        FPlace fp = fieldPlace(a);
        if (fp.ok && !fp.prop) {
            int cell = allocRefTemp();
            if (fp.st) { ensureInit(fp.owner); emit(TOp::TSFldAddr, cell, 0, 0, fp.idx); }
            else { V o = objOf(fp); emit(TOp::TFldAddr, cell, o.reg, 0, fp.idx); }
            return { Bank::Ref, cell, T, true };
        }
        if (auto* ix = dynamic_cast<const IndexExpr*>(a)) if (isArrayType(ix->arr->ty)) {
            V arr = stable(expr(ix->arr.get()), ix->idx.get()); V i = asType(ix->idx.get(), "i32", -1);
            int cell = allocRefTemp(); emit(TOp::TElemAddr, cell, arr.reg, i.reg);
            return { Bank::Ref, cell, T, true };
        }
        (void)b; unsupported("a `mut &` argument must be a variable, field or array element", arg->line);
        return {};
    }

    // x op= value  /  x = value   (locals only)
    V assign(const AssignExpr* x, int hint, bool disc = false) {
        if (auto* ix = dynamic_cast<const IndexExpr*>(x->target.get()))
            if (isArrayType(ix->arr->ty)) return assignElem(x, ix, hint, disc);
            else if (gsIsTupleType(ix->arr->ty)) unsupported("assigning to a tuple element (tuples are immutable)", x->line);
            else if (ix->setter && mslot_.count(ix->setter)) {
                if (x->op != TT::Eq) unsupported("compound assignment through an indexer", x->line);
                if (!disc) unsupported("indexer assignment used as a value", x->line);
                return methodCallG(ix->setter, ix->arr.get(), false, { ix->idx.get(), x->val.get() }, mslot_.at(ix->setter), -1, x->line);
            }
        { FPlace fp = fieldPlace(x->target.get()); if (fp.ok) return assignField(x, fp, hint, disc); }
        auto* tv = dynamic_cast<const VarExpr*>(x->target.get());
        if (!tv) unsupported("assignment target", x->line);
        const Local* L = findLocal(tv->name);
        if (!L) unsupported("assignment to '" + tv->name + "'", x->line);
        if (isInd(*L)) return assignInd(x, *L, hint, disc);
        V self{ L->b, L->reg, L->type, false };
        if (x->op == TT::Eq) {
            auto m = mark();
            V v = asType(x->val.get(), L->type, L->reg);
            if (v.reg != L->reg) emitMov(L->b, L->reg, v.reg);
            release(m);
            return finish(self, hint);
        }
        TT bop;
        switch (x->op) {
            case TT::PlusEq: bop = TT::Plus; break;  case TT::MinusEq: bop = TT::Minus; break; case TT::StarEq: bop = TT::Star; break;
            case TT::SlashEq: bop = TT::Slash; break; case TT::PercentEq: bop = TT::Percent; break;
            default: unsupported("compound assignment operator", x->line);
        }
        compound(self, bop, x->val.get(), x->line);
        return finish(self, hint);
    }
    V finish(const V& self, int hint) {                 // value of an assignment expression = the target
        if (hint >= 0 && hint != self.reg) { emitMov(self.b, hint, self.reg); return { self.b, hint, self.type, false }; }
        return self;
    }
    void compound(const V& x, TT op, const Expr* rhs, int line) {
        if (x.b == Bank::Ref) {
            if (op != TT::Plus || x.type != "String") unsupported("compound assignment on " + x.type, line);
            auto m = mark();
            V b = toStrV(rhs);
            emit(TOp::TStrCat, x.reg, x.reg, b.reg);
            release(m);
            return;
        }
        string P = Typer::promote(x.type, rhs->ty);
        if (x.type == "bool" || (P != "i32" && P != "i64" && P != "u32" && P != "u64" && P != "f32" && P != "f64")) unsupported("compound assignment on " + x.type, line);
        auto m = mark();
        V a = convertTo(x, P, -1);
        V b = asType(rhs, P, -1);
        const char* name = op == TT::Plus ? "Add" : op == TT::Minus ? "Sub" : op == TT::Star ? "Mul" : op == TT::Slash ? "Div" : "Rem";
        if (a.reg == x.reg && a.b == x.b) emit(opNamed(name, P), x.reg, x.reg, b.reg);
        else { emit(opNamed(name, P), a.reg, a.reg, b.reg); V back = convertTo(a, x.type, x.reg); (void)back; }
        release(m);
    }
    V incDec(const Expr* target, int delta, bool returnOld, int hint, int line) {
        if (auto* ix = dynamic_cast<const IndexExpr*>(target)) {                       // a[i]++  ==  a[i] += 1 (value of the old element when used)
            if (!isArrayType(ix->arr->ty)) unsupported("++/-- on a string element", line);
            string E = elemOf(ix->arr->ty); checkElem(E, line);
            Bank eb = elemBank(E); string k = ekind(E);
            if (eb == Bank::Ref) unsupported("++/-- on a reference element", line);
            int d = returnOld ? dest(eb, hint) : -1;
            auto m = mark();
            V a = expr(ix->arr.get());
            V i = asType(ix->idx.get(), "i32", -1);
            int t = alloc(eb); emit(opNamed("LdElem", k), t, a.reg, i.reg);
            V cur{ eb, t, E, true };
            if (returnOld) emitMov(eb, d, t);
            NumExpr one; one.v = 1; one.ty = "i32";
            compound(cur, delta > 0 ? TT::Plus : TT::Minus, &one, line);
            emit(opNamed("StElem", k), cur.reg, a.reg, i.reg);
            release(m);
            return returnOld ? V{ eb, d, E, hint < 0 } : V{ Bank::None, 0, "void", false };
        }
        { FPlace fp = fieldPlace(target); if (fp.ok) return fieldIncDec(fp, delta, returnOld, hint, line); }
        auto* tv = dynamic_cast<const VarExpr*>(target);
        const Local* L = tv ? findLocal(tv->name) : nullptr;
        if (!L) unsupported("++/-- target", line);
        if (isInd(*L)) return indIncDec(*L, delta, returnOld, hint, line);
        V self{ L->b, L->reg, L->type, false };
        auto m = mark();
        V old{};
        if (returnOld) { int d = hint >= 0 ? hint : alloc(L->b); emitMov(L->b, d, L->reg); old = { L->b, d, L->type, hint < 0 }; m = mark(); }
        auto* one = new NumExpr(); one->v = 1; one->ty = "i32";
        unique_ptr<NumExpr> hold(one);
        compound(self, delta > 0 ? TT::Plus : TT::Minus, one, line);
        release(m);
        return returnOld ? old : finish(self, hint);
    }
    V postfix(const PostfixExpr* x, int hint, bool disc) { return incDec(x->target.get(), x->op == TT::PlusPlus ? 1 : -1, !disc, hint, x->line); }

    // ------------------------------------------------------------------ calls
    static bool isPrintName(const string& n) { return n == "print"; }
    V call(const CallExpr* x, int hint) {
        // builtin printing: Println(x) / Print(x) / System::Println(x) / System.Println(x)
        if (auto* v = dynamic_cast<const VarExpr*>(x->callee.get())) if (!x->target && isPrintName(v->name)) return printCall(x);
        if (auto* f = dynamic_cast<const FieldExpr*>(x->callee.get()))          // "text".Length() / .Size()
            if (f->obj->ty == "String" && x->args.empty() && (f->field == "Length" || f->field == "Size")) return strLen(f->obj.get(), hint);
            else if (isArrayType(f->obj->ty) && x->args.empty() && (f->field == "Length" || f->field == "Size")) return arrLen(f->obj.get(), hint);
        if (!x->target && x->args.size() == 1) if (auto* v = dynamic_cast<const VarExpr*>(x->callee.get()))
            if (v->name == "hash" && !findLocal("hash")) {                                  // builtin hash(key) -> int, for Dictionary keys
                const Expr* a = x->args[0].get(); string at = a->ty;
                int d = hint >= 0 ? hint : alloc(Bank::I32); auto m = mark();
                if (at == "String") { V s = asType(a, "String", -1); emit(TOp::THashStr, d, s.reg); }
                else if (at == "f32" || at == "f64") { V f = asType(a, "f64", -1); emit(TOp::THashF64, d, f.reg); }
                else if (bankOf(at) != Bank::Ref && bankOf(at) != Bank::None) { V i = asType(a, "i64", -1); emit(TOp::THashI64, d, i.reg); }
                else unsupported("hash of a value of type " + at, x->line);
                release(m);
                return { Bank::I32, d, "i32", hint < 0 };
            }
        if (!x->target && x->args.size() == 1) if (auto* v = dynamic_cast<const VarExpr*>(x->callee.get()))
            if (v->name == "panic" && !findLocal("panic")) {                               // builtin panic(msg): fatal runtime fault, never returns
                auto m = mark(); V s = toStrV(x->args[0].get()); emit(TOp::TPanic, 0, s.reg); release(m);
                return { Bank::None, 0, "void", false };
            }
        if (!x->target && x->args.size() == 1) if (auto* v = dynamic_cast<const VarExpr*>(x->callee.get()))
            if (v->name == "str" && !findLocal("str")) {                                  // builtin str(x): the string form of any value (also what $"..." expands to)
                V s = toStrV(x->args[0].get());
                if (hint >= 0 && hint != s.reg) { emitMov(Bank::Ref, hint, s.reg); return { Bank::Ref, hint, "String", false }; }
                return s;
            }
        if (!x->target) if (auto* f = dynamic_cast<const FieldExpr*>(x->callee.get()))
            if (f->obj->ty == "String") if (auto* sm = strMethodInfo(f->field, x->args.size())) return strMethodCall(x, f->obj.get(), *sm, hint);
        if (!x->target) {                                                         // call through a delegate-typed variable, parameter or field
            string dt; const Expr* ce = x->callee.get();
            if (auto* v = dynamic_cast<const VarExpr*>(ce)) { if (const Local* L = findLocal(v->name)) dt = L->type; else { FPlace fp = fieldPlace(ce); if (fp.ok && !fp.prop) dt = fp.type; } }
            else if (dynamic_cast<const FieldExpr*>(ce)) { FPlace fp = fieldPlace(ce); if (fp.ok && !fp.prop) dt = fp.type; }
            auto ds = dsig_.find(dt);
            if (ds != dsig_.end()) return closureCall(x, ce, ds->second, hint);
        }
        if (!x->target) if (auto* f = dynamic_cast<const FieldExpr*>(x->callee.get())) {
            string rt0 = f->obj->ty; if (!rt0.empty() && rt0.back() == '?') rt0.pop_back();
            if (idecl_.count(rt0)) if (auto* im = findIMethod(rt0, x)) return ifaceCall(x, f->obj.get(), *im, hint);
        }
        if (x->target && x->target->isNative && x->target->name == "GetClassName" && x->args.empty()) {     // Object.GetClassName(): the runtime class name
            const Expr* recv = nullptr;
            if (auto* f = dynamic_cast<const FieldExpr*>(x->callee.get())) recv = f->obj.get();
            int d = hint >= 0 ? hint : allocRefTemp();
            auto m = mark(); V r = recv ? expr(recv) : V{ Bank::Ref, findLocal("this")->reg, "Object", false };
            emit(TOp::TClassName, d, r.reg); release(m);
            return { Bank::Ref, d, "String", hint < 0 };
        }
        if (x->target && x->target->isNative) return nativeCall(x, hint);
        if (!x->target) {                                                         // builtin natives: Math.X(...), System::X(...)
            string ns, mem; const Expr* ce = x->callee.get();
            if (auto* n = dynamic_cast<const NamespacedExpr*>(ce)) { ns = n->ns; mem = n->member; }
            else if (auto* f = dynamic_cast<const FieldExpr*>(ce)) if (auto* v = dynamic_cast<const VarExpr*>(f->obj.get())) if (!findLocal(v->name)) { ns = v->name; mem = f->field; }
            if (ns == "system") ns = "System";
            int nid = -1; const NatInfo* ni = gsNativeInfo(ns, mem, &nid);
            if (ni && (int)x->args.size() == ni->nargs) {
                bool isF = string(ni->ret) == "f64", isI64 = string(ni->ret) == "i64";
                Bank rb = isF ? Bank::F64 : isI64 ? Bank::I64 : Bank::None; int d = 0;
                auto m = mark(); vector<uint8_t> regs;
                bool sysI = ns == "System";
                for (auto& a : x->args) regs.push_back((uint8_t)asType(a.get(), sysI ? "i32" : "f64", -1).reg);
                release(m); F_->argLists.push_back(regs);
                if (rb != Bank::None) d = hint >= 0 ? hint : alloc(rb);
                emit(TOp::TNative, d, 0, 0, nid, (int64_t)F_->argLists.size() - 1);
                return { rb, d, isF ? "f64" : isI64 ? "i64" : "void", rb != Bank::None && hint < 0 };
            }
        }
        if (!x->target) unsupported("call (only user functions and print are supported)", x->line);
        { auto ms = mslot_.find(x->target); if (ms != mslot_.end()) return methodCall(x, ms->second, hint); }
        auto fi = fidx_.find(x->target);
        if (fi == fidx_.end()) unsupported("call to a non-static or external function", x->line);
        const FuncStmt* callee = x->target;
        { auto so = sowner_.find(callee); if (so != sowner_.end()) ensureInit(so->second); }   // static call initializes the class first
        vector<const Expr*> A = bindArgs(callee->params, x->args, &x->argNames, x->line);
        string rt = Typer::typeStr(callee->returnType, callee->returnTypeArgs);
        Bank rb = (rt.empty() || rt == "void") ? Bank::None : bankOf(rt);
        if (!rt.empty() && rt != "void" && rb == Bank::None) unsupported("return type " + rt, x->line);
        int d = 0;
        bool anyMut = false; for (auto& p : callee->params) if (p.isMutRef) anyMut = true;
        if (rb == Bank::Ref) d = dest(Bank::Ref, hint);      // writable result slot, allocated before the arguments
        else if (anyMut && rb != Bank::None) d = hint >= 0 ? hint : alloc(rb);        // kept clear of the cells lent to the callee
        auto m = mark();
        vector<uint8_t> regs; vector<Boxed> post;
        for (size_t i = 0; i < A.size(); ++i) {
            string pt = Typer::typeStr(callee->params[i].typeAnnot, callee->params[i].typeArgs);
            V a = callee->params[i].isMutRef ? mutArg(A[i], pt, post) : asType(A[i], pt, -1);
            if (!a.temp) {                                  // keep argument registers distinct from later arguments' temps
                regs.push_back((uint8_t)a.reg);
            } else regs.push_back((uint8_t)a.reg);
        }
        if (!anyMut) release(m);
        F_->argLists.push_back(regs);
        if (!anyMut && rb != Bank::None && rb != Bank::Ref) d = hint >= 0 ? hint : alloc(rb);
        emit(TOp::TCall, d, 0, 0, fi->second, (int64_t)F_->argLists.size() - 1);
        for (auto& bx : post) emit(opNamed("LdRef", bx.kind), bx.valReg, bx.cell);        // take the callee's changes back into the register local
        if (anyMut) release(m);
        return { rb, d, rt.empty() ? "void" : rt, rb != Bank::None && hint < 0 };
    }
    // print(objects..., file: system.stdout, sep: " ", end: "\n", flush: false)
    void printOne(const Expr* a, int line) {
        V v = expr(a); string t = v.type;
        if (v.b == Bank::Ref) emit(TOp::TPrintRef, 0, v.reg);
        else if (t == "bool") emit(TOp::TPrintBool, 0, v.reg);
        else if (t == "char") emit(TOp::TPrintChar, 0, v.reg);
        else if (bankOf(t) == Bank::None) unsupported("printing a value of type " + t, line);
        else emit(opNamed("Print", bankName(v.b)), 0, v.reg);
    }
    V printCall(const CallExpr* x) {
        auto m = mark();
        vector<const Expr*> pos; const Expr *fileE = nullptr, *sepE = nullptr, *endE = nullptr, *flushE = nullptr;
        for (size_t i = 0; i < x->args.size(); ++i) {
            const string nm = i < x->argNames.size() ? x->argNames[i] : string();
            const Expr* a = x->args[i].get();
            if (nm.empty()) { if (fileE || sepE || endE || flushE) unsupported("positional argument after a named argument in print", x->line); pos.push_back(a); }
            else if (nm == "file") fileE = a; else if (nm == "sep") sepE = a; else if (nm == "end") endE = a; else if (nm == "flush") flushE = a;
            else unsupported("print has no parameter '" + nm + "' (file, sep, end, flush)", x->line);
        }
        if (fileE) { V f = asType(fileE, "Stream", -1); emit(TOp::TSetOut, 0, f.reg); }
        V sep{}, end{}, fl{};
        if (sepE) sep = asType(sepE, "String", -1);
        if (endE) end = asType(endE, "String", -1);
        if (flushE) fl = asType(flushE, "bool", -1);
        for (size_t i = 0; i < pos.size(); ++i) {
            if (i) { if (sepE) emit(TOp::TPrintRef, 0, sep.reg); else emit(TOp::TPrintSp); }
            printOne(pos[i], x->line);
        }
        if (endE) emit(TOp::TPrintRef, 0, end.reg); else emit(TOp::TPrintNl);
        if (flushE) { int skip = newLabel(); jump(TOp::TBrFalse, fl.reg, skip); emit(TOp::TFlush); place(skip); }
        if (fileE) { V one = emitConst("i32", 1, -1); emit(TOp::TSetOut, 0, one.reg); }
        release(m);
        return { Bank::None, 0, "void", false };
    }

    // ------------------------------------------------------------------ statements
    void block(const vector<unique_ptr<Stmt>>& b) { for (auto& s : b) stmt(s.get()); }
    void pushScope() { scopes_.emplace_back(); }
    void popScope(const Mark& m) { scopes_.pop_back(); release(m); }
    Local declare(const string& name, const string& type, int line) {
        Bank b = bankOf(type);
        if (b == Bank::None) unsupported("variable '" + name + "' of type " + type, line);
        Local l{ b, b == Bank::Ref ? allocRefTemp() : alloc(b), type };   // a reference local owns a slot for its whole scope
        scopes_.back()[name] = l;
        return l;
    }

    void stmt(const Stmt* s) {
        if (!s) return;
        if (auto* x = dynamic_cast<const ExprStmt*>(s)) if (auto* cx = dynamic_cast<const CallExpr*>(x->expr.get()))        // #[no_discard]
            for (auto& kv : gsDataEnums()) if (kv.second.noDiscard && (cx->ty == kv.first || cx->ty.compare(0, kv.first.size() + 1, kv.first + "_") == 0))
                throw runtime_error("line " + to_string(x->expr->line) + ": the result of type " + kv.first + " is marked #[no_discard] and must be used (match on it, store it or return it)");
        if (auto* x = dynamic_cast<const ExprStmt*>(s)) { auto m = mark(); discard_ = true; expr(x->expr.get()); discard_ = false; release(m); return; }
        if (auto* x = dynamic_cast<const VarStmt*>(s)) {
            string T = Typer::typeStr(x->typeAnnot, x->typeArgs);
            if (T.empty() || T == "auto" || T == "var") T = x->init ? x->init->ty : "?";
            Local l = declare(x->name, T, x->line);
            if (!x->hasInit) if (CInfo* sc = classOf(T)) if (sc->isValue) {      // `My m;` : a default-constructed struct
                static const vector<unique_ptr<Expr>> none;
                emit(TOp::TNewObj, l.reg, 0, 0, sc->idx); emitCtorCall(*sc, pickCtor(*sc, none, x->line), l.reg, none); return;
            }
            if (!x->hasInit) {                                   // `int x;` is zero; a reference local stays unset until assigned
                if (l.b != Bank::Ref) { V z = emitConst(T, 0, l.reg); if (z.reg != l.reg) emitMov(l.b, l.reg, z.reg); }
                return;
            }
            if (x->init) {
                auto m = mark();
                V v = asType(x->init.get(), T, l.reg);
                if (v.reg != l.reg) emitMov(l.b, l.reg, v.reg);
                release(m);
            }
            return;
        }
        if (auto* x = dynamic_cast<const BlockStmt*>(s)) { auto m = mark(); pushScope(); block(x->body); popScope(m); return; }
        if (auto* x = dynamic_cast<const IfStmt*>(s)) {
            int elseL = newLabel(), endL = newLabel();
            cond(x->cond.get(), elseL);
            scoped(x->then_.get());
            if (x->else_) { jump(TOp::TJmp, 0, endL); place(elseL); scoped(x->else_.get()); place(endL); }
            else { place(elseL); place(endL); }
            return;
        }
        if (auto* x = dynamic_cast<const WhileStmt*>(s)) {
            int top = newLabel(), end = newLabel();
            place(top); cond(x->cond.get(), end);
            loops_.push_back({ end, top }); scoped(x->body.get()); loops_.pop_back();
            jump(TOp::TJmp, 0, top); place(end);
            return;
        }
        if (auto* x = dynamic_cast<const ForStmt*>(s)) {
            auto m = mark(); pushScope();
            stmt(x->init.get());
            int top = newLabel(), cont = newLabel(), end = newLabel();
            place(top);
            if (x->cond) cond(x->cond.get(), end);
            loops_.push_back({ end, cont }); scoped(x->body.get()); loops_.pop_back();
            place(cont);
            if (x->incr) { auto m2 = mark(); expr(x->incr.get()); release(m2); }
            jump(TOp::TJmp, 0, top); place(end);
            popScope(m);
            return;
        }
        if (auto* x = dynamic_cast<const ForRangeStmt*>(s)) { forRange(x); return; }
        if (auto* x = dynamic_cast<const ForEachStmt*>(s)) { forEach(x); return; }
        if (dynamic_cast<const BreakStmt*>(s))    { if (loops_.empty()) unsupported("break outside a loop", s->line); jump(TOp::TJmp, 0, loops_.back().brk); return; }
        if (dynamic_cast<const ContinueStmt*>(s)) { if (loops_.empty()) unsupported("continue outside a loop", s->line); jump(TOp::TJmp, 0, loops_.back().cont); return; }
        if (auto* x = dynamic_cast<const ReturnStmt*>(s)) {
            if (!x->val) { emit(TOp::TRetVoid); return; }
            auto m = mark();
            V v = asType(x->val.get(), retType_, -1);
            if (v.b == Bank::Ref) emit(TOp::TRetRef, 0, v.reg); else emit(opNamed("Ret", bankName(v.b)), 0, v.reg);
            release(m);
            return;
        }
        unsupported("statement form", s->line);
    }
    void scoped(const Stmt* s) {
        if (!s) return;
        auto m = mark(); pushScope(); stmt(s); popScope(m);
    }
    void cond(const Expr* e, int falseLabel) {
        auto m = mark();
        V v = asType(e, "bool", -1);
        jump(TOp::TBrFalse, v.reg, falseLabel);
        release(m);
    }
    void forEach(const ForEachStmt* x) {
        string AT = x->iterable->ty;
        if (AT == "String") {                                          // for (char c in text): one iteration per character
            auto m = mark(); pushScope();
            int sReg = allocRefTemp();
            { auto m2 = mark(); V a = expr(x->iterable.get()); emitMov(Bank::Ref, sReg, a.reg); release(m2); }
            int idx = alloc(Bank::I32); { V z = emitConst("i32", 0, idx); (void)z; }
            int len = alloc(Bank::I32); emit(TOp::TStrLen, len, sReg);
            Local v = declare(x->var, "char", x->line);
            int top = newLabel(), cont = newLabel(), end = newLabel();
            place(top);
            { auto m2 = mark(); int c = alloc(Bank::U8); emit(TOp::Lt_i32, c, idx, len); jump(TOp::TBrFalse, c, end); release(m2); }
            emit(TOp::TStrAt, v.reg, sReg, idx);
            loops_.push_back({ end, cont }); scoped(x->body.get()); loops_.pop_back();
            place(cont);
            { auto m2 = mark(); V one = emitConst("i32", 1, -1); emit(TOp::Add_i32, idx, idx, one.reg); release(m2); }
            jump(TOp::TJmp, 0, top); place(end);
            popScope(m);
            return;
        }
        if (!isArrayType(AT)) { if (x->viaIterator) { stmt(x->viaIterator.get()); return; } unsupported("foreach over " + AT, x->line); }
        string E = elemOf(AT); checkElem(E, x->line);
        Bank eb = elemBank(E); string k = ekind(E);
        auto m = mark(); pushScope();
        int arrReg = allocRefTemp();                                   // the array reference is copied once into a hidden local
        { auto m2 = mark(); V a = expr(x->iterable.get()); emitMov(Bank::Ref, arrReg, a.reg); release(m2); }
        int idx = alloc(Bank::I32); { V z = emitConst("i32", 0, idx); (void)z; }
        int len = alloc(Bank::I32); emit(TOp::TArrLen, len, arrReg);
        string VT = (x->varType.empty() || x->varType == "auto" || x->varType == "var") ? E : Typer::canon(x->varType);
        Local v = declare(x->var, VT, x->line);
        int top = newLabel(), cont = newLabel(), end = newLabel();
        place(top);
        { auto m2 = mark(); int c = alloc(Bank::U8); emit(TOp::Lt_i32, c, idx, len); jump(TOp::TBrFalse, c, end); release(m2); }
        {
            auto m2 = mark();
            if (VT == E) { if (eb == Bank::Ref) emit(TOp::TLdElemRef, v.reg, arrReg, idx); else emit(opNamed("LdElem", k), v.reg, arrReg, idx); }
            else {
                if (eb == Bank::Ref) unsupported("foreach converting reference elements", x->line);
                int t = alloc(eb); emit(opNamed("LdElem", k), t, arrReg, idx);
                V cv = convertTo({ eb, t, E, true }, VT, v.reg); emitMov(v.b, v.reg, cv.reg);
            }
            release(m2);
        }
        loops_.push_back({ end, cont }); scoped(x->body.get()); loops_.pop_back();
        place(cont);
        { auto m2 = mark(); V one = emitConst("i32", 1, -1); emit(TOp::Add_i32, idx, idx, one.reg); release(m2); }
        jump(TOp::TJmp, 0, top); place(end);
        popScope(m);
    }

    bool sizeAlign(const string& t, size_t& size, size_t& align, int depth) {
        static const unordered_map<string, size_t> prim = { {"bool",1},{"i8",1},{"u8",1},{"i16",2},{"u16",2},{"char",2},{"i32",4},{"u32",4},{"f32",4},{"i64",8},{"u64",8},{"f64",8} };
        auto pi = prim.find(t); if (pi != prim.end()) { size = align = pi->second; return true; }
        if (t == "String" || isArrayType(t)) { size = align = 8; return true; }
        CInfo* c = classOf(t); if (!c) return false;
        if (!c->isValue) { size = align = 8; return true; }
        if (depth > 32) return false;
        layout(*c);
        size_t off = 0, maxA = 1;
        for (auto& ft : c->ftypes) { size_t fs, fa; if (!sizeAlign(ft, fs, fa, depth + 1)) return false; off = (off + fa - 1) / fa * fa + fs; maxA = std::max(maxA, fa); }
        size = (off + maxA - 1) / maxA * maxA; align = maxA; if (size == 0) size = 1;
        return true;
    }
    V inArray(const BinaryExpr* x, int hint) {
        string AT = x->r->ty, E = elemOf(AT); checkElem(E, x->line);
        Bank eb = elemBank(E); string k = ekind(E);
        bool isStr = (E == "String");
        if (eb == Bank::Ref && !isStr) unsupported("`in` over an array of " + E, x->line);
        string CT = isStr ? "String" : (E == "f32" || E == "f64" || E == "i64" || E == "u64" || E == "u32") ? E : "i32";
        int d = hint >= 0 ? hint : alloc(Bank::U8);
        auto m = mark();
        int arrReg = allocRefTemp(); { auto m2 = mark(); V a = expr(x->r.get()); emitMov(Bank::Ref, arrReg, a.reg); release(m2); }
        Bank cb = bankOf(CT); int needle = isStr ? allocRefTemp() : alloc(cb);
        { auto m2 = mark(); V nv = asType(x->l.get(), CT, -1); emitMov(cb, needle, nv.reg); release(m2); }
        int idx = alloc(Bank::I32); { V z = emitConst("i32", 0, idx); (void)z; }
        int len = alloc(Bank::I32); emit(TOp::TArrLen, len, arrReg);
        { V f = emitConst("bool", 0, d); if (f.reg != d) emit(TOp::Mov_u8, d, f.reg); }
        int top = newLabel(), end = newLabel();
        place(top);
        { auto m2 = mark(); int c = alloc(Bank::U8); emit(TOp::Lt_i32, c, idx, len); jump(TOp::TBrFalse, c, end); release(m2); }
        {
            auto m2 = mark(); int c = alloc(Bank::U8);
            if (isStr) { int el = allocRefTemp(); emit(TOp::TLdElemRef, el, arrReg, idx); emit(TOp::TStrEq, c, el, needle); }
            else {
                int el = alloc(eb); emit(opNamed("LdElem", k), el, arrReg, idx);
                V ev = E == CT ? V{ eb, el, E, true } : convertTo({ eb, el, E, true }, CT, -1);
                emit(opNamed("Eq", CT), c, ev.reg, needle);
            }
            int skip = newLabel(); jump(TOp::TBrFalse, c, skip);
            { V tr = emitConst("bool", 1, d); if (tr.reg != d) emit(TOp::Mov_u8, d, tr.reg); }
            jump(TOp::TJmp, 0, end); place(skip);
            release(m2);
        }
        { auto m2 = mark(); V one = emitConst("i32", 1, -1); emit(TOp::Add_i32, idx, idx, one.reg); release(m2); }
        jump(TOp::TJmp, 0, top); place(end);
        release(m);
        return { Bank::U8, d, "bool", hint < 0 };
    }

    void forRange(const ForRangeStmt* x) {
        auto m = mark(); pushScope();
        string T = x->varType.empty() ? Typer::promote(x->start->ty, x->end->ty) : Typer::canon(x->varType);
        if (T == "?" || bankOf(T) == Bank::None || !Typer::isNum(T) || Typer::isFloat(T)) unsupported("range loop over " + T, x->line);
        Local i = declare(x->var, T, x->line);
        { auto m2 = mark(); V s = asType(x->start.get(), T, i.reg); if (s.reg != i.reg) emitMov(i.b, i.reg, s.reg); release(m2); }
        int endReg = alloc(i.b);
        { auto m2 = mark(); V e = asType(x->end.get(), T, endReg); if (e.reg != endReg) emitMov(i.b, endReg, e.reg); release(m2); }
        int stepReg = -1;
        if (x->step) { stepReg = alloc(i.b); auto m2 = mark(); V st = asType(x->step.get(), T, stepReg); if (st.reg != stepReg) emitMov(i.b, stepReg, st.reg); release(m2); }
        int top = newLabel(), cont = newLabel(), end = newLabel();
        place(top);
        { auto m2 = mark(); int c = alloc(Bank::U8); emit(opNamed(x->inclusive ? "Le" : "Lt", conv(T)), c, i.reg, endReg); jump(TOp::TBrFalse, c, end); release(m2); }
        loops_.push_back({ end, cont }); scoped(x->body.get()); loops_.pop_back();
        place(cont);
        if (stepReg < 0) { auto m2 = mark(); V one = emitConst(T, 1, -1); emit(opNamed("Add", conv(T)), i.reg, i.reg, one.reg); release(m2); }
        else emit(opNamed("Add", conv(T)), i.reg, i.reg, stepReg);
        jump(TOp::TJmp, 0, top); place(end);
        popScope(m);
    }

    // ------------------------------------------------------------------ functions
    void beginFunc(int idx, const vector<FuncStmt::Param>& params, const string& ret, CInfo* self, int line, CInfo* owner = nullptr, bool closure = false) {
        TFunc& fn = prog_.funcs[idx];
        F_ = &fn; fd_ = nullptr; curCls_ = self; curOwner_ = owner ? owner : self; cur_.fill(0); max_.fill(0); scopes_.clear(); labels_.clear(); loops_.clear();
        retType_ = ret.empty() ? "void" : ret;
        pushScope();
        if (closure) {                                                   // a closure body receives its closure object as parameter 0
            Local l{ Bank::Ref, alloc(Bank::Ref), "$closure" }; scopes_.back()["$clo"] = l;
            fn.paramSlot.push_back(allocSlot()); fn.params.push_back(Bank::Ref); fn.paramReg.push_back((uint8_t)l.reg); fn.paramByRef.push_back(0);
        }
        if (self) {                                                      // `this` is parameter 0 (a reference)
            Local l{ Bank::Ref, alloc(Bank::Ref), self->name }; scopes_.back()["this"] = l;
            fn.paramSlot.push_back(allocSlot()); fn.params.push_back(Bank::Ref); fn.paramReg.push_back((uint8_t)l.reg); fn.paramByRef.push_back(0);
        }
        for (auto& p : params) {
            string T = Typer::typeStr(p.typeAnnot, p.typeArgs);
            Bank pb = bankOf(T);
            if (pb == Bank::None) unsupported("parameter '" + p.name + "' of type " + T, line);
            Local l;
            if (p.isMutRef) {                                                // mut &T: the register holds a pointer to the caller's cell
                l = { Bank::Ref, alloc(Bank::Ref), T }; scopes_.back()[p.name] = l; fn.paramSlot.push_back(-1);
            } else if (pb == Bank::Ref) { l = { pb, alloc(pb), T }; scopes_.back()[p.name] = l; fn.paramSlot.push_back(allocSlot()); }
            else { l = declare(p.name, T, line); fn.paramSlot.push_back(-1); }
            fn.params.push_back(l.b); fn.paramReg.push_back((uint8_t)l.reg); fn.paramByRef.push_back(p.isMutRef ? 1 : 0);
        }
        fn.ret = retType_ == "void" ? Bank::None : bankOf(retType_);
        if (retType_ != "void" && fn.ret == Bank::None) unsupported("return type " + retType_, line);
    }
    void endFunc() {
        TFunc& fn = *F_;
        emit(TOp::TRetVoid);
        for (auto& l : labels_) if (l.pos < 0 && !l.fixups.empty()) throw runtime_error("TirGen: unplaced label");
        VMRegisterInfo& ri = fn.info;
        ri.i8_count = max_[0]; ri.u8_count = max_[1]; ri.i32_count = max_[2]; ri.u32_count = max_[3];
        ri.i64_count = max_[4]; ri.u64_count = max_[5]; ri.f32_count = max_[6]; ri.f64_count = max_[7];
        fn.slotCount = max_[kBanks];
    }
    FPlace backingPlace(const PInfo& pi) {
        CInfo& c = *reinterpret_cast<CInfo*>(pi.owner); string bf = "$bf_" + pi.p->name;
        if (pi.isStatic) return { true, nullptr, c.sf.at(bf), pi.type, true, &c };
        return { true, nullptr, c.fidx.at(bf), pi.type };
    }
    void compileFunc(const FuncStmt* f, int idx, CInfo* self) {
        auto so = sowner_.find(f);
        auto ac = acc_.find(f);
        if (ac != acc_.end()) {                                              // property accessor
            PInfo& pi = *ac->second.first; bool isGet = ac->second.second;
            beginFunc(idx, f->params, f->returnType, self, f->line, so == sowner_.end() ? nullptr : so->second);
            const auto& body = isGet ? pi.p->getBody : pi.p->setBody;
            if (body.empty() && pi.autoP) {
                FPlace bp = backingPlace(pi);
                if (isGet) { V v = loadField(bp, -1); if (v.b == Bank::Ref) emit(TOp::TRetRef, 0, v.reg); else emit(opNamed("Ret", bankName(v.b)), 0, v.reg); }
                else { const Local* L = findLocal("value"); V val{ L->b, L->reg, L->type, false }; storeField(bp, bp.st ? V{} : thisV(), val); }
            } else block(body);
            endFunc();
            return;
        }
        beginFunc(idx, f->params, Typer::typeStr(f->returnType, f->returnTypeArgs), self, f->line, so == sowner_.end() ? nullptr : so->second);
        if (idx == prog_.entry && curOwner_ && needInit(*curOwner_)) emit(TOp::TInitCls, 0, 0, 0, curOwner_->idx);   // the entry class initializes before Main
        block(f->body);
        endFunc();
    }
    bool needInit(const CInfo& c) { return c.hasInit || (c.base >= 0 && needInit(cls_[(size_t)c.base])); }
    bool derivesFrom(const CInfo* a, const CInfo* b) { for (; a; a = a->base >= 0 ? &cls_[(size_t)a->base] : nullptr) if (a == b) return true; return false; }
    void ensureInit(CInfo* c) {      // code of the class itself (or a subclass) only runs after the class was initialized
        if (!c || !needInit(*c) || derivesFrom(curOwner_, c)) return;
        emit(TOp::TInitCls, 0, 0, 0, c->idx);
    }
    // static field initializers and static { } blocks run in declaration order (field i sorts at 2i+1, a block after i members at 2i)
    void compileCctor(CInfo& c) {
        static const vector<FuncStmt::Param> noParams;
        beginFunc(c.cctor, noParams, "void", nullptr, c.d->line, &c);
        struct Item { int key, ord; const ClassMember* f; const Stmt* s; };
        vector<Item> items; int ord = 0;
        for (size_t i = 0; i < c.d->members.size(); ++i) { auto& m = c.d->members[i]; if ((m.kind == ClassMember::Kind::Field && m.isStatic && m.fieldInit) || (m.kind == ClassMember::Kind::Property && m.isStatic && m.property && m.property->initializer && !m.isNative)) items.push_back({ 2 * (int)i + 1, ord++, &m, nullptr }); }
        for (size_t k = 0; k < c.d->staticInitStmts.size(); ++k)
            items.push_back({ 2 * (k < c.d->staticInitPos.size() ? c.d->staticInitPos[k] : (int)c.d->members.size()), ord++, nullptr, c.d->staticInitStmts[k].get() });
        std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key != b.key ? a.key < b.key : a.ord < b.ord; });
        for (auto& it : items) {
            if (it.f && it.f->kind == ClassMember::Kind::Property) {
                const PInfo& pi = *static_cast<PInfo*>(c.props.at(it.f->property->name));
                auto mk = mark(); V v = asType(it.f->property->initializer.get(), pi.type, -1);
                storeField(backingPlace(pi), V{}, v); release(mk);
            } else if (it.f) {
                int g = c.sf.at(it.f->fieldName); auto mk = mark();
                V v = asType(it.f->fieldInit.get(), sfType_[(size_t)g], -1);
                storeField({ true, nullptr, g, sfType_[(size_t)g], true, &c }, V{}, v); release(mk);
            } else scoped(it.s);
        }
        endFunc();
    }
    // constructor: base constructor first, then this class's field initializers, then the body (same order as the old VM)
    void compileCtor(CInfo& c, const CtorDecl* k, int idx) {
        static const vector<FuncStmt::Param> noParams; static const vector<unique_ptr<Expr>> noArgs;
        beginFunc(idx, k ? k->params : noParams, "void", &c, k ? k->line : c.d->line);
        int self = findLocal("this")->reg;
        if (c.base >= 0) {
            CInfo& b = cls_[(size_t)c.base];
            const auto& bargs = k && k->hasBaseCall ? k->baseArgs : noArgs;
            const CtorDecl* bk = pickCtor(b, bargs, k ? k->line : c.d->line);
            emitCtorCall(b, bk, self, bargs);
        }
        for (auto& m : c.d->members)
            if (m.kind == ClassMember::Kind::Field && m.fieldInit && !m.isStatic) {
                FPlace fp{ true, nullptr, c.fidx.at(m.fieldName), c.ftypes[(size_t)c.fidx.at(m.fieldName)] };
                auto mk = mark();
                V v = asType(m.fieldInit.get(), fp.type, -1);
                storeField(fp, thisV(), v);
                release(mk);
            }
        for (auto& m : c.d->members)
            if (m.kind == ClassMember::Kind::Property && m.property && m.property->initializer && !m.isStatic && !m.isNative) {
                const PInfo& pi = *static_cast<PInfo*>(c.props.at(m.property->name));
                auto mk = mark(); V v = asType(m.property->initializer.get(), pi.type, -1);
                storeField(backingPlace(pi), thisV(), v); release(mk);
            }
        if (k) block(k->body);
        endFunc();
    }
};
