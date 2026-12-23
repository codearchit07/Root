#pragma once
// Interpreter of the typed IR (new backend). Registers are the typed banks of gs_vmregs.h: no Value, no runtime type tests.
// A call opens a new register window directly above the caller's registers (per bank) and copies the arguments into the
// callee's parameter registers; a return value travels through retBits_.
#include "gs_native_host.h"
#include "gs_tir.h"
#include "gs_typed_exec.h"
#include "gs_strobj.h"
#include "gs_types.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

// instance of a user class: fields are Values (typed LdFld_/StFld_ read the payload member of the field's kind)
struct InstObj : GCObject {
    int cls{0};                         // class index; -1 for a closure
    int fn{-1};                         // closure: function index (captured values are in f)
    std::vector<Value> f;
    void markRefs(GC& gc) override { for (auto& v : f) gc.markValue(v); }
    size_t gcSize() const override { return sizeof(InstObj) + f.capacity() * sizeof(Value); }
};

static_assert(sizeof(gs::Cell) == sizeof(Value), "gs::Cell must mirror Value");

class TVM {
public:
    explicit TVM(const TProgram& p) : P(p) {
        alloc(i8_, kStack); alloc(u8_, kStack); alloc(i32_, kStack); alloc(u32_, kStack);
        alloc(i64_, kStack); alloc(u64_, kStack); alloc(f32_, kStack); alloc(f64_, kStack);
        slots_.resize(kSlots);
        gc_.setRootMarker([this] { for (Value* v = slots_.data(); v < top_; ++v) gc_.markValue(*v); for (auto& v : statics_) gc_.markValue(v); });   // live frames' slots
        top_ = slots_.data();
        for (auto& k : P.statics) statics_.push_back(zeroOf(k));
        clsState_.assign(P.classes.size(), 0);
        for (auto& c : P.classes) {                                    // dense interface table: key id -> function (-1 = not implemented)
            int mx = -1; for (auto& kv : c.itab) mx = std::max(mx, kv.first);
            std::vector<int> d((size_t)mx + 1, -1); for (auto& kv : c.itab) d[(size_t)kv.first] = kv.second;
            itab_.push_back(std::move(d));
        }
        for (auto& c : P.classes) {                                    // zeroed field templates
            std::vector<Value> pr;
            for (auto& k : c.fieldKinds) pr.push_back(zeroOf(k));
            protos_.push_back(std::move(pr));
            std::vector<int> vc; for (auto& k : c.fieldKinds) vc.push_back(k.compare(0, 3, "val") == 0 ? std::atoi(k.c_str() + 3) : -1);
            valCls_.push_back(std::move(vc));
        }
        for (auto& lit : P.strings) {                                  // immutable literals; registers point at these
            StrObj* o = gc_.make<StrObj>(lit);
            gc_.addExternalRoot(o);
            strPool_.push_back(Value::fromStrObj(o));
        }
    }
    ~TVM() { std::free(i8_); std::free(u8_); std::free(i32_); std::free(u32_); std::free(i64_); std::free(u64_); std::free(f32_); std::free(f64_); }
    TVM(const TVM&) = delete; TVM& operator=(const TVM&) = delete;

    int run() {
        try {
            VMRegisters R{ i8_, u8_, i32_, u32_, i64_, u64_, f32_, f64_ };
            exec(P.entry, R, slots_.data());
        } catch (const std::exception& e) {
            fflush(stdout);
            fprintf(stderr, "Runtime error: %s\n", e.what());
            return 1;
        }
        fflush(stdout);
        return 0;
    }

private:
    static constexpr size_t kStack = 1u << 20;           // registers per bank (windows are carved out of this)
    static constexpr size_t kSlots = 1u << 18;           // Value slots (frame-local reference storage; the GC root range for objects later)
    static constexpr int kMaxDepth = 20000;
    const TProgram& P;
    int8_t* i8_{}; uint8_t* u8_{}; int32_t* i32_{}; uint32_t* u32_{}; int64_t* i64_{}; uint64_t* u64_{}; float* f32_{}; double* f64_{};
    uint64_t retBits_{0};
    Value retVal_;
    std::vector<Value> slots_, strPool_;
    std::vector<Value> statics_;                // static fields of all classes
    std::vector<std::vector<int>> itab_;
    std::vector<uint8_t> clsState_;             // per class: 0 = not initialized, 1 = initializing or done (circular use sees current values)
    std::vector<std::vector<Value>> protos_;
    std::vector<std::vector<int>> valCls_;      // per class, per field: class index of an inline struct field, else -1
    Value* top_{nullptr};                 // end of the slot range owned by live frames (the GC scans [slots_, top_))
    GC gc_;
    int depth_{0};

    template<class T> static void alloc(T*& p, size_t n) { p = (T*)std::calloc(n, sizeof(T)); if (!p) throw std::bad_alloc(); }
    template<class S> static S fromImm(int64_t imm) {
        if constexpr (std::is_floating_point_v<S>) {
            if constexpr (sizeof(S) == 4) { uint32_t b = (uint32_t)imm; float f; memcpy(&f, &b, 4); return f; }
            else { double d; memcpy(&d, &imm, 8); return d; }
        } else return (S)imm;
    }
    template<class S> void putRet(S v) { retBits_ = 0; memcpy(&retBits_, &v, sizeof(S)); }
    template<class S> S getRet() const { S v; memcpy(&v, &retBits_, sizeof(S)); return v; }
    static inline FILE* out_ = nullptr;                          // current print stream (null = stdout)
    static FILE* o() { return out_ ? out_ : stdout; }
    template<class S> static void print(S v) {
        if constexpr (std::is_floating_point_v<S>) fputs(std::to_string(v).c_str(), o());
        else if constexpr (std::is_signed_v<S>) fputs(std::to_string((long long)v).c_str(), o());
        else fputs(std::to_string((unsigned long long)v).c_str(), o());
    }

    static Value zeroOf(const std::string& k) {
        if (k == "i8" || k == "u8") return Value::fromByte(0);
        if (k == "i16") return Value::fromShort(0);
        if (k == "u16" || k == "char") return Value::fromChar(0);
        if (k == "i32") return Value::fromInt(0);
        if (k == "u32") return Value::fromUInt((uint32_t)0);
        if (k == "i64") return Value::fromLong((int64_t)0);
        if (k == "u64") return Value::fromUInt64((uint64_t)0);
        if (k == "f32") return Value::fromFloat(0);
        if (k == "f64") return Value::fromDouble(0);
        if (k == "bool") return Value::fromBool(false);
        return Value();
    }
    Value makeInst(int cls) {                                       // nested struct fields are allocated too (zeroed, no ctor)
        InstObj* o = gc_.make<InstObj>(); o->cls = cls; o->f = protos_[(size_t)cls];
        const auto& vc = valCls_[(size_t)cls]; bool nested = false; for (int c : vc) if (c >= 0) nested = true;
        if (nested) { gc_.addExternalRoot(o); for (size_t i = 0; i < vc.size(); ++i) if (vc[i] >= 0) o->f[i] = makeInst(vc[i]); gc_.removeExternalRoot(o); }
        return Value::fromObj(o, VT::Struct);
    }
    Value cloneInst(const InstObj* s) {                              // struct copy: deep over inline struct fields
        InstObj* o = gc_.make<InstObj>(); o->cls = s->cls; gc_.addExternalRoot(o); o->f = s->f;
        const auto& vc = valCls_[(size_t)s->cls];
        for (size_t i = 0; i < vc.size(); ++i) if (vc[i] >= 0) o->f[i] = cloneInst(inst(&s->f[i]));
        gc_.removeExternalRoot(o);
        return Value::fromObj(o, VT::Struct);
    }
    void initClass(int c, const TFunc& F, const VMRegisters& R, Value* S) {   // lazy, once, base class first
        if (clsState_[(size_t)c]) return;
        clsState_[(size_t)c] = 1;
        const TClass& K = P.classes[(size_t)c];
        if (K.base >= 0) initClass(K.base, F, R, S);
        if (K.cctor < 0) return;
        const TFunc& C = P.funcs[(size_t)K.cctor];
        VMRegisters N = window(R, F.info);
        checkRoom(N, C.info);
        Value* NS = S + F.slotCount;
        if (NS + C.slotCount > slots_.data() + kSlots) throw std::runtime_error("stack overflow (value slots exhausted)");
        for (int k = 0; k < C.slotCount; ++k) NS[k] = Value();
        if (++depth_ > kMaxDepth) throw std::runtime_error("stack overflow (call depth)");
        exec(K.cctor, N, NS);
        --depth_;
        top_ = S + F.slotCount;
    }
    // ---- String methods (TStrM): byte strings, semantics of the old VM's builtin methods
    void strMethod(int id, VMRegisters& R, const TFunc& F, const TInstr& ins) {
        const auto& A = F.argLists[(size_t)ins.imm];
        const std::string& s = str(val(R, A[0]));
        auto S = [&](size_t i) -> const std::string& { return str(val(R, A[i])); };
        auto I = [&](size_t i) -> int64_t { return (int64_t)R.i32[A[i]]; };
        auto ret = [&](std::string t) { *val(R, ins.rd) = newStr(std::move(t)); };
        static const char* WS = " \t\r\n";
        auto pad = [&](bool left, int64_t w, std::string p) {
            if (p.empty()) p = " ";
            std::string fill; for (size_t i = 0; (int64_t)(s.size() + fill.size()) < w; ++i) fill += p[i % p.size()];
            ret(left ? fill + s : s + fill);
        };
        switch ((StrM)id) {
        case StrM::Trim:      { size_t a = s.find_first_not_of(WS), b = s.find_last_not_of(WS); ret(a == std::string::npos ? "" : s.substr(a, b - a + 1)); break; }
        case StrM::TrimStart: { size_t a = s.find_first_not_of(WS); ret(a == std::string::npos ? "" : s.substr(a)); break; }
        case StrM::TrimEnd:   { size_t b = s.find_last_not_of(WS);  ret(b == std::string::npos ? "" : s.substr(0, b + 1)); break; }
        case StrM::ToUpper:   { std::string t = s; for (auto& c : t) c = (char)toupper((unsigned char)c); ret(std::move(t)); break; }
        case StrM::ToLower:   { std::string t = s; for (auto& c : t) c = (char)tolower((unsigned char)c); ret(std::move(t)); break; }
        case StrM::Reverse:   ret(std::string(s.rbegin(), s.rend())); break;
        case StrM::Capitalize:{ std::string t = s; if (!t.empty()) t[0] = (char)toupper((unsigned char)t[0]); ret(std::move(t)); break; }
        case StrM::IsBlank:   R.u8[ins.rd] = s.find_first_not_of(WS) == std::string::npos; break;
        case StrM::IsEmpty:   R.u8[ins.rd] = s.empty(); break;
        case StrM::Contains:  R.u8[ins.rd] = s.find(S(1)) != std::string::npos; break;
        case StrM::StartsWith:R.u8[ins.rd] = s.rfind(S(1), 0) == 0; break;
        case StrM::EndsWith:  { const std::string& p = S(1); R.u8[ins.rd] = p.size() <= s.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; break; }
        case StrM::EqualsIgnoreCase: { const std::string& o = S(1); bool eq = o.size() == s.size(); for (size_t i = 0; eq && i < s.size(); ++i) eq = tolower((unsigned char)s[i]) == tolower((unsigned char)o[i]); R.u8[ins.rd] = eq; break; }
        case StrM::Equals:    R.u8[ins.rd] = s == S(1); break;
        case StrM::CharAt:    { int64_t i = I(1); if (i < 0 || (size_t)i >= s.size()) throw std::runtime_error("String index out of bounds: " + std::to_string(i)); R.u32[ins.rd] = (uint32_t)(unsigned char)s[(size_t)i]; break; }
        case StrM::Substring1: case StrM::Substring2: {
            int64_t st = I(1), en = (StrM)id == StrM::Substring2 ? I(2) : (int64_t)s.size();
            if (st < 0 || en < st || (size_t)en > s.size()) throw std::runtime_error("String substring index out of bounds");
            ret(s.substr((size_t)st, (size_t)(en - st))); break; }
        case StrM::IndexOf1: case StrM::IndexOf2: { size_t from = (StrM)id == StrM::IndexOf2 ? (size_t)I(2) : 0; auto p = s.find(S(1), from); R.i32[ins.rd] = p == std::string::npos ? -1 : (int32_t)p; break; }
        case StrM::LastIndexOf: { auto p = s.rfind(S(1)); R.i32[ins.rd] = p == std::string::npos ? -1 : (int32_t)p; break; }
        case StrM::Count:     { const std::string& sub = S(1); int32_t n = 0; if (!sub.empty()) for (size_t p = s.find(sub); p != std::string::npos; p = s.find(sub, p + sub.size())) ++n; R.i32[ins.rd] = n; break; }
        case StrM::CompareTo: { const std::string& o = S(1); R.i32[ins.rd] = s < o ? -1 : (s > o ? 1 : 0); break; }
        case StrM::Repeat:    { int64_t n = I(1); std::string t; if (n > 0) { t.reserve(s.size() * (size_t)n); for (int64_t i = 0; i < n; ++i) t += s; } ret(std::move(t)); break; }
        case StrM::PadLeft1:  pad(true, I(1), " "); break;
        case StrM::PadLeft2:  pad(true, I(1), S(2)); break;
        case StrM::PadRight1: pad(false, I(1), " "); break;
        case StrM::PadRight2: pad(false, I(1), S(2)); break;
        case StrM::Replace:   { const std::string from = S(1), to = S(2); std::string t = s; if (!from.empty()) for (size_t p = 0; (p = t.find(from, p)) != std::string::npos; p += to.size()) t.replace(p, from.size(), to); ret(std::move(t)); break; }
        case StrM::ReplaceFirst: { const std::string a = S(1), b = S(2); size_t p = a.empty() ? std::string::npos : s.find(a); ret(p == std::string::npos ? s : s.substr(0, p) + b + s.substr(p + a.size())); break; }
        case StrM::Insert:    { int64_t at = I(1); if (at < 0 || (size_t)at > s.size()) throw std::runtime_error("String insert index out of bounds"); ret(s.substr(0, (size_t)at) + S(2) + s.substr((size_t)at)); break; }
        case StrM::Remove1: case StrM::Remove2: {
            int64_t at = I(1), n = (StrM)id == StrM::Remove2 ? I(2) : (int64_t)s.size() - at;
            if (at < 0 || n < 0 || (size_t)(at + n) > s.size()) throw std::runtime_error("String remove range out of bounds");
            ret(s.substr(0, (size_t)at) + s.substr((size_t)(at + n))); break; }
        case StrM::Split: {
            const std::string delim = S(1); const std::string src = s; std::vector<std::string> parts;
            if (delim.empty()) parts.push_back(src);
            else { size_t prev = 0, pos; while ((pos = src.find(delim, prev)) != std::string::npos) { parts.push_back(src.substr(prev, pos - prev)); prev = pos + delim.size(); } parts.push_back(src.substr(prev)); }
            *val(R, ins.rd) = newArray((int32_t)parts.size(), Value());                       // rooted in the destination slot while the pieces are allocated
            for (size_t i = 0; i < parts.size(); ++i) { Value pv = newStr(parts[i]); arr(val(R, ins.rd))->at((int32_t)i) = pv; }
            break; }
        case StrM::ToChars: {
            const std::string src = s;
            *val(R, ins.rd) = newArray((int32_t)src.size(), Value::fromChar(0));
            for (size_t i = 0; i < src.size(); ++i) arr(val(R, ins.rd))->at((int32_t)i) = Value::fromChar((uint16_t)(unsigned char)src[i]);
            break; }
        case StrM::ToInt:    R.i32[ins.rd] = (int32_t)strtoll(s.c_str(), nullptr, 10); break;
        case StrM::ToLong:   R.i64[ins.rd] = (int64_t)strtoll(s.c_str(), nullptr, 10); break;
        case StrM::ToFloat:  R.f32[ins.rd] = strtof(s.c_str(), nullptr); break;
        case StrM::ToDouble: R.f64[ins.rd] = strtod(s.c_str(), nullptr); break;
        case StrM::ToBool:   R.u8[ins.rd] = s == "true"; break;
        }
    }
    static InstObj* inst(const Value* v) {
        if (v->type != VT::Struct || !v->obj) throw std::runtime_error("unset reference (an object array element that was never assigned)");
        return static_cast<InstObj*>(v->obj);
    }
    static void* refPtr(const Value* v) { return v->type == VT::Null ? nullptr : (void*)v->obj; }
    struct Native { gs::Thunk fn{nullptr}; std::vector<char> codes; char ret{'v'}; bool canFail{false}; };
    std::vector<Native> nat_;
    static char natCode(const std::string& c) {
        if (c == "str") return 's'; if (c == "obj") return 'o'; if (c[0] == '[') return 'a'; if (c[0] == '&') return 'r'; if (c == "v") return 'v';
        if (c == "bool" || c == "u8") return 'B'; if (c == "i8") return 'C'; if (c == "char" || c == "u16" || c == "u32") return 'U';
        if (c == "i16" || c == "i32") return 'I'; if (c == "i64") return 'L'; if (c == "u64") return 'Q'; return c == "f32" ? 'f' : 'd';
    }
    Native& bindNative(size_t id) {                                 // once per native: System.load has run by now
        if (nat_.empty()) { nat_.resize(P.natives.size()); gshost::registerBuiltins(); }
        Native& n = nat_[id];
        if (n.fn) return n;
        const auto& decl = P.natives[id];
        auto it = gshost::table().find(decl.first);
        if (it == gshost::table().end()) throw std::runtime_error("native '" + decl.first + "' is not registered (was its library loaded?)");
        std::string got = it->second.sig; size_t bang = got.find('!'); if (bang != std::string::npos) { got.erase(bang, 1); n.canFail = true; }
        if (got != decl.second) throw std::runtime_error("native '" + decl.first + "' signature mismatch: G# declares " + decl.second + ", C++ registered " + it->second.sig);
        size_t a = 0, gt = decl.second.find('>');
        for (size_t c; (c = decl.second.find(',', a)) != std::string::npos && c < gt; a = c + 1) n.codes.push_back(natCode(decl.second.substr(a, c - a)));
        n.ret = natCode(decl.second.substr(gt + 1));
        if (n.codes.size() > 16) throw std::runtime_error("a native takes at most 16 arguments");
        n.fn = it->second.fn;
        return n;
    }
    void nativeCall(size_t id, const std::vector<uint8_t>& A, VMRegisters& R, int rd) {
        Native& n = (id < nat_.size() && nat_[id].fn) ? nat_[id] : bindNative(id);
        gs::Arg in[16], out[2];
        out[1].p = nullptr; out[1].n = 0;
        for (size_t i = 0; i < n.codes.size(); ++i) {
            const int r = A[i];
            switch (n.codes[i]) {
                case 'B': in[i].i = R.u8[r]; break;
                case 'C': in[i].i = R.i8[r]; break;
                case 'I': in[i].i = R.i32[r]; break;
                case 'U': in[i].i = R.u32[r]; break;
                case 'L': in[i].i = R.i64[r]; break;
                case 'Q': in[i].i = (int64_t)R.u64[r]; break;
                case 'f': in[i].f = R.f32[r]; break;
                case 'd': in[i].f = R.f64[r]; break;
                case 'r': in[i].p = &val(R, r)->u8; break;                        // `mut &T`: the caller's cell
                case 's': { const std::string& s = str(val(R, r)); in[i].p = const_cast<char*>(s.data()); in[i].n = s.size(); break; }
                default: {
                    Value* v = val(R, r);
                    if (!v->obj) throw std::runtime_error("unset reference passed to a native");
                    if (n.codes[i] == 'a') { auto& items = static_cast<ArrayObj*>(v->obj)->items; in[i].p = items.begin(); in[i].n = items.size(); }
                    else { auto& fs = static_cast<InstObj*>(v->obj)->f; in[i].p = fs.data(); in[i].n = fs.size(); }
                }
            }
        }
        n.fn(in, out);
        if (n.canFail) {                                                  // only `-> Result` natives touch the error state
            gshost::failed() = out[1].p != nullptr;
            if (out[1].p) gshost::error().assign(static_cast<const char*>(out[1].p), (size_t)out[1].n);
        }
        const bool bad = out[1].p != nullptr;
        switch (n.ret) {
            case 'v': break;
            case 'B': R.u8[rd] = bad ? 0 : (uint8_t)out[0].i; break;
            case 'C': R.i8[rd] = bad ? 0 : (int8_t)out[0].i; break;
            case 'I': R.i32[rd] = bad ? 0 : (int32_t)out[0].i; break;
            case 'U': R.u32[rd] = bad ? 0 : (uint32_t)out[0].i; break;
            case 'L': R.i64[rd] = bad ? 0 : out[0].i; break;
            case 'Q': R.u64[rd] = bad ? 0 : (uint64_t)out[0].i; break;
            case 'f': R.f32[rd] = bad ? 0 : (float)out[0].f; break;
            case 'd': R.f64[rd] = bad ? 0 : out[0].f; break;
            case 's': { std::string s = bad ? std::string() : std::string(static_cast<const char*>(out[0].p), (size_t)out[0].n); *val(R, rd) = newStr(std::move(s)); break; }
            default: throw std::runtime_error("natives cannot return objects or arrays; fill a `mut &` argument instead");
        }
    }
    static Value* val(const VMRegisters& R, int r) { return reinterpret_cast<Value*>((uintptr_t)R.u64[r]); }
    static const std::string& str(const Value* v) {
        static const std::string kNull = "null";
        if (v->type == VT::String && v->obj) return static_cast<StrObj*>(v->obj)->s;
        return kNull;
    }
    // array objects: elements are Values (GSArray); an element kind fixes the payload member the opcodes touch
    static ArrayObj* arr(const Value* v) {
        if (v->type != VT::Array || !v->obj) throw std::runtime_error("null array reference");
        return static_cast<ArrayObj*>(v->obj);
    }
    Value newArray(int32_t n, const Value& zero) {
        if (n < 0) throw std::runtime_error("negative array length: " + std::to_string(n));
        ArrayObj* a = gc_.make<ArrayObj>();
        gc_.checkAndTrackGrowth((size_t)n * sizeof(Value));
        a->items.assign((size_t)n, zero);
        return Value::fromObj(a, VT::Array);
    }
    Value newStr(std::string t) { return Value::fromStrObj(gc_.make<StrObj>(std::move(t))); }   // may run a collection first
    template<class S> static std::string toS(S v) {
        if constexpr (std::is_floating_point_v<S>) return std::to_string(v);
        else if constexpr (std::is_signed_v<S>) return std::to_string((long long)v);
        else return std::to_string((unsigned long long)v);
    }

    VMRegisters window(const VMRegisters& R, const VMRegisterInfo& c) const {
        VMRegisters N{ R.i8 + c.i8_count, R.u8 + c.u8_count, R.i32 + c.i32_count, R.u32 + c.u32_count,
                       R.i64 + c.i64_count, R.u64 + c.u64_count, R.f32 + c.f32_count, R.f64 + c.f64_count };
        return N;
    }
    void checkRoom(const VMRegisters& N, const VMRegisterInfo& c) const {
        if (N.i8 + c.i8_count > i8_ + kStack || N.u8 + c.u8_count > u8_ + kStack || N.i32 + c.i32_count > i32_ + kStack ||
            N.u32 + c.u32_count > u32_ + kStack || N.i64 + c.i64_count > i64_ + kStack || N.u64 + c.u64_count > u64_ + kStack ||
            N.f32 + c.f32_count > f32_ + kStack || N.f64 + c.f64_count > f64_ + kStack)
            throw std::runtime_error("stack overflow (register stack exhausted)");
    }
    static void copyArg(Bank b, const VMRegisters& from, int src, VMRegisters& to, int dst) {
        switch (b) {
            case Bank::I8:  to.i8 [dst] = from.i8 [src]; break;  case Bank::U8:  to.u8 [dst] = from.u8 [src]; break;
            case Bank::I32: to.i32[dst] = from.i32[src]; break;  case Bank::U32: to.u32[dst] = from.u32[src]; break;
            case Bank::I64: to.i64[dst] = from.i64[src]; break;  case Bank::U64: to.u64[dst] = from.u64[src]; break;
            case Bank::F32: to.f32[dst] = from.f32[src]; break;  case Bank::F64: to.f64[dst] = from.f64[src]; break;
            default: break;
        }
    }

#define TVM_BANK_CASES(T) \
    case TOp::Mov_##T:   R.GS_BK_##T[ins.rd] = R.GS_BK_##T[ins.rs1]; break; \
    case TOp::Ldc_##T:   R.GS_BK_##T[ins.rd] = fromImm<GS_ST_##T>(ins.imm); break; \
    case TOp::Ret_##T:   putRet<GS_ST_##T>(R.GS_BK_##T[ins.rs1]); return; \
    case TOp::Print_##T: print<GS_PT_##T>((GS_PT_##T)R.GS_BK_##T[ins.rs1]); break; \
    case TOp::ToStr_##T: *val(R, ins.rd) = newStr(toS<GS_PT_##T>((GS_PT_##T)R.GS_BK_##T[ins.rs1])); break;
#define GS_PT_i8  int
#define GS_PT_u8  unsigned
#define GS_PT_i32 int32_t
#define GS_PT_u32 uint32_t
#define GS_PT_i64 int64_t
#define GS_PT_u64 uint64_t
#define GS_PT_f32 float
#define GS_PT_f64 double

    // element kind tables: bank member, element Value constructor / payload member / program-visible C++ type
#define GS_EK_BK_i8 i8
#define GS_EK_BK_u8 u8
#define GS_EK_BK_i16 i32
#define GS_EK_BK_u16 u32
#define GS_EK_BK_i32 i32
#define GS_EK_BK_u32 u32
#define GS_EK_BK_i64 i64
#define GS_EK_BK_u64 u64
#define GS_EK_BK_f32 f32
#define GS_EK_BK_f64 f64
#define GS_EK_BK_bool u8
#define GS_EK_BK_char u32
#define GS_EK_NT_i8 int8_t
#define GS_EK_NT_u8 uint8_t
#define GS_EK_NT_i16 int16_t
#define GS_EK_NT_u16 uint16_t
#define GS_EK_NT_i32 int32_t
#define GS_EK_NT_u32 uint32_t
#define GS_EK_NT_i64 int64_t
#define GS_EK_NT_u64 uint64_t
#define GS_EK_NT_f32 float
#define GS_EK_NT_f64 double
#define GS_EK_NT_bool uint8_t
#define GS_EK_NT_char uint16_t
#define GS_EK_MK_i8(x)   Value::fromByte((int8_t)(x))
#define GS_EK_MK_u8(x)   Value::fromByte((int8_t)(uint8_t)(x))
#define GS_EK_MK_i16(x)  Value::fromShort((int16_t)(x))
#define GS_EK_MK_u16(x)  Value::fromChar((uint16_t)(x))
#define GS_EK_MK_i32(x)  Value::fromInt((int32_t)(x))
#define GS_EK_MK_u32(x)  Value::fromUInt((uint32_t)(x))
#define GS_EK_MK_i64(x)  Value::fromLong((int64_t)(x))
#define GS_EK_MK_u64(x)  Value::fromUInt64((uint64_t)(x))
#define GS_EK_MK_f32(x)  Value::fromFloat((float)(x))
#define GS_EK_MK_f64(x)  Value::fromDouble((double)(x))
#define GS_EK_MK_bool(x) Value::fromBool((x) != 0)
#define GS_EK_MK_char(x) Value::fromChar((uint16_t)(x))
#define GS_EK_RD_i8(v)   ((v).i1)
#define GS_EK_RD_u8(v)   ((uint8_t)(v).i1)
#define GS_EK_RD_i16(v)  ((v).i2)
#define GS_EK_RD_u16(v)  ((v).u2)
#define GS_EK_RD_i32(v)  ((v).i4)
#define GS_EK_RD_u32(v)  ((v).u4)
#define GS_EK_RD_i64(v)  ((v).i8)
#define GS_EK_RD_u64(v)  ((v).u8)
#define GS_EK_RD_f32(v)  ((v).f4)
#define GS_EK_RD_f64(v)  ((v).f8)
#define GS_EK_RD_bool(v) ((v).bval)
#define GS_EK_RD_char(v) ((v).u2)
#define TVM_ELEM_CASES(K) \
    case TOp::NewArr_##K: *val(R, ins.rd) = newArray(R.i32[ins.rs1], GS_EK_MK_##K(0)); break; \
    case TOp::LdElem_##K: R.GS_EK_BK_##K[ins.rd] = GS_EK_RD_##K(arr(val(R, ins.rs1))->at(R.i32[ins.rs2])); break; \
    case TOp::StElem_##K: arr(val(R, ins.rs1))->at(R.i32[ins.rs2]) = GS_EK_MK_##K((GS_EK_NT_##K)R.GS_EK_BK_##K[ins.rd]); break; \
    case TOp::LdSFld_##K: R.GS_EK_BK_##K[ins.rd] = GS_EK_RD_##K(statics_[(size_t)ins.t]); break; \
    case TOp::StSFld_##K: statics_[(size_t)ins.t] = GS_EK_MK_##K((GS_EK_NT_##K)R.GS_EK_BK_##K[ins.rd]); break; \
    case TOp::LdRef_##K:  R.GS_EK_BK_##K[ins.rd] = GS_EK_RD_##K(*val(R, ins.rs1)); break; \
    case TOp::StRef_##K:  *val(R, ins.rs1) = GS_EK_MK_##K((GS_EK_NT_##K)R.GS_EK_BK_##K[ins.rd]); break; \
    case TOp::LdFld_##K:  R.GS_EK_BK_##K[ins.rd] = GS_EK_RD_##K(inst(val(R, ins.rs1))->f[(size_t)ins.t]); break; \
    case TOp::StFld_##K:  inst(val(R, ins.rs1))->f[(size_t)ins.t] = GS_EK_MK_##K((GS_EK_NT_##K)R.GS_EK_BK_##K[ins.rd]); break;

    void exec(int fi, VMRegisters R, Value* S) {
        const TFunc& F = P.funcs[fi];
        top_ = S + F.slotCount;
        const TInstr* code = F.code.data();
        size_t pc = 0;
        for (;;) {
            const TInstr& ins = code[pc++];
            switch (ins.op) {
                GS_TYPED_NUMERIC_CASES
                GS_BANK_TYPES(TVM_BANK_CASES)
                GS_ELEM_TYPES(TVM_ELEM_CASES)
                case TOp::TNewArrStr: {                                     // String arrays start with empty strings (the language has no null)
                    *val(R, ins.rd) = newArray(R.i32[ins.rs1], Value());
                    Value e = newStr(std::string());
                    ArrayObj* a = arr(val(R, ins.rd)); for (size_t i = 0; i < a->items.size(); ++i) a->items[i] = e;
                    break; }
                case TOp::TNewArrRef: *val(R, ins.rd) = newArray(R.i32[ins.rs1], Value()); break;
                case TOp::TLdElemRef: *val(R, ins.rd) = arr(val(R, ins.rs1))->at(R.i32[ins.rs2]); break;
                case TOp::TStElemRef: arr(val(R, ins.rs1))->at(R.i32[ins.rs2]) = *val(R, ins.rd); break;
                case TOp::TArrLen:    R.i32[ins.rd] = (int32_t)arr(val(R, ins.rs1))->items.size(); break;
                case TOp::TNewObj:   { Value nv = makeInst(ins.t); *val(R, ins.rd) = nv; break; }
                case TOp::TLdSFldRef: *val(R, ins.rd) = statics_[(size_t)ins.t]; break;
                case TOp::TStSFldRef: statics_[(size_t)ins.t] = *val(R, ins.rd); break;
                case TOp::TInitCls:   initClass(ins.t, F, R, S); break;
                case TOp::TNewClos:  { InstObj* o = gc_.make<InstObj>(); o->cls = -1; o->fn = ins.t; o->f.assign((size_t)ins.imm, Value()); *val(R, ins.rd) = Value::fromObj(o, VT::Struct); break; }
                case TOp::TClone:    { Value nv = cloneInst(inst(val(R, ins.rs1))); *val(R, ins.rd) = nv; break; }
                case TOp::TLdFldRef: *val(R, ins.rd) = inst(val(R, ins.rs1))->f[(size_t)ins.t]; break;
                case TOp::TStFldRef: inst(val(R, ins.rs1))->f[(size_t)ins.t] = *val(R, ins.rd); break;
                case TOp::TPanic:              // panic(msg): a fatal runtime fault (like an array bounds error); there are no exceptions
                    throw std::runtime_error(str(val(R, ins.rs1)));
                case TOp::TCallNative: nativeCall((size_t)ins.t, F.argLists[(size_t)ins.imm], R, ins.rd); break;
                case TOp::TNative: {
                    const auto& A = F.argLists[(size_t)ins.imm]; NatF id = (NatF)ins.t;
                    auto a = [&](size_t i) { return R.f64[A[i]]; };
                    auto now = [](auto unit) { return (int64_t)std::chrono::duration_cast<decltype(unit)>(std::chrono::system_clock::now().time_since_epoch()).count(); };
                    double r = 0;
                    switch (id) {
                        case NatF::Sqrt: r = std::sqrt(a(0)); break;   case NatF::Floor: r = std::floor(a(0)); break;
                        case NatF::Ceil: r = std::ceil(a(0)); break;   
                        case NatF::Pow: r = std::pow(a(0), a(1)); break; case NatF::Sin: r = std::sin(a(0)); break;
                        case NatF::Cos: r = std::cos(a(0)); break;     case NatF::Tan: r = std::tan(a(0)); break;
                        case NatF::Asin: r = std::asin(a(0)); break;   case NatF::Acos: r = std::acos(a(0)); break;
                        case NatF::Atan: r = std::atan(a(0)); break;   case NatF::Atan2: r = std::atan2(a(0), a(1)); break;
                        case NatF::Log: r = std::log(a(0)); break;     case NatF::Log10: r = std::log10(a(0)); break;
                        case NatF::Log2: r = std::log2(a(0)); break;   case NatF::Exp: r = std::exp(a(0)); break;
                        case NatF::Round: r = std::round(a(0)); break; 
                         
                        
                        
                        
                        case NatF::Cbrt: r = std::cbrt(a(0)); break;   case NatF::Hypot: r = std::hypot(a(0), a(1)); break;
                        case NatF::TimeMilli: R.i64[ins.rd] = now(std::chrono::milliseconds{}); break;
                        case NatF::TimeMicro: R.i64[ins.rd] = now(std::chrono::microseconds{}); break;
                        case NatF::TimeNano:  R.i64[ins.rd] = now(std::chrono::nanoseconds{}); break;
                        case NatF::Sleep: std::this_thread::sleep_for(std::chrono::milliseconds(R.i32[A[0]])); break;
                        case NatF::Exit: fflush(stdout); fflush(stderr); std::exit(R.i32[A[0]]);
                    }
                    if (id <= NatF::Hypot) R.f64[ins.rd] = r;
                    break;
                }
                case TOp::TCast: {                 // (T)obj: checked downcast, a failed check is a fatal runtime error
                    Value* cv = val(R, ins.rs1); InstObj* o = (cv->type == VT::Null || !cv->obj) ? nullptr : inst(cv);
                    bool ok = false; if (o) for (int c = o->cls; c >= 0; c = P.classes[(size_t)c].base) if (c == ins.t) { ok = true; break; }
                    if (!ok) throw std::runtime_error("invalid cast: " + (o && o->cls >= 0 ? P.classes[(size_t)o->cls].name : std::string("a value")) + " is not a " + P.classes[(size_t)ins.t].name);
                    break;
                }
                case TOp::TClassName: {            // obj.GetClassName()
                    Value* cv = val(R, ins.rs1); InstObj* o = (cv->type == VT::Null || !cv->obj) ? nullptr : inst(cv);
                    *val(R, ins.rd) = newStr(o && o->cls >= 0 ? P.classes[(size_t)o->cls].name : std::string("Object")); break;
                }
                case TOp::THashI64: { uint64_t x = (uint64_t)R.i64[ins.rs1]; x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; R.i32[ins.rd] = (int32_t)(uint32_t)(x >> 16); break; }
                case TOp::THashF64: { double d = R.f64[ins.rs1]; if (d == 0) d = 0; uint64_t x; std::memcpy(&x, &d, 8); x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; R.i32[ins.rd] = (int32_t)(uint32_t)(x >> 16); break; }
                case TOp::THashStr: { uint32_t h = 2166136261u; for (unsigned char ch : str(val(R, ins.rs1))) { h ^= ch; h *= 16777619u; } R.i32[ins.rd] = (int32_t)h; break; }
                case TOp::TIsNull:   R.u8[ins.rd] = refPtr(val(R, ins.rs1)) == nullptr; break;
                case TOp::TRefEq:    R.u8[ins.rd] = refPtr(val(R, ins.rs1)) == refPtr(val(R, ins.rs2)); break;
                case TOp::TRefNe:    R.u8[ins.rd] = refPtr(val(R, ins.rs1)) != refPtr(val(R, ins.rs2)); break;
                case TOp::TJmp:     pc = (size_t)ins.t; break;
                case TOp::TBrTrue:  if (R.u8[ins.rs1])  pc = (size_t)ins.t; break;
                case TOp::TBrFalse: if (!R.u8[ins.rs1]) pc = (size_t)ins.t; break;
                case TOp::TNot:     R.u8[ins.rd] = !R.u8[ins.rs1]; break;
                case TOp::TRetVoid: return;
                case TOp::TPrintNl:   fputc('\n', o()); break;
                case TOp::TPrintSp:   fputc(' ', o()); break;
                case TOp::TSetOut:    out_ = R.i32[ins.rs1] == 2 ? stderr : stdout; break;      // print(file: ...) redirects the print ops
                case TOp::TFldAddr:  R.u64[ins.rd] = (uint64_t)(uintptr_t)&inst(val(R, ins.rs1))->f[(size_t)ins.t]; break;      // pointer to a field cell (mut &T argument)
                case TOp::TSFldAddr: R.u64[ins.rd] = (uint64_t)(uintptr_t)&statics_[(size_t)ins.t]; break;
                case TOp::TElemAddr: R.u64[ins.rd] = (uint64_t)(uintptr_t)&arr(val(R, ins.rs1))->at(R.i32[ins.rs2]); break;
                case TOp::TFlush:     fflush(o()); break;
                case TOp::TPrintBool: fputs(R.u8[ins.rs1] ? "true" : "false", o()); break;
                case TOp::TPrintChar: fputc((int)(uint8_t)R.u32[ins.rs1], o()); break;
                case TOp::TSlotAddr:  R.u64[ins.rd] = (uint64_t)(uintptr_t)&S[ins.t]; break;
                case TOp::TLdStr:     R.u64[ins.rd] = (uint64_t)(uintptr_t)&strPool_[ins.t]; break;
                case TOp::TMovRef:    *val(R, ins.rd) = *val(R, ins.rs1); break;
                case TOp::TLdNull:    *val(R, ins.rd) = Value(); break;
                case TOp::TStrCat:    { std::string t = str(val(R, ins.rs1)) + str(val(R, ins.rs2)); *val(R, ins.rd) = newStr(std::move(t)); break; }
                case TOp::TStrM:      strMethod(ins.t, R, F, ins); break;
                case TOp::TStrLen:    R.i32[ins.rd] = (int32_t)str(val(R, ins.rs1)).size(); break;
                case TOp::TStrEq:     R.u8[ins.rd] = str(val(R, ins.rs1)) == str(val(R, ins.rs2)); break;
                case TOp::TStrNe:     R.u8[ins.rd] = str(val(R, ins.rs1)) != str(val(R, ins.rs2)); break;
                case TOp::TStrAt:     { const std::string& t = str(val(R, ins.rs1)); int32_t i = R.i32[ins.rs2];
                                        if (i < 0 || (size_t)i >= t.size()) throw std::runtime_error("index out of range");
                                        R.u32[ins.rd] = (uint8_t)t[(size_t)i]; break; }
                case TOp::TPrintRef:  { const std::string& t = str(val(R, ins.rs1)); fwrite(t.data(), 1, t.size(), o()); break; }
                case TOp::TRetRef:    retVal_ = *val(R, ins.rs1); return;
                case TOp::TToStrBool: *val(R, ins.rd) = newStr(R.u8[ins.rs1] ? "true" : "false"); break;
                case TOp::TToStrChar: *val(R, ins.rd) = newStr(std::string(1, (char)(uint8_t)R.u32[ins.rs1])); break;
                case TOp::TCall: case TOp::TInvoke: case TOp::TInvokeV: case TOp::TInvokeI: case TOp::TInvokeC: {      // TCall = function call; TInvoke* = object/class method invocation
                    const auto& args = F.argLists[(size_t)ins.imm];
                    int ci = ins.t;
                    if (ins.op == TOp::TInvokeV) {                                  // virtual: the receiver's class picks the implementation
                        ci = P.classes[(size_t)inst(val(R, args[0]))->cls].vtable[(size_t)ins.t];
                        if (ci < 0) throw std::runtime_error("call of an abstract method");
                    }
                    if (ins.op == TOp::TInvokeC) {                                  // closure call: the closure object (args[0]) names the function
                        ci = inst(val(R, args[0]))->fn;
                        if (ci < 0) throw std::runtime_error("call of a value that is not a function");
                    }
                    if (ins.op == TOp::TInvokeI) {                                  // interface: look the method up by signature key
                        const auto& tb = itab_[(size_t)inst(val(R, args[0]))->cls];
                        ci = (size_t)ins.t < tb.size() ? tb[(size_t)ins.t] : -1;
                        if (ci < 0) throw std::runtime_error("interface method not implemented by the object's class");
                    }
                    const TFunc& C = P.funcs[(size_t)ci];
                    VMRegisters N = window(R, F.info);
                    checkRoom(N, C.info);
                    Value* NS = S + F.slotCount;
                    if (NS + C.slotCount > slots_.data() + kSlots) throw std::runtime_error("stack overflow (value slots exhausted)");
                    for (int k = 0; k < C.slotCount; ++k) NS[k] = Value();          // fresh frame: every slot starts null
                    for (size_t i = 0; i < args.size(); ++i) {
                        if (C.paramByRef[i]) {                                       // mut &T: a true reference, the callee gets the caller's cell
                            N.u64[C.paramReg[i]] = (uint64_t)(uintptr_t)val(R, args[i]);
                        } else if (C.params[i] == Bank::Ref) {                       // by value: the callee owns a copy in its own slot
                            Value* ps = &NS[C.paramSlot[i]]; *ps = *val(R, args[i]); N.u64[C.paramReg[i]] = (uint64_t)(uintptr_t)ps;
                        } else copyArg(C.params[i], R, args[i], N, C.paramReg[i]);
                    }
                    if (++depth_ > kMaxDepth) throw std::runtime_error("stack overflow (call depth)");
                    exec(ci, N, NS);
                    --depth_;
                    top_ = S + F.slotCount;
                    switch (C.ret) {
                        case Bank::Ref: *val(R, ins.rd) = retVal_; break;
                        case Bank::I8:  R.i8 [ins.rd] = getRet<int8_t>();   break;  case Bank::U8:  R.u8 [ins.rd] = getRet<uint8_t>();  break;
                        case Bank::I32: R.i32[ins.rd] = getRet<int32_t>();  break;  case Bank::U32: R.u32[ins.rd] = getRet<uint32_t>(); break;
                        case Bank::I64: R.i64[ins.rd] = getRet<int64_t>();  break;  case Bank::U64: R.u64[ins.rd] = getRet<uint64_t>(); break;
                        case Bank::F32: R.f32[ins.rd] = getRet<float>();    break;  case Bank::F64: R.f64[ins.rd] = getRet<double>();   break;
                        default: break;
                    }
                    break;
                }
                default: throw std::runtime_error(std::string("TVM: unimplemented opcode ") + gsTypedOpName(ins.op));
            }
        }
    }
#undef TVM_BANK_CASES
#undef TVM_ELEM_CASES
};
