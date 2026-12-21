# Applied to the fetched RmlUi source (FetchContent PATCH_COMMAND, see the
# RmlUi block in the top-level CMakeLists.txt). Idempotent: running it on an
# already-patched tree changes nothing.
#
#   cmake -DRMLUI_SOURCE_DIR=<dir> -P build-setup/cmake/patch_rmlui.cmake
#
# Fix: a `data-for` element and the data views on its own attributes
# (data-class-*, data-style-*, data-attr-*, ...) sit at the same tree depth,
# so RmlUi's depth sort gave them equal priority and the row views could
# update before the `data-for` view removed rows past the new end of a
# shrunk array. Each stale row then logged "Data array index out of
# bounds" + "Could not get value from data variable 'x[i].y'". Giving the
# `data-for` view the lowest offset at its depth makes it always run
# first, so stale rows are gone (and their views invalid) before anything
# reads them. Guarded by tests/test_rml_data_binding.cpp.

if(NOT RMLUI_SOURCE_DIR)
    message(FATAL_ERROR "patch_rmlui.cmake: RMLUI_SOURCE_DIR not set")
endif()

set(file "${RMLUI_SOURCE_DIR}/Source/Core/DataViewDefault.cpp")
file(READ "${file}" contents)
set(before "DataViewFor::DataViewFor(Element* element) : DataView(element, 0) {}")
set(after  "DataViewFor::DataViewFor(Element* element) : DataView(element, -1000) {}")

string(FIND "${contents}" "${after}" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_rmlui.cmake: DataViewFor constructor not found in ${file}; "
                            "RmlUi changed, re-check whether the data-for update-order fix is still needed")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched RmlUi: data-for views update before their rows' views")
endif()

# Fix: in optimized builds (Release, RelWithDebInfo) GCC 13 warned
# -Warray-bounds four times ("array subscript 6 is outside array bounds of
# 'char [0]'") where a Dictionary's operator[] is first called with a
# string literal (ElementForm::Submit, ElementTabSet, WidgetDropDown,
# WidgetSlider). itlib::flat_map::operator[] built the std::string key
# inside vector::emplace, and GCC's inliner lost track of the vector's
# storage there. Building the key first and moving it in is the same
# operation and gives the optimizer a complete string to move; the
# warnings are gone (checked with the Release packaging build,
# docs/RELEASES.md).
set(file "${RMLUI_SOURCE_DIR}/Include/RmlUi/Core/Containers/itlib/flat_map.hpp")
file(READ "${file}" contents)
set(before "        i = m_container.emplace(i, std::forward<K>(k), mapped_type());")
set(after  "        key_type key(std::forward<K>(k));\n        i = m_container.emplace(i, std::move(key), mapped_type());")
string(FIND "${contents}" "key_type key(std::forward<K>(k));" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_rmlui.cmake: flat_map::operator[] emplace not found in ${file}; "
                            "RmlUi changed, re-check whether the Release -Warray-bounds fix is still needed")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched RmlUi: flat_map::operator[] builds its key before emplacing it")
endif()

# Fix: RmlUi read the "C" of a Windows path like "C:/game/ui/menu.rml" as a URL protocol
# and logged "Malformed protocol identifier found in URL C:/...; expected C://, found C:/."
# for every document, style sheet and image it resolved (25 times in one run on Windows),
# and the URL was rejected. A single letter followed by a colon and a slash is a drive
# letter: the URL is then a plain path. Guarded by tests/test_rml_url.cpp.
set(file "${RMLUI_SOURCE_DIR}/Source/Core/URL.cpp")
file(READ "${file}" contents)
set(before "\tconst char* host_begin = strchr(_url.c_str(), ':');\n\tif (nullptr != host_begin)\n\t{\n\t\tprotocol = String(_url.c_str(), host_begin);")
set(after  "\tconst char* host_begin = strchr(_url.c_str(), ':');\n\t// A Windows drive letter (\"C:/game/ui/menu.rml\") is a path, not a protocol.\n\tif (host_begin == _url.c_str() + 1 && ((_url[0] >= 'A' && _url[0] <= 'Z') || (_url[0] >= 'a' && _url[0] <= 'z')) && (host_begin[1] == '/' || host_begin[1] == '\\\\'))\n\t\thost_begin = nullptr;\n\tif (nullptr != host_begin)\n\t{\n\t\tprotocol = String(_url.c_str(), host_begin);")
string(FIND "${contents}" "A Windows drive letter" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_rmlui.cmake: URL::SetURL protocol search not found in ${file}; "
                            "RmlUi changed, re-check whether the drive-letter fix is still needed")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched RmlUi: a Windows drive letter is not a URL protocol")
endif()

# Addition (G640): Context::RenderInViewport(viewport) renders as Context::Render does, but clips to `viewport` (pixels
# from the context's top left) instead of the context's own dimensions. The engine draws its pages again over each extra
# OS window (Application::openWindow), which sits beside the main window, so a player's HUD there is outside the
# context's dimensions: Render() intersected every scissor region (a minimap's overflow: hidden) with them and the
# clipped elements drew nothing there. Used by UiModule (engine/src/backends/rmlui/UiModule.cpp drawOverWindows).
set(file "${RMLUI_SOURCE_DIR}/Include/RmlUi/Core/Context.h")
file(READ "${file}" contents)
set(before "\t/// Renders all visible elements in the context's documents.\n\tbool Render();")
set(after  "${before}\n\t/// Khymera (build-setup/cmake/patch_rmlui.cmake): Render() clipped to `viewport` (pixels from the context's top\n\t/// left) instead of the context's dimensions, for the pages drawn again over a window beside the main one.\n\tbool RenderInViewport(Vector2i viewport);")
string(FIND "${contents}" "RenderInViewport" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_rmlui.cmake: Context::Render declaration not found in ${file}; RmlUi changed, re-check RenderInViewport")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched RmlUi: Context::RenderInViewport declared")
endif()
set(file "${RMLUI_SOURCE_DIR}/Source/Core/Context.cpp")
file(READ "${file}" contents)
set(before "bool Context::Render()\n{")
set(after  "bool Context::RenderInViewport(Vector2i viewport)\n{\n\trender_manager->PrepareRender(viewport);\n\troot->Render();\n\trender_manager->ResetState();\n\treturn true;\n}\n\n${before}")
string(FIND "${contents}" "Context::RenderInViewport" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_rmlui.cmake: Context::Render not found in ${file}; RmlUi changed, re-check RenderInViewport")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched RmlUi: Context::RenderInViewport")
endif()

# Fix: with link-time optimisation GCC 13 warned -Walloc-size-larger-than three times: the tiled decorators make an array of
# `int num_textures` Geometry, and a negative int would ask for more memory than there is. The count is a number of textures,
# never negative; as an unsigned number it always fits (the low-end-pc and Release builds, 2026-12-21).
foreach(shape Vertical Horizontal Box)
    set(file "${RMLUI_SOURCE_DIR}/Source/Core/DecoratorTiled${shape}.cpp")
    file(READ "${file}" contents)
    set(before "geometry = new Geometry[num_textures];")
    set(after  "geometry = new Geometry[static_cast<unsigned int>(num_textures)];")
    string(FIND "${contents}" "${after}" already)
    if(already EQUAL -1)
        string(FIND "${contents}" "${before}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR "patch_rmlui.cmake: the Geometry array not found in ${file}; "
                                "RmlUi changed, re-check whether the -Walloc-size-larger-than fix is still needed")
        endif()
        string(REPLACE "${before}" "${after}" contents "${contents}")
        file(WRITE "${file}" "${contents}")
        message(STATUS "Patched RmlUi: DecoratorTiled${shape} counts its textures unsigned")
    endif()
endforeach()
