#pragma once
// Serialization of a TProgram (typed bytecode) to/from a .gsrc file, plus a text disassembler.
// Layout (little endian): "GSTV" u32 version | strings | functions | entry.  A function stores its per-bank register counts, parameter
// banks/registers/slots, return bank, slot count, call-site argument lists and fixed-size instructions.
#include "gs_tir.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace gstbc {
constexpr uint32_t kVersion = 6;

struct Out {
    std::string b;
    void u8(uint8_t v)   { b.push_back((char)v); }
    void u16(uint16_t v) { b.append((const char*)&v, 2); }
    void u32(uint32_t v) { b.append((const char*)&v, 4); }
    void i32(int32_t v)  { b.append((const char*)&v, 4); }
    void i64(int64_t v)  { b.append((const char*)&v, 8); }
    void str(const std::string& s) { u32((uint32_t)s.size()); b += s; }
};
struct In {
    const std::string& b; size_t p{0};
    explicit In(const std::string& s) : b(s) {}
    void need(size_t n) { if (p + n > b.size()) throw std::runtime_error("corrupt or truncated .gsrc"); }
    template<class T> T get() { need(sizeof(T)); T v; memcpy(&v, b.data() + p, sizeof(T)); p += sizeof(T); return v; }
    std::string str() { uint32_t n = get<uint32_t>(); need(n); std::string s = b.substr(p, n); p += n; return s; }
};

inline void save(const TProgram& P, const std::string& path) {
    Out o;
    o.b.append("GSTV", 4); o.u32(kVersion);
    o.u32((uint32_t)P.strings.size()); for (auto& s : P.strings) o.str(s);
    o.u32((uint32_t)P.funcs.size());
    for (auto& f : P.funcs) {
        o.str(f.name);
        o.u16(f.info.i8_count); o.u16(f.info.u8_count); o.u16(f.info.i32_count); o.u16(f.info.u32_count);
        o.u16(f.info.i64_count); o.u16(f.info.u64_count); o.u16(f.info.f32_count); o.u16(f.info.f64_count);
        o.u32((uint32_t)f.params.size());
        for (size_t i = 0; i < f.params.size(); ++i) { o.u8((uint8_t)f.params[i]); o.u8(f.paramReg[i]); o.i32(f.paramSlot[i]); o.u8(f.paramByRef[i]); }
        o.u8((uint8_t)f.ret); o.i32(f.slotCount);
        o.u32((uint32_t)f.argLists.size());
        for (auto& al : f.argLists) { o.u32((uint32_t)al.size()); for (uint8_t r : al) o.u8(r); }
        o.u32((uint32_t)f.code.size());
        for (auto& c : f.code) { o.u16((uint16_t)c.op); o.u8(c.rd); o.u8(c.rs1); o.u8(c.rs2); o.u8(c.nargs); o.i32(c.t); o.i64(c.imm); }
    }
    o.u32((uint32_t)P.statics.size()); for (auto& k : P.statics) o.str(k);
    o.u32((uint32_t)P.natives.size()); for (auto& n : P.natives) { o.str(n.first); o.str(n.second); }
    o.u32((uint32_t)P.classes.size());
    for (auto& c : P.classes) {
        o.str(c.name); o.i32(c.base); o.i32(c.cctor);
        o.u32((uint32_t)c.fieldKinds.size()); for (auto& k : c.fieldKinds) o.str(k);
        o.u32((uint32_t)c.vtable.size());     for (int v : c.vtable) o.i32(v);
        o.u32((uint32_t)c.itab.size());       for (auto& kv : c.itab) { o.i32(kv.first); o.i32(kv.second); }
    }
    o.i32(P.entry);
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write '" + path + "'");
    f.write(o.b.data(), (std::streamsize)o.b.size());
}

inline TProgram load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open '" + path + "'");
    std::stringstream ss; ss << f.rdbuf();
    std::string data = ss.str();
    In in(data);
    in.need(8);
    if (memcmp(data.data(), "GSTV", 4) != 0) throw std::runtime_error("'" + path + "' is not a typed-VM .gsrc file");
    in.p = 4;
    if (in.get<uint32_t>() != kVersion) throw std::runtime_error("unsupported .gsrc version in '" + path + "'");
    TProgram P;
    uint32_t ns = in.get<uint32_t>(); for (uint32_t i = 0; i < ns; ++i) P.strings.push_back(in.str());
    uint32_t nf = in.get<uint32_t>();
    for (uint32_t k = 0; k < nf; ++k) {
        TFunc fn; fn.name = in.str();
        fn.info.i8_count = in.get<uint16_t>(); fn.info.u8_count = in.get<uint16_t>(); fn.info.i32_count = in.get<uint16_t>(); fn.info.u32_count = in.get<uint16_t>();
        fn.info.i64_count = in.get<uint16_t>(); fn.info.u64_count = in.get<uint16_t>(); fn.info.f32_count = in.get<uint16_t>(); fn.info.f64_count = in.get<uint16_t>();
        uint32_t np = in.get<uint32_t>();
        for (uint32_t i = 0; i < np; ++i) { fn.params.push_back((Bank)in.get<uint8_t>()); fn.paramReg.push_back(in.get<uint8_t>()); fn.paramSlot.push_back(in.get<int32_t>()); fn.paramByRef.push_back(in.get<uint8_t>()); }
        fn.ret = (Bank)in.get<uint8_t>(); fn.slotCount = in.get<int32_t>();
        uint32_t na = in.get<uint32_t>();
        for (uint32_t i = 0; i < na; ++i) { uint32_t n = in.get<uint32_t>(); std::vector<uint8_t> al; for (uint32_t j = 0; j < n; ++j) al.push_back(in.get<uint8_t>()); fn.argLists.push_back(std::move(al)); }
        uint32_t nc = in.get<uint32_t>();
        for (uint32_t i = 0; i < nc; ++i) {
            TInstr c; c.op = (TOp)in.get<uint16_t>(); c.rd = in.get<uint8_t>(); c.rs1 = in.get<uint8_t>(); c.rs2 = in.get<uint8_t>(); c.nargs = in.get<uint8_t>();
            c.t = in.get<int32_t>(); c.imm = in.get<int64_t>();
            if ((size_t)c.op >= (size_t)TOp::Count) throw std::runtime_error("corrupt .gsrc: bad opcode");
            fn.code.push_back(c);
        }
        P.funcs.push_back(std::move(fn));
    }
    uint32_t nst = in.get<uint32_t>(); for (uint32_t i = 0; i < nst; ++i) P.statics.push_back(in.str());
    uint32_t nnat = in.get<uint32_t>(); for (uint32_t i = 0; i < nnat; ++i) { auto a = in.str(); auto b = in.str(); P.natives.push_back({ a, b }); }
    uint32_t ncl = in.get<uint32_t>();
    for (uint32_t k = 0; k < ncl; ++k) {
        TClass c; c.name = in.str(); c.base = in.get<int32_t>(); c.cctor = in.get<int32_t>();
        uint32_t nk = in.get<uint32_t>(); for (uint32_t i = 0; i < nk; ++i) c.fieldKinds.push_back(in.str());
        uint32_t nv = in.get<uint32_t>(); for (uint32_t i = 0; i < nv; ++i) { int32_t v = in.get<int32_t>(); if (v >= (int32_t)P.funcs.size()) throw std::runtime_error("corrupt .gsrc: bad vtable"); c.vtable.push_back(v); }
        uint32_t ni = in.get<uint32_t>(); for (uint32_t i = 0; i < ni; ++i) { int32_t k = in.get<int32_t>(), f = in.get<int32_t>(); if (f < 0 || f >= (int32_t)P.funcs.size() || k < 0 || k > 100000) throw std::runtime_error("corrupt .gsrc: bad itab"); c.itab.push_back({k, f}); }
        P.classes.push_back(std::move(c));
    }
    P.entry = in.get<int32_t>();
    if (P.entry < 0 || (size_t)P.entry >= P.funcs.size()) throw std::runtime_error("corrupt .gsrc: bad entry point");
    return P;
}

inline std::string disassemble(const TProgram& P, const std::string& source) {
    std::ostringstream o;
    o << "; typed-register bytecode of " << source << "  (" << P.funcs.size() << " functions, entry = " << P.funcs[P.entry].name << ")\n";
    for (size_t k = 0; k < P.funcs.size(); ++k) {
        auto& f = P.funcs[k]; auto& r = f.info;
        o << "\nfunc #" << k << " " << f.name << "   registers: i8=" << r.i8_count << " u8=" << r.u8_count << " i32=" << r.i32_count << " u32=" << r.u32_count
          << " i64=" << r.i64_count << " u64=" << r.u64_count << " f32=" << r.f32_count << " f64=" << r.f64_count << "   slots=" << f.slotCount << "\n";
        for (size_t i = 0; i < f.code.size(); ++i) {
            auto& c = f.code[i]; char line[160];
            snprintf(line, sizeof line, "  %4zu  %-14s rd=%-3u rs1=%-3u rs2=%-3u t=%-5d imm=%lld\n", i, gsTypedOpName(c.op), c.rd, c.rs1, c.rs2, c.t, (long long)c.imm);
            o << line;
        }
    }
    return o.str();
}
} // namespace gstbc
