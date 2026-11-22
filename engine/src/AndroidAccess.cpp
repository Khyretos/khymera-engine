// kke::ui::AccessKitBridge on Android (docs/ACCESSIBILITY.md "Android"):
// the game UI's tree for TalkBack. AccessKit's Android adapter wants a
// View of its own; ours is SDL's surface, so the Java side
// (build-setup/android/java/.../KkeAccessibility.java) shows the tree as virtual views
// of it. This keeps the tree as text for it to read, queues what TalkBack
// asks for (done on the game's thread, takeActions), and the lines it
// should say (announcements, captions).
#include "kke/AccessKitBridge.h"
#include <SDL3/SDL.h>

#if defined(__ANDROID__) && !defined(KKE_HAS_ACCESSKIT)

#include <jni.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace kke::ui {

namespace {

// One per process: the Java side reaches it through static natives.
struct Shared {
    std::mutex mutex;
    std::string tree;    // "version\n" + one line per node (KkeAccessibility.refresh)
    uint64_t version = 0;
    std::vector<AccessKitBridge::Action> actions;
    std::deque<std::string> said;
    std::atomic<bool> active{ false };
    bool started = false;
};

Shared& shared() {
    static Shared s;
    return s;
}

// A field for the tab-separated line: no tabs or line breaks inside.
std::string clean(const std::string& s) {
    std::string out = s;
    for (char& c : out)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return out;
}

std::string number(double v) {
    if (!std::isfinite(v)) return "0";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
}

// The tree as KkeAccessibility reads it, one node per line:
// id, role, flags (1 focusable, 2 disabled, 4 has a number, 8 focused),
// checked (-1 none), x, y, width, height, number, minimum, maximum,
// children (comma separated), name, value.
std::string androidTreeText(const AccessTree& tree, uint64_t version) {
    std::string out = std::to_string(version) + "\n";
    for (const AccessNode& n : tree.nodes) {
        const int flags = (n.focusable ? 1 : 0) | (n.disabled ? 2 : 0) | (n.hasNumber ? 4 : 0) | (tree.focus == n.id ? 8 : 0);
        std::string children;
        for (uint64_t c : n.children) {
            if (!children.empty()) children += ',';
            children += std::to_string(c);
        }
        out += std::to_string(n.id) + '\t' + std::to_string(int(n.role)) + '\t' + std::to_string(flags) + '\t' + std::to_string(n.checked) +
               '\t' + number(n.x) + '\t' + number(n.y) + '\t' + number(n.width) + '\t' + number(n.height) + '\t' + number(n.number) + '\t' +
               number(n.minimum) + '\t' + number(n.maximum) + '\t' + children + '\t' + clean(n.name) + '\t' + clean(n.value) + '\n';
    }
    return out;
}

} // namespace

struct AccessKitBridge::State {
    AccessTree last;
};

AccessKitBridge::AccessKitBridge() : m_state(std::make_unique<State>()) {}
AccessKitBridge::~AccessKitBridge() { stop(); }

bool AccessKitBridge::available() { return true; }

bool AccessKitBridge::start(SDL_Window*) {
    std::lock_guard lock(shared().mutex);
    shared().started = true;
    return true;
}

void AccessKitBridge::stop() {
    Shared& s = shared();
    std::lock_guard lock(s.mutex);
    s.started = false;
    s.tree.clear();
    s.actions.clear();
    s.said.clear();
}

bool AccessKitBridge::started() const {
    std::lock_guard lock(shared().mutex);
    return shared().started;
}

bool AccessKitBridge::active() const { return started() && shared().active.load(); }

void AccessKitBridge::publish(const AccessTree& tree) {
    if (tree.nodes == m_state->last.nodes && tree.focus == m_state->last.focus) return; // TalkBack only hears of changes
    m_state->last = tree;
    Shared& s = shared();
    std::lock_guard lock(s.mutex);
    if (!s.started) return;
    s.tree = androidTreeText(tree, ++s.version);
}

void AccessKitBridge::announce(const std::string& text, bool interrupt) {
    Shared& s = shared();
    std::lock_guard lock(s.mutex);
    if (interrupt) s.said.clear();
    if (s.said.size() < 32) s.said.push_back(text);
}

void AccessKitBridge::windowChanged(SDL_Window*) {}
void AccessKitBridge::windowFocus(bool) {}

std::vector<AccessKitBridge::Action> AccessKitBridge::takeActions() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().actions, {});
}

} // namespace kke::ui

namespace {

jstring utf8(JNIEnv* env, const std::string& s) {
    // NewStringUTF wants modified UTF-8; a byte array through String(bytes, "UTF-8") takes anything.
    jbyteArray bytes = env->NewByteArray(jsize(s.size()));
    env->SetByteArrayRegion(bytes, 0, jsize(s.size()), reinterpret_cast<const jbyte*>(s.data()));
    jclass stringClass = env->FindClass("java/lang/String");
    jmethodID ctor = env->GetMethodID(stringClass, "<init>", "([BLjava/lang/String;)V");
    jstring charset = env->NewStringUTF("UTF-8");
    auto out = static_cast<jstring>(env->NewObject(stringClass, ctor, bytes, charset));
    env->DeleteLocalRef(charset);
    env->DeleteLocalRef(stringClass);
    env->DeleteLocalRef(bytes);
    return out;
}

} // namespace

extern "C" {

JNIEXPORT jstring JNICALL Java_com_kreativekompas_kke_KkeAccessibility_nativeTree(JNIEnv* env, jclass) {
    std::string tree;
    {
        std::lock_guard lock(kke::ui::shared().mutex);
        if (!kke::ui::shared().started || kke::ui::shared().tree.empty()) return nullptr;
        tree = kke::ui::shared().tree;
    }
    return utf8(env, tree);
}

JNIEXPORT void JNICALL Java_com_kreativekompas_kke_KkeAccessibility_nativeAction(JNIEnv* env, jclass, jlong id, jint kind, jdouble value,
                                                                                 jstring text) {
    using Action = kke::ui::AccessKitBridge::Action;
    if (kind < Action::Focus || kind > Action::SetValue) return;
    Action a;
    a.kind = static_cast<Action::Kind>(kind);
    a.target = static_cast<uint64_t>(id);
    if (a.kind == Action::SetValue) {
        if (text) {
            const char* chars = env->GetStringUTFChars(text, nullptr);
            a.text = chars ? chars : "";
            if (chars) env->ReleaseStringUTFChars(text, chars);
        } else if (std::isfinite(value)) {
            a.number = value;
            a.hasNumber = true;
        }
    }
    std::lock_guard lock(kke::ui::shared().mutex);
    if (kke::ui::shared().actions.size() < 64) kke::ui::shared().actions.push_back(std::move(a));
}

JNIEXPORT void JNICALL Java_com_kreativekompas_kke_KkeAccessibility_nativeSetActive(JNIEnv*, jclass, jboolean active) {
    kke::ui::shared().active = active != JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_com_kreativekompas_kke_KkeAccessibility_nativeTakeAnnouncement(JNIEnv* env, jclass) {
    std::string line;
    {
        std::lock_guard lock(kke::ui::shared().mutex);
        if (kke::ui::shared().said.empty()) return nullptr;
        line = std::move(kke::ui::shared().said.front());
        kke::ui::shared().said.pop_front();
    }
    return utf8(env, line);
}

} // extern "C"

#endif
