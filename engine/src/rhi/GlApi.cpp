#include "GlApi.h"

namespace khy::rhi::gl {

bool Api::load(void* (*getProc)(const char* name), const char** missing) {
    if (!getProc) return false;
#define KHY_GL_LOAD(ret, name, params)                                       \
    (name) = reinterpret_cast<decltype(name)>(getProc("gl" #name));          \
    if (!(name)) {                                                           \
        if (missing) *missing = "gl" #name;                                  \
        return false;                                                        \
    }
    KHY_GL_FUNCTIONS(KHY_GL_LOAD)
#undef KHY_GL_LOAD
    return true;
}

} // namespace khy::rhi::gl
