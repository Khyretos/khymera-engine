# khy_registry: the project registry on the command line: analyze, ids, history, time travel (docs/PROJECT_REGISTRY.md).
add_executable(khy_registry main.cpp)
target_link_libraries(khy_registry PRIVATE khy_engine)
