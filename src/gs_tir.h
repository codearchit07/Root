#pragma once
// Typed IR for the typed register VM (new backend). One TInstr = one machine-typed operation; every register operand
// is an index into the bank implied by the opcode (see gs_vmregs.h). Frames are windows over per-bank stacks: a callee's
// window starts right after the caller's registers, and its parameters are the leading registers of their banks.
#include "gs_tops.h"
#include "gs_vmregs.h"
#include <string>
#include <vector>
#include <deque>
#include <unordered_set>

// Ref is a logical bank: a reference register lives in the u64 bank and holds a pointer to a Value (frame slot, string pool, heap).
enum class Bank : uint8_t { I8, U8, I32, U32, I64, U64, F32, F64, Ref, None };
constexpr int kBanks = 8;
inline int bi(Bank b) { return b == Bank::Ref ? (int)Bank::U64 : (int)b; }   // physical bank index

// canonical type (Typer) -> bank. bool -> u8, i16 -> i32, u16/char -> u32; references are not handled yet (None).
// names of user classes (filled by the generator before any bankOf call): a class-typed value is a reference
inline std::unordered_set<std::string>& gsClassNames() { static std::unordered_set<std::string> s; return s; }
inline Bank bankOf(const std::string& t0) {
    const std::string& t = t0;
    if (t.size() > 1 && t.back() == '?') { Bank b = bankOf(t.substr(0, t.size() - 1)); return b == Bank::Ref ? b : Bank::None; }
    if (gsClassNames().count(t)) return Bank::Ref;
    if (t == "Stream") return Bank::I32;                  // system.stdin / stdout / stderr: file descriptors 0 / 1 / 2
    if (t == "i8") return Bank::I8;
    if (t == "u8" || t == "bool") return Bank::U8;
    if (t == "i16" || t == "i32") return Bank::I32;
    if (t == "u16" || t == "char" || t == "u32") return Bank::U32;
    if (t == "i64") return Bank::I64;
    if (t == "u64") return Bank::U64;
    if (t == "f32") return Bank::F32;
    if (t == "f64") return Bank::F64;
    if (t == "String") return Bank::Ref;
    if (t.size() > 2 && t.compare(t.size() - 2, 2, "[]") == 0) return Bank::Ref;    // arrays are references to an array object
    return Bank::None;
}

struct TInstr {
    TOp      op{TOp::Nop};
    uint8_t  rd{0}, rs1{0}, rs2{0}, nargs{0};
    int32_t  t{0};        // jump target (instruction index) / callee function index / string-pool index
    int64_t  imm{0};      // constants (floats as their bit pattern) / index into TFunc::argLists for calls
};

struct TFunc {
    std::string                      name;
    std::vector<TInstr>              code;
    VMRegisterInfo                   info;          // registers needed per bank (computed by the generator, reused aggressively)
    std::vector<Bank>                params;        // bank of each parameter, in order
    std::vector<uint8_t>             paramReg;      // register index of each parameter inside its bank
    Bank                             ret{Bank::None};
    std::vector<uint8_t>             paramByRef;    // 1 = `mut &T` parameter: the register holds a pointer to the caller's storage cell (no copy)
    std::vector<int>                 paramSlot;     // frame slot of each reference parameter (-1 for primitives)
    int                              slotCount{0};  // Value slots this frame needs (reference locals and temporaries)
    std::vector<std::vector<uint8_t>> argLists;     // call sites: caller register (in the parameter's bank) per argument
};

struct TClass {
    std::string              name;
    int                      base{-1};
    std::vector<std::string> fieldKinds;   // per field: i8 u8 i16 u16 i32 u32 i64 u64 f32 f64 bool char, or "ref"
    std::vector<int>         vtable;       // virtual slot -> function index (-1 = abstract)
    std::vector<std::pair<int,int>> itab;  // interface method key id -> function index (interface dispatch)
    int                      cctor{-1};    // static initializer function (static field initializers + static blocks), -1 = none
};

struct TProgram {
    std::deque<TFunc>         funcs;        // deque: element references stay valid while lambdas are added during code generation
    std::vector<TClass>       classes;
    std::vector<std::string>  statics;      // kind of every static field (same names as TClass::fieldKinds)
    std::vector<std::string>  strings;
    std::vector<std::pair<std::string,std::string>> natives;    // "Class.method", signature "i32,&i32,[f64,>str"
    int                       entry{-1};
};
