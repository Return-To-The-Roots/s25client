// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlText.h"
#include "desktops/Desktop.h"
#include "desktops/dskMenuBase.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "touch/MenuPage.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include <RescaleWindowProp.h>
#include <algorithm>
#include <cmath>

namespace touch {

namespace {
    /// Design of the button list of dskMenuBase::AddMenuButton: 22 pixel high buttons starting at y=180 on a 800x600
    /// screen
    constexpr DrawPoint menuButtonsOrigin(115, 180);
    constexpr Extent designButtonSize(220, 22);
    /// The menu buttons keep their size in landscape and portrait instead of being stretched with the screen,
    /// large enough for fingers (42pt). They are placed as a block below the logo
    constexpr Extent fixedButtonSize(330, 42);
    /// Position of the RTTR logo in the main menus
    constexpr DrawPoint logoPos(20, 20);
    /// Footer of the menus (version, address, copyright), see LayoutMenuFooter
    /// Distance to the safe area at the left and the right (round corners cut off text)
    constexpr int footerSideMargin = 24;
    /// Distance of the texts above the bottom edge of the screen where there is no home indicator
    constexpr int footerBottomMargin = 4;
    /// With a home indicator (auto-hidden) the texts sit just above the bottom edge; side margins clear rounded corners
    constexpr int footerHomeIndicatorClearance = 6;
    /// Smallest distance between two texts in a line
    constexpr int footerTextGap = 16;
    /// Distance between two lines
    constexpr int footerLineGap = 2;
    /// Horizontal position (0..1) in the background of the RTTR menus that keeps its relative position on the screen
    /// when the sides are cut off on narrow (portrait) screens. The ship is on the right, so it stays visible
    constexpr double menuBackgroundFocusX = 0.7;
    /// Nearly square screens (aspect from menuBackgroundSquareFrom to menuBackgroundSquareTo) move the focus smoothly
    /// to the left edge of the image (focus 0): the ship then sits further right and leaves room for a column of
    /// buttons on its left. Narrower screens keep menuBackgroundFocusX.
    constexpr double menuBackgroundSquareFrom = 0.8;
    constexpr double menuBackgroundSquareTo = 1.0;
    /// How much the background may be compressed horizontally before the sides are cut off
    constexpr double menuBackgroundMaxCompression = 1.6;
    constexpr double defaultBackgroundFocusX = 0.5;
    /// Like a 4:3 image on a square screen
    constexpr double defaultBackgroundMaxCompression = 4. / 3.;
    /// Left edge of the ship in the menu background (menu.bmp, 1920x1080), as a fraction of the image width. Measured
    /// on the image: the left sail starts at about 54 % and the right edge of the ship is at about 88 %.
    constexpr double menuShipLeftFraction = 0.54;
    /// Size of the menu background if the game files are missing (tests): menu.bmp is 1920x1080
    constexpr Extent fallbackMenuBackgroundSize(1920, 1080);

    double menuFocusFor(const double screenAspect)
    {
        const double t = std::clamp(
          (screenAspect - menuBackgroundSquareFrom) / (menuBackgroundSquareTo - menuBackgroundSquareFrom), 0., 1.);
        return menuBackgroundFocusX * (1. - t);
    }

    /// The part of the background that is shown: left edge and width in image pixels. Width is the whole image if
    /// nothing is cut off.
    struct BackgroundCrop
    {
        int srcLeft;
        int srcWidth;
        bool cropped;
    };

    /// Stretch the image to the screen, but compress it horizontally at most by maxCompression. On narrower (portrait)
    /// screens the sides are cut off instead.
    BackgroundCrop cropBackground(const Extent& imgSize, const Extent& dstSize, const bool isMenuBackground)
    {
        const double maxCompression = isMenuBackground ? menuBackgroundMaxCompression : defaultBackgroundMaxCompression;
        const double imgAspect = static_cast<double>(imgSize.x) / imgSize.y;
        const double dstAspect = static_cast<double>(dstSize.x) / std::max(1u, dstSize.y);
        if(dstAspect * maxCompression >= imgAspect)
            return {0, static_cast<int>(imgSize.x), false};
        const double focusX = isMenuBackground ? menuFocusFor(dstAspect) : defaultBackgroundFocusX;
        const auto srcWidth = static_cast<int>(std::lround(imgSize.y * dstAspect * maxCompression));
        // The focus point stays at the same relative position as on the full image
        const auto srcLeft = static_cast<int>(std::lround((imgSize.x - srcWidth) * focusX));
        const int maxLeft = static_cast<int>(imgSize.x) - srcWidth;
        return {std::clamp(srcLeft, 0, maxLeft), srcWidth, true};
    }
} // namespace

bool drawBackground(const Desktop& desktop, glArchivItem_Bitmap& background)
{
    if(!isTouchDevice())
        return false;
    const bool isMenuBackground = &background == LOADER.getImageN("menu", 0);
    const Rect dstArea = desktop.getDrawRect();
    const Extent imgSize = background.getSize();
    const BackgroundCrop crop = cropBackground(imgSize, dstArea.getSize(), isMenuBackground);
    if(!crop.cropped)
        return false;
    background.draw(dstArea, Rect(DrawPoint(crop.srcLeft, 0), Extent(crop.srcWidth, imgSize.y)));
    return true;
}

int menuShipLeftEdge(const Rect& desktopArea)
{
    const glArchivItem_Bitmap* menuImage = LOADER.getImageN("menu", 0);
    const Extent imgSize = (menuImage && menuImage->getSize().x > 0 && menuImage->getSize().y > 0) ?
                             menuImage->getSize() :
                             fallbackMenuBackgroundSize;
    const BackgroundCrop crop = cropBackground(imgSize, desktopArea.getSize(), true);
    const double shipInImage = menuShipLeftFraction * imgSize.x;
    const double onScreen = (shipInImage - crop.srcLeft) / crop.srcWidth * desktopArea.getSize().x;
    return desktopArea.left + static_cast<int>(std::lround(onScreen));
}

void layoutMenuButtons(dskMenuBase& menu, const std::vector<std::pair<unsigned, int>>& buttons)
{
    if(!isTouchDevice())
        return;
    // The page of the desktop places the buttons itself
    if(getMenuPage(menu))
        return;
    // The block starts where it would on a stretched 800x600 screen, the distances between the buttons grow
    // with the button height only. In portrait it is aligned with the logo at the left edge, so it does not
    // cover the ship of the background
    const Extent renderSize = VIDEODRIVER.getRenderSize();
    DrawPoint origin = ScaleWindowPropUp::scale(menuButtonsOrigin, renderSize);
    if(menu.getSize().x < menu.getSize().y)
        origin.x = ScaleWindowPropUp::scale(logoPos, renderSize).x;
    for(const auto& [id, designY] : buttons)
    {
        if(auto* button = menu.getCtrl<ctrlButton>(id))
        {
            const int offsetY = (designY - menuButtonsOrigin.y) * fixedButtonSize.y / designButtonSize.y;
            button->setPos(origin + DrawPoint(0, offsetY));
            button->resize(fixedButtonSize);
        }
    }
}

int layoutMenuFooter(dskMenuBase& menu)
{
    if(!isTouchDevice())
        return static_cast<int>(VIDEODRIVER.getRenderSize().y);
    auto* version = menu.getCtrl<ctrlText>(dskMenuBase::ID_txtVersion);
    auto* url = menu.getCtrl<ctrlText>(dskMenuBase::ID_txtURL);
    auto* copyright = menu.getCtrl<ctrlText>(dskMenuBase::ID_txtCopyright);
    if(!version || !url || !copyright || !version->getFont())
        return static_cast<int>(VIDEODRIVER.getRenderSize().y);

    const Rect safe = getSafeArea();
    const int left = safe.left + footerSideMargin;
    const int right = safe.right - footerSideMargin;
    const int available = std::max(1, right - left);
    const int centerX = (left + right) / 2;
    // The texts sit at the bottom of the screen, just above the home indicator, not above the whole inset
    const int screenBottom = static_cast<int>(VIDEODRIVER.getRenderSize().y);
    const int bottomInset = std::max(0, screenBottom - safe.bottom);
    const int bottom = screenBottom - std::max(footerBottomMargin, std::min(bottomInset, footerHomeIndicatorClearance));
    const int height = static_cast<int>(version->getFont()->getHeight());
    const auto widthOf = [](const ctrlText& text) {
        return static_cast<int>(text.getFont()->getWidth(text.getText()));
    };
    const int wV = widthOf(*version);
    const int wU = widthOf(*url);
    const int wC = widthOf(*copyright);

    // The anchor of a text is the point its format refers to (left, center or right end of the bottom line)
    const auto put = [](ctrlText& text, const DrawPoint& anchor, const bool visible, const unsigned short maxWidth) {
        // A shift of the arrangement of a desktop without a page does not count anymore
        resetShift(text);
        if(text.getPos() != anchor)
            text.setPos(anchor);
        text.setVisible(visible);
        text.setMaxWidth(maxWidth);
    };
    constexpr unsigned short noLimit = 0xFFFF;

    const bool urlFits = wV + wU + wC + 2 * footerTextGap <= available && left + wV + footerTextGap <= centerX - wU / 2
                         && centerX + wU / 2 + footerTextGap <= right - wC;
    if(urlFits || wV + wC + footerTextGap <= available)
    {
        put(*version, DrawPoint(left, bottom), true, noLimit);
        put(*url, DrawPoint(centerX, bottom), urlFits, noLimit);
        put(*copyright, DrawPoint(right, bottom), true, noLimit);
        return bottom - height;
    }
    // Two lines: the version below, the copyright above, both centered. A text that is wider than the room is cut
    const auto limit = static_cast<unsigned short>(std::min(available, static_cast<int>(noLimit) - 1));
    const int shownV = std::min(wV, available);
    const int shownC = std::min(wC, available);
    put(*version, DrawPoint(centerX - shownV / 2, bottom), true, wV > available ? limit : noLimit);
    put(*url, DrawPoint(centerX, bottom), false, noLimit);
    put(*copyright, DrawPoint(centerX + shownC / 2, bottom - height - footerLineGap), true,
        wC > available ? limit : noLimit);
    return bottom - 2 * height - footerLineGap;
}

} // namespace touch
