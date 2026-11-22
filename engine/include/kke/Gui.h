#pragma once

// kke::gui: the immediate-mode tool UI the editor and the developer panels (F1) are built with.
//
// Call these while a module draws its tools (Module::renderUi, the editor's views). Every call
// describes this frame's UI; nothing is kept between frames but what you keep yourself:
//
//     if (gui::begin("Physics")) {
//         gui::text("Bodies: %d", count);
//         if (gui::button("Reset")) reset();
//         gui::sliderFloat("Gravity", &g, -20.0f, 0.0f);
//     }
//     gui::end();
//
// The names and the meaning of every call follow Dear ImGui's (ImGui::SliderFloat is gui::sliderFloat,
// ImGui::GetCursorScreenPos is gui::cursorScreenPos), so its documentation and examples apply. The types
// are the engine's: glm vectors for points and sizes, uint32_t colours packed as kke::ui::rgba packs them
// (red in the low byte), kke::Key and kke::MouseButton for input. The library itself is a backend behind
// this header (engine/src/backends/imgui/, docs/BACKENDS.md "Write a tool UI backend"), and no other file
// includes it (tools/ci/check_layer.py).
//
// Positions are window points, the units the mouse reports. Flags are the named numbers below; combine
// them with |.

#include "kke/InputKeys.h"

#include <glm/glm.hpp>

#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <string>

#if defined(__GNUC__) || defined(__clang__)
#define KKE_GUI_FMT(n) __attribute__((format(printf, n, n + 1)))
#else
#define KKE_GUI_FMT(n)
#endif

namespace kke::gui {

using Vec2 = glm::vec2;
using Vec4 = glm::vec4;
using Id = uint32_t; // a widget or window id: gui::id("name")
using TextureId = uint64_t; // a texture the backend can draw (DebugUi::addTexture)

// A rectangle on screen.
struct Rect {
    Vec2 min{ 0.0f }, max{ 0.0f };
    float width() const { return max.x - min.x; }
    float height() const { return max.y - min.y; }
    Vec2 size() const { return max - min; }
    bool contains(Vec2 p) const { return p.x >= min.x && p.y >= min.y && p.x < max.x && p.y < max.y; }
    bool overlaps(const Rect& o) const { return o.min.x < max.x && min.x < o.max.x && o.min.y < max.y && min.y < o.max.y; }
};

// A font the tool UI has loaded (kke::ui::font in kke/EditorUi.h). Only ever used through a pointer.
struct Font;

class DrawList; // below

// ---- flags (the same numbers as Dear ImGui's, checked by the backend)

namespace WindowFlags {
enum : int {
    None = 0,
    NoTitleBar = 1 << 0,
    NoResize = 1 << 1,
    NoMove = 1 << 2,
    NoScrollbar = 1 << 3,
    NoScrollWithMouse = 1 << 4,
    NoCollapse = 1 << 5,
    AlwaysAutoResize = 1 << 6,
    NoBackground = 1 << 7,
    NoSavedSettings = 1 << 8,
    NoMouseInputs = 1 << 9,
    MenuBar = 1 << 10,
    HorizontalScrollbar = 1 << 11,
    NoFocusOnAppearing = 1 << 12,
    NoBringToFrontOnFocus = 1 << 13,
    AlwaysVerticalScrollbar = 1 << 14,
    AlwaysHorizontalScrollbar = 1<< 15,
    NoNavInputs = 1 << 16,
    NoNavFocus = 1 << 17,
    UnsavedDocument = 1 << 18,
    NoDocking = 1 << 19,
    NoNav = NoNavInputs | NoNavFocus,
    NoDecoration = NoTitleBar | NoResize | NoScrollbar | NoCollapse,
    NoInputs = NoMouseInputs | NoNavInputs | NoNavFocus,
    DockNodeHost = 1 << 23,
    ChildWindow = 1 << 24,
    Tooltip = 1 << 25,
    Popup = 1 << 26,
    Modal = 1 << 27,
    ChildMenu = 1 << 28,
};
}
namespace ChildFlags {
enum : int {
    None = 0,
    Borders = 1 << 0,
    AlwaysUseWindowPadding = 1 << 1,
    ResizeX = 1 << 2,
    ResizeY = 1 << 3,
    AutoResizeX = 1 << 4,
    AutoResizeY = 1 << 5,
    AlwaysAutoResize = 1 << 6,
    FrameStyle = 1 << 7,
    NavFlattened = 1 << 8,
};
}
namespace InputTextFlags {
enum : int {
    None = 0,
    CharsDecimal = 1 << 0,
    CharsHexadecimal = 1 << 1,
    CharsScientific = 1 << 2,
    CharsUppercase = 1 << 3,
    CharsNoBlank = 1 << 4,
    AllowTabInput = 1 << 5,
    EnterReturnsTrue = 1 << 6,
    EscapeClearsAll = 1 << 7,
    CtrlEnterForNewLine = 1 << 8,
    ReadOnly = 1 << 9,
    Password = 1 << 10,
    AlwaysOverwrite = 1 << 11,
    AutoSelectAll = 1 << 12,
    ParseEmptyRefVal = 1 << 13,
    DisplayEmptyRefVal = 1 << 14,
    NoHorizontalScroll = 1 << 15,
    NoUndoRedo = 1 << 16,
    ElideLeft = 1 << 17,
    CallbackCompletion = 1 << 18,
    CallbackHistory = 1 << 19,
    CallbackAlways = 1 << 20,
    CallbackCharFilter = 1 << 21,
    CallbackResize = 1 << 22,
    CallbackEdit = 1 << 23,
    WordWrap = 1 << 24,
};
}
namespace TreeNodeFlags {
enum : int {
    None = 0,
    Selected = 1 << 0,
    Framed = 1 << 1,
    AllowOverlap = 1 << 2,
    NoTreePushOnOpen = 1 << 3,
    NoAutoOpenOnLog = 1 << 4,
    DefaultOpen = 1 << 5,
    OpenOnDoubleClick = 1 << 6,
    OpenOnArrow = 1 << 7,
    Leaf = 1 << 8,
    Bullet = 1 << 9,
    FramePadding = 1 << 10,
    SpanAvailWidth = 1 << 11,
    SpanFullWidth = 1 << 12,
    SpanLabelWidth = 1 << 13,
    SpanAllColumns = 1 << 14,
    LabelSpanAllColumns = 1 << 15,
    NavLeftJumpsToParent = 1 << 17,
    CollapsingHeader = Framed | NoTreePushOnOpen | NoAutoOpenOnLog,
    DrawLinesNone = 1 << 18,
    DrawLinesFull = 1 << 19,
    DrawLinesToNodes = 1 << 20,
};
}
namespace PopupFlags {
enum : int {
    None = 0,
    MouseButtonLeft = 1 << 2,
    MouseButtonRight = 2 << 2,
    MouseButtonMiddle = 3 << 2,
    NoReopen = 1 << 5,
    NoOpenOverExistingPopup = 1 << 7,
    NoOpenOverItems = 1 << 8,
    AnyPopupId = 1 << 10,
    AnyPopupLevel = 1 << 11,
    AnyPopup = AnyPopupId | AnyPopupLevel,
};
}
namespace SelectableFlags {
enum : int {
    None = 0,
    NoAutoClosePopups = 1 << 0,
    SpanAllColumns = 1 << 1,
    AllowDoubleClick = 1 << 2,
    Disabled = 1 << 3,
    AllowOverlap = 1 << 4,
    Highlight = 1 << 5,
    SelectOnNav = 1 << 6,
};
}
namespace ComboFlags {
enum : int {
    None = 0,
    PopupAlignLeft = 1 << 0,
    HeightSmall = 1 << 1,
    HeightRegular = 1 << 2,
    HeightLarge = 1 << 3,
    HeightLargest = 1 << 4,
    NoArrowButton = 1 << 5,
    NoPreview = 1 << 6,
    WidthFitPreview = 1 << 7,
};
}
namespace TabBarFlags {
enum : int {
    None = 0,
    Reorderable = 1 << 0,
    AutoSelectNewTabs = 1 << 1,
    TabListPopupButton = 1 << 2,
    NoCloseWithMiddleMouseButton = 1 << 3,
    NoTabListScrollingButtons = 1 << 4,
    NoTooltip = 1 << 5,
    DrawSelectedOverline = 1 << 6,
    FittingPolicyMixed = 1 << 7,
    FittingPolicyShrink = 1 << 8,
    FittingPolicyScroll = 1 << 9,
};
}
namespace TabItemFlags {
enum : int {
    None = 0,
    UnsavedDocument = 1 << 0,
    SetSelected = 1 << 1,
    NoCloseWithMiddleMouseButton = 1 << 2,
    NoPushId = 1 << 3,
    NoTooltip = 1 << 4,
    NoReorder = 1 << 5,
    Leading = 1 << 6,
    Trailing = 1 << 7,
    NoAssumedClosure = 1 << 8,
};
}
namespace FocusedFlags {
enum : int {
    None = 0,
    ChildWindows = 1 << 0,
    RootWindow = 1 << 1,
    AnyWindow = 1 << 2,
    NoPopupHierarchy = 1 << 3,
    DockHierarchy = 1 << 4,
    RootAndChildWindows = RootWindow | ChildWindows,
};
}
namespace HoveredFlags {
enum : int {
    None = 0,
    ChildWindows = 1 << 0,
    RootWindow = 1 << 1,
    AnyWindow = 1 << 2,
    NoPopupHierarchy = 1 << 3,
    DockHierarchy = 1 << 4,
    AllowWhenBlockedByPopup = 1 << 5,
    AllowWhenBlockedByActiveItem = 1 << 7,
    AllowWhenOverlappedByItem = 1 << 8,
    AllowWhenOverlappedByWindow = 1 << 9,
    AllowWhenDisabled = 1 << 10,
    NoNavOverride = 1 << 11,
    AllowWhenOverlapped = AllowWhenOverlappedByItem | AllowWhenOverlappedByWindow,
    RectOnly = AllowWhenBlockedByPopup | AllowWhenBlockedByActiveItem | AllowWhenOverlapped,
    RootAndChildWindows = RootWindow | ChildWindows,
    ForTooltip = 1 << 12,
    Stationary = 1 << 13,
    DelayNone = 1 << 14,
    DelayShort = 1 << 15,
    DelayNormal = 1 << 16,
    NoSharedDelay = 1 << 17,
};
}
namespace DockNodeFlags {
enum : int {
    None = 0,
    KeepAliveOnly = 1 << 0,
    NoDockingOverCentralNode = 1 << 2,
    PassthruCentralNode = 1 << 3,
    NoDockingSplit = 1 << 4,
    NoResize = 1 << 5,
    AutoHideTabBar = 1 << 6,
    NoUndocking = 1 << 7,
    NoTabBar = 1 << 12, // ImGui keeps these in imgui_internal.h
    HiddenTabBar = 1 << 13,
};
}
namespace DragDropFlags {
enum : int {
    None = 0,
    SourceNoPreviewTooltip = 1 << 0,
    SourceNoDisableHover = 1 << 1,
    SourceNoHoldToOpenOthers = 1 << 2,
    SourceAllowNullID = 1 << 3,
    SourceExtern = 1 << 4,
    PayloadAutoExpire = 1 << 5,
    PayloadNoCrossContext = 1 << 6,
    PayloadNoCrossProcess = 1 << 7,
    AcceptBeforeDelivery = 1 << 10,
    AcceptNoDrawDefaultRect = 1 << 11,
    AcceptNoPreviewTooltip = 1 << 12,
    AcceptDrawAsHovered = 1 << 13,
    AcceptPeekOnly = AcceptBeforeDelivery | AcceptNoDrawDefaultRect,
};
}
namespace InputFlags {
enum : int {
    None = 0,
    Repeat = 1 << 0,
    RouteActive = 1 << 10,
    RouteFocused = 1 << 11,
    RouteGlobal = 1 << 12,
    RouteAlways = 1 << 13,
    RouteOverFocused = 1 << 14,
    RouteOverActive = 1 << 15,
    RouteUnlessBgFocused = 1 << 16,
    RouteFromRootWindow = 1 << 17,
    Tooltip = 1 << 18,
};
}
namespace StyleColor {
enum : int {
    Text,
    TextDisabled,
    WindowBg,
    ChildBg,
    PopupBg,
    Border,
    BorderShadow,
    FrameBg,
    FrameBgHovered,
    FrameBgActive,
    TitleBg,
    TitleBgActive,
    TitleBgCollapsed,
    MenuBarBg,
    ScrollbarBg,
    ScrollbarGrab,
    ScrollbarGrabHovered,
    ScrollbarGrabActive,
    CheckMark,
    CheckboxSelectedBg,
    SliderGrab,
    SliderGrabActive,
    Button,
    ButtonHovered,
    ButtonActive,
    Header,
    HeaderHovered,
    HeaderActive,
    Separator,
    SeparatorHovered,
    SeparatorActive,
    ResizeGrip,
    ResizeGripHovered,
    ResizeGripActive,
    InputTextCursor,
    TabHovered,
    Tab,
    TabSelected,
    TabSelectedOverline,
    TabDimmed,
    TabDimmedSelected,
    TabDimmedSelectedOverline,
    DockingPreview,
    DockingEmptyBg,
    PlotLines,
    PlotLinesHovered,
    PlotHistogram,
    PlotHistogramHovered,
    TableHeaderBg,
    TableBorderStrong,
    TableBorderLight,
    TableRowBg,
    TableRowBgAlt,
    TextLink,
    TextSelectedBg,
    TreeLines,
    DragDropTarget,
    DragDropTargetBg,
    UnsavedMarker,
    NavCursor,
    NavWindowingHighlight,
    NavWindowingDimBg,
    ModalWindowDimBg,
    Count,
};
}
namespace StyleVar {
enum : int {
    Alpha,
    DisabledAlpha,
    WindowPadding,
    WindowRounding,
    WindowBorderSize,
    WindowMinSize,
    WindowTitleAlign,
    ChildRounding,
    ChildBorderSize,
    PopupRounding,
    PopupBorderSize,
    FramePadding,
    FrameRounding,
    FrameBorderSize,
    ItemSpacing,
    ItemInnerSpacing,
    IndentSpacing,
    CellPadding,
    ScrollbarSize,
    ScrollbarRounding,
    ScrollbarPadding,
    GrabMinSize,
    GrabRounding,
    ImageRounding,
    ImageBorderSize,
    TabRounding,
    TabBorderSize,
    TabMinWidthBase,
    TabMinWidthShrink,
    TabBarBorderSize,
    TabBarOverlineSize,
    TableAngledHeadersAngle,
    TableAngledHeadersTextAlign,
    TreeLinesSize,
    TreeLinesRounding,
    MenuItemRounding,
    SelectableRounding,
    DragDropTargetRounding,
    ButtonTextAlign,
    SelectableTextAlign,
    SeparatorSize,
    SeparatorTextBorderSize,
    SeparatorTextAlign,
    SeparatorTextPadding,
    DockingSeparatorSize,
};
}
namespace ButtonFlags {
enum : int {
    None = 0,
    MouseButtonLeft = 1 << 0,
    MouseButtonRight = 1 << 1,
    MouseButtonMiddle = 1 << 2,
    EnableNav = 1 << 3,
    AllowOverlap = 1 << 12,
};
}
namespace ColorEditFlags {
enum : int {
    None = 0,
    NoAlpha = 1 << 1,
    NoPicker = 1 << 2,
    NoOptions = 1 << 3,
    NoSmallPreview = 1 << 4,
    NoInputs = 1 << 5,
    NoTooltip = 1 << 6,
    NoLabel = 1 << 7,
    NoSidePreview = 1 << 8,
    NoDragDrop = 1 << 9,
    NoBorder = 1 << 10,
    NoColorMarkers = 1 << 11,
    AlphaOpaque = 1 << 12,
    AlphaNoBg = 1 << 13,
    AlphaPreviewHalf = 1 << 14,
    AlphaBar = 1 << 18,
    HDR = 1 << 19,
    DisplayRGB = 1 << 20,
    DisplayHSV = 1 << 21,
    DisplayHex = 1 << 22,
    Uint8 = 1 << 23,
    Float = 1 << 24,
    PickerHueBar = 1 << 25,
    PickerHueWheel = 1 << 26,
    PickerNoRotate = 1 << 27,
    InputRGB = 1 << 28,
    InputHSV = 1 << 29,
};
}
namespace SliderFlags {
enum : int {
    None = 0,
    Logarithmic = 1 << 5,
    NoRoundToFormat = 1 << 6,
    NoInput = 1 << 7,
    WrapAround = 1 << 8,
    ClampOnInput = 1 << 9,
    ClampZeroRange = 1 << 10,
    NoSpeedTweaks = 1 << 11,
    ColorMarkers = 1 << 12,
    AlwaysClamp = ClampOnInput | ClampZeroRange,
};
}
namespace Cursor {
enum : int {
    None = -1,
    Arrow = 0,
    TextInput,
    ResizeAll,
    ResizeNS,
    ResizeEW,
    ResizeNESW,
    ResizeNWSE,
    Hand,
    Wait,
    Progress,
    NotAllowed,
};
}
namespace Cond {
enum : int {
    None = 0,
    Always = 1 << 0,
    Once = 1 << 1,
    FirstUseEver = 1 << 2,
    Appearing = 1 << 3,
};
}
namespace TableFlags {
enum : int {
    None = 0,
    Resizable = 1 << 0,
    Reorderable = 1 << 1,
    Hideable = 1 << 2,
    Sortable = 1 << 3,
    NoSavedSettings = 1 << 4,
    ContextMenuInBody = 1 << 5,
    RowBg = 1 << 6,
    BordersInnerH = 1 << 7,
    BordersOuterH = 1 << 8,
    BordersInnerV = 1 << 9,
    BordersOuterV = 1 << 10,
    BordersH = BordersInnerH | BordersOuterH,
    BordersV = BordersInnerV | BordersOuterV,
    BordersInner = BordersInnerV | BordersInnerH,
    BordersOuter = BordersOuterV | BordersOuterH,
    Borders = BordersInner | BordersOuter,
    NoBordersInBody = 1 << 11,
    NoBordersInBodyUntilResize = 1 << 12,
    SizingFixedFit = 1 << 13,
    SizingFixedSame = 2 << 13,
    SizingStretchProp = 3 << 13,
    SizingStretchSame = 4 << 13,
    NoHostExtendX = 1 << 16,
    NoHostExtendY = 1 << 17,
    NoKeepColumnsVisible = 1 << 18,
    PreciseWidths = 1 << 19,
    NoClip = 1 << 20,
    PadOuterX = 1 << 21,
    NoPadOuterX = 1 << 22,
    NoPadInnerX = 1 << 23,
    ScrollX = 1 << 24,
    ScrollY = 1 << 25,
    SortMulti = 1 << 26,
    SortTristate = 1 << 27,
    HighlightHoveredColumn = 1 << 28,
};
}
namespace TableColumnFlags {
enum : int {
    None = 0,
    Disabled = 1 << 0,
    DefaultHide = 1 << 1,
    DefaultSort = 1 << 2,
    WidthStretch = 1 << 3,
    WidthFixed = 1 << 4,
    NoResize = 1 << 5,
    NoReorder = 1 << 6,
    NoHide = 1 << 7,
    NoClip = 1 << 8,
    NoSort = 1 << 9,
    NoSortAscending = 1 << 10,
    NoSortDescending = 1 << 11,
    NoHeaderLabel = 1 << 12,
    NoHeaderWidth = 1 << 13,
    PreferSortAscending = 1 << 14,
    PreferSortDescending = 1 << 15,
    IndentEnable = 1 << 16,
    IndentDisable = 1 << 17,
    AngledHeader = 1 << 18,
    IsEnabled = 1 << 24,
    IsVisible = 1 << 25,
    IsSorted = 1 << 26,
    IsHovered = 1 << 27,
};
}
namespace TableRowFlags {
enum : int {
    None = 0,
    Headers = 1 << 0,
};
}
namespace TableBgTarget {
enum : int {
    None = 0,
    RowBg0 = 1,
    RowBg1 = 2,
    CellBg = 3,
};
}
namespace DrawFlags {
enum : int {
    None = 0,
    RoundTopLeft = 1 << 4,
    RoundTopRight = 1 << 5,
    RoundBottomLeft = 1 << 6,
    RoundBottomRight = 1 << 7,
    RoundNone = 1 << 8,
    RoundAll = RoundTopLeft | RoundTopRight | RoundBottomLeft | RoundBottomRight,
    RoundTop = RoundTopLeft | RoundTopRight,
    RoundBottom = RoundBottomLeft | RoundBottomRight,
    RoundLeft = RoundBottomLeft | RoundTopLeft,
    RoundRight = RoundBottomRight | RoundTopRight,
    Closed = 1 << 9,
    JoinMiter = 1 << 10,
    CapSquare = 1 << 11,
    AAFill = 1 << 12,
    AALines = 1 << 13,
    AALineEnds = 1 << 14,
    StrokeInside = 1 << 17,
    StrokeCenter = 2 << 17,
    StrokeCenterBiased = 3 << 17,
    StrokeOutside = 4 << 17,
    StrokeLegacy = 7 << 17,
    TextNoPixelSnap = 1 << 20,
    UseTexForRoundCorners = 1 << 21,
    UseVtxOffset = 1 << 22,
};
}
namespace Dir {
enum : int {
    None = -1,
    Left = 0,
    Right = 1,
    Up = 2,
    Down = 3,
};
}

// Modifier bits for shortcut(): gui::shortcut(Key::S, Mod::Ctrl).
namespace Mod {
enum : int { None = 0, Ctrl = 1 << 0, Shift = 1 << 1, Alt = 1 << 2, Super = 1 << 3 };
}

// ---- reading what the tool UI holds

// The style values a panel lays itself out with (the theme's sizes, after push/popStyleVar).
struct Style {
    Vec2 windowPadding{ 0.0f };
    Vec2 framePadding{ 0.0f };
    Vec2 itemSpacing{ 0.0f };
    Vec2 itemInnerSpacing{ 0.0f };
    Vec2 cellPadding{ 0.0f };
    Vec2 windowTitleAlign{ 0.0f };
    float windowRounding = 0.0f;
    float windowBorderSize = 0.0f;
    float childRounding = 0.0f;
    float childBorderSize = 0.0f;
    float popupRounding = 0.0f;
    float popupBorderSize = 0.0f;
    float frameRounding = 0.0f;
    float frameBorderSize = 0.0f;
    float indentSpacing = 0.0f;
    float scrollbarSize = 0.0f;
    float scrollbarRounding = 0.0f;
    float grabMinSize = 0.0f;
    float grabRounding = 0.0f;
    float tabRounding = 0.0f;
    float tabBorderSize = 0.0f;
    float fontSizeBase = 0.0f;
    Vec4 colors[StyleColor::Count]{};
};
const Style& style(); // valid until the next style() call

// The screen the tool UI covers.
struct Viewport {
    Id id = 0;
    Vec2 pos{ 0.0f }, size{ 0.0f };         // the whole window
    Vec2 workPos{ 0.0f }, workSize{ 0.0f }; // without menu, activity and status bars, inside the safe area
    Vec2 center() const { return pos + size * 0.5f; }
};
const Viewport* mainViewport();

bool hasContext(); // false before the tool UI exists (tests, a server) and after it is gone

// Mouse and keyboard as the tool UI saw them this frame.
Vec2 mousePos();
Vec2 mouseDelta();
float mouseWheel();
Vec2 displaySize();
Vec2 displayFramebufferScale();
float deltaTime();
float framerate();
bool keyCtrl();
bool keyShift();
bool keyAlt();
bool wantCaptureMouse(); // a tool window is under the mouse or holds it: games ignore the mouse
bool wantTextInput();    // a text field has the keyboard: games ignore typed keys
void injectKey(Key key, bool down); // as if the key was pressed or let go (tests, a pad driving the editor)
void injectMods(int mods, bool down); // Mod:: bits

double time();
int frameCount();

// ---- windows

bool begin(const char* name, bool* open = nullptr, int flags = 0);
void end(); // always, also when begin() returned false
bool beginChild(const char* id, Vec2 size = Vec2(0.0f), int childFlags = 0, int windowFlags = 0);
bool beginChild(Id id, Vec2 size = Vec2(0.0f), int childFlags = 0, int windowFlags = 0);
void endChild();
bool isWindowAppearing();
bool isWindowFocused(int focusedFlags = 0);
bool isWindowHovered(int hoveredFlags = 0);
Vec2 windowPos();
float windowWidth();
float windowHeight();
void setNextWindowPos(Vec2 pos, int cond = 0, Vec2 pivot = Vec2(0.0f));
void setNextWindowSize(Vec2 size, int cond = 0);
void setNextWindowSizeConstraints(Vec2 min, Vec2 max);
void setNextWindowCollapsed(bool collapsed, int cond = 0);
void setNextWindowFocus();
void setNextWindowBgAlpha(float alpha);
void setNextWindowDockId(Id dock, int cond = 0);
void setWindowPos(Vec2 pos, int cond = 0);
void setWindowPos(const char* name, Vec2 pos, int cond = 0);
void setWindowSize(Vec2 size, int cond = 0);
void setWindowSize(const char* name, Vec2 size, int cond = 0);
void setWindowCollapsed(bool collapsed, int cond = 0);
void setWindowCollapsed(const char* name, bool collapsed, int cond = 0);
void setWindowFocus();
void setWindowFocus(const char* name);
float scrollY();
float scrollMaxY();
void setScrollY(float y);
void setScrollHereY(float centerRatio = 0.5f);

// A bar along one edge of the screen (activity bar, status bar): Dir::Left, Dir::Down... Pair with end().
bool beginViewportSideBar(const char* name, int dir, float size, int windowFlags);
Id dockSpace(Id id, Vec2 size = Vec2(0.0f), int dockNodeFlags = 0);
Id dockSpaceOverViewport(Id id = 0, int dockNodeFlags = 0);

// ---- style

void pushStyleColor(int styleColor, uint32_t colour);
void pushStyleColor(int styleColor, Vec4 colour);
void popStyleColor(int count = 1);
void pushStyleVar(int styleVar, float value);
void pushStyleVar(int styleVar, Vec2 value);
void popStyleVar(int count = 1);
void pushFont(Font* font, float size); // nullptr: the current font at a new size
void popFont();
Font* font(); // the current font
float fontSize();
uint32_t colorU32(int styleColor, float alpha = 1.0f); // the theme's colour
uint32_t colorU32(uint32_t colour, float alpha = 1.0f); // with the style's alpha applied
const Vec4& styleColorVec4(int styleColor);
const char* styleColorName(int styleColor);
Vec4 toVec4(uint32_t colour);
uint32_t toU32(Vec4 colour);
void hsvToRgb(float h, float s, float v, float& r, float& g, float& b);

// ---- layout

void separator();
void separatorText(const char* label);
void sameLine(float offsetFromStartX = 0.0f, float spacing = -1.0f);
void newLine();
void spacing();
void dummy(Vec2 size);
void indent(float width = 0.0f);
void unindent(float width = 0.0f);
void beginGroup();
void endGroup();
void alignTextToFramePadding();
Vec2 cursorScreenPos();
void setCursorScreenPos(Vec2 pos);
float cursorPosX();
float cursorPosY();
void setCursorPos(Vec2 localPos);
void setCursorPosX(float x);
void setCursorPosY(float y);
Vec2 contentRegionAvail();
float textLineHeight();
float textLineHeightWithSpacing();
float frameHeight();
float frameHeightWithSpacing();
void pushTextWrapPos(float wrapLocalPosX = 0.0f);
void popTextWrapPos();
void pushClipRect(Vec2 min, Vec2 max, bool intersectWithCurrent);
void popClipRect();
void setNextItemWidth(float width);

// ---- ids

void pushId(const char* id);
void pushId(const char* begin, const char* end);
void pushId(const void* id);
void pushId(int id);
void popId();
Id id(const char* name);
Id id(const void* ptr);
Id id(int n);
Id hash(const char* name); // a window's or dock's id from its name, outside any pushId

// ---- text

void text(const char* fmt, ...) KKE_GUI_FMT(1);
void textColored(Vec4 colour, const char* fmt, ...) KKE_GUI_FMT(2);
void textDisabled(const char* fmt, ...) KKE_GUI_FMT(1);
void textWrapped(const char* fmt, ...) KKE_GUI_FMT(1);
void textUnformatted(const char* text, const char* end = nullptr);
void bulletText(const char* fmt, ...) KKE_GUI_FMT(1);
void bullet();
Vec2 calcTextSize(const char* text, const char* end = nullptr, bool hideAfterDoubleHash = false, float wrapWidth = -1.0f);
Vec2 fontTextSize(Font* font, float size, const char* text, const char* end = nullptr, float wrapWidth = 0.0f); // a font at a size
float fontLoadedSize(Font* font); // the size the font was made for
const char* renderedTextEnd(const char* text, const char* end = nullptr); // where "Label##id" stops being shown

// ---- widgets

bool button(const char* label, Vec2 size = Vec2(0.0f));
bool smallButton(const char* label);
bool invisibleButton(const char* id, Vec2 size, int buttonFlags = 0);
bool checkbox(const char* label, bool* value);
bool radioButton(const char* label, bool active);
bool radioButton(const char* label, int* value, int buttonValue);
void progressBar(float fraction, Vec2 size = Vec2(-FLT_MIN, 0.0f), const char* overlay = nullptr);
bool beginCombo(const char* label, const char* preview, int comboFlags = 0);
void endCombo();
bool combo(const char* label, int* current, const char* const items[], int count, int maxHeightInItems = -1);
bool combo(const char* label, int* current, const char* itemsSeparatedByZeros, int maxHeightInItems = -1);
bool combo(const char* label, int* current, const char* (*getter)(void* user, int index), void* user, int count, int maxHeightInItems = -1);
bool dragFloat(const char* label, float* v, float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
bool dragFloat2(const char* label, float v[2], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
bool dragFloat3(const char* label, float v[3], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
bool dragFloat4(const char* label, float v[4], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
bool dragInt(const char* label, int* v, float speed = 1.0f, int min = 0, int max = 0, const char* format = "%d", int sliderFlags = 0);
bool sliderFloat(const char* label, float* v, float min, float max, const char* format = "%.3f", int sliderFlags = 0);
bool sliderInt(const char* label, int* v, int min, int max, const char* format = "%d", int sliderFlags = 0);
bool inputInt(const char* label, int* v, int step = 1, int stepFast = 100, int inputTextFlags = 0);
bool inputDouble(const char* label, double* v, double step = 0.0, double stepFast = 0.0, const char* format = "%.6f", int inputTextFlags = 0);
bool colorEdit3(const char* label, float rgb[3], int colorEditFlags = 0);
bool colorEdit4(const char* label, float rgba[4], int colorEditFlags = 0);
bool colorPicker3(const char* label, float rgb[3], int colorEditFlags = 0);
bool colorButton(const char* id, Vec4 colour, int colorEditFlags = 0, Vec2 size = Vec2(0.0f));
void plotLines(const char* label, const float* values, int count, int offset = 0, const char* overlay = nullptr, float min = FLT_MAX, float max = FLT_MAX,
               Vec2 size = Vec2(0.0f), int stride = sizeof(float));

// Text fields. The char-buffer forms are ImGui's; the std::string forms grow the string as the person types.
bool inputText(const char* label, char* buf, size_t size, int inputTextFlags = 0);
bool inputTextWithHint(const char* label, const char* hint, char* buf, size_t size, int inputTextFlags = 0);
bool inputTextMultiline(const char* label, char* buf, size_t size, Vec2 boxSize = Vec2(0.0f), int inputTextFlags = 0);
bool inputText(const char* label, std::string& text, int inputTextFlags = 0);
bool inputTextWithHint(const char* label, const char* hint, std::string& text, int inputTextFlags = 0);

// A text box with a hook (InputTextFlags::CallbackAlways / CallbackEdit): the code editor's. The hook sees the
// text, the cursor and the selection, and can change them.
struct TextEdit {
    int event = 0;       // which InputTextFlags::Callback... this call is for
    void* user = nullptr;
    char* buf = nullptr;  // the text (bufTextLen bytes)
    int bufTextLen = 0;
    int cursorPos = 0, selectionStart = 0, selectionEnd = 0;
    void deleteChars(int pos, int count);
    void insertChars(int pos, const char* text);
    void* impl = nullptr; // the backend's own
};
using TextEditHook = int (*)(TextEdit& edit);
bool inputTextMultiline(const char* label, std::string& text, Vec2 boxSize, int inputTextFlags, TextEditHook hook, void* user);

// Where a multi-line text box drew its text (its own scrolled child window): for drawing colours over it.
struct TextBox {
    bool found = false;
    Vec2 pos{ 0.0f }, size{ 0.0f }; // the box on screen
    Vec2 scroll{ 0.0f };           // how far its text is scrolled (y: the box, x: the text inside)
    Vec2 clipMin{ 0.0f }, clipMax{ 0.0f };
};
TextBox textBox(const char* label); // call right after the inputTextMultiline with that label
void setTextBoxScrollY(const char* label, float y);
DrawList textBoxDrawList(const char* label);
void releaseTextBox(); // the text box being typed in lets go, so it takes text changed from outside when clicked again

// ---- trees, lists, menus, popups, tabs, tables

bool treeNode(const char* label);
bool treeNode(const char* id, const char* fmt, ...) KKE_GUI_FMT(2);
bool treeNode(const void* id, const char* fmt, ...) KKE_GUI_FMT(2);
bool treeNodeEx(const char* label, int treeNodeFlags = 0);
bool treeNodeEx(const char* id, int treeNodeFlags, const char* fmt, ...) KKE_GUI_FMT(3);
bool treeNodeEx(const void* id, int treeNodeFlags, const char* fmt, ...) KKE_GUI_FMT(3);
void treePop();
void setNextItemOpen(bool open, int cond = 0);
bool collapsingHeader(const char* label, int treeNodeFlags = 0);
bool collapsingHeader(const char* label, bool* visible, int treeNodeFlags = 0);
bool selectable(const char* label, bool selected = false, int selectableFlags = 0, Vec2 size = Vec2(0.0f));
bool selectable(const char* label, bool* selected, int selectableFlags = 0, Vec2 size = Vec2(0.0f));

// A list too long to draw whole: only the rows on screen.
//     gui::ListClipper clip; clip.begin(rows, rowHeight);
//     while (clip.step()) for (int r = clip.displayStart; r < clip.displayEnd; ++r) ...
class ListClipper {
public:
    ListClipper();
    ~ListClipper();
    ListClipper(const ListClipper&) = delete;
    ListClipper& operator=(const ListClipper&) = delete;
    void begin(int count, float itemHeight = -1.0f);
    bool step();
    void end();
    int displayStart = 0, displayEnd = 0;

private:
    void* m_impl = nullptr;
};

bool beginMainMenuBar();
void endMainMenuBar();
bool beginMenu(const char* label, bool enabled = true);
void endMenu();
bool menuItem(const char* label, const char* shortcut = nullptr, bool selected = false, bool enabled = true);
bool menuItem(const char* label, const char* shortcut, bool* selected, bool enabled = true);

void openPopup(const char* id, int popupFlags = 0);
void openPopup(Id id, int popupFlags = 0);
bool beginPopup(const char* id, int windowFlags = 0);
bool beginPopupModal(const char* name, bool* open = nullptr, int windowFlags = 0);
bool beginPopupContextItem(const char* id = nullptr, int popupFlags = 0);
bool beginPopupContextWindow(const char* id = nullptr, int popupFlags = 0);
void endPopup();
void closeCurrentPopup();
bool isPopupOpen(const char* id, int popupFlags = 0);

bool beginTooltip();
bool beginItemTooltip();
void endTooltip();
void setTooltip(const char* fmt, ...) KKE_GUI_FMT(1);
void setItemTooltip(const char* fmt, ...) KKE_GUI_FMT(1);

bool beginTabBar(const char* id, int tabBarFlags = 0);
void endTabBar();
bool beginTabItem(const char* label, bool* open = nullptr, int tabItemFlags = 0);
void endTabItem();
bool tabItemButton(const char* label, int tabItemFlags = 0);

bool beginTable(const char* id, int columns, int tableFlags = 0, Vec2 outerSize = Vec2(0.0f), float innerWidth = 0.0f);
void endTable();
void tableSetupColumn(const char* label, int tableColumnFlags = 0, float widthOrWeight = 0.0f, Id user = 0);
void tableSetupScrollFreeze(int columns, int rows);
void tableHeadersRow();
void tableHeader(const char* label);
void tableNextRow(int tableRowFlags = 0, float minHeight = 0.0f);
bool tableNextColumn();
bool tableSetColumnIndex(int column);
void tableSetBgColor(int tableBgTarget, uint32_t colour, int column = -1);

// ---- the last item drawn, and focus

bool isItemHovered(int hoveredFlags = 0);
bool isItemActive();
bool isItemActivated();
bool isItemDeactivated();
bool isItemDeactivatedAfterEdit();
bool isItemEdited();
bool isItemClicked(MouseButton button = MouseButton::Left);
bool isItemToggledOpen();
bool isAnyItemActive();
Vec2 itemRectMin();
Vec2 itemRectMax();
Vec2 itemRectSize();
Id itemId();
void setItemDefaultFocus();
void setKeyboardFocusHere(int offset = 0);
void beginDisabled(bool disabled = true);
void endDisabled();

// ---- mouse and keys

bool isMouseDown(MouseButton button);
bool isMouseClicked(MouseButton button, bool repeat = false);
bool isMouseDoubleClicked(MouseButton button);
bool isMouseReleased(MouseButton button);
bool isMouseDragging(MouseButton button, float threshold = -1.0f);
bool isMouseHoveringRect(Vec2 min, Vec2 max, bool clip = true);
void setMouseCursor(int cursor); // Cursor::
bool isKeyPressed(Key key, bool repeat = true);
bool shortcut(Key key, int mods = Mod::None, bool global = true); // the key with exactly those modifiers, this frame
void setClipboardText(const char* text);

// ---- drag and drop

bool beginDragDropSource(int dragDropFlags = 0);
bool setDragDropPayload(const char* type, const void* data, size_t size, int cond = 0);
void endDragDropSource();
bool beginDragDropTarget();
void endDragDropTarget();
struct Payload {
    const void* data = nullptr;
    int size = 0;
};
bool acceptDragDropPayload(const char* type, Payload& out, int dragDropFlags = 0); // dropped here this frame
bool dragDropPayload(const char* type, Payload* out = nullptr); // something of that type is being dragged now

// ---- drawing

// Shapes and text drawn into one layer: a window's (windowDrawList), over everything (foregroundDrawList)
// or under every window (backgroundDrawList). A value; cheap to copy. Points are window points.
class DrawList {
public:
    DrawList() = default;
    explicit DrawList(void* impl) : m_impl(impl) {}
    explicit operator bool() const { return m_impl != nullptr; }
    bool operator==(const DrawList& o) const { return m_impl == o.m_impl; }
    void* impl() const { return m_impl; }

    void addLine(Vec2 a, Vec2 b, uint32_t colour, float thickness = 1.0f) const;
    void addRect(Vec2 min, Vec2 max, uint32_t colour, float rounding = 0.0f, float thickness = 1.0f, int drawFlags = 0) const;
    void addRectFilled(Vec2 min, Vec2 max, uint32_t colour, float rounding = 0.0f, int drawFlags = 0) const;
    void addQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t colour, float thickness = 1.0f) const;
    void addQuadFilled(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t colour) const;
    void addTriangle(Vec2 a, Vec2 b, Vec2 c, uint32_t colour, float thickness = 1.0f) const;
    void addTriangleFilled(Vec2 a, Vec2 b, Vec2 c, uint32_t colour) const;
    void addCircle(Vec2 center, float radius, uint32_t colour, int segments = 0, float thickness = 1.0f) const;
    void addCircleFilled(Vec2 center, float radius, uint32_t colour, int segments = 0) const;
    void addText(Vec2 pos, uint32_t colour, const char* text, const char* end = nullptr) const;
    void addText(Font* font, float size, Vec2 pos, uint32_t colour, const char* text, const char* end = nullptr, float wrapWidth = 0.0f) const;
    void addPolyline(const Vec2* points, int count, uint32_t colour, float thickness, int drawFlags = 0) const;
    void addConvexPolyFilled(const Vec2* points, int count, uint32_t colour) const;
    void addConcavePolyFilled(const Vec2* points, int count, uint32_t colour) const;
    void addBezierCubic(Vec2 p1, Vec2 p2, Vec2 p3, Vec2 p4, uint32_t colour, float thickness, int segments = 0) const;
    void addBezierQuadratic(Vec2 p1, Vec2 p2, Vec2 p3, uint32_t colour, float thickness, int segments = 0) const;
    void addImage(TextureId texture, Vec2 min, Vec2 max, Vec2 uvMin = Vec2(0.0f), Vec2 uvMax = Vec2(1.0f), uint32_t colour = 0xFFFFFFFFu) const;
    // An axis-aligned line drawn on whole pixels (kke::ui::line).
    void addLineH(float x0, float x1, float y, uint32_t colour, float thickness, int drawFlags = 0) const;
    void addLineV(float x, float y0, float y1, uint32_t colour, float thickness, int drawFlags = 0) const;
    // A right-pointing (Dir::Right) or other triangle arrow, as tree nodes draw it.
    void addArrow(Vec2 pos, uint32_t colour, int dir, float scale = 1.0f) const;
    void pathLineTo(Vec2 p) const;
    void pathFillConvex(uint32_t colour) const;
    void pushClipRect(Vec2 min, Vec2 max, bool intersectWithCurrent = false) const;
    void pushClipRectFullScreen() const;
    void popClipRect() const;
    void pushDrawFlag(int drawFlag, bool on) const; // DrawFlags:: for everything drawn until popDrawFlag (StrokeLegacy, ...)
    void popDrawFlag() const;
    void channelsSplit(int count) const;
    void channelsSetCurrent(int channel) const;
    void channelsMerge() const;

private:
    void* m_impl = nullptr;
};
DrawList windowDrawList();
DrawList foregroundDrawList();
DrawList backgroundDrawList();

// ---- docking: the editor's layout of panels

namespace dock {
struct Node {
    Id id = 0;
    Vec2 pos{ 0.0f }, size{ 0.0f };
    bool visible = false;
    bool central = false;
    bool leaf = true;       // not split
    int windowCount = 0;
    const char* firstWindow = nullptr; // the name of the first window in it
    Id parent = 0;
    int splitAxis = -1; // the parent's split: 0 across (side by side), 1 down (stacked)
    int childIndex = -1; // 0 or 1 in the parent
};
struct Window {
    const char* name = nullptr;
    Id id = 0;
    int flags = 0;          // WindowFlags:: (a docked panel is a ChildWindow of its dock node's host)
    Id dockId = 0;          // the dock it is saved in; 0: floating
    Id dockNode = 0;        // the node it is in now; 0: none
    bool dockActive = false; // shown docked this frame
    bool active = false, wasActive = false, hidden = false;
    bool dockHost = false;  // the window a dock node draws its tabs into
    bool dockTabVisible = false; // docked and its tab is the one shown
    Vec2 pos{ 0.0f }, size{ 0.0f };
};
void clear(Id dockspace);                           // removes every split under it
Id split(Id node, int dir, float ratio, Id* rest); // a new node at dir taking ratio; *rest gets the remainder
void put(const char* window, Id node);               // docks a window into a node
void finish(Id dockspace);
void setSize(Id node, Vec2 size);
bool node(Id id, Node& out);
bool centralNode(Id dockspace, Node& out);
bool window(Id id, Window& out);      // by gui::hash(name); false when it was never drawn
bool window(const char* name, Window& out);
int windowCount();
bool windowAt(int index, Window& out); // every window the tool UI knows, back to front
bool hasSettings(Id window);           // the window was saved in the layout file
bool nodeHolds(Id node, Id inside);    // inside is that node or one of its children
} // namespace dock

// The layout file's text (window places and docks).
const char* saveIniSettings(size_t* size = nullptr);
void loadIniSettings(const char* text, size_t size = 0);

// ---- the move/turn/scale handles in a 3D view

namespace gizmo {
enum : unsigned {
    TranslateX = 1u << 0, TranslateY = 1u << 1, TranslateZ = 1u << 2,
    RotateX = 1u << 3, RotateY = 1u << 4, RotateZ = 1u << 5, RotateScreen = 1u << 6,
    ScaleX = 1u << 7, ScaleY = 1u << 8, ScaleZ = 1u << 9, Bounds = 1u << 10,
    ScaleXU = 1u << 11, ScaleYU = 1u << 12, ScaleZU = 1u << 13,
    Translate = TranslateX | TranslateY | TranslateZ,
    Rotate = RotateX | RotateY | RotateZ | RotateScreen,
    Scale = ScaleX | ScaleY | ScaleZ,
};
enum class Space { Local, World };
void beginFrame();
void setDrawList(DrawList dl);
void setRect(float x, float y, float width, float height);
void setOrthographic(bool ortho);
void setSize(float clipSpace); // the handles' size as a share of the view
void pushId(int id);
void popId();
// Moves *matrix (column-major 4x4) by what the mouse does on the handles; true when it changed. projection is OpenGL's (y up).
bool manipulate(const float* view, const float* projection, unsigned operation, Space space, float* matrix, float* delta = nullptr,
                const float* snap = nullptr);
bool isUsing();
bool isOver();
} // namespace gizmo

// ---- the frame (DebugUi and the tests call these, modules never do)

void showDemoWindow(bool* open = nullptr);

} // namespace kke::gui
