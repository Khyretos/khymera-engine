// KKE addition: one place for FEMFX's x86 SIMD intrinsics.
//
// On x86 this is the compiler's own SSE/AVX2/FMA headers, as before. On
// every other CPU (arm64 phones and Apple silicon, later WebAssembly)
// SIMDe (external/simde, MIT) supplies the same _mm_* / _mm256_* names,
// built from NEON (or plain C where a CPU has no match), so FEMFX's
// solver code compiles unchanged. See external/FEMFX/KKE_FORK.md.
//
// Every FEMFX header that used an intrinsic header includes this file
// instead, and it must come first: soa_float.h defines __AVX2__ by hand
// (AMD's avx_mathfun.h picks its AVX2 paths from it), and SIMDe must
// have made up its mind about the CPU before that.
#ifndef KKE_FEMFX_SIMD_H
#define KKE_FEMFX_SIMD_H

#if !defined(KKE_FEMFX_FORCE_SIMDE) && (defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86))
#  define KKE_FEMFX_NATIVE_X86 1
#  include <xmmintrin.h>
#  include <emmintrin.h>
#  include <pmmintrin.h>
#  include <immintrin.h>
#else
#  define KKE_FEMFX_NATIVE_X86 0
#  ifndef SIMDE_ENABLE_NATIVE_ALIASES
#    define SIMDE_ENABLE_NATIVE_ALIASES
#  endif
#  include <simde/x86/avx2.h>
#  include <simde/x86/fma.h>
#  include <simde/x86/sse4.2.h>
#endif

#endif // KKE_FEMFX_SIMD_H
