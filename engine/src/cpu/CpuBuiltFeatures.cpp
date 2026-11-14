// What this build's engine code was compiled for, read by the start-up CPU
// check (kke/CpuCheck.h, task 107). DATA ONLY: this file is compiled with the
// flags every kke_engine user gets (Jolt's USE_* options, FEMFX's -mavx2 -mfma,
// a preset's -march), so it must hold no code that could run; the check reads
// the constant from code built for baseline x86-64 (CpuCheck.cpp).
#include "kke/CpuCheck.h"

namespace {
constexpr uint32_t kBuilt = 0u
#if defined(__SSE4_1__)
    | kke::cpu::SSE4_1
#endif
#if defined(__SSE4_2__)
    | kke::cpu::SSE4_2
#endif
#if defined(__POPCNT__)
    | kke::cpu::POPCNT
#endif
#if defined(__AVX__)
    | kke::cpu::AVX
#endif
#if defined(__AVX2__)
    | kke::cpu::AVX2
#endif
#if defined(__FMA__)
    | kke::cpu::FMA
#endif
#if defined(__F16C__)
    | kke::cpu::F16C
#endif
#if defined(__LZCNT__)
    | kke::cpu::LZCNT
#endif
#if defined(__BMI__)
    | kke::cpu::BMI1
#endif
#if defined(__BMI2__)
    | kke::cpu::BMI2
#endif
#if defined(__MOVBE__)
    | kke::cpu::MOVBE
#endif
#if defined(__AVX512F__)
    | kke::cpu::AVX512F
#endif
    ;
} // namespace

// C linkage and a plain constant: one name the check can find, no
// constructor.
extern "C" const uint32_t kke_cpu_built_features = kBuilt;
