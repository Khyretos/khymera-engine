# kke_gen: one command makes a world (task 170, docs/WORLD_GENERATORS.md). `./kke gen ...` runs it.
# The engine's generators come with kke_engine; the crowd demo's town ("city") is compiled in
# from its pure-data sources, as the tests do.
add_executable(kke_gen
    main.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/CityGen.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownLayout.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownBlueprint.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/CityKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownGrammar.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/FloorPlan.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownRules.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownValidate.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/KitUv.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/RoomClutter.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/TownLife.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/Interiors.cpp)
target_include_directories(kke_gen PRIVATE ${CMAKE_SOURCE_DIR}/demos/crowd_demo)
target_link_libraries(kke_gen PRIVATE kke_engine)
