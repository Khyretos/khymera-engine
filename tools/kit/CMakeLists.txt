# kke_kit: tag a pack's pieces once, so every generator can use them (task 171, docs/KITS.md).
# `./kke kit ...` runs it.
add_executable(kke_kit main.cpp)
target_link_libraries(kke_kit PRIVATE kke_engine)
