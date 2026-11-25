# kke_check: the built-in file checker (kke/CodeCheck.h checkFile): `./kke check FILE` and the editor and AI tools' same code.
add_executable(kke_check main.cpp)
target_link_libraries(kke_check PRIVATE kke_engine)
