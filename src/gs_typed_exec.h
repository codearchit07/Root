#pragma once
// Execution of the typed numeric opcodes on the typed register banks (gs_vmregs.h).
// The compiler has already chosen the exact opcode, so there is no type dispatch and no Value anywhere:
//   Add_i32 rd rs1 rs2   =>   R.i32[rd] = R.i32[rs1] + R.i32[rs2]          (wrapping)
//   Lt_f64  rd rs1 rs2   =>   R.u8 [rd] = R.f64[rs1] <  R.f64[rs2]          (bool lives in the u8 bank)
//   Conv_f64_i16 rd rs1  =>   R.i32[rd] = (int16)saturate(R.f64[rs1])        (i16 lives in the i32 bank)
#include "gs_tops.h"
#include "gs_vmregs.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace gsvm_typed {

template<class T> inline T wrapAdd(T a, T b) { if constexpr (std::is_floating_point_v<T>) return a + b; else { using U = std::make_unsigned_t<T>; return (T)((U)a + (U)b); } }
template<class T> inline T wrapSub(T a, T b) { if constexpr (std::is_floating_point_v<T>) return a - b; else { using U = std::make_unsigned_t<T>; return (T)((U)a - (U)b); } }
template<class T> inline T wrapMul(T a, T b) { if constexpr (std::is_floating_point_v<T>) return a * b; else { using U = std::make_unsigned_t<T>; return (T)((U)a * (U)b); } }
template<class T> inline T wrapNeg(T a)      { if constexpr (std::is_floating_point_v<T>) return -a;    else { using U = std::make_unsigned_t<T>; return (T)((U)0 - (U)a); } }
template<class T> inline T divide(T x, T y) {
    if constexpr (std::is_floating_point_v<T>) return x / y;
    else {
        if (y == 0) throw std::runtime_error("RegInterp: division by zero");
        if constexpr (std::is_signed_v<T>) if (y == (T)-1) return wrapNeg<T>(x);          // MIN / -1 wraps
        return (T)(x / y);
    }
}
template<class T> inline T remainder_(T x, T y) {
    if constexpr (std::is_floating_point_v<T>) return (T)std::fmod(x, y);
    else {
        if (y == 0) throw std::runtime_error("RegInterp: division by zero");
        if constexpr (std::is_signed_v<T>) if (y == (T)-1) return (T)0;
        return (T)(x % y);
    }
}
template<class To, class From> inline To convert(From x) {
    if constexpr (std::is_floating_point_v<From> && std::is_integral_v<To>) {              // saturating, NaN -> 0
        if (x != x) return (To)0;
        if (x <= (From)std::numeric_limits<To>::min()) return std::numeric_limits<To>::min();
        if (x >= (From)std::numeric_limits<To>::max()) return std::numeric_limits<To>::max();
        return (To)x;
    } else return (To)x;
}

} // namespace gsvm_typed

// type token -> bank member (BK), bank element type (ST) and the value type seen by the program (NT)
#define GS_BK_i8 i8
#define GS_ST_i8 int8_t
#define GS_NT_i8 int8_t
#define GS_BK_u8 u8
#define GS_ST_u8 uint8_t
#define GS_NT_u8 uint8_t
#define GS_BK_i16 i32
#define GS_ST_i16 int32_t
#define GS_NT_i16 int16_t
#define GS_BK_u16 u32
#define GS_ST_u16 uint32_t
#define GS_NT_u16 uint16_t
#define GS_BK_char u32
#define GS_ST_char uint32_t
#define GS_NT_char uint16_t
#define GS_BK_i32 i32
#define GS_ST_i32 int32_t
#define GS_NT_i32 int32_t
#define GS_BK_u32 u32
#define GS_ST_u32 uint32_t
#define GS_NT_u32 uint32_t
#define GS_BK_i64 i64
#define GS_ST_i64 int64_t
#define GS_NT_i64 int64_t
#define GS_BK_u64 u64
#define GS_ST_u64 uint64_t
#define GS_NT_u64 uint64_t
#define GS_BK_f32 f32
#define GS_ST_f32 float
#define GS_NT_f32 float
#define GS_BK_f64 f64
#define GS_ST_f64 double
#define GS_NT_f64 double

#define GS_RD(T, r) (R.GS_BK_##T[r])
// one case per (op, type); operands are register numbers inside the bank of their type, bool results go to the u8 bank
#define GS_X_Add(T)    GS_RD(T, ins.rd) = gsvm_typed::wrapAdd<GS_NT_##T>(GS_RD(T, ins.rs1), GS_RD(T, ins.rs2));
#define GS_X_Sub(T)    GS_RD(T, ins.rd) = gsvm_typed::wrapSub<GS_NT_##T>(GS_RD(T, ins.rs1), GS_RD(T, ins.rs2));
#define GS_X_Mul(T)    GS_RD(T, ins.rd) = gsvm_typed::wrapMul<GS_NT_##T>(GS_RD(T, ins.rs1), GS_RD(T, ins.rs2));
#define GS_X_Div(T)    GS_RD(T, ins.rd) = gsvm_typed::divide<GS_NT_##T>(GS_RD(T, ins.rs1), GS_RD(T, ins.rs2));
#define GS_X_Rem(T)    GS_RD(T, ins.rd) = gsvm_typed::remainder_<GS_NT_##T>(GS_RD(T, ins.rs1), GS_RD(T, ins.rs2));
#define GS_X_Neg(T)    GS_RD(T, ins.rd) = gsvm_typed::wrapNeg<GS_NT_##T>(GS_RD(T, ins.rs1));
#define GS_X_Eq(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) == GS_RD(T, ins.rs2);
#define GS_X_Ne(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) != GS_RD(T, ins.rs2);
#define GS_X_Lt(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) <  GS_RD(T, ins.rs2);
#define GS_X_Le(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) <= GS_RD(T, ins.rs2);
#define GS_X_Gt(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) >  GS_RD(T, ins.rs2);
#define GS_X_Ge(T)     R.u8[ins.rd] = GS_RD(T, ins.rs1) >= GS_RD(T, ins.rs2);
#define GS_X_BitAnd(T) GS_RD(T, ins.rd) = (GS_ST_##T)(GS_RD(T, ins.rs1) & GS_RD(T, ins.rs2));
#define GS_X_BitOr(T)  GS_RD(T, ins.rd) = (GS_ST_##T)(GS_RD(T, ins.rs1) | GS_RD(T, ins.rs2));
#define GS_X_Xor(T)    GS_RD(T, ins.rd) = (GS_ST_##T)(GS_RD(T, ins.rs1) ^ GS_RD(T, ins.rs2));
#define GS_X_Compl(T)  GS_RD(T, ins.rd) = (GS_ST_##T)~GS_RD(T, ins.rs1);
// the shift count is an i32 register (the compiler converts it) and is masked to the operand width
#define GS_X_Shl(T)    GS_RD(T, ins.rd) = (GS_ST_##T)((std::make_unsigned_t<GS_NT_##T>)GS_RD(T, ins.rs1) << (R.i32[ins.rs2] & (sizeof(GS_NT_##T) * 8 - 1)));
#define GS_X_Shr(T)    GS_RD(T, ins.rd) = (GS_ST_##T)(GS_RD(T, ins.rs1) >> (R.i32[ins.rs2] & (sizeof(GS_NT_##T) * 8 - 1)));

#define GS_TCASE_OP(O, T)   case TOp::O##_##T: GS_X_##O(T) break;
#define GS_TCASE_NUM(T)     GS_NUM_OPS(GS_TCASE_OP, T)
#define GS_TCASE_INT(T)     GS_INT_OPS(GS_TCASE_OP, T)
#define GS_TCASE_CONV(F, T) case TOp::Conv_##F##_##T: \
        GS_RD(T, ins.rd) = (GS_ST_##T)gsvm_typed::convert<GS_NT_##T, GS_NT_##F>((GS_NT_##F)GS_RD(F, ins.rs1)); break;
#define GS_TCASE_CONVROW(F) GS_CONV_ROW(GS_TCASE_CONV, F)

// the numeric/bitwise/conversion cases, for inclusion in an interpreter's own `switch (ins.op)` (needs `R` and `ins` in scope)
#define GS_TYPED_NUMERIC_CASES  GS_NUM_TYPES(GS_TCASE_NUM) GS_INT_TYPES(GS_TCASE_INT) GS_CONV_TYPES(GS_TCASE_CONVROW)

// Executes one typed arithmetic instruction on the register banks. Returns false if `ins` is not one.
template<class Ins> inline bool gsExecTyped(VMRegisters& R, const Ins& ins) {
    switch (ins.op) {
        GS_TYPED_NUMERIC_CASES
        default: return false;
    }
    return true;
}
