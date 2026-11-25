# kke_editor (tools/editor_app/main.cpp): the editor on its own, opening on the launcher. Built into bin/editor/.
kke_add_game(kke_editor main.cpp)
kke_set_program_kind(kke_editor editor)
target_link_libraries(kke_editor PRIVATE kke_engine)
# The shaders and fonts it draws with come from kke_editor_shaders (the top CMakeLists.txt), not from the starter game.
add_dependencies(kke_editor kke_editor_shaders)
# New projects run in the starter game (their "host"), so its program is built beside the editor.
add_dependencies(kke_editor starter_game)
# Older builds made bin/editor/kke_editor a link to the showcase: take the link away, or linking would write through it.
if(KKE_BIN_BY_KIND AND IS_SYMLINK ${KKE_BIN_DIR}/editor/kke_editor)
    file(REMOVE ${KKE_BIN_DIR}/editor/kke_editor)
endif()
