#!/usr/bin/env python3
"""Rewrites ImGui calls in a file to the engine's tool UI, khy/Gui.h (task 221).

    python3 tools/gui/port_imgui.py FILE...

For a branch that still calls ImGui directly (it was started before the move): run this on its changed
files, build, and fix the few lines it leaves (the compiler names them). What it does:
ImGui::SliderFloat( -> gui::sliderFloat(  (small first letter, no "Get", ID -> Id)
ImGuiWindowFlags_NoTitleBar -> gui::WindowFlags::NoTitleBar, ImGuiCol_Text -> gui::StyleColor::Text,
ImGuiKey_S -> khy::Key::S, ImGuiMouseButton_Left -> khy::MouseButton::Left, ImGuiMod_Ctrl -> gui::Mod::Ctrl
ImVec2 -> glm::vec2, ImU32 -> uint32_t, ImDrawList* dl -> gui::DrawList dl (dl->AddLine( -> dl.addLine()
ImGui::GetIO().MousePos -> gui::mousePos(), ImGui::GetStyle().ItemSpacing -> gui::style().itemSpacing
ImGuizmo:: -> gui::gizmo::, the include lines -> #include "khy/Gui.h"
Left by hand: docking internals (use gui::dock), drag payloads (gui::acceptDragDropPayload), shortcuts
(gui::shortcut(Key, mods)), text box hooks (gui::TextEdit). It is idempotent.
"""
import re, sys

FLAG_GROUPS = ['WindowFlags', 'ChildFlags', 'InputTextFlags', 'TreeNodeFlags', 'PopupFlags', 'SelectableFlags', 'ComboFlags',
               'TabBarFlags', 'TabItemFlags', 'FocusedFlags', 'HoveredFlags', 'DockNodeFlags', 'DragDropFlags', 'InputFlags',
               'ButtonFlags', 'ColorEditFlags', 'SliderFlags', 'Cond', 'TableFlags', 'TableColumnFlags', 'TableRowFlags',
               'TableBgTarget']
INT_TYPES = FLAG_GROUPS + ['Col', 'StyleVar', 'MouseCursor', 'Dir', 'MouseButton', 'KeyChord']
SPECIAL = {
    'GetWindowDrawList': 'windowDrawList', 'GetForegroundDrawList': 'foregroundDrawList', 'GetBackgroundDrawList': 'backgroundDrawList',
    'ColorConvertU32ToFloat4': 'toVec4', 'ColorConvertFloat4ToU32': 'toU32', 'ColorConvertHSVtoRGB': 'hsvToRgb',
    'FindRenderedTextEnd': 'renderedTextEnd', 'SaveIniSettingsToMemory': 'saveIniSettings', 'LoadIniSettingsFromMemory': 'loadIniSettings',
    'GetCurrentContext': None, 'GetIO': None, 'GetDragDropPayload': None, 'Shortcut': None,
}
IO_FIELDS = {'MousePos': 'mousePos', 'MouseDelta': 'mouseDelta', 'MouseWheel': 'mouseWheel', 'DisplaySize': 'displaySize',
             'DisplayFramebufferScale': 'displayFramebufferScale', 'DeltaTime': 'deltaTime', 'Framerate': 'framerate',
             'KeyCtrl': 'keyCtrl', 'KeyShift': 'keyShift', 'KeyAlt': 'keyAlt', 'WantCaptureMouse': 'wantCaptureMouse',
             'WantTextInput': 'wantTextInput'}
STYLE_FIELDS = ['WindowPadding', 'FramePadding', 'ItemSpacing', 'ItemInnerSpacing', 'CellPadding', 'WindowTitleAlign', 'WindowRounding',
                'WindowBorderSize', 'ChildRounding', 'ChildBorderSize', 'PopupRounding', 'PopupBorderSize', 'FrameRounding',
                'FrameBorderSize', 'IndentSpacing', 'ScrollbarSize', 'ScrollbarRounding', 'GrabMinSize', 'GrabRounding', 'TabRounding',
                'TabBorderSize', 'FontSizeBase', 'Colors']
VP_FIELDS = {'WorkPos': 'workPos', 'WorkSize': 'workSize', 'Pos': 'pos', 'Size': 'size', 'ID': 'id'}
DL_METHODS = ['AddLine', 'AddRect', 'AddRectFilled', 'AddQuad', 'AddQuadFilled', 'AddTriangle', 'AddTriangleFilled', 'AddCircle',
              'AddCircleFilled', 'AddText', 'AddPolyline', 'AddConvexPolyFilled', 'AddConcavePolyFilled', 'AddBezierCubic',
              'AddBezierQuadratic', 'AddImage', 'AddLineH', 'AddLineV', 'PathLineTo', 'PathFillConvex', 'PushClipRect',
              'PushClipRectFullScreen', 'PopClipRect', 'ChannelsSplit', 'ChannelsSetCurrent', 'ChannelsMerge']
KEYS = {'Enter': 'Return', 'GraveAccent': 'Grave', 'RightArrow': 'Right', 'LeftArrow': 'Left', 'DownArrow': 'Down', 'UpArrow': 'Up',
        'Equal': 'Equals'}
GIZMO = {'BeginFrame': 'beginFrame', 'SetDrawlist': 'setDrawList', 'SetRect': 'setRect', 'SetOrthographic': 'setOrthographic',
         'SetGizmoSizeClipSpace': 'setSize', 'Manipulate': 'manipulate', 'IsUsing': 'isUsing', 'IsOver': 'isOver', 'PushID': 'pushId',
         'PopID': 'popId', 'TRANSLATE': 'Translate', 'ROTATE': 'Rotate', 'ROTATE_Y': 'RotateY', 'SCALE': 'Scale',
         'LOCAL': 'Space::Local', 'WORLD': 'Space::World', 'MODE': 'Space'}


def lower_first(name):
    if name.startswith('Get') and len(name) > 3 and name[3].isupper():
        name = name[3:]
    name = re.sub(r'ID(?=$|[A-Z])', 'Id', name)
    return name[0].lower() + name[1:]


def convert(src):
    s = src
    # includes
    first = [True]

    def inc(m):
        if first[0]:
            first[0] = False
            return '#include "khy/Gui.h"'
        return None

    lines = []
    for line in s.split('\n'):
        if re.match(r'\s*#\s*include\s*[<"](imgui\.h|imgui_internal\.h|ImGuizmo\.h)[>"]', line):
            r = inc(None)
            if r: lines.append(r)
            continue
        if re.match(r'\s*//\s*imgui\.h first', line):
            continue
        lines.append(line)
    s = '\n'.join(lines)

    # IO
    s = re.sub(r'ImGui::GetIO\(\)\.(\w+)', lambda m: f'gui::{IO_FIELDS[m.group(1)]}()' if m.group(1) in IO_FIELDS else m.group(0), s)
    for var in re.findall(r'(?:const\s+)?ImGuiIO\s*&\s*(\w+)\s*=\s*ImGui::GetIO\(\);', s):
        s = re.sub(r'\b' + var + r'\.(\w+)\b', lambda m: f'gui::{IO_FIELDS[m.group(1)]}()' if m.group(1) in IO_FIELDS else m.group(0), s)
    s = re.sub(r'[ \t]*(?:const\s+)?ImGuiIO\s*&\s*\w+\s*=\s*ImGui::GetIO\(\);[ \t]*\n', '', s)
    s = re.sub(r'ImGui::GetCurrentContext\(\)\s*!=\s*nullptr', 'gui::hasContext()', s)
    s = re.sub(r'ImGui::GetCurrentContext\(\)(?!\s*->)', 'gui::hasContext()', s)

    # style
    sf = '|'.join(STYLE_FIELDS)
    s = re.sub(r'(?:const\s+)?ImGuiStyle\s*&\s*(\w+)\s*=\s*ImGui::GetStyle\(\);', r'const gui::Style& \1 = gui::style();', s)
    for var in re.findall(r'const gui::Style& (\w+) = gui::style\(\);', s):
        s = re.sub(r'\b' + var + r'\.(' + sf + r')\b', lambda m: var + '.' + m.group(1)[0].lower() + m.group(1)[1:], s)
    s = re.sub(r'ImGui::GetStyle\(\)\.(' + sf + r')\b', lambda m: 'gui::style().' + m.group(1)[0].lower() + m.group(1)[1:], s)

    # viewport
    s = re.sub(r'(?:const\s+)?ImGuiViewport\s*\*\s*(\w+)\s*=\s*ImGui::GetMainViewport\(\);', r'const gui::Viewport* \1 = gui::mainViewport();', s)
    for var in set(re.findall(r'const gui::Viewport\* (\w+) = gui::mainViewport\(\);', s)) | {'gui::mainViewport()'}:
        v = re.escape(var) if '(' in var else r'\b' + var
        s = re.sub(v + r'->(WorkPos|WorkSize|Pos|Size|ID)\b', lambda m: var + '->' + VP_FIELDS[m.group(1)], s)
        s = re.sub(v + r'->GetCenter\(\)', var + '->center()', s)
    s = s.replace('ImGui::GetMainViewport()->', 'gui::mainViewport()->')

    # gizmo
    s = re.sub(r'ImGuizmo::OPERATION\(([^()]*)\)', r'unsigned(\1)', s)
    s = re.sub(r'ImGuizmo::(\w+)', lambda m: 'gui::gizmo::' + GIZMO.get(m.group(1), m.group(1)), s)

    # list clipper
    s = s.replace('ImGuiListClipper', 'gui::ListClipper')
    for a, b in [('.Begin(', '.begin('), ('.Step()', '.step()'), ('.DisplayStart', '.displayStart'), ('.DisplayEnd', '.displayEnd'), ('.End()', '.end()')]:
        s = re.sub(r'\b(clip|clipper)' + re.escape(a), lambda m: m.group(1) + b, s)

    # functions
    def fn(m):
        n = m.group(1)
        if n in SPECIAL:
            return m.group(0) if SPECIAL[n] is None else 'gui::' + SPECIAL[n] + '('
        return 'gui::' + lower_first(n) + '('
    s = re.sub(r'\bImGui::(\w+)\(', fn, s)

    # draw list methods
    for meth in DL_METHODS:
        s = re.sub(r'->' + meth + r'\(', '.' + meth[0].lower() + meth[1:] + '(', s)

    # enums
    s = re.sub(r'\bImGuiCol_COUNT\b', 'gui::StyleColor::Count', s)
    s = re.sub(r'\bImGuiCol_(\w+)', r'gui::StyleColor::\1', s)
    s = re.sub(r'\bImGuiStyleVar_(\w+)', r'gui::StyleVar::\1', s)
    s = re.sub(r'\bImGuiMouseCursor_(\w+)', r'gui::Cursor::\1', s)
    s = re.sub(r'\bImDrawFlags_(\w+)', r'gui::DrawFlags::\1', s)
    s = re.sub(r'\bImGuiDir_(\w+)', r'gui::Dir::\1', s)
    s = re.sub(r'\bImGuiMouseButton_(\w+)', r'khy::MouseButton::\1', s)
    s = re.sub(r'\bImGuiMod_(\w+)', r'gui::Mod::\1', s)

    def key(m):
        k = m.group(1)
        if k.isdigit(): return 'khy::Key::Num' + k
        return 'khy::Key::' + KEYS.get(k, k)
    s = re.sub(r'\bImGuiKey_(\w+)', key, s)
    s = re.sub(r'\bImGui(' + '|'.join(FLAG_GROUPS) + r')_(\w+)', r'gui::\1::\2', s)
    # types
    s = re.sub(r'\bImGui(' + '|'.join(INT_TYPES) + r')\b(?!_|::)', 'int', s)
    s = re.sub(r'\bImGuiID\b', 'gui::Id', s)
    s = re.sub(r'\bImU32\b', 'uint32_t', s)
    s = re.sub(r'\bImVec2\(\)', 'glm::vec2(0.0f)', s)
    s = re.sub(r'\bImVec4\(\)', 'glm::vec4(0.0f)', s)
    s = re.sub(r'\bImVec2 (\w+);', r'glm::vec2 \1{ 0.0f };', s)
    s = re.sub(r'\bImVec2\b', 'glm::vec2', s)
    s = re.sub(r'\bImVec4\b', 'glm::vec4', s)
    s = re.sub(r'(?:const\s+)?\bImDrawList\s*\*\s*(const\s+)?', 'gui::DrawList ', s)
    s = re.sub(r'\bImFont\s*\*', 'gui::Font*', s)
    s = re.sub(r'\bIM_COL32\(', 'khy::ui::rgba(', s)
    s = s.replace('gui::DrawList  ', 'gui::DrawList ')
    return s


for path in sys.argv[1:]:
    src = open(path, encoding='utf-8').read()
    out = convert(src)
    if out != src:
        open(path, 'w', encoding='utf-8').write(out)
