#pragma once

#include "khy/Module.h"
#include "khy/ui/Page.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class SettingsModule;
struct InputSource;
class UiModule;
}

namespace khy_demo {

// The UI showcase: seven screens (main menu, settings, input, inventory, HUD,
// dialogue/chat, loading) plus a nav bar, each a plain .rml/.rcss file
// in demos/rmlui_demo/ui/ shown through a khy::ui::Page: the page reads values
// this class sets (sync*) and calls handlers it registers.
// The documents hold all the layout and styling — this class only owns
// data and reacts to events, which is the split a game built on the
// engine should copy: artists and modders edit RML/RCSS (F5 reloads
// styles live), programmers own the model.
//
// What each screen demonstrates is listed at the top of its .rml file's
// <style> block and in docs/HISTORY.md "The demo suite".
class ShowcaseModule : public khy::Module {
public:
    const char* name() const override { return "UiShowcase"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;

    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;

    // --- Data-model types (public so RmlUi's member pointers can reach them)
    struct Item {
        std::string icon, name, rarity, category, equipType, description;
        int count = 0, power = 0, armor = 0, value = 0;
        float weight = 0.0f;
        std::string slotLabel, slotType; // equipment slots only
        bool empty() const { return icon.empty(); }
    };
    struct Ability { std::string icon, name; float cooldown = 0.0f, maxCooldown = 1.0f; float manaCost = 0.0f; };
    struct Blip { std::string kind; float x = 50.0f, y = 50.0f, vx = 0.0f, vy = 0.0f; };
    struct Quest { std::string title, step; bool done = false; };
    struct Toast { std::string text, kind; float ttl = 4.0f; };
    struct Damage { int amount = 0; float x = 50.0f, y = 45.0f, ttl = 1.1f; bool crit = false; };
    struct Choice { std::string text; int next = -1; bool leave = false; };
    struct ChatMessage { std::string who, text, color; bool system = false; };
    // A row of the simple key list in Settings: the action, then its key
    // and its controller button as prompt glyphs (RML).
    struct KeyRow { std::string id, label, key, pad; bool waitKey = false, waitPad = false; };

private:
    void setScreen(const std::string& screen);

    void buildNavModel();
    void buildMenuModel();
    void buildSettingsModel();
    void buildInventoryModel();
    void buildHudModel();
    void buildDialogModel();
    void buildLoadingModel();

    void updateHud(float dt);
    void updateDialog(float dt);
    void updateLoading(float dt);
    void updateInventoryToast(float dt);

    // Each screen's values, pushed to its page (a value that did not change costs nothing).
    void syncNav();
    void syncMenu();
    void syncSettings();
    void syncInventory();
    void syncHud();
    void syncDialog();
    void syncLoading();

    // Inventory helpers. Slot ids are "b<N>" (bag) or "e<N>" (equipment).
    Item* slotById(const std::string& id);
    void moveItem(const std::string& from, const std::string& to);
    void useItem(const std::string& id); // drink or eat a consumable (double-click, pad X, U)
    void recomputeWeight();
    void showInventoryToast(const std::string& text);

    // HUD helpers
    void castAbility(int index);
    void takeHit();
    void addToast(const std::string& text, const std::string& kind);

    // Dialogue helpers
    void startDialogNode(int node);
    void chooseDialog(int index);
    void finishTyping();
    void sendChat();

    // Settings helpers

    khy::Application* m_app = nullptr;
    khy::UiModule* m_ui = nullptr;
    khy::SettingsModule* m_settings = nullptr;
    std::map<std::string, std::unique_ptr<khy::ui::Page>> m_pages; // the screens but "input" (InputScreen owns it)
    std::unique_ptr<khy::ui::Page> m_nav;
    std::string m_screen = "menu";
    std::string m_lastUiScaleShown;

    // nav/menu
    float m_uiScaleShown = 1.0f;
    int m_width = 0, m_height = 0;
    std::string m_version = "0.3-showcase";
    int m_fps = 0;
    float m_fpsAccum = 0.0f;
    int m_fpsFrames = 0;
    bool m_showCredits = false, m_showQuit = false;

    // settings
    std::string m_settingsPath;
    // the simple key list (Settings > Controls); the Input screen is the
    // advanced editor
    void refreshKeyRows();
    void startKeyCapture(int row, bool pad);
    void finishKeyCapture(const khy::InputSource* source);
    void keyCaptureEvent(const khy::InputEvent& event);
    std::vector<KeyRow> m_keyRows;
    std::string m_keyCapture; // the action waiting for a key or button
    bool m_keyCapturePad = false;
    bool m_keyCaptureArmed = false; // from the frame after the press that picked the row
    std::string m_keyStatus;

    // inventory
    std::vector<Item> m_bag, m_equipment;
    std::vector<std::string> m_filters{ "All", "Weapon", "Armor", "Consumable", "Material" };
    std::string m_filter = "All", m_selected, m_hovered; // m_hovered: under the mouse or the focus
    Item m_detail;
    float m_weight = 0.0f, m_maxWeight = 80.0f;
    int m_gold = 1250;
    std::string m_invToast;
    float m_invToastTtl = 0.0f;

    // HUD
    float m_hp = 82.0f, m_ghostHp = 82.0f, m_mp = 60.0f, m_sp = 100.0f, m_xp = 340.0f;
    int m_maxHp = 120, m_maxMp = 80, m_xpNext = 500, m_level = 7;
    std::string m_playerName = "Aria";
    std::vector<Ability> m_abilities;
    std::vector<Blip> m_blips;
    std::vector<Quest> m_quests;
    std::vector<Toast> m_toasts;
    std::vector<Damage> m_damage;
    std::string m_heading = "N";
    bool m_hitFlash = false;
    float m_hitFlashTtl = 0.0f, m_nextAutoHit = 4.0f, m_ghostDelay = 0.0f;
    float m_hudTime = 0.0f;
    uint32_t m_rng = 12345;
    float random01();

    // dialogue / chat
    struct DialogNode { std::string speaker, role, portrait, text; std::vector<Choice> choices; };
    std::vector<DialogNode> m_nodes;
    int m_node = 0;
    std::string m_speaker, m_role, m_portrait, m_fullText, m_shownText;
    std::vector<Choice> m_choices;
    bool m_typing = false;
    float m_typeClock = 0.0f;
    size_t m_typedBytes = 0;
    std::vector<ChatMessage> m_messages;
    std::string m_draft;
    float m_npcReplyTimer = -1.0f;

    // loading
    std::string m_area = "The Hollow Keep", m_stage, m_tip;
    float m_progress = 0.0f, m_tipTimer = 0.0f;
    int m_stepIndex = 0, m_tipIndex = 0;
    std::vector<std::string> m_steps{ "Reading world manifest", "Streaming terrain chunks", "Loading Synty props",
                                      "Compiling shaders", "Baking physics islands", "Spawning NPCs" };
    std::vector<std::string> m_tips;
};

} // namespace khy_demo
