#pragma once
// Register file of the typed VM. Registers are NOT Values: there is one bank per machine type, every opcode names its bank
// implicitly (Add_i32 reads/writes the i32 bank), and the compiler reports how many registers of each bank a function needs.
//   bool            -> u8 bank          i16            -> i32 bank (sign-extended)        u16 / char -> u32 bank (zero-extended)
//   reference       -> u64 bank         holds a pointer to a Value that lives in the frame's slot array (GC scans the slots)
// A function may use at most VM_MAX_REGS registers per bank; the compiler reuses registers aggressively and spills the rest to
// the frame's stack area, so the interpreter never has to cope with more.
#include <cstdint>

constexpr int VM_MAX_REGS = 256;

struct VMRegisterInfo {                 // per function, written by the compiler (counts may be 0..VM_MAX_REGS)
    uint16_t i8_count{0}, u8_count{0};
    uint16_t i32_count{0}, u32_count{0};
    uint16_t i64_count{0}, u64_count{0};
    uint16_t f32_count{0}, f64_count{0};
    uint32_t bytes() const {
        return i8_count + u8_count + 4u * (i32_count + u32_count + f32_count) + 8u * (i64_count + u64_count + f64_count);
    }
};

struct VMRegisters {                    // window onto the running function's registers (rebased on call / return)
    int8_t*   i8;   uint8_t*  u8;
    int32_t*  i32;  uint32_t* u32;
    int64_t*  i64;  uint64_t* u64;
    float*    f32;  double*   f64;
};
