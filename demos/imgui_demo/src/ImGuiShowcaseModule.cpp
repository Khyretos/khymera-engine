#include "ImGuiShowcaseModule.h"

#include "kke/ui/Panel.h"
#include "kke/ui/Tools.h"

namespace kke_demo {

void ImGuiShowcaseModule::renderUi() {
    namespace ui = kke::ui;
    // A small orientation panel: the big widget catalogue below is dense, and without any
    // context a viewer might not realize that big window *is* the showcase, not something to dismiss.
    if (ui::Panel::begin("Tool UI Showcase", nullptr, { 10, 200 }, { 320, 100 }))
        ui::Panel::wrapped("The big window elsewhere on screen is the tool UI's own widget catalogue "
                           "(kke::ui::tools::showWidgetCatalogue()): every widget type the developer panels have, in one place.");
    ui::Panel::end();
    ui::tools::showWidgetCatalogue();
}

} // namespace kke_demo
