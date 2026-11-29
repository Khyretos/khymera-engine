#!/usr/bin/env python3
"""Moves the usual game event code from SDL_Event to khy::InputEvent (task 225).

    python3 tools/input/migrate_sdl_events.py [--dry] [FILE...]

Rewrites onEvent(const SDL_Event&) handlers that only use the plain cases (mouse button, key, Esc, wheel, the
ImGui "does it want the mouse" check) and drops an SDL include nothing in the file needs any more. A handler with
anything else (finger events, gamepad devices, SDL calls) is left as it is, and the build says which: do those by hand.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PAIRS = [
    (r"\bSDL_EVENT_MOUSE_BUTTON_DOWN\b", "khy::EventType::MouseDown"),
    (r"\bSDL_EVENT_MOUSE_BUTTON_UP\b", "khy::EventType::MouseUp"),
    (r"\bSDL_EVENT_MOUSE_WHEEL\b", "khy::EventType::MouseWheel"),
    (r"\bSDL_EVENT_KEY_DOWN\b", "khy::EventType::KeyDown"),
    (r"\bSDL_EVENT_KEY_UP\b", "khy::EventType::KeyUp"),
    (r"\bSDL_EVENT_GAMEPAD_BUTTON_DOWN\b", "khy::EventType::PadButtonDown"),
    (r"\bSDL_EVENT_GAMEPAD_BUTTON_UP\b", "khy::EventType::PadButtonUp"),
    (r"\b(\w+)\.button\.button == SDL_BUTTON_LEFT\b", r"\1.button == khy::MouseButton::Left"),
    (r"\b(\w+)\.button\.button == SDL_BUTTON_RIGHT\b", r"\1.button == khy::MouseButton::Right"),
    (r"\b(\w+)\.button\.button == SDL_BUTTON_MIDDLE\b", r"\1.button == khy::MouseButton::Middle"),
    (r"\b(\w+)\.key\.repeat\b", r"\1.repeat"),
    (r"\b(\w+)\.key\.key == SDLK_ESCAPE\b", r"\1.key == khy::Key::Escape"),
    (r"\b(\w+)\.key\.scancode == SDL_SCANCODE_ESCAPE\b", r"\1.key == khy::Key::Escape"),
    (r"\b(\w+)\.wheel\.y\b", r"\1.dy"),
    (r"\b(\w+)\.motion\.xrel\b", r"\1.dx"),
    (r"\b(\w+)\.motion\.yrel\b", r"\1.dy"),
    (r"\bImGui::GetIO\(\)\.WantCaptureMouse\b", "m_app->toolsCaptureMouse()"),
    (r"\bonEvent\(const SDL_Event& (\w+)\)", r"onInput(const khy::InputEvent& \1)"),
    (r"\bvoid (\w+)::onEvent\(const SDL_Event&", r"void \1::onInput(const khy::InputEvent&"),
]


def rewrite(path, text):
    if "onEvent(const SDL_Event" not in text and not path.endswith(".h"):
        return text, 0
    n = 0
    for pat, rep in PAIRS:
        text, k = re.subn(pat, rep, text)
        n += k
    return text, n


def drop_unused_includes(text):
    body = re.sub(r"#include [<\"](SDL3/SDL\.h|imgui\.h)[>\"][^\n]*\n", "", text)
    out = text
    if not re.search(r"\bSDL_|\bSDLK_|\bSDL[A-Z]\w*\b", body):
        out = re.sub(r"#include <SDL3/SDL\.h>[^\n]*\n", "", out)
    if not re.search(r"\bImGui|\bIm[A-Z]\w+", body):
        out = re.sub(r"#include <imgui\.h>[^\n]*\n", "", out)
    return out


LEFTOVER = re.compile(r"SDL_EVENT_|SDLK_|SDL_KMOD|\.gbutton\b|\.gaxis\b|\.gdevice\b|\.tfinger\b|\.key\.(key|scancode|mod|which)\b|\.button\.(which|x|y|clicks)\b|\.motion\.(x|y)\b|\.text\.text\b|SDL_Event")


def convert(path):
    """New text for one file, or None when it is not a plain case (left for a hand edit)."""
    text = open(path, encoding="utf-8", errors="surrogateescape").read()
    if "onEvent(const SDL_Event" not in text:
        return None
    new, n = rewrite(path, text)
    if n == 0 or LEFTOVER.search(new):
        return None
    return drop_unused_includes(new)


def main(argv):
    dry = "--dry" in argv
    files = [a for a in argv if not a.startswith("--")]
    if not files:
        for top in ("games", "demos"):
            for base, _, names in os.walk(os.path.join(ROOT, top)):
                files += [os.path.join(base, n) for n in names if n.endswith(".cpp")]
    changed = 0
    for path in sorted(files):
        new = convert(path)
        if new is None:
            continue
        changed += 1
        if dry:
            print("would change", os.path.relpath(path, ROOT))
            continue
        open(path, "w", encoding="utf-8", errors="surrogateescape").write(new)
        header = os.path.splitext(path)[0] + ".h"
        if os.path.exists(header):
            h = open(header, encoding="utf-8", errors="surrogateescape").read()
            h2 = re.sub(r"void onEvent\(const SDL_Event& (\w+)\) override;", r"void onInput(const khy::InputEvent& \1) override;", h)
            if h2 != h:
                open(header, "w", encoding="utf-8", errors="surrogateescape").write(h2)
    print("migrate_sdl_events: %d files changed%s" % (changed, " (dry run)" if dry else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
