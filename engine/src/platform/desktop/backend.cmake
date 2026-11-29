# khy::platform backend: desktop and mobile (khy/Platform.h,
# docs/PLATFORMS.md). A private backend folder passed as
# -DKHY_PLATFORM_BACKEND_DIR=... contains a file like this one:
#   KHY_PLATFORM_BACKEND_SOURCES    .cpp files implementing khy/Platform.h
#   KHY_PLATFORM_BACKEND_LIBRARIES  extra libraries to link (optional)
set(KHY_PLATFORM_BACKEND_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/PlatformDesktop.cpp
)
if(WIN32)
    # bcrypt: secureRandom(); advapi32: machineId() (MachineGuid);
    # psapi: peakResidentMemoryMb().
    set(KHY_PLATFORM_BACKEND_LIBRARIES bcrypt advapi32 psapi)
elseif(ANDROID)
    # android: the APK's AssetManager, for unpacking the game's files
    # (bundledFilesDir()); log: logcat (captureConsoleOutput()).
    set(KHY_PLATFORM_BACKEND_LIBRARIES android log)
else()
    set(KHY_PLATFORM_BACKEND_LIBRARIES "")
endif()
