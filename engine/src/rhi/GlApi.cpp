#include "GlApi.h"

namespace kke::rhi::gl {

bool Api::load(void* (*getProc)(const char* name), const char** missing) {
    if (!getProc) return false;
#define KKE_GL_LOAD(ret, name, params)                                       \
    name = reinterpret_cast<ret(*) params>(getProc("gl" #name));             \
    if (!name) {                                                             \
        if (missing) *missing = "gl" #name;                                  \
        return false;                                                        \
    }
    KKE_GL_FUNCTIONS(KKE_GL_LOAD)
#undef KKE_GL_LOAD
    return true;
}

} // namespace kke::rhi::gl
