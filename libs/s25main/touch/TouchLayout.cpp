// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchLayout.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "desktops/dskCampaignMissionSelection.h"
#include "desktops/dskCampaignSelection.h"
#include "desktops/dskGameLobby.h"
#include "desktops/dskMenuBase.h"
#include "desktops/dskSelectMap.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "touch/Adopt.h"
#include "touch/MenuPage.h"
#include "touch/TouchUi.h"
#include "touch/WindowAccess.h"
#include "touch/WindowSkin.h"
#include "gameData/const_gui_ids.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace {
/// Smallest distance in GUI pixels between two enlarged controls that were not touching in the design
constexpr int minTouchGap = 6;
/// Distances in the design are kept up to this many GUI pixels, larger ones can shrink to it
constexpr int maxGap = 20;
/// Distance to keep to the bottom of the screen in GUI pixels
constexpr int bottomMargin = 10;
/// Factors for the distances that are tried in turn if the controls do not fit on the screen
constexpr std::array<double, 5> gapFactors{1., 0.75, 0.5, 0.25, 0.};

struct Child
{
    Window* wnd;
    int left, right;               // Horizontal extent
    int logicalTop, logicalBottom; // Without the height added for fingers
    int top, bottom;               // As it is now
    bool isTouch;
};

/// Controls on the same line. They are placed together
struct Line
{
    std::vector<const Child*> members;
    int logicalTop = 0, logicalBottom = 0;
    int idealTop = 0, idealBottom = 0;
    bool hasTouch = false;
    int top = 0; // Result
    int height() const { return idealBottom - idealTop; }
    int logicalHeight() const { return std::max(1, logicalBottom - logicalTop); }
};

struct Relation
{
    unsigned above, below;
    int gap; // Distance in the design (scaled to the screen)
};

bool xOverlap(const Child& a, const Child& b)
{
    return std::min(a.right, b.right) > std::max(a.left, b.left);
}

bool sameLine(const Child& a, const Child& b)
{
    if(xOverlap(a, b))
        return false;
    const int ha = a.logicalBottom - a.logicalTop, hb = b.logicalBottom - b.logicalTop;
    if(ha <= 0 || hb <= 0)
        return false;
    // Like label and input field: similar heights, centers close together
    if(std::min(ha, hb) * 10 < std::max(ha, hb) * 4)
        return false;
    const int centerA = a.logicalTop + ha / 2, centerB = b.logicalTop + hb / 2;
    return std::abs(centerA - centerB) <= std::max(3, std::min(ha, hb) * 3 / 10);
}

/// Distances between the lines with the given factor. Positions: x = top of the line
bool solve(std::vector<Line>& lines, const std::vector<Relation>& relations, const double gapFactor,
           const int bottomLimit)
{
    // Lines are sorted by their top in the design. Push down what is too close
    std::vector<int> pos(lines.size());
    const auto gapOf = [&](const Relation& rel) {
        const Line& a = lines[rel.above];
        const Line& b = lines[rel.below];
        // The distance grows with the controls, if both of them were enlarged
        double scale = 1.;
        if(a.hasTouch && b.hasTouch)
        {
            scale = (static_cast<double>(a.height()) / a.logicalHeight()
                     + static_cast<double>(b.height()) / b.logicalHeight())
                    / 2.;
        }
        // Large distances are only a separation, they may shrink down to maxGap if the screen is full
        int gap = std::min(maxGap, static_cast<int>(std::ceil(rel.gap * scale * gapFactor)));
        if(a.hasTouch && b.hasTouch && rel.gap > 0)
            gap = std::max(gap, static_cast<int>(std::lround(minTouchGap * gapFactor)));
        return gap;
    };
    for(unsigned i = 0; i < lines.size(); i++)
        pos[i] = lines[i].idealTop;
    for(unsigned j = 0; j < lines.size(); j++)
    {
        for(const auto& rel : relations)
        {
            if(rel.below == j)
                pos[j] = std::max(pos[j], pos[rel.above] + lines[rel.above].height() + gapOf(rel));
        }
    }
    // Pull up what is too far down. Lines that already were below the limit stay where they are
    for(unsigned i = static_cast<unsigned>(lines.size()); i-- > 0;)
    {
        const int limit = std::max(bottomLimit, lines[i].idealBottom);
        pos[i] = std::min(pos[i], limit - lines[i].height());
        for(const auto& rel : relations)
        {
            if(rel.above == i)
                pos[i] = std::min(pos[i], pos[rel.below] - gapOf(rel) - lines[i].height());
        }
    }
    for(unsigned i = 0; i < lines.size(); i++)
    {
        // Nothing may leave the screen at the top
        if(pos[i] < std::min(0, lines[i].idealTop))
            return false;
    }
    for(unsigned i = 0; i < lines.size(); i++)
        lines[i].top = pos[i];
    return true;
}

void resetShifts(Window& parent)
{
    for(Window* child : parent.getCtrls<Window>())
    {
        touch::resetShift(*child);
        if(dynamic_cast<ctrlGroup*>(child))
            resetShifts(*child);
    }
}

/// Area of a visible control relative to its parent. A group covers the area of its controls
bool measure(Window& wnd, Child& c)
{
    if(!wnd.isVisible())
        return false;
    c.wnd = &wnd;
    if(dynamic_cast<ctrlGroup*>(&wnd))
    {
        bool any = false;
        for(Window* sub : wnd.getCtrls<Window>())
        {
            Child s;
            if(!measure(*sub, s))
                continue;
            if(!any)
                c = s;
            else
            {
                c.left = std::min(c.left, s.left);
                c.right = std::max(c.right, s.right);
                c.top = std::min(c.top, s.top);
                c.bottom = std::max(c.bottom, s.bottom);
                c.logicalTop = std::min(c.logicalTop, s.logicalTop);
                c.logicalBottom = std::max(c.logicalBottom, s.logicalBottom);
                c.isTouch |= s.isTouch;
            }
            any = true;
        }
        if(!any)
            return false;
        const DrawPoint pos = wnd.getPos();
        c.wnd = &wnd;
        c.left += pos.x;
        c.right += pos.x;
        c.top += pos.y;
        c.bottom += pos.y;
        c.logicalTop += pos.y;
        c.logicalBottom += pos.y;
        return true;
    }
    const int extra = static_cast<int>(touch::getExtraHeight(wnd));
    c.left = wnd.getPos().x;
    c.top = wnd.getPos().y;
    c.right = c.left + static_cast<int>(wnd.getSize().x);
    c.bottom = c.top + static_cast<int>(wnd.getSize().y);
    if(wnd.getSize().x == 0 || wnd.getSize().y == 0)
    {
        // Texts have no size, but know the area they cover (absolute, relative to the parent here)
        const Rect bounds = wnd.getBoundaryRect();
        const DrawPoint origin = wnd.getDrawPos() - wnd.getPos();
        c.left = bounds.left - origin.x;
        c.right = bounds.right - origin.x;
        c.top = bounds.top - origin.y;
        c.bottom = bounds.bottom - origin.y;
    }
    // Window::ApplyTouchHeight moved the control up by half of the added height
    c.logicalTop = c.top + extra / 2;
    c.logicalBottom = c.bottom - (extra - extra / 2);
    c.isTouch = extra > 0;
    return true;
}

void arrangeLevel(Window& parent, const int offsetY, const int screenHeight)
{
    std::vector<Child> children;
    for(Window* child : parent.getCtrls<Window>())
    {
        // The controls inside a group are arranged first, then the group as a whole
        if(dynamic_cast<ctrlGroup*>(child))
            arrangeLevel(*child, offsetY + child->getPos().y, screenHeight);
        Child c;
        if(measure(*child, c))
            children.push_back(c);
    }
    if(children.empty() || std::none_of(children.begin(), children.end(), [](const Child& c) { return c.isTouch; }))
        return;

    // Controls on the same line
    std::vector<unsigned> lineOf(children.size());
    std::iota(lineOf.begin(), lineOf.end(), 0u);
    const auto find = [&](unsigned i) {
        while(lineOf[i] != i)
            i = lineOf[i] = lineOf[lineOf[i]];
        return i;
    };
    for(unsigned i = 0; i < children.size(); i++)
    {
        for(unsigned j = i + 1; j < children.size(); j++)
        {
            if(sameLine(children[i], children[j]))
                lineOf[find(j)] = find(i);
        }
    }
    std::vector<Line> lines;
    std::vector<int> rootToLine(children.size(), -1);
    for(unsigned i = 0; i < children.size(); i++)
    {
        const unsigned root = find(i);
        if(rootToLine[root] < 0)
        {
            rootToLine[root] = static_cast<int>(lines.size());
            Line line;
            line.logicalTop = children[i].logicalTop;
            line.logicalBottom = children[i].logicalBottom;
            line.idealTop = children[i].top;
            line.idealBottom = children[i].bottom;
            lines.push_back(line);
        }
        Line& line = lines[rootToLine[root]];
        line.members.push_back(&children[i]);
        line.logicalTop = std::min(line.logicalTop, children[i].logicalTop);
        line.logicalBottom = std::max(line.logicalBottom, children[i].logicalBottom);
        line.idealTop = std::min(line.idealTop, children[i].top);
        line.idealBottom = std::max(line.idealBottom, children[i].bottom);
        line.hasTouch |= children[i].isTouch;
    }
    // Sort by the top in the design. The members' pointers stay valid (children is not changed anymore)
    std::vector<unsigned> order(lines.size());
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin(), order.end(),
                     [&](unsigned a, unsigned b) { return lines[a].logicalTop < lines[b].logicalTop; });
    std::vector<Line> sorted;
    for(const unsigned idx : order)
        sorted.push_back(lines[idx]);
    lines = std::move(sorted);

    // Which line is completely above another one in the same column?
    std::vector<Relation> relations;
    for(unsigned a = 0; a < lines.size(); a++)
    {
        for(unsigned b = a + 1; b < lines.size(); b++)
        {
            if(lines[a].logicalBottom > lines[b].logicalTop + 1)
                continue;
            const bool related = std::any_of(lines[a].members.begin(), lines[a].members.end(), [&](const Child* ca) {
                return std::any_of(lines[b].members.begin(), lines[b].members.end(),
                                   [&](const Child* cb) { return xOverlap(*ca, *cb); });
            });
            if(related)
                relations.push_back({a, b, std::max(0, lines[b].logicalTop - lines[a].logicalBottom)});
        }
    }

    const int bottomLimit = screenHeight - offsetY - bottomMargin;
    bool solved = false;
    for(const double factor : gapFactors)
    {
        if((solved = solve(lines, relations, factor, bottomLimit)))
            break;
    }
    if(!solved)
        return;
    for(const Line& line : lines)
    {
        const int delta = line.top - line.idealTop;
        if(delta == 0)
            continue;
        for(const Child* member : line.members)
            touch::shiftControl(*member->wnd, delta);
    }
}
} // namespace

namespace touch {

namespace {
    /// Minimum height of buttons and fields in points (Apple recommends 44, but the menus are too dense in landscape)
    constexpr float minControlHeightPt = 40.f;

    /// Request a new layout of the top level window
    void markLayoutDirty(Window& wnd)
    {
        Window* root = &wnd;
        while(root->getParent())
            root = root->getParent();
        WindowAccess::state(*root).layoutDirty = true;
    }

    /// Look for the page of the desktop once
    void ensurePage(Desktop& desktop)
    {
        ControlState& state = WindowAccess::state(desktop);
        if(state.pageCreated)
            return;
        state.pageCreated = true;
        state.page = createMenuPage(desktop);
    }

    /// The footer of a menu without a page (pages place it themselves). After the arrangement, which may have moved it
    void layoutFooter(Desktop& desktop)
    {
        if(auto* menu = dynamic_cast<dskMenuBase*>(&desktop))
            layoutMenuFooter(*menu);
    }
} // namespace

Rect getSafeArea()
{
    const Extent screen = VIDEODRIVER.getRenderSize();
    const ScreenInsets insets = VIDEODRIVER.getScreenInsets();
    // Insets larger than the screen (during a transition) are ignored
    const unsigned left = std::min(screen.x, insets.left);
    const unsigned top = std::min(screen.y, insets.top);
    const unsigned right = std::min(screen.x - left, insets.right);
    const unsigned bottom = std::min(screen.y - top, insets.bottom);
    return Rect(DrawPoint(static_cast<int>(left), static_cast<int>(top)),
                Extent(std::max(1u, screen.x - left - right), std::max(1u, screen.y - top - bottom)));
}

unsigned getKeyboardHeight()
{
    return isTouchDevice() ? VIDEODRIVER.getScreenInsets().keyboard : 0u;
}

namespace {
    /// The safe area without the part of the screen that a keyboard of this height covers
    Rect safeAreaAbove(const unsigned keyboardHeight)
    {
        const Rect safe = getSafeArea();
        const Extent screen = VIDEODRIVER.getRenderSize();
        const unsigned keyboard = std::min(keyboardHeight, screen.y);
        if(keyboard == 0)
            return safe;
        // The keyboard reaches from the bottom edge up to this line
        const int keyboardTop = static_cast<int>(screen.y - keyboard);
        const int bottom = std::max(safe.top + 1, std::min(safe.bottom, keyboardTop));
        return Rect(safe.getOrigin(), Extent(safe.getSize().x, static_cast<unsigned>(bottom - safe.top)));
    }
} // namespace

Rect getSafeAreaAboveKeyboard()
{
    return safeAreaAbove(getKeyboardHeight());
}

unsigned getTypicalKeyboardHeight()
{
    if(!isTouchDevice())
        return 0u;
    // A typical on-screen keyboard (a little generous): about 40 % of the height of a portrait screen, about 48 % of a
    // landscape one. The real keyboard does not change it, so the layout decided with it does not change when the
    // keyboard comes and goes.
    const Extent screen = VIDEODRIVER.getRenderSize();
    const float share = screen.x > screen.y ? 0.48f : 0.4f;
    return static_cast<unsigned>(share * static_cast<float>(screen.y));
}

unsigned getReservedKeyboardHeight()
{
    return std::max(getKeyboardHeight(), getTypicalKeyboardHeight());
}

Rect getSafeAreaAboveTypicalKeyboard()
{
    return safeAreaAbove(getTypicalKeyboardHeight());
}

Rect getSafeAreaAboveReservedKeyboard()
{
    return safeAreaAbove(getReservedKeyboardHeight());
}

unsigned minControlHeight()
{
    if(!isTouchDevice())
        return 0;
    return static_cast<unsigned>(
      std::ceil(VIDEODRIVER.getGuiScale().screenToView(minControlHeightPt * VIDEODRIVER.getDpiScale())));
}

bool wantsMinHeight(const Window& ctrl)
{
    return dynamic_cast<const ctrlButton*>(&ctrl) || dynamic_cast<const ctrlCheck*>(&ctrl)
           || dynamic_cast<const ctrlComboBox*>(&ctrl) || dynamic_cast<const ctrlEdit*>(&ctrl)
           || dynamic_cast<const ctrlProgress*>(&ctrl);
}

bool appliesMinHeights(const Window& parent)
{
    if(WindowAccess::isScaled(parent))
        return true;
    // Groups only arrange controls of their parent
    return dynamic_cast<const ctrlGroup*>(&parent) && parent.getParent() && appliesMinHeights(*parent.getParent());
}

bool arrangesControls(const Desktop& desktop)
{
    // A desktop with a page places everything itself in every frame (so the listed desktops, e.g. dskSelectMap, are
    // only arranged here when they have no page, i.e. on desktop builds without a touch device)
    if(WindowAccess::state(desktop).page)
        return false;
    // Every menu desktop of the game has a page on touch devices. Without a page this still arranges the menus derived
    // from dskMenuBase without menu buttons that only developers open (dskBenchmark, dskTest, dskTextureTest), and all
    // menus when the desktop has no page because the build has a touch module but the device is no touch device.
    if(const auto* menu = dynamic_cast<const dskMenuBase*>(&desktop))
        return !menu->hasMenuButtons();
    return dynamic_cast<const dskSelectMap*>(&desktop) || dynamic_cast<const dskGameLobby*>(&desktop)
           || dynamic_cast<const dskCampaignSelection*>(&desktop)
           || dynamic_cast<const dskCampaignMissionSelection*>(&desktop);
}

void applyMinHeight(Window& ctrl)
{
    ControlState& state = WindowAccess::state(ctrl);
    if(!(wantsMinHeight(ctrl) || state.forceMinHeight) || state.extraHeight > 0)
        return;
    const unsigned minHeight = minControlHeight();
    if(ctrl.getSize().y >= minHeight)
        return;
    state.extraHeight = minHeight - ctrl.getSize().y;
    ctrl.setPos(ctrl.getPos() - DrawPoint(0, static_cast<int>(state.extraHeight / 2)));
    ctrl.resize(ctrl.getSize() + Extent(0, state.extraHeight));
}

unsigned getExtraHeight(const Window& ctrl)
{
    return WindowAccess::state(ctrl).extraHeight;
}

void shiftControl(Window& ctrl, const int dy)
{
    ctrl.setPos(ctrl.getPos() + DrawPoint(0, dy));
    WindowAccess::state(ctrl).shiftY += dy;
}

void resetShift(Window& ctrl)
{
    ControlState& state = WindowAccess::state(ctrl);
    if(state.shiftY != 0)
        ctrl.setPos(ctrl.getPos() - DrawPoint(0, state.shiftY));
    state.shiftY = 0;
}

void arrangeControls(Window& wnd)
{
    WindowAccess::state(wnd).layoutDirty = false;
    arrange(wnd, static_cast<int>(wnd.getSize().y));
}

void arrange(Window& parent, const int screenHeight)
{
    resetShifts(parent);
    arrangeLevel(parent, 0, screenHeight);
}

void onWindowShown(IngameWindow& wnd)
{
    if(!isTouchDevice())
        return;
    // The window is larger with the skin: make sure it is still on the screen
    wnd.setPos(wnd.getPos());
}

unsigned short comboListMaxHeight(const unsigned short maxHeight, const unsigned rowHeight, const unsigned fontHeight)
{
    // Larger rows (touch): Show as many items as with the font height. How much of that fits on the screen is up to
    // PlaceComboList.
    if(rowHeight <= fontHeight)
        return maxHeight;
    const unsigned largerHeight = maxHeight * rowHeight / fontHeight;
    return static_cast<unsigned short>(std::min<unsigned>(std::max<unsigned>(maxHeight, largerHeight), 0xFFFF));
}

ComboListPlace placeComboList(const unsigned wantedHeight, const unsigned rowHeight, const int comboTop,
                              const int comboBottom)
{
    const auto wanted = static_cast<unsigned short>(std::min<unsigned>(wantedHeight, 0xFFFF));
    if(!isTouchDevice())
        return {wanted, false};
    // The list border (top and bottom) around the whole rows, like ctrlComboBox::Resize sums it up
    constexpr unsigned listBorder = 4;
    const Rect safe = getSafeArea();
    const int below = safe.bottom - comboBottom;
    const int above = comboTop - safe.top;
    if(static_cast<int>(wanted) <= below)
        return {wanted, false};
    const bool useAbove = above > below;
    const auto space = static_cast<unsigned>(std::max(useAbove ? above : below, 0));
    const unsigned rows = std::max(1u, rowHeight > 0 && space > listBorder ? (space - listBorder) / rowHeight : 0u);
    const unsigned fitted = listBorder + rows * std::max(1u, rowHeight);
    return {static_cast<unsigned short>(std::min<unsigned>(wanted, fitted)), useAbove};
}

void onControlAdded(Window& parent, Window& ctrl)
{
    markLayoutDirty(parent);
    // Not for the parts of a control (e.g. the buttons of a progress bar)
    if(appliesMinHeights(parent) && !wantsMinHeight(parent))
        applyMinHeight(ctrl);
    // A scroll panel takes over new controls of the window that it was asked to
    const ControlState& state = WindowAccess::state(parent);
    if(state.autoAdopt && state.autoAdoptHost && state.autoAdopt(ctrl.getID()))
        adopt(parent, ctrl.getID(), *state.autoAdoptHost);
}

void onControlRemoved(Window& parent)
{
    markLayoutDirty(parent);
}

void beforeRescale(Window& ctrl)
{
    // Take the added height back so the design size is scaled
    resetShift(ctrl);
    ControlState& state = WindowAccess::state(ctrl);
    if(state.extraHeight > 0)
    {
        ctrl.setPos(ctrl.getPos() + DrawPoint(0, static_cast<int>(state.extraHeight / 2)));
        ctrl.resize(ctrl.getSize() - Extent(0, state.extraHeight));
        state.extraHeight = 0;
    }
}

void afterRescale(Window& ctrl)
{
    applyMinHeight(ctrl);
}

void forceMinHeight(Window& ctrl)
{
    WindowAccess::state(ctrl).forceMinHeight = true;
    applyMinHeight(ctrl);
}

void onDesktopActivated(Desktop& desktop)
{
    ensurePage(desktop);
    if(MenuPage* page = getMenuPage(desktop))
        page->layout(desktop);
    else
    {
        if(arrangesControls(desktop))
            arrangeControls(desktop);
        layoutFooter(desktop);
    }
}

namespace {
    /// Keep the FPS counter inside the 12 px top game border, shifted left past rounded display corners
    void layoutFpsDisplay(Desktop& desktop)
    {
        if(!isTouchDevice())
            return;
        if(auto* fpsDisplay = desktop.getCtrl<ctrlText>(Desktop::fpsDisplayId))
        {
            const Extent screen = VIDEODRIVER.getRenderSize();
            const ScreenInsets insets = VIDEODRIVER.getScreenInsets();
            const int cornerInset = static_cast<int>(std::max(insets.top, insets.right));
            const int marginX = std::max(8, std::min(static_cast<int>(screen.x) / 4, cornerInset + 8));
            constexpr int marginY = 2;
            fpsDisplay->setPos(DrawPoint(static_cast<int>(screen.x) - marginX, marginY));
        }
    }
} // namespace

void onDesktopDraw(Desktop& desktop)
{
    // A page lays out in every frame, so it also follows controls that the desktop replaced
    if(MenuPage* page = getMenuPage(desktop))
        page->layout(desktop);
    else
    {
        // Controls were added or replaced
        if(WindowAccess::state(desktop).layoutDirty && arrangesControls(desktop))
            arrangeControls(desktop);
        layoutFooter(desktop);
    }
    layoutFpsDisplay(desktop);
}

void onDesktopResized(Desktop& desktop)
{
    // Window::Msg_ScreenResize has scaled the direct controls already; the page places everything anew
    if(MenuPage* page = getMenuPage(desktop))
        page->layout(desktop);
    else
    {
        if(arrangesControls(desktop))
            arrangeControls(desktop);
        layoutFooter(desktop);
    }
    layoutFpsDisplay(desktop);
}

} // namespace touch
