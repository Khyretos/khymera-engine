add_executable(khy_imgdiff main.cpp)
target_link_libraries(khy_imgdiff PRIVATE khy_engine)
target_include_directories(khy_imgdiff PRIVATE ${CMAKE_SOURCE_DIR}/engine/src) # the image compare lives in the engine's test harness (engine-internal)
