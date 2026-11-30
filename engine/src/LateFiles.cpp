#include "khy/LateFiles.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>

// The page counts the batches it wrote (tools/packaging/web/index.html,
// fetchLateFiles). Module is the page's on the main thread; a worker's has
// no count, so it reads 0 there.
EM_JS(unsigned, khy_late_files_arrived, (), { return (typeof Module !== 'undefined' && Module.khyLateFiles) >>> 0; });
EM_JS(int, khy_late_files_pending, (), { return (typeof Module !== 'undefined' && Module.khyLatePending) ? 1 : 0; });
#endif

namespace khy {

unsigned lateFilesArrived() {
#ifdef __EMSCRIPTEN__
    return khy_late_files_arrived();
#else
    return 0;
#endif
}

bool lateFilesPending() {
#ifdef __EMSCRIPTEN__
    return khy_late_files_pending() != 0;
#else
    return false;
#endif
}

} // namespace khy
