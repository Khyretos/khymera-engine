#include "kke/AccessKitBridge.h"

#include <utility>

#ifdef KKE_HAS_ACCESSKIT

#include "kke/Log.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <mutex>

#if defined(_WIN32)
#include <windows.h>
#endif
#include <accesskit.h>

#if (defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)) && !defined(__ANDROID__)
#define KKE_AK_UNIX 1
#elif defined(_WIN32)
#define KKE_AK_WINDOWS 1
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#define KKE_AK_MACOS 1
#endif
#endif

namespace kke::ui {

namespace {

constexpr uint64_t kLiveId = 2; // the live region under the root: announcements

accesskit_role akRole(AccessRole r) {
    switch (r) {
    case AccessRole::Window: return ACCESSKIT_ROLE_WINDOW;
    case AccessRole::Document: return ACCESSKIT_ROLE_DOCUMENT;
    case AccessRole::Dialog: return ACCESSKIT_ROLE_DIALOG;
    case AccessRole::Alert: return ACCESSKIT_ROLE_ALERT;
    case AccessRole::Group: return ACCESSKIT_ROLE_GROUP;
    case AccessRole::Label: return ACCESSKIT_ROLE_LABEL;
    case AccessRole::Heading: return ACCESSKIT_ROLE_HEADING;
    case AccessRole::Image: return ACCESSKIT_ROLE_IMAGE;
    case AccessRole::Button: return ACCESSKIT_ROLE_BUTTON;
    case AccessRole::Link: return ACCESSKIT_ROLE_LINK;
    case AccessRole::Tab: return ACCESSKIT_ROLE_TAB;
    case AccessRole::CheckBox: return ACCESSKIT_ROLE_CHECK_BOX;
    case AccessRole::RadioButton: return ACCESSKIT_ROLE_RADIO_BUTTON;
    case AccessRole::Slider: return ACCESSKIT_ROLE_SLIDER;
    case AccessRole::ComboBox: return ACCESSKIT_ROLE_COMBO_BOX;
    case AccessRole::TextInput: return ACCESSKIT_ROLE_TEXT_INPUT;
    case AccessRole::PasswordInput: return ACCESSKIT_ROLE_PASSWORD_INPUT;
    case AccessRole::MultilineTextInput: return ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
    case AccessRole::ProgressIndicator: return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
    }
    return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}

accesskit_node* akNode(const AccessNode& n) {
    accesskit_node* node = accesskit_node_new(akRole(n.role));
    if (n.role == AccessRole::Label) accesskit_node_set_value(node, n.name.c_str());
    else if (!n.name.empty()) accesskit_node_set_label(node, n.name.c_str());
    if (!n.value.empty()) accesskit_node_set_value(node, n.value.c_str());
    accesskit_node_set_bounds(node, accesskit_rect{ n.x, n.y, double(n.x) + n.width, double(n.y) + n.height });
    if (n.disabled) accesskit_node_set_disabled(node);
    if (n.checked >= 0) accesskit_node_set_toggled(node, n.checked ? ACCESSKIT_TOGGLED_TRUE : ACCESSKIT_TOGGLED_FALSE);
    if (n.level > 0) accesskit_node_set_level(node, static_cast<size_t>(n.level));
    if (n.hasNumber) {
        accesskit_node_set_numeric_value(node, n.number);
        accesskit_node_set_min_numeric_value(node, n.minimum);
        accesskit_node_set_max_numeric_value(node, n.maximum);
        if (n.step > 0) accesskit_node_set_numeric_value_step(node, n.step);
    }
    for (uint64_t c : n.children) accesskit_node_push_child(node, c);
    if (n.id == kRootId) accesskit_node_push_child(node, kLiveId);
    if (n.focusable) accesskit_node_add_action(node, ACCESSKIT_ACTION_FOCUS);
    if (!n.disabled) switch (n.role) {
        case AccessRole::Button:
        case AccessRole::Link:
        case AccessRole::Tab:
        case AccessRole::CheckBox:
        case AccessRole::RadioButton:
        case AccessRole::ComboBox: accesskit_node_add_action(node, ACCESSKIT_ACTION_CLICK); break;
        case AccessRole::Slider:
            accesskit_node_add_action(node, ACCESSKIT_ACTION_INCREMENT);
            accesskit_node_add_action(node, ACCESSKIT_ACTION_DECREMENT);
            accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_VALUE);
            break;
        case AccessRole::TextInput:
        case AccessRole::MultilineTextInput: accesskit_node_add_action(node, ACCESSKIT_ACTION_SET_VALUE); break;
        default: break;
        }
    return node;
}

accesskit_node* akLive(const std::string& text, bool assertive) {
    accesskit_node* node = accesskit_node_new(ACCESSKIT_ROLE_LABEL);
    accesskit_node_set_value(node, text.c_str());
    accesskit_node_set_live(node, assertive ? ACCESSKIT_LIVE_ASSERTIVE : ACCESSKIT_LIVE_POLITE);
    return node;
}

} // namespace

struct AccessKitBridge::State {
    std::mutex mutex;
    AccessTree tree;             // the latest published
    AccessTree sent;             // what the screen reader has
    std::string live;
    bool liveAssertive = false;
    std::vector<Action> actions;
    std::atomic<bool> active{ false };
    // An update being sent: built on the caller's thread before the adapter asks for it.
    std::vector<AccessNode> pendingNodes;
    uint64_t pendingFocus = kRootId;
    bool pendingLive = false;
#if defined(KKE_AK_UNIX)
    accesskit_unix_adapter* adapter = nullptr;
#elif defined(KKE_AK_WINDOWS)
    accesskit_windows_subclassing_adapter* adapter = nullptr;
#elif defined(KKE_AK_MACOS)
    accesskit_macos_subclassing_adapter* adapter = nullptr;
#endif
    bool started = false;

    // The whole tree, for a screen reader that has just come (any thread).
    static accesskit_tree_update* initial(void* userdata) {
        State* s = static_cast<State*>(userdata);
        std::lock_guard lock(s->mutex);
        s->active = true;
        accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(s->tree.nodes.size() + 1, s->tree.focus);
        accesskit_tree_info* info = accesskit_tree_info_new(kRootId);
        accesskit_tree_info_set_toolkit_name(info, "Kreative Kompas Engine");
        accesskit_tree_update_set_tree_info(update, info);
        // A screen reader that is already running asks for the tree before the
        // first publish(): then there is no root yet, the live region would hang
        // under nothing and AccessKit aborts. An empty window root holds it.
        if (s->tree.nodes.empty()) {
            AccessNode root;
            root.id = kRootId;
            root.role = AccessRole::Window;
            s->tree.nodes.push_back(std::move(root));
            s->tree.focus = kRootId;
        }
        for (const AccessNode& n : s->tree.nodes) accesskit_tree_update_push_node(update, n.id, akNode(n));
        accesskit_tree_update_push_node(update, kLiveId, akLive(s->live, s->liveAssertive));
        s->sent = s->tree;
        return update;
    }
    // The changes prepared by publish() / announce().
    static accesskit_tree_update* changes(void* userdata) {
        State* s = static_cast<State*>(userdata);
        accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(s->pendingNodes.size() + 1, s->pendingFocus);
        for (const AccessNode& n : s->pendingNodes) accesskit_tree_update_push_node(update, n.id, akNode(n));
        if (s->pendingLive) accesskit_tree_update_push_node(update, kLiveId, akLive(s->live, s->liveAssertive));
        return update;
    }
    static void deactivated(void* userdata) { static_cast<State*>(userdata)->active = false; }
    static void action(accesskit_action_request* request, void* userdata) {
        State* s = static_cast<State*>(userdata);
        Action a;
        a.target = request->target_node;
        bool known = true;
        switch (request->action) {
        case ACCESSKIT_ACTION_FOCUS: a.kind = Action::Focus; break;
        case ACCESSKIT_ACTION_CLICK: a.kind = Action::Click; break;
        case ACCESSKIT_ACTION_INCREMENT: a.kind = Action::Increment; break;
        case ACCESSKIT_ACTION_DECREMENT: a.kind = Action::Decrement; break;
        case ACCESSKIT_ACTION_SET_VALUE:
            a.kind = Action::SetValue;
            if (request->data.has_value && request->data.value.tag == ACCESSKIT_ACTION_DATA_VALUE && request->data.value.value)
                a.text = request->data.value.value;
            else if (request->data.has_value && request->data.value.tag == ACCESSKIT_ACTION_DATA_NUMERIC_VALUE) {
                a.number = request->data.value.numeric_value;
                a.hasNumber = true;
            } else
                known = false;
            break;
        default: known = false; break;
        }
        accesskit_action_request_free(request);
        if (!known) return;
        std::lock_guard lock(s->mutex);
        s->actions.push_back(std::move(a));
    }

    // Hands the prepared update to the adapter (the caller holds no lock: the adapter calls back).
    void send() {
#if defined(KKE_AK_UNIX)
        accesskit_unix_adapter_update_if_active(adapter, &State::changes, this);
#elif defined(KKE_AK_WINDOWS)
        if (accesskit_windows_queued_events* events = accesskit_windows_subclassing_adapter_update_if_active(adapter, &State::changes, this))
            accesskit_windows_queued_events_raise(events);
#elif defined(KKE_AK_MACOS)
        if (accesskit_macos_queued_events* events = accesskit_macos_subclassing_adapter_update_if_active(adapter, &State::changes, this))
            accesskit_macos_queued_events_raise(events);
#endif
    }
};

AccessKitBridge::AccessKitBridge() : m_state(std::make_unique<State>()) {}
AccessKitBridge::~AccessKitBridge() { stop(); }

bool AccessKitBridge::available() {
#if defined(KKE_AK_UNIX) || defined(KKE_AK_WINDOWS) || defined(KKE_AK_MACOS)
    return true;
#else
    return false;
#endif
}

bool AccessKitBridge::start(SDL_Window* window) {
    State& s = *m_state;
    if (s.started || !window) return s.started;
#if defined(KKE_AK_UNIX)
    s.adapter = accesskit_unix_adapter_new(&State::initial, &s, &State::action, &s, &State::deactivated, &s);
#elif defined(KKE_AK_WINDOWS)
    HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (hwnd) s.adapter = accesskit_windows_subclassing_adapter_new(hwnd, &State::initial, &s, &State::action, &s);
#elif defined(KKE_AK_MACOS)
    void* nswindow = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    if (nswindow) s.adapter = accesskit_macos_subclassing_adapter_for_window(nswindow, &State::initial, &s, &State::action, &s);
#endif
#if defined(KKE_AK_UNIX) || defined(KKE_AK_WINDOWS) || defined(KKE_AK_MACOS)
    s.started = s.adapter != nullptr;
#endif
    if (s.started) {
        windowChanged(window);
        // A window that already has the keyboard sends no "focus gained" later,
        // and a screen reader stays silent for a window it thinks is in the
        // background: say now whether it has the focus.
        windowFocus((SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0);
        log::get("UI")->info("screen reader bridge (AccessKit) ready");
    } else
        log::get("UI")->warn("screen reader bridge (AccessKit) could not attach to the window");
    return s.started;
}

void AccessKitBridge::stop() {
    State& s = *m_state;
    if (!s.started) return;
#if defined(KKE_AK_UNIX)
    accesskit_unix_adapter_free(s.adapter);
#elif defined(KKE_AK_WINDOWS)
    accesskit_windows_subclassing_adapter_free(s.adapter);
#elif defined(KKE_AK_MACOS)
    accesskit_macos_subclassing_adapter_free(s.adapter);
#endif
#if defined(KKE_AK_UNIX) || defined(KKE_AK_WINDOWS) || defined(KKE_AK_MACOS)
    s.adapter = nullptr;
#endif
    s.started = false;
    s.active = false;
}

bool AccessKitBridge::started() const { return m_state->started; }
bool AccessKitBridge::active() const { return m_state->started && m_state->active; }

void AccessKitBridge::publish(const AccessTree& tree) {
    State& s = *m_state;
    {
        std::lock_guard lock(s.mutex);
        s.tree = tree;
        if (!s.started || !s.active) return;
        s.pendingNodes.clear();
        for (const AccessNode* n : changedNodes(s.sent, tree)) s.pendingNodes.push_back(*n);
        if (s.pendingNodes.empty() && tree.focus == s.sent.focus) return;
        s.pendingFocus = tree.focus;
        s.pendingLive = false;
        s.sent = tree;
    }
    s.send();
}

void AccessKitBridge::announce(const std::string& text, bool interrupt) {
    State& s = *m_state;
    {
        std::lock_guard lock(s.mutex);
        // The same words twice would not be a change: a space makes it one.
        s.live = (text == s.live) ? text + " " : text;
        s.liveAssertive = interrupt;
        if (!s.started || !s.active) return;
        s.pendingNodes.clear();
        s.pendingFocus = s.sent.focus;
        s.pendingLive = true;
    }
    s.send();
}

void AccessKitBridge::windowChanged(SDL_Window* window) {
#if defined(KKE_AK_UNIX)
    State& s = *m_state;
    if (!s.started || !window) return;
    int x = 0, y = 0, w = 0, h = 0, top = 0, left = 0, bottom = 0, right = 0;
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
    accesskit_unix_adapter_set_root_window_bounds(s.adapter, accesskit_rect{ double(x - left), double(y - top), double(x + w + right), double(y + h + bottom) },
                                                  accesskit_rect{ double(x), double(y), double(x + w), double(y + h) });
#else
    (void)window; // the subclassing adapters follow the window themselves
#endif
}

void AccessKitBridge::windowFocus(bool focused) {
    if (m_state->started) log::get("UI")->info("screen reader bridge: window {}", focused ? "has the focus" : "lost the focus");
#if defined(KKE_AK_UNIX)
    if (m_state->started) accesskit_unix_adapter_update_window_focus_state(m_state->adapter, focused);
#elif defined(KKE_AK_MACOS)
    if (m_state->started)
        if (accesskit_macos_queued_events* events = accesskit_macos_subclassing_adapter_update_view_focus_state(m_state->adapter, focused))
            accesskit_macos_queued_events_raise(events);
#else
    (void)focused;
#endif
}

std::vector<AccessKitBridge::Action> AccessKitBridge::takeActions() {
    std::lock_guard lock(m_state->mutex);
    return std::exchange(m_state->actions, {});
}

} // namespace kke::ui

#elif !defined(__ANDROID__) // no AccessKit in this build (Android has its own: AndroidAccess.cpp)

namespace kke::ui {

struct AccessKitBridge::State {};
AccessKitBridge::AccessKitBridge() = default;
AccessKitBridge::~AccessKitBridge() = default;
bool AccessKitBridge::available() { return false; }
bool AccessKitBridge::start(SDL_Window*) { return false; }
void AccessKitBridge::stop() {}
bool AccessKitBridge::started() const { return false; }
bool AccessKitBridge::active() const { return false; }
void AccessKitBridge::publish(const AccessTree&) {}
void AccessKitBridge::announce(const std::string&, bool) {}
void AccessKitBridge::windowChanged(SDL_Window*) {}
void AccessKitBridge::windowFocus(bool) {}
std::vector<AccessKitBridge::Action> AccessKitBridge::takeActions() { return {}; }

} // namespace kke::ui

#endif
