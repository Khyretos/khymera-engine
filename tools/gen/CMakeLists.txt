# khy_gen: one command makes a world (task 170, docs/WORLD_GENERATORS.md). `./khy gen ...` runs it.
# The engine's generators come with khy_engine; the crowd demo's town ("city") is compiled in
# from its pure-data sources, as the tests do.
add_executable(khy_gen
    main.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityGen.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLayout.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownBlueprint.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownGrammar.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/FloorPlan.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRules.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownValidate.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRegional.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/KitUv.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/RoomClutter.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLife.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/Interiors.cpp)
target_include_directories(khy_gen PRIVATE ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src)
target_link_libraries(khy_gen PRIVATE khy_engine)
