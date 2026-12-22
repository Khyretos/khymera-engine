#pragma once

// khy::gui: the immediate-mode tool UI the editor and the developer panels (F1) are built with.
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
// are the engine's: glm vectors for points and sizes, uint32_t colours packed as khy::ui::rgba packs them
// (red in the low byte), khy::Key and khy::MouseButton for input. The library itself is a backend behind
// this header (engine/src/backends/imgui/, docs/BACKENDS.md "Write a tool UI backend"), and no other file
// includes it (tools/ci/check_layer.py).
//
// Positions are window points, the units the mouse reports. Flags are the named numbers below; combine
// them with |.

#include "khy/InputKeys.h"

#include <glm/glm.hpp>

#include <cfloat>
#include <cstddef>
#include <vector>
#include <cstdint>
#include <functional>
#include <string>

#if defined(__MINGW32__) // C99 printf rules (%zu, %lld): __USE_MINGW_ANSI_STDIO=1, see khy/Printf.h
#define KHY_GUI_FMT(n) __attribute__((format(gnu_printf, n, n + 1)))
#elif defined(__GNUC__) || defined(__clang__)
#define KHY_GUI_FMT(n) __attribute__((format(printf, n, n + 1)))
#else
#define KHY_GUI_FMT(n)
#endif

namespace khy {
class Texture;
namespace rhi {
class Texture;
}
} // namespace khy

namespace khy::gui {

using Vec2 = glm::vec2;
using Vec4 = glm::vec4;
using Id = uint32_t; // a widget or window id: gui::id("name")
using TextureId = uint64_t; // a texture the panels can draw: gui::texture(...), 0 none

/// A picture from an image file (png, jpg, ...) as a texture a panel can draw (DrawList::addImage), loaded the first time and kept: the
/// same id on every call, valid until the program ends. 0 when the file can't be read, or the renderer has no way to show textures
/// in panels (the GL tier).
TextureId imageFile(const std::string& path);
/// Who loads image files for imageFile(). The engine sets it when it starts; a test may set its own (an empty function: none).
void setImageProvider(std::function<TextureId(const std::string&)> provider);
/// A picture made of pixels (a video's frame: width*height RGBA, top row first) as a texture a panel can draw. `key` names
/// it; each call makes a new texture of the new pixels, so call it only when they change and keep the id in between (the
/// last few stay valid while the GPU may still draw them). 0 when the renderer has no panel textures (the GL tier).
TextureId imagePixels(const std::string& key, const uint8_t* rgba, int width, int height);
/// Who makes the textures for imagePixels(). The engine sets it when it starts.
void setPixelsProvider(std::function<TextureId(const std::string&, const uint8_t*, int, int)> provider);

// A rectangle on screen.
struct Rect {
    Vec2 min{ 0.0f }, max{ 0.0f };
    // Its width.
    float width() const { return max.x - min.x; }
    // Its height.
    float height() const { return max.y - min.y; }
    // Its width and height.
    Vec2 size() const { return max - min; }
    // Is the point inside it?
    bool contains(Vec2 p) const { return p.x >= min.x && p.y >= min.y && p.x < max.x && p.y < max.y; }
    // Do the two rectangles overlap?
    bool overlaps(const Rect& o) const { return o.min.x < max.x && min.x < o.max.x && o.min.y < max.y && min.y < o.max.y; }
};

// A font the tool UI has loaded (khy::ui::font in khy/EditorUi.h). Only ever used through a pointer.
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
    // The middle of the window.
    Vec2 center() const { return pos + size * 0.5f; }
};
// The game window as the tool UI sees it: its whole area and the work area panels keep to.
const Viewport* mainViewport();

bool hasContext(); // false before the tool UI exists (tests, a server) and after it is gone

// Mouse and keyboard as the tool UI saw them this frame.
Vec2 mousePos();
Vec2 mouseDelta(); // how far the mouse moved since the last frame
float mouseWheel(); // the wheel's turn this frame (up is positive)
Vec2 displaySize(); // the window's size in points
Vec2 displayFramebufferScale(); // pixels per point (2 on a Retina or 200 % screen)
float deltaTime(); // seconds since the last tool UI frame
float framerate(); // frames per second, averaged over the last second
bool keyCtrl(); // Ctrl is held
bool keyShift(); // Shift is held
bool keyAlt(); // Alt is held
bool wantCaptureMouse(); // a tool window is under the mouse or holds it: games ignore the mouse
bool wantTextInput();    // a text field has the keyboard: games ignore typed keys
void injectKey(Key key, bool down); // as if the key was pressed or let go (tests, a pad driving the editor)
void injectMods(int mods, bool down); // Mod:: bits

// Seconds since the tool UI started (counts on also while the panels are hidden).
double time();
// How many tool UI frames have run; changes once per frame (handy to do something only once a frame).
int frameCount();

// ---- windows

// Starts a tool window called `name` (the name is its id and its title; "Title###id" keeps the id when the title changes). False when it is collapsed or hidden: skip its contents, but always call end(). `open` shows a close button that sets it to false.
bool begin(const char* name, bool* open = nullptr, int flags = 0);
void end(); // always, also when begin() returned false
bool beginChild(const char* id, Vec2 size = Vec2(0.0f), int childFlags = 0, int windowFlags = 0); // a scrolled part inside a window (size 0: the rest; gui::ChildFlags::Borders...); call endChild() always
bool beginChild(Id id, Vec2 size = Vec2(0.0f), int childFlags = 0, int windowFlags = 0); // the same, by id
void endChild(); // always, also when beginChild() returned false
bool isWindowAppearing(); // true on the frame the window first shows (or shows again)
bool isWindowFocused(int focusedFlags = 0); // the window has the keyboard (gui::FocusedFlags::ChildWindows counts its children)
bool isWindowHovered(int hoveredFlags = 0); // the mouse is over the window (gui::HoveredFlags)
Vec2 windowPos(); // the window's top left corner, in screen points
float windowWidth(); // the window's width
float windowHeight(); // the window's height
void setNextWindowPos(Vec2 pos, int cond = 0, Vec2 pivot = Vec2(0.0f)); // where the next begin() puts its window (pivot 0.5, 0.5: centred on pos); cond 0: every frame, Cond::FirstUseEver: only until moved
void setNextWindowSize(Vec2 size, int cond = 0); // the size of the next begin()'s window (0 on an axis: fit its contents)
void setNextWindowSizeConstraints(Vec2 min, Vec2 max); // the smallest and largest size the next window may be resized to (-1: no limit on that axis)
void setNextWindowCollapsed(bool collapsed, int cond = 0); // folds (or unfolds) the next window
void setNextWindowFocus(); // brings the next window to the front and gives it the keyboard
void setNextWindowBgAlpha(float alpha); // how see-through the next window's background is (0-1)
void setNextWindowDockId(Id dock, int cond = 0); // docks the next window into the dock node dock
void setWindowPos(Vec2 pos, int cond = 0); // moves the current window
void setWindowPos(const char* name, Vec2 pos, int cond = 0); // moves the window called name
void setWindowSize(Vec2 size, int cond = 0); // resizes the current window
void setWindowSize(const char* name, Vec2 size, int cond = 0); // resizes the window called name
void setWindowCollapsed(bool collapsed, int cond = 0); // folds (or unfolds) the current window
void setWindowCollapsed(const char* name, bool collapsed, int cond = 0); // folds (or unfolds) the window called name
void setWindowFocus(); // brings the current window to the front
void setWindowFocus(const char* name); // brings the window called name to the front (nullptr: no window has focus)
float scrollY(); // how far the current window is scrolled down
float scrollMaxY(); // how far it can be scrolled down
void setScrollY(float y); // scrolls the current window to y
float scrollX(); // how far the current window is scrolled right
float scrollMaxX(); // how far it can be scrolled right (0: everything fits)
void setScrollX(float x); // scrolls the current window to x
void setScrollHereY(float centerRatio = 0.5f); // scrolls so the cursor sits at that share of the window's height (0.5: the middle)
// True when the last item is in its window's visible area (not scrolled away or clipped off).
bool isItemVisible();

// A bar along one edge of the screen (activity bar, status bar): Dir::Left, Dir::Down... Pair with end().
[[nodiscard]] bool beginViewportSideBar(const char* name, int dir, float size, int windowFlags);
Id dockSpace(Id id, Vec2 size = Vec2(0.0f), int dockNodeFlags = 0); // a dock space filling size in the current window: panels dock into it
Id dockSpaceOverViewport(Id id = 0, int dockNodeFlags = 0); // a dock space over the whole screen (id 0: one made up)
// Three dots in the middle of every gap between two docked panels, `hovered` while the mouse is on the gap: where an edge is
// dragged (call once a frame, after the windows).
void dockSplitterGrips(uint32_t colour, uint32_t hovered);
// Runs `draw`. When it throws, closes every window, child, table and pushed style it left open, so what is drawn after it is
// drawn as usual, and returns the error's text ("" when it did not throw).
[[nodiscard]] std::string guarded(const std::function<void()>& draw);

// ---- style

// Draws the widgets after this with the theme colour `styleColor` (gui::StyleColor::Text...) replaced by `colour`. Undo with popStyleColor().
void pushStyleColor(int styleColor, uint32_t colour);
// The same, with a 0-1 RGBA colour.
void pushStyleColor(int styleColor, Vec4 colour);
// Undoes the last `count` pushStyleColor() calls.
void popStyleColor(int count = 1);
// Draws the widgets after this with the style value `styleVar` (gui::StyleVar::Alpha, FrameRounding...) set to `value`. Undo with popStyleVar().
void pushStyleVar(int styleVar, float value);
// The same, for the style values that are two numbers (FramePadding, ItemSpacing, WindowPadding...).
void pushStyleVar(int styleVar, Vec2 value);
// Undoes the last `count` pushStyleVar() calls.
void popStyleVar(int count = 1);
void pushFont(Font* font, float size); // nullptr: the current font at a new size
void popFont(); // undoes the last pushFont()
Font* font(); // the current font
float fontSize(); // the current font size in points
uint32_t colorU32(int styleColor, float alpha = 1.0f); // the theme's colour
uint32_t colorU32(uint32_t colour, float alpha = 1.0f); // with the style's alpha applied
const Vec4& styleColorVec4(int styleColor); // the theme's colour as 0-1 RGBA
const char* styleColorName(int styleColor); // the colour's name ("Text", "WindowBg"...)
Vec4 toVec4(uint32_t colour); // a packed colour as 0-1 RGBA
uint32_t toU32(Vec4 colour); // 0-1 RGBA packed
void hsvToRgb(float h, float s, float v, float& r, float& g, float& b); // hue, saturation, value (0-1) to red, green, blue (0-1)

// ---- layout

// A thin line across the window (or a column in a menu bar): splits a panel into parts.
void separator();
// A line with a short title in it: the heading of a part of a panel.
void separatorText(const char* label);
// Puts the next widget on the same line as the last one, `spacing` apart (-1: the style's spacing). `offsetFromStartX` places it that far from the window's left edge instead.
void sameLine(float offsetFromStartX = 0.0f, float spacing = -1.0f);
// Ends the line: the next widget starts below, also after sameLine().
void newLine();
// A little empty space before the next widget (the style's item spacing).
void spacing();
// An empty block of `size`: takes room in the layout and draws nothing.
void dummy(Vec2 size);
// Moves everything after it right by `width` (0: the style's indent). Undo with unindent().
void indent(float width = 0.0f);
// Moves everything after it back left by `width` (0: the style's indent).
void unindent(float width = 0.0f);
// Starts a group: the widgets until endGroup() count as one item (sameLine after it, isItemHovered over all of them).
void beginGroup();
// Ends the group beginGroup() started.
void endGroup();
// Lowers the next text to where text inside a button or field sits, so a label lines up with the widgets beside it.
void alignTextToFramePadding();
// Where the next widget will be drawn, in screen points: start custom drawing (DrawList) here.
Vec2 cursorScreenPos();
// Moves where the next widget is drawn, in screen points.
void setCursorScreenPos(Vec2 pos);
// Where the next widget will be drawn, across, from the window's left edge (scrolled with the window).
float cursorPosX();
// Where the next widget will be drawn, down, from the window's top edge (scrolled with the window).
float cursorPosY();
// Moves where the next widget is drawn, measured from the window's top left corner.
void setCursorPos(Vec2 localPos);
// Moves where the next widget is drawn across, from the window's left edge.
void setCursorPosX(float x);
// Moves where the next widget is drawn down, from the window's top edge.
void setCursorPosY(float y);
// The room left in the window from the cursor to its right and bottom edges: size a widget to fill the rest.
Vec2 contentRegionAvail();
// The height of one line of text (the font size).
float textLineHeight();
// The height of one line of text and the gap to the next line.
float textLineHeightWithSpacing();
// The height of a button or field (the font size and the frame's padding).
float frameHeight();
// The height of a button or field and the gap to the next one: rows of widgets are this far apart.
float frameHeightWithSpacing();
// Wraps text from here on at `wrapLocalPosX` points from the window's left edge (0: at the window's right edge, below 0: no wrapping). Undo with popTextWrapPos().
void pushTextWrapPos(float wrapLocalPosX = 0.0f);
// Undoes the last pushTextWrapPos().
void popTextWrapPos();
// Draws only inside the screen rectangle `min` to `max` until popClipRect() (inside the current clip too when `intersectWithCurrent`).
void pushClipRect(Vec2 min, Vec2 max, bool intersectWithCurrent);
// Undoes the last pushClipRect().
void popClipRect();
// The width of the next field, slider or combo (above 0: points; below 0: leave that much room on the right; -FLT_MIN: fill the row).
void setNextItemWidth(float width);

// ---- ids

// Starts a part of the UI whose widgets get ids of their own: two buttons both called "Delete" in two pushId("rowA")/("rowB") parts no longer clash. Undo with popId().
void pushId(const char* id);
// The same, with the id taken from the text from `begin` up to `end`.
void pushId(const char* begin, const char* end);
// The same, with a pointer as the id (each object in a list).
void pushId(const void* id);
// The same, with a number as the id (each index in a loop).
void pushId(int id);
// Undoes the last pushId().
void popId();
// The id a widget called `name` gets here (inside the current pushId parts): to open a popup or ask about a widget by id.
Id id(const char* name);
// The id for a pointer, inside the current pushId parts.
Id id(const void* ptr);
// The id for a number, inside the current pushId parts.
Id id(int n);
Id hash(const char* name); // a window's or dock's id from its name, outside any pushId

// ---- text

// Text, formatted like printf.
void text(const char* fmt, ...) KHY_GUI_FMT(1);
// Text in `colour` (0-1 RGBA), formatted like printf.
void textColored(Vec4 colour, const char* fmt, ...) KHY_GUI_FMT(2);
// Text in the theme's dim colour (a hint, a disabled value), formatted like printf.
void textDisabled(const char* fmt, ...) KHY_GUI_FMT(1);
// Text that wraps at the window's right edge, formatted like printf.
void textWrapped(const char* fmt, ...) KHY_GUI_FMT(1);
// Text as it is, without formatting (fastest; `end` stops it early). Use this for text from files or the user.
void textUnformatted(const char* text, const char* end = nullptr);
// A bullet point and text, formatted like printf.
void bulletText(const char* fmt, ...) KHY_GUI_FMT(1);
// Only a bullet point; put text after it with sameLine().
void bullet();
// The size `text` takes in the current font (up to `end`, wrapped at `wrapWidth` when above 0; `hideAfterDoubleHash` stops at "##" like a label does).
Vec2 calcTextSize(const char* text, const char* end = nullptr, bool hideAfterDoubleHash = false, float wrapWidth = -1.0f);
Vec2 fontTextSize(Font* font, float size, const char* text, const char* end = nullptr, float wrapWidth = 0.0f); // a font at a size
float fontLoadedSize(Font* font); // the size the font was made for
const char* renderedTextEnd(const char* text, const char* end = nullptr); // where "Label##id" stops being shown

// ---- widgets

// A button; true on the frame it is clicked. `size` 0: fits its label (x below 0: fill the row).
bool button(const char* label, Vec2 size = Vec2(0.0f));
// A button with no padding around its label: fits in a line of text.
bool smallButton(const char* label);
// An area that reacts like a button but draws nothing: draw it yourself (DrawList) and ask isItemHovered/isItemActive. `buttonFlags` picks the mouse buttons (gui::ButtonFlags).
bool invisibleButton(const char* id, Vec2 size, int buttonFlags = 0);
// A tick box for `value`; true on the frame it changes.
bool checkbox(const char* label, bool* value);
// A round option button that shows as chosen when `active`; true when clicked.
bool radioButton(const char* label, bool active);
// A round option button that sets `*value` to `buttonValue` when clicked; shows as chosen while they are equal.
bool radioButton(const char* label, int* value, int buttonValue);
// A bar filled to `fraction` (0-1), with `overlay` text on it (nullptr: the percentage).
void progressBar(float fraction, Vec2 size = Vec2(-FLT_MIN, 0.0f), const char* overlay = nullptr);

// ---- pictures in panels (an atlas, a thumbnail, a preview)

// An engine texture (khy/Texture.h, or the rhi::Texture a module made) as something the panels can draw: the same id
// every time for the same texture, 0 while the tool UI isn't running or when its renderer can't. Call forgetTexture
// before the texture is destroyed.
TextureId texture(const Texture& texture);
TextureId texture(const rhi::Texture& texture);
void forgetTexture(const Texture& texture);
void forgetTexture(const rhi::Texture& texture);
// Draws `texture` as a widget `size` points big; `uvMin`/`uvMax` pick a part of it (an atlas cell: Atlas::cellUv), `tint`
// multiplies it. Nothing but the space when `texture` is 0. Use DrawList::addImage to place one freely.
void image(TextureId texture, Vec2 size, Vec2 uvMin = Vec2(0.0f), Vec2 uvMax = Vec2(1.0f), uint32_t tint = 0xFFFFFFFFu);
// Starts a drop-down list showing `preview`; true while it is open: draw its choices (selectable) and call endCombo().
[[nodiscard]] bool beginCombo(const char* label, const char* preview, int comboFlags = 0);
// Ends the drop-down list beginCombo() opened (only when it returned true).
void endCombo();
// A drop-down list of `count` names; `*current` is the chosen index. True when the choice changes.
bool combo(const char* label, int* current, const char* const items[], int count, int maxHeightInItems = -1);
// The same, with the names in one string, each ended by a zero ("Low\0Mid\0High\0").
bool combo(const char* label, int* current, const char* itemsSeparatedByZeros, int maxHeightInItems = -1);
// The same, with each name asked from `getter(user, index)`.
bool combo(const char* label, int* current, const char* (*getter)(void* user, int index), void* user, int count, int maxHeightInItems = -1);
// A number changed by dragging the mouse across it (`speed` per point) or typed after a double click; clamped to `min`-`max` unless both are 0. True while it changes.
bool dragFloat(const char* label, float* v, float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
// The same, for two numbers side by side.
bool dragFloat2(const char* label, float v[2], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
// The same, for three numbers side by side (a position, a direction).
bool dragFloat3(const char* label, float v[3], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
// The same, for four numbers side by side.
bool dragFloat4(const char* label, float v[4], float speed = 1.0f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f", int sliderFlags = 0);
// The same, for a whole number.
bool dragInt(const char* label, int* v, float speed = 1.0f, int min = 0, int max = 0, const char* format = "%d", int sliderFlags = 0);
// A slider from `min` to `max` for `*v`; true while it changes. `format` is how the number is shown ("%.1f m").
bool sliderFloat(const char* label, float* v, float min, float max, const char* format = "%.3f", int sliderFlags = 0);
// A slider for a whole number from `min` to `max`.
bool sliderInt(const char* label, int* v, int min, int max, const char* format = "%d", int sliderFlags = 0);
// A field to type a whole number in, with - and + buttons (`step`, `stepFast` while Ctrl is held; 0: no buttons). True when it changes.
bool inputInt(const char* label, int* v, int step = 1, int stepFast = 100, int inputTextFlags = 0);
// A field to type a number in, with - and + buttons when `step` is above 0.
bool inputDouble(const char* label, double* v, double step = 0.0, double stepFast = 0.0, const char* format = "%.6f", int inputTextFlags = 0);
// A colour field (red, green, blue, 0-1) with a swatch that opens a picker. True when it changes.
bool colorEdit3(const char* label, float rgb[3], int colorEditFlags = 0);
// The same, with alpha.
bool colorEdit4(const char* label, float rgba[4], int colorEditFlags = 0);
// A full colour picker (a hue wheel or square) for red, green, blue.
bool colorPicker3(const char* label, float rgb[3], int colorEditFlags = 0);
// A colour swatch; true when clicked. Shows the colour's numbers as a tooltip.
bool colorButton(const char* id, Vec4 colour, int colorEditFlags = 0, Vec2 size = Vec2(0.0f));
// A line graph of `count` values (starting at `offset`: a ring buffer), from `min` to `max` (FLT_MAX: the values' own range); `size` 0 fits the row, `stride` is the bytes from one value to the next.
void plotLines(const char* label, const float* values, int count, int offset = 0, const char* overlay = nullptr, float min = FLT_MAX, float max = FLT_MAX,
               Vec2 size = Vec2(0.0f), int stride = sizeof(float));

// Text fields. The char-buffer forms are ImGui's; the std::string forms grow the string as the person types.
bool inputText(const char* label, char* buf, size_t size, int inputTextFlags = 0);
bool inputTextWithHint(const char* label, const char* hint, char* buf, size_t size, int inputTextFlags = 0); // the same, showing hint while it is empty
bool inputTextMultiline(const char* label, char* buf, size_t size, Vec2 boxSize = Vec2(0.0f), int inputTextFlags = 0); // a text box of many lines in buf
bool inputText(const char* label, std::string& text, int inputTextFlags = 0); // a one-line field for text
bool inputTextWithHint(const char* label, const char* hint, std::string& text, int inputTextFlags = 0); // the same, showing hint while it is empty

// A text box with a hook (InputTextFlags::CallbackAlways / CallbackEdit): the code editor's. The hook sees the
// text, the cursor and the selection, and can change them.
struct TextEdit {
    int event = 0;       // which InputTextFlags::Callback... this call is for
    void* user = nullptr;
    char* buf = nullptr;  // the text (bufTextLen bytes)
    int bufTextLen = 0;
    int cursorPos = 0, selectionStart = 0, selectionEnd = 0;
    // Removes `count` bytes of the text from `pos` (in the edit hook only).
    void deleteChars(int pos, int count);
    // Inserts `text` at `pos` (in the edit hook only).
    void insertChars(int pos, const char* text);
    void* impl = nullptr; // the backend's own
};
using TextEditHook = int (*)(TextEdit& edit);
// A text box of many lines editing `text` (it grows as you type), `boxSize` 0: the default size. `hook` (with gui::InputTextFlags::Callback*) is called while editing, with `user` as TextEdit::user. True when the text changes.
bool inputTextMultiline(const char* label, std::string& text, Vec2 boxSize, int inputTextFlags, TextEditHook hook, void* user);

// Where a multi-line text box drew its text (its own scrolled child window): for drawing colours over it.
struct TextBox {
    bool found = false;
    Vec2 pos{ 0.0f }, size{ 0.0f }; // the box on screen
    Vec2 scroll{ 0.0f };           // how far its text is scrolled (y: the box, x: the text inside)
    Vec2 clipMin{ 0.0f }, clipMax{ 0.0f };
};
TextBox textBox(const char* label); // call right after the inputTextMultiline with that label
void setTextBoxScrollY(const char* label, float y); // scrolls that text box to y
DrawList textBoxDrawList(const char* label); // draws inside that text box, scrolled and clipped with its text
void releaseTextBox(); // the text box being typed in lets go, so it takes text changed from outside when clicked again

// ---- trees, lists, menus, popups, tabs, tables

// A node of a tree that opens and closes; true while open: draw its children and call treePop().
bool treeNode(const char* label);
// The same, with `id` as its id and a printf-formatted label.
bool treeNode(const char* id, const char* fmt, ...) KHY_GUI_FMT(2);
// The same, with a pointer as its id.
bool treeNode(const void* id, const char* fmt, ...) KHY_GUI_FMT(2);
// A tree node with gui::TreeNodeFlags (Leaf, DefaultOpen, Selected, SpanAvailWidth...). Call treePop() when it returns true (unless NoTreePushOnOpen).
bool treeNodeEx(const char* label, int treeNodeFlags = 0);
// The same, with `id` as its id and a printf-formatted label.
bool treeNodeEx(const char* id, int treeNodeFlags, const char* fmt, ...) KHY_GUI_FMT(3);
// The same, with a pointer as its id.
bool treeNodeEx(const void* id, int treeNodeFlags, const char* fmt, ...) KHY_GUI_FMT(3);
// Closes the tree node whose children were just drawn.
void treePop();
// A row inside an open tree node that is not a tree node itself (a clip, a file, a material row drawn as a selectable):
// the node's guide line runs down to it and a dash reaches `rowStart` (the row's icon or text, at its middle height), as
// the theme's lines reach child nodes (Kees 19 Dec: "everything that is a tree view ... should have the indicator
// lines"). Nothing outside an open node. tools/ci/check_panel_style.py asks for this (or treeLeafItem) under every
// tree node that lists rows.
void treeLeafLine(const glm::vec2& rowStart);
// The same for the item just drawn: the dash reaches its left edge at its middle height.
void treeLeafItem();
// Opens (or closes) the next tree node or collapsing header; `cond` 0 every frame, gui::Cond::Once only the first time.
void setNextItemOpen(bool open, int cond = 0);
// A header that folds the part below it; true while open (nothing to close afterwards).
bool collapsingHeader(const char* label, int treeNodeFlags = 0);
// The same, with a close button that sets `*visible` to false.
bool collapsingHeader(const char* label, bool* visible, int treeNodeFlags = 0);
// A row that can be chosen (a list entry, a menu choice); shown highlighted while `selected`. True when clicked.
bool selectable(const char* label, bool selected = false, int selectableFlags = 0, Vec2 size = Vec2(0.0f));
// The same, flipping `*selected` when clicked.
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
    // Starts going over a list of `count` rows each `itemHeight` tall (-1: measured from the first row).
    void begin(int count, float itemHeight = -1.0f);
    // True while there are rows to draw; then draw rows displayStart to displayEnd (only the ones on screen).
    bool step();
    // Ends early (it ends by itself when step() returns false).
    void end();
    // Draws row `index` too even when it is off screen (call after begin, before step): a row being scrolled to.
    void includeItem(int index);
    int displayStart = 0, displayEnd = 0;

private:
    void* m_impl = nullptr;
};

// Starts the menu bar along the top of the screen; true when it is shown: add menus and call endMainMenuBar().
[[nodiscard]] bool beginMainMenuBar();
// Ends the screen's menu bar (only when beginMainMenuBar() returned true).
void endMainMenuBar();
// A menu in a menu bar or a submenu; true while open: add menu items and call endMenu().
[[nodiscard]] bool beginMenu(const char* label, bool enabled = true);
// Ends the menu beginMenu() opened (only when it returned true).
void endMenu();
// A menu item; true when chosen. `shortcut` is only shown (the keys are handled elsewhere), `selected` shows a tick.
bool menuItem(const char* label, const char* shortcut = nullptr, bool selected = false, bool enabled = true);
// The same, flipping `*selected` when chosen.
bool menuItem(const char* label, const char* shortcut, bool* selected, bool enabled = true);

// Opens the popup `id` (shown from the next beginPopup(id) on). Call it once, when the button is clicked, not every frame.
void openPopup(const char* id, int popupFlags = 0);
// The same, by id (gui::id).
void openPopup(Id id, int popupFlags = 0);
// Draws the popup `id` while it is open; true while open: draw its contents and call endPopup().
[[nodiscard]] bool beginPopup(const char* id, int windowFlags = 0);
// A popup window that blocks everything behind it (a question, a dialog) with a title; `open` shows a close button.
[[nodiscard]] bool beginPopupModal(const char* name, bool* open = nullptr, int windowFlags = 0);
// Opens a popup on right click of the last widget and draws it while open; true while open (call endPopup()).
[[nodiscard]] bool beginPopupContextItem(const char* id = nullptr, int popupFlags = 0);
// Opens a popup on right click in the window's empty space and draws it while open; true while open (call endPopup()).
[[nodiscard]] bool beginPopupContextWindow(const char* id = nullptr, int popupFlags = 0);
// Ends a popup (only when its begin returned true).
void endPopup();
// Closes the popup being drawn (after a choice in it).
void closeCurrentPopup();
// True while the popup `id` is open.
bool isPopupOpen(const char* id, int popupFlags = 0);

// The widest a tooltip's text may run (G618): `wanted`, or less when the panel being drawn is narrower, so the tooltip
// stays over its own panel (never under 12 font sizes). Call it before the tooltip begins.
float tooltipTextWidth(float wanted);
// Starts a tooltip next to the mouse: draw any widgets in it, then endTooltip(). True when it is shown.
bool beginTooltip();
// A tooltip for the last widget, only while it is hovered long enough; true then (call endTooltip()).
[[nodiscard]] bool beginItemTooltip();
// Ends a tooltip (only when its begin returned true).
void endTooltip();
// A text tooltip next to the mouse this frame, formatted like printf.
void setTooltip(const char* fmt, ...) KHY_GUI_FMT(1);
// A text tooltip for the last widget while it is hovered, formatted like printf.
void setItemTooltip(const char* fmt, ...) KHY_GUI_FMT(1);

// Starts a row of tabs; true when shown: add tabs (beginTabItem) and call endTabBar().
[[nodiscard]] bool beginTabBar(const char* id, int tabBarFlags = 0);
// Ends the row of tabs (only when beginTabBar() returned true).
void endTabBar();
// A tab; true while it is the chosen one: draw its page and call endTabItem(). `open` shows a close button.
[[nodiscard]] bool beginTabItem(const char* label, bool* open = nullptr, int tabItemFlags = 0);
// Ends the chosen tab's page (only when beginTabItem() returned true).
void endTabItem();
// A tab that acts as a button (a "+" tab); true when clicked.
bool tabItemButton(const char* label, int tabItemFlags = 0);

// Starts a table of `columns` columns (gui::TableFlags: borders, resizing, sorting, scrolling); true when shown: add rows and call endTable().
[[nodiscard]] bool beginTable(const char* id, int columns, int tableFlags = 0, Vec2 outerSize = Vec2(0.0f), float innerWidth = 0.0f);
// Ends the table (only when beginTable() returned true).
void endTable();
// Names a column and sets how it sizes (fixed width in points, or a weight of the rest); call once per column after beginTable().
void tableSetupColumn(const char* label, int tableColumnFlags = 0, float widthOrWeight = 0.0f, Id user = 0);
// Keeps the first `columns` columns and `rows` rows in place while the table scrolls.
void tableSetupScrollFreeze(int columns, int rows);
// A header row with the names given to tableSetupColumn().
void tableHeadersRow();
// One header cell of your own (after tableSetColumnIndex).
void tableHeader(const char* label);
// Starts the next row, at least `minHeight` tall.
void tableNextRow(int tableRowFlags = 0, float minHeight = 0.0f);
// Moves to the next cell of the row (the first cell of a new row after the last); false when that column is hidden or scrolled away.
bool tableNextColumn();
// Moves to cell `column` of the row; false when that column is hidden.
bool tableSetColumnIndex(int column);
// Paints a row's or a cell's background `colour` (gui::TableBgTarget::RowBg0, CellBg...; `column` -1: the current one).
void tableSetBgColor(int tableBgTarget, uint32_t colour, int column = -1);

// ---- the last item drawn, and focus

// True while the mouse is over the last widget (gui::HoveredFlags: ForTooltip waits a little, AllowWhenBlockedByActiveItem...).
bool isItemHovered(int hoveredFlags = 0);
// True while the last widget is held (a button pressed, a slider dragged, a field typed in).
bool isItemActive();
// True on the frame the last widget started being held or typed in.
bool isItemActivated();
// True on the frame the last widget stopped being held or typed in.
bool isItemDeactivated();
// True on the frame the last widget stopped being edited and its value changed while it was: make one undo step here.
bool isItemDeactivatedAfterEdit();
// True on the frame the last widget changed its value.
bool isItemEdited();
// True on the frame the last widget was clicked with `button` (also for widgets that have no click of their own, like text).
bool isItemClicked(MouseButton button = MouseButton::Left);
// True on the frame the last tree node was opened or closed.
bool isItemToggledOpen();
// True while any widget is held or typed in.
bool isAnyItemActive();
// The top left corner of the last widget, in screen points.
Vec2 itemRectMin();
// The bottom right corner of the last widget, in screen points.
Vec2 itemRectMax();
// The size of the last widget.
Vec2 itemRectSize();
// The id of the last widget.
Id itemId();
// Makes the last widget the one the keyboard starts on when its window or popup appears.
void setItemDefaultFocus();
// Gives the keyboard to the next widget (`offset` -1: the last one), so you can type in a field right away.
void setKeyboardFocusHere(int offset = 0);
// Greys out the widgets after it and ignores clicks on them while `disabled`, until endDisabled().
void beginDisabled(bool disabled = true);
// Ends beginDisabled().
void endDisabled();

// ---- mouse and keys

// True while `button` is held.
bool isMouseDown(MouseButton button);
// True on the frame `button` was pressed (and again as it repeats while held, with `repeat`).
bool isMouseClicked(MouseButton button, bool repeat = false);
// True on the frame `button` was pressed for the second time quickly.
bool isMouseDoubleClicked(MouseButton button);
// True on the frame `button` was let go.
bool isMouseReleased(MouseButton button);
// True while `button` is held and the mouse moved more than `threshold` points (-1: the default) since the press.
bool isMouseDragging(MouseButton button, float threshold = -1.0f);
// True when the mouse is inside the screen rectangle `min` to `max` (inside the current clip too when `clip`).
bool isMouseHoveringRect(Vec2 min, Vec2 max, bool clip = true);
void setMouseCursor(int cursor); // Cursor::
bool isKeyPressed(Key key, bool repeat = true); // true on the frame key was pressed (and as it repeats while held, with repeat)
bool shortcut(Key key, int mods = Mod::None, bool global = true); // the key with exactly those modifiers, this frame
void setClipboardText(const char* text); // puts text on the system clipboard

// ---- drag and drop

// Starts dragging from the last widget once the mouse is dragged off it; true while dragging: call setDragDropPayload(), draw a preview, then endDragDropSource().
[[nodiscard]] bool beginDragDropSource(int dragDropFlags = 0);
// What is dragged: `size` bytes copied from `data`, of `type` (a name of up to 32 letters that targets accept). Call inside beginDragDropSource().
bool setDragDropPayload(const char* type, const void* data, size_t size, int cond = 0);
// Ends the drag source (only when beginDragDropSource() returned true).
void endDragDropSource();
// Makes the last widget a place things can be dropped on; true while something is dragged over it: call acceptDragDropPayload(), then endDragDropTarget().
[[nodiscard]] bool beginDragDropTarget();
// Ends the drop target (only when beginDragDropTarget() returned true).
void endDragDropTarget();
// What is being dragged, as acceptDragDropPayload()/dragDropPayload() give it.
struct Payload {
    const void* data = nullptr;
    int size = 0;
};
[[nodiscard]] bool acceptDragDropPayload(const char* type, Payload& out, int dragDropFlags = 0); // dropped here this frame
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
    // The backend's own draw list (backends only).
    void* impl() const { return m_impl; }

    // A line from `a` to `b`.
    void addLine(Vec2 a, Vec2 b, uint32_t colour, float thickness = 1.0f) const;
    // A rectangle's outline from `min` to `max`, corners rounded by `rounding` (gui::DrawFlags::RoundCornersTop... picks which).
    void addRect(Vec2 min, Vec2 max, uint32_t colour, float rounding = 0.0f, float thickness = 1.0f, int drawFlags = 0) const;
    // A filled rectangle from `min` to `max`, corners rounded by `rounding`.
    void addRectFilled(Vec2 min, Vec2 max, uint32_t colour, float rounding = 0.0f, int drawFlags = 0) const;
    // The outline of a four-cornered shape through a, b, c, d.
    void addQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t colour, float thickness = 1.0f) const;
    // A filled four-cornered shape (convex) through a, b, c, d.
    void addQuadFilled(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t colour) const;
    // A triangle's outline.
    void addTriangle(Vec2 a, Vec2 b, Vec2 c, uint32_t colour, float thickness = 1.0f) const;
    // A filled triangle.
    void addTriangleFilled(Vec2 a, Vec2 b, Vec2 c, uint32_t colour) const;
    // A circle's outline (`segments` 0: as many as its size needs).
    void addCircle(Vec2 center, float radius, uint32_t colour, int segments = 0, float thickness = 1.0f) const;
    // A filled circle (`segments` 0: as many as its size needs).
    void addCircleFilled(Vec2 center, float radius, uint32_t colour, int segments = 0) const;
    // An ellipse's outline: `radius` across and down, turned by `rotation` radians (`segments` 0: as many as its size needs).
    void addEllipse(Vec2 center, Vec2 radius, uint32_t colour, float rotation = 0.0f, int segments = 0, float thickness = 1.0f) const;
    // A filled ellipse: `radius` across and down, turned by `rotation` radians.
    void addEllipseFilled(Vec2 center, Vec2 radius, uint32_t colour, float rotation = 0.0f, int segments = 0) const;
    // Text in the current font at its current size, its top left corner at `pos`.
    void addText(Vec2 pos, uint32_t colour, const char* text, const char* end = nullptr) const;
    // Text in `font` at `size` (nullptr, 0: the current ones), wrapped at `wrapWidth` when above 0.
    void addText(Font* font, float size, Vec2 pos, uint32_t colour, const char* text, const char* end = nullptr, float wrapWidth = 0.0f) const;
    // A line through `count` points (gui::DrawFlags::Closed joins the last to the first).
    void addPolyline(const Vec2* points, int count, uint32_t colour, float thickness, int drawFlags = 0) const;
    // A filled shape through `count` points that has no dents (convex).
    void addConvexPolyFilled(const Vec2* points, int count, uint32_t colour) const;
    // A filled shape through `count` points, also one with dents (concave); slower than addConvexPolyFilled.
    void addConcavePolyFilled(const Vec2* points, int count, uint32_t colour) const;
    // A smooth curve from p1 to p4, bent towards p2 and p3 (`segments` 0: as many as it needs).
    void addBezierCubic(Vec2 p1, Vec2 p2, Vec2 p3, Vec2 p4, uint32_t colour, float thickness, int segments = 0) const;
    // A smooth curve from p1 to p3, bent towards p2.
    void addBezierQuadratic(Vec2 p1, Vec2 p2, Vec2 p3, uint32_t colour, float thickness, int segments = 0) const;
    // A picture (gui::texture) stretched over `min` to `max`; `uvMin`/`uvMax` pick a part of it, `colour` tints it.
    void addImage(TextureId texture, Vec2 min, Vec2 max, Vec2 uvMin = Vec2(0.0f), Vec2 uvMax = Vec2(1.0f), uint32_t colour = 0xFFFFFFFFu) const;
    // An axis-aligned line drawn on whole pixels (khy::ui::line).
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
// The current window's drawing list: shapes here are drawn with the window, under its later widgets and clipped to it.
DrawList windowDrawList();
// A drawing list over every window (markers, drag previews).
DrawList foregroundDrawList();
// A drawing list under every window (over the game).
DrawList backgroundDrawList();

// ---- docking: the editor's layout of panels

namespace dock {
// A dock node: one part of a docked layout. A split node has two children; a leaf node holds tabbed windows.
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
// What the layout code needs to know about one tool window.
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
void finish(Id dockspace); // ends a layout built with clear/split/put
void setSize(Id node, Vec2 size); // sets a node's size (before finish)
bool node(Id id, Node& out); // the node with that id; false when there is none
bool centralNode(Id dockspace, Node& out); // the dock space's middle node (the game in the editor); false when there is none
bool window(Id id, Window& out);      // by gui::hash(name); false when it was never drawn
bool window(const char* name, Window& out); // the same, by name
int windowCount(); // how many windows the tool UI knows
bool windowAt(int index, Window& out); // every window the tool UI knows, back to front
bool hasSettings(Id window);           // the window was saved in the layout file
bool nodeHolds(Id node, Id inside);    // inside is that node or one of its children
// A node's tabs left to right (the windows' ids) and the one shown; false when it has no tabs now.
bool tabs(Id node, std::vector<Id>& order, Id& shown);
// Puts a node's tabs in that order (windows not named keep their place after them) and shows `shown` (0: leaves it).
void setTabs(Id node, const std::vector<Id>& order, Id shown);
// Lets the mouse through the dock space to what is under it (the game's picture) in [min, max) for the next frame: a
// panel docked in the middle (the Scene view) otherwise holds the mouse there. Call it every frame.
void passMouseThrough(Id dockspace, Vec2 min, Vec2 max);
} // namespace dock

// The layout file's text (window places and docks).
const char* saveIniSettings(size_t* size = nullptr);
void loadIniSettings(const char* text, size_t size = 0); // replaces the window places and docks with a saved layout (size 0: up to the ending zero)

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
// Local: turn and move along the model's own axes; World: along the world's.
enum class Space { Local, World };
// Starts the move handles' frame; call once per frame after the tool UI frame began.
void beginFrame();
// Draws the handles into `dl` (a window's drawing list: the scene view's).
void setDrawList(DrawList dl);
// The screen rectangle the view's camera fills (the handles' viewport).
void setRect(float x, float y, float width, float height);
// True when the camera is orthographic (a top or side view).
void setOrthographic(bool ortho);
void setSize(float clipSpace); // the handles' size as a share of the view
void pushId(int id); // keeps the handles of each model apart (one id each)
void popId(); // undoes pushId()
// Moves *matrix (column-major 4x4) by what the mouse does on the handles; true when it changed. projection is OpenGL's (y up).
bool manipulate(const float* view, const float* projection, unsigned operation, Space space, float* matrix, float* delta = nullptr,
                const float* snap = nullptr);
bool isUsing(); // the handles are being dragged
bool isOver(); // the mouse is over a handle
} // namespace gizmo

// ---- the frame (DebugUi and the tests call these, modules never do)

// A window that shows every widget the tool UI has, with code for each (Dear ImGui's own demo window).
void showDemoWindow(bool* open = nullptr);

} // namespace khy::gui
