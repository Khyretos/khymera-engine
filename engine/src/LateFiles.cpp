#include "kke/LateFiles.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>

// The page counts the batches it wrote (tools/packaging/web/index.html,
// fetchLateFiles). Module is the page's on the main thread; a worker's has
// no count, so it reads 0 there.
EM_JS(unsigned, kke_late_files_arrived, (), { return (typeof Module !== 'undefined' && Module.kkeLateFiles) >>> 0; });
#endif

namespace kke {

unsigned lateFilesArrived() {
#ifdef __EMSCRIPTEN__
    return kke_late_files_arrived();
#else
    return 0;
#endif
}

} // namespace kke
