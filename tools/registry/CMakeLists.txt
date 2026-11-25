# kke_registry: the project registry on the command line: analyze, ids, history, time travel (docs/PROJECT_REGISTRY.md).
add_executable(kke_registry main.cpp)
target_link_libraries(kke_registry PRIVATE kke_engine)
