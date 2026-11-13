/* kke: stand-in for a header RNNoise v0.2 forgot to ship.
 *
 * RNNoise v0.2 took its neural network code from Opus. On every CPU that is
 * not x86 (ARM phones with NEON, the web, anything else) src/vec.h and
 * src/vec_neon.h include Opus's "os_support.h" for one macro, OPUS_CLEAR,
 * and that file is not in the RNNoise source tree, so those builds stop with
 * "os_support.h: No such file". x86 never includes it, which is how the
 * release got out. Upstream fixed it after v0.2 (vec.h now includes
 * common.h); until a release has that, this file supplies the one macro with
 * RNNoise's own RNN_CLEAR. Drop it when the RNNoise pin moves past v0.2
 * (the build stops if the upstream tree ever has an os_support.h of its own:
 * see the RNNoise block in the top-level CMakeLists.txt). */
#ifndef KKE_RNNOISE_OS_SUPPORT_H
#define KKE_RNNOISE_OS_SUPPORT_H

#include "common.h"

#define OPUS_CLEAR(dst, n) RNN_CLEAR((dst), (n))

#endif
