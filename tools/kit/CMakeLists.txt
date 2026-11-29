# khy_kit: tag a pack's pieces once, so every generator can use them (task 171, docs/KITS.md).
# `./khy kit ...` runs it.
add_executable(khy_kit main.cpp)
target_link_libraries(khy_kit PRIVATE khy_engine)
