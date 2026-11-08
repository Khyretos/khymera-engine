# kke_sync_canary: one known Vulkan hazard, to prove sync validation runs on
# a machine before trusting a 0 from it (main.cpp's top comment).
add_executable(kke_sync_canary main.cpp)
target_link_libraries(kke_sync_canary PRIVATE volk)
