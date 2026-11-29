# khy_editor (tools/editor_app/main.cpp): the editor on its own, opening on the launcher. Built into bin/editor/.
khy_add_game(khy_editor main.cpp)
khy_set_program_kind(khy_editor editor)
target_link_libraries(khy_editor PRIVATE khy_engine)
# The shaders and fonts it draws with come from khy_editor_shaders (the top CMakeLists.txt), not from the starter game.
add_dependencies(khy_editor khy_editor_shaders)
# New projects run in the starter game (their "host"), so its program is built beside the editor.
add_dependencies(khy_editor starter_game)
# Older builds made bin/editor/khy_editor a link to the showcase: take the link away, or linking would write through it.
if(KHY_BIN_BY_KIND AND IS_SYMLINK ${KHY_BIN_DIR}/editor/khy_editor)
    file(REMOVE ${KHY_BIN_DIR}/editor/khy_editor)
endif()
