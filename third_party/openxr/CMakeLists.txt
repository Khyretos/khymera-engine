# The Khronos OpenXR loader, built as a static library for khy::XrSession
# (ENG-F20, docs/XR.md). Vendored from KhronosGroup/OpenXR-SDK (see
# KHY_VENDORED.md for the tag and what was left out). Our own build file:
# the SDK's needs Python for nothing here and builds tests and layers we
# don't use. Linux and Windows; Android (Quest) needs the SDK's JNI
# helpers and is not built yet.

add_library(khy_openxr_loader STATIC
    src/loader/api_layer_interface.cpp
    src/loader/loader_core.cpp
    src/loader/loader_init_data.cpp
    src/loader/loader_instance.cpp
    src/loader/loader_logger.cpp
    src/loader/loader_logger_recorders.cpp
    src/loader/loader_properties.cpp
    src/loader/manifest_file.cpp
    src/loader/runtime_interface.cpp
    src/loader/xr_generated_loader.cpp
    src/common/filesystem_utils.cpp
    src/common/object_info.cpp
    src/xr_generated_dispatch_table_core.c
    src/external/jsoncpp/src/lib_json/json_reader.cpp
    src/external/jsoncpp/src/lib_json/json_value.cpp
    src/external/jsoncpp/src/lib_json/json_writer.cpp
)
target_include_directories(khy_openxr_loader SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(khy_openxr_loader PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/common
    ${CMAKE_CURRENT_SOURCE_DIR}/src/loader
    ${CMAKE_CURRENT_SOURCE_DIR}/src/external/jsoncpp/include)
set_target_properties(khy_openxr_loader PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Exceptions stay on inside the loader (its default): it catches its own.
target_compile_definitions(khy_openxr_loader PRIVATE XR_USE_TIMESPEC JSON_USE_EXCEPTION=1)
find_package(Threads REQUIRED)
target_link_libraries(khy_openxr_loader PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
    target_compile_definitions(khy_openxr_loader PRIVATE XR_OS_WINDOWS XR_USE_PLATFORM_WIN32 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(khy_openxr_loader PRIVATE advapi32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(khy_openxr_loader PRIVATE XR_OS_LINUX HAVE_SECURE_GETENV
        FALLBACK_CONFIG_DIRS="/etc/xdg" FALLBACK_DATA_DIRS="/usr/local/share:/usr/share" SYSCONFDIR="/etc")
elseif(APPLE)
    target_compile_definitions(khy_openxr_loader PRIVATE XR_OS_APPLE)
endif()
# Not our code: no warnings from it (the zero-warnings rule is for the engine).
if(MSVC)
    target_compile_options(khy_openxr_loader PRIVATE /w)
else()
    target_compile_options(khy_openxr_loader PRIVATE -w)
endif()
