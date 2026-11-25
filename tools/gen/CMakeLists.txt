# kke_gen: one command makes a world (task 170, docs/WORLD_GENERATORS.md). `./kke gen ...` runs it.
# The engine's generators come with kke_engine; the crowd demo's town ("city") is compiled in
# from its pure-data sources, as the tests do.
add_executable(kke_gen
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
target_include_directories(kke_gen PRIVATE ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src)
target_link_libraries(kke_gen PRIVATE kke_engine)
