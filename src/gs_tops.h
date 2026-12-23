#pragma once
// Opcodes of the typed-register VM. Every opcode names the machine type it works on, chosen by the compiler from the static
// types, so the VM never tests a type at run time: Add_i32 always adds two i32 registers.
//   arithmetic / compare : i32 i64 u32 u64 f32 f64      bitwise / shift : i32 i64 u32 u64      Conv_<from>_<to> : see GS_CONV_TYPES
//   per-bank families    : Mov / Ldc / Ret / Print / ToStr for i8 u8 i32 u32 i64 u64 f32 f64
// Operand registers are indices into the bank implied by the opcode (see gs_vmregs.h).
#include <cstdint>
#include <string>
#include <vector>

#define GS_NUM_TYPES(X)  X(i32) X(i64) X(u32) X(u64) X(f32) X(f64)
#define GS_INT_TYPES(X)  X(i32) X(i64) X(u32) X(u64)
#define GS_CONV_TYPES(X) X(i8) X(i16) X(i32) X(i64) X(u8) X(u16) X(u32) X(u64) X(f32) X(f64) X(char)
#define GS_NUM_OPS(X, T) X(Add,T) X(Sub,T) X(Mul,T) X(Div,T) X(Rem,T) X(Neg,T) X(Eq,T) X(Ne,T) X(Lt,T) X(Le,T) X(Gt,T) X(Ge,T)
#define GS_INT_OPS(X, T) X(BitAnd,T) X(BitOr,T) X(Xor,T) X(Compl,T) X(Shl,T) X(Shr,T)
#define GS_CONV_ROW(M, F) M(F,i8) M(F,i16) M(F,i32) M(F,i64) M(F,u8) M(F,u16) M(F,u32) M(F,u64) M(F,f32) M(F,f64) M(F,char)
#define GS_ENUM_OP(O, T)   O##_##T,
#define GS_ENUM_CONV(F, T) Conv_##F##_##T,
#define GS_BANK_TYPES(X) X(i8) X(u8) X(i32) X(u32) X(i64) X(u64) X(f32) X(f64)
#define GS_BANK_OPS(X, T) X(Mov,T) X(Ldc,T) X(Ret,T) X(Print,T) X(ToStr,T)
#define GS_ENUM_BANK(T)    GS_BANK_OPS(GS_ENUM_OP, T)
// array element kinds (an element is a Value inside the array object; the kind fixes which payload member the opcode reads/writes)
#define GS_ELEM_TYPES(X) X(i8) X(u8) X(i16) X(u16) X(i32) X(u32) X(i64) X(u64) X(f32) X(f64) X(bool) X(char)
#define GS_ELEM_OPS(X, T) X(NewArr,T) X(LdElem,T) X(StElem,T) X(LdFld,T) X(StFld,T) X(LdSFld,T) X(StSFld,T) X(LdRef,T) X(StRef,T)
#define GS_ENUM_ELEM(T)    GS_ELEM_OPS(GS_ENUM_OP, T)
#define GS_ENUM_NUM(T)     GS_NUM_OPS(GS_ENUM_OP, T)
#define GS_ENUM_INT(T)     GS_INT_OPS(GS_ENUM_OP, T)
#define GS_ENUM_CONVROW(F) GS_CONV_ROW(GS_ENUM_CONV, F)

enum class TOp : uint16_t {
    Nop,
    GS_NUM_TYPES(GS_ENUM_NUM)
    GS_INT_TYPES(GS_ENUM_INT)
    GS_CONV_TYPES(GS_ENUM_CONVROW)
    GS_BANK_TYPES(GS_ENUM_BANK)
    GS_ELEM_TYPES(GS_ENUM_ELEM)
    // control flow and calls
    TJmp, TBrTrue, TBrFalse, TCall, TRetVoid, TNot,
    // output
    TPrintNl, TPrintBool, TPrintChar, TPrintRef,
    // references and strings (a reference register points at a Value in a frame slot / the literal pool)
    TSlotAddr, TLdStr, TMovRef, TLdNull, TStrCat, TStrLen, TStrEq, TStrNe, TStrAt, TRetRef, TToStrBool, TToStrChar,
    // arrays of references (String[], T[][]) and the length of any array
    TNewArrRef, TLdElemRef, TStElemRef, TArrLen,
    // objects: allocate, reference fields, virtual call (vtable slot), reference tests
    TNewObj, TClone, TLdFldRef, TStFldRef, TInvoke, TInvokeV, TInvokeI, TInvokeC, TNewClos, TStrM, TNewArrStr, TSetOut, TPrintSp, TFlush, TFldAddr, TSFldAddr, TElemAddr, TIsNull, TRefEq, TRefNe, TLdSFldRef, TStSFldRef, TInitCls, TPanic, TNative, THashI64, THashF64, THashStr, TCast, TClassName, TCallNative,
    Count
};

inline const char* gsTypedOpName(TOp op) {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        v.push_back("Nop");
#define GS_NAME_OP(O, T)   v.push_back(#O "_" #T);
#define GS_NAME_CONV(F, T) v.push_back("Conv_" #F "_" #T);
#define GS_NAME_NUM(T)     GS_NUM_OPS(GS_NAME_OP, T)
#define GS_NAME_INT(T)     GS_INT_OPS(GS_NAME_OP, T)
#define GS_NAME_BANK(T)    GS_BANK_OPS(GS_NAME_OP, T)
#define GS_NAME_ELEM(T)    GS_ELEM_OPS(GS_NAME_OP, T)
#define GS_NAME_CONVROW(F) GS_CONV_ROW(GS_NAME_CONV, F)
        GS_NUM_TYPES(GS_NAME_NUM)
        GS_INT_TYPES(GS_NAME_INT)
        GS_CONV_TYPES(GS_NAME_CONVROW)
        GS_BANK_TYPES(GS_NAME_BANK)
        GS_ELEM_TYPES(GS_NAME_ELEM)
        for (const char* n : {"TJmp","TBrTrue","TBrFalse","TCall","TRetVoid","TNot","TPrintNl","TPrintBool","TPrintChar","TPrintRef",
                              "TSlotAddr","TLdStr","TMovRef","TLdNull","TStrCat","TStrLen","TStrEq","TStrNe","TStrAt","TRetRef","TToStrBool","TToStrChar","TNewArrRef","TLdElemRef","TStElemRef","TArrLen",
                              "TNewObj","TClone","TLdFldRef","TStFldRef","TInvoke","TInvokeV","TInvokeI","TInvokeC","TNewClos","TStrM","TNewArrStr","TSetOut","TPrintSp","TFlush","TFldAddr","TSFldAddr","TElemAddr","TIsNull","TRefEq","TRefNe","TLdSFldRef","TStSFldRef","TInitCls","TPanic","TNative","THashI64","THashF64","THashStr","TCast","TClassName","TCallNative"})
            v.push_back(n);
        return v;
    }();
    size_t i = (size_t)op;
    return i < names.size() ? names[i].c_str() : "?op?";
}

// String methods executed by TOp::TStrM (instruction t = method id; imm = argument list, args[0] is the receiver).
// Strings are byte strings, like the old VM: CharAt/Substring/IndexOf work on bytes.
enum class StrM : int {
    Trim, TrimStart, TrimEnd, ToUpper, ToLower, Reverse, Capitalize, IsBlank, IsEmpty,
    Contains, StartsWith, EndsWith, EqualsIgnoreCase, Equals, CharAt, Substring1, Substring2,
    IndexOf1, IndexOf2, LastIndexOf, Count, CompareTo, Repeat, PadLeft1, PadLeft2, PadRight1, PadRight2,
    Replace, ReplaceFirst, Insert, Remove1, Remove2, Split, ToChars, ToInt, ToLong, ToFloat, ToDouble, ToBool
};

// Builtin natives executed by TOp::TNative (t = id, imm = argument list). Math functions take and return f64.
enum class NatF : int {
    Sqrt, Floor, Ceil, Pow, Sin, Cos, Tan, Asin, Acos, Atan, Atan2, Log, Log10, Log2, Exp, Round, Cbrt, Hypot,
    TimeMilli, TimeMicro, TimeNano, Sleep, Exit
};
struct NatInfo { const char* ns; const char* name; int nargs; const char* ret; };
inline const NatInfo* gsNativeInfo(const std::string& ns, const std::string& name, int* id) {
    static const NatInfo T[] = {
        {"Math","Sqrt",1,"f64"},{"Math","Floor",1,"f64"},{"Math","Ceil",1,"f64"},{"Math","Pow",2,"f64"},
        {"Math","Sin",1,"f64"},{"Math","Cos",1,"f64"},{"Math","Tan",1,"f64"},{"Math","Asin",1,"f64"},{"Math","Acos",1,"f64"},
        {"Math","Atan",1,"f64"},{"Math","Atan2",2,"f64"},{"Math","Log",1,"f64"},{"Math","Log10",1,"f64"},{"Math","Log2",1,"f64"},
        {"Math","Exp",1,"f64"},{"Math","Round",1,"f64"},{"Math","Cbrt",1,"f64"},{"Math","Hypot",2,"f64"},
        {"System","TimeMilli",0,"i64"},{"System","TimeMicro",0,"i64"},{"System","TimeNano",0,"i64"},{"System","Sleep",1,"void"},{"System","Exit",1,"void"} };
    for (int i = 0; i < (int)(sizeof(T) / sizeof(T[0])); ++i) if (ns == T[i].ns && name == T[i].name) { if (id) *id = i; return &T[i]; }
    return nullptr;
}
