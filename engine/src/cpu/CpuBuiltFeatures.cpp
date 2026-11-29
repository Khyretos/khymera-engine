// What this build's engine code was compiled for, read by the start-up CPU
// check (khy/CpuCheck.h, task 107). DATA ONLY: this file is compiled with the
// flags every khy_engine user gets (Jolt's USE_* options, FEMFX's -mavx2 -mfma,
// a preset's -march), so it must hold no code that could run; the check reads
// the constant from code built for baseline x86-64 (CpuCheck.cpp).
#include "khy/CpuCheck.h"

namespace {
constexpr uint32_t kBuilt = 0u
#if defined(__SSE4_1__)
    | khy::cpu::SSE4_1
#endif
#if defined(__SSE4_2__)
    | khy::cpu::SSE4_2
#endif
#if defined(__POPCNT__)
    | khy::cpu::POPCNT
#endif
#if defined(__AVX__)
    | khy::cpu::AVX
#endif
#if defined(__AVX2__)
    | khy::cpu::AVX2
#endif
#if defined(__FMA__)
    | khy::cpu::FMA
#endif
#if defined(__F16C__)
    | khy::cpu::F16C
#endif
#if defined(__LZCNT__)
    | khy::cpu::LZCNT
#endif
#if defined(__BMI__)
    | khy::cpu::BMI1
#endif
#if defined(__BMI2__)
    | khy::cpu::BMI2
#endif
#if defined(__MOVBE__)
    | khy::cpu::MOVBE
#endif
#if defined(__AVX512F__)
    | khy::cpu::AVX512F
#endif
    ;
} // namespace

// C linkage and a plain constant: one name the check can find, no
// constructor.
extern "C" const uint32_t khy_cpu_built_features = kBuilt;
