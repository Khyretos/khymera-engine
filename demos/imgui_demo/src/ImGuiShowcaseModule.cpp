#include "ImGuiShowcaseModule.h"

#include "khy/ui/Panel.h"
#include "khy/ui/Tools.h"

namespace khy_demo {

void ImGuiShowcaseModule::renderUi() {
    namespace ui = khy::ui;
    // A small orientation panel: the big widget catalogue below is dense, and without any
    // context a viewer might not realize that big window *is* the showcase, not something to dismiss.
    if (ui::Panel::begin("Tool UI Showcase", nullptr, { 10, 200 }, { 320, 100 }))
        ui::Panel::wrapped("The big window elsewhere on screen is the tool UI's own widget catalogue "
                           "(khy::ui::tools::showWidgetCatalogue()): every widget type the developer panels have, in one place.");
    ui::Panel::end();
    ui::tools::showWidgetCatalogue();
}

} // namespace khy_demo
