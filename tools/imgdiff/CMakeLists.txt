add_executable(kke_imgdiff main.cpp)
target_link_libraries(kke_imgdiff PRIVATE kke_engine)
target_include_directories(kke_imgdiff PRIVATE ${CMAKE_SOURCE_DIR}/engine/src) # the image compare lives in the engine's test harness (engine-internal)
