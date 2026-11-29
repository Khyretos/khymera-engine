#include "khy/HeldKeys.h"

#include "khy/InputEvent.h"

namespace khy {

void HeldKeys::onEvent(const InputEvent& e) {
    switch (e.type) {
    case EventType::KeyDown:
    case EventType::KeyUp: {
        const int key = static_cast<int>(e.key);
        if (key > 0 && key < keyCount) m_down.set(static_cast<size_t>(key), e.type == EventType::KeyDown);
        break;
    }
    case EventType::WindowFocusLost: m_down.reset(); break; // the key-ups go to some other window
    default: break;
    }
}

} // namespace khy
