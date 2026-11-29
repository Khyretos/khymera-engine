# khy_check: the built-in file checker (khy/CodeCheck.h checkFile): `./khy check FILE` and the editor and AI tools' same code.
add_executable(khy_check main.cpp)
target_link_libraries(khy_check PRIVATE khy_engine)
