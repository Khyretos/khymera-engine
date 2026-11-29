// The Animation Studio's stage copy (EditorStudioUi.cpp) is a preview: it stays only while editing, never in Play
// (Kees 2026-11-28: two riders on the motorbike in Play, the game's and the Studio's posed copy).
#include "khy/modules/EditorModule.h"

#include <gtest/gtest.h>

TEST(EditorStudio, TheStageCopyStaysOnlyWhileEditing) {
    using khy::EditorModule;
    EXPECT_TRUE(EditorModule::studioCopyStays(true, false));   // editing: the game hears no keys
    EXPECT_FALSE(EditorModule::studioCopyStays(true, true));   // Ctrl+G: the game is played in the editor's view
    EXPECT_FALSE(EditorModule::studioCopyStays(false, false)); // F5: the editor closed, the game has the window
    EXPECT_FALSE(EditorModule::studioCopyStays(false, true));
}
