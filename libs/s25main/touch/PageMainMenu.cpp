// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RescaleWindowProp.h"
#include "controls/ctrlImage.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskMenuBase.h"
#include "drivers/VideoDriverWrapper.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include "touch/CreditsPage.h"
#include "touch/IntroPage.h"
#include "touch/MenuButtonsPage.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "touch/ZoomedImage.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace touch {

namespace {
    // The credits (dskCredits.cpp enum): the two headings at the top
    constexpr unsigned creditsHeadingId = 1;
    constexpr unsigned creditsSubHeadingId = 2;
    /// First heading this far below the safe area, the next one creditsHeadingStep further down (as in the design)
    constexpr int creditsHeadingTop = 6;
    constexpr int creditsHeadingStep = 23;
    /// Below this width the credits are laid out for the screen, above it they are at the places of the design
    constexpr int creditsCompactBelowWidth = 640;
    /// Distance of the text to the safe area, indent of the lines below their title, gap between the parts
    constexpr int creditsMargin = 16;
    constexpr int creditsColumnIndent = 12;
    constexpr int creditsHeadingGap = 16;
    /// Gap between the text of a page and its picture
    constexpr int creditsPictureGap = 16;
    /// Width and height of the menu buttons: wide enough for the texts, high enough for fingers
    constexpr int menuButtonWidth = 330;
    constexpr int menuButtonHeight = 42;
    /// Below this width of the safe area the block of buttons (and the logo) is centered, above it is left aligned
    constexpr int centerBelowWidth = 700;
    /// Distance between the logo and the buttons
    constexpr int logoGap = 12;
    /// Distance between two buttons in the compact layout
    constexpr int compactGap = 6;
    /// Distance in the compact layout where the design has a gap between two groups of buttons
    constexpr int compactSectionGap = 14;
    /// A distance in the design (800x600) that is larger than this separates two groups
    constexpr int designSectionGap = 30;
    /// Standard distance between two groups of buttons in the 800x600 design (larger gaps, such as before "Back" in
    /// single player, may shrink to this before the whole menu switches to compact spacing)
    constexpr int designSectionStep = 40;
    /// Without enough room (height of the area) the logo is not shown at all while the buttons scroll
    constexpr int hideLogoBelowHeight = 240;
    /// The logo is not shrunk below this zoom (1/3 is the smallest sharp step on a phone with 3x screen)
    constexpr double smallestLogoZoom = 0.33;
    // Column left of the ship in the background (see MenuShipLeftEdge): the logo and the buttons stay in it where the
    // screen is wide enough for a column of at least minColumnWidth buttons. Its measures are tighter than the compact
    // ones above. Buttons stay at least as high as a finger needs (MinControlHeight, 40).
    constexpr int tightButtonHeight = 40;
    constexpr int tightGap = 4;
    constexpr int tightSectionGap = 8;
    constexpr int tightLogoGap = 4;
    constexpr int tightTopMargin = 4;
    /// Narrowest button (and column) left of the ship. If even that does not fit the screen is too narrow (portrait
    /// phone): the layout then covers the ship as before
    constexpr int minColumnWidth = 200;
    /// The design of the menus: 22 pixel high buttons from y=180, the logo at (20, 20), on a 800x600 screen
    constexpr int designButtonHeight = 22;
    constexpr DrawPoint designBlockOrigin(115, 180);
    constexpr DrawPoint designLogoPos(20, 20);

    Rect makeRect(const int x, const int y, const int w, const int h)
    {
        return Rect(x, y, static_cast<unsigned>(std::max(0, w)), static_cast<unsigned>(std::max(0, h)));
    }

    bool overlaps(const Rect& a, const Rect& b)
    {
        return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    }

    bool inside(const Rect& area, const Rect& rect)
    {
        return rect.left >= area.left && rect.top >= area.top && rect.right <= area.right && rect.bottom <= area.bottom;
    }

    /// Zoom steps of the logo from large to small. A logo pixel covers a whole number of screen pixels at these steps:
    /// k/s of the size for s = GUI scale in whole steps (2 on an iPad, 3 on an iPhone). Without a scale (tests) 1 and
    /// 1/2.
    std::vector<double> logoZooms()
    {
        const auto scale = std::max<long>(1, std::lround(VIDEODRIVER.getGuiScale().percent() / 100.));
        std::vector<double> zooms;
        if(scale == 1)
            return {1., 0.5};
        for(long k = scale; k >= 1; --k)
        {
            const double zoom = static_cast<double>(k) / static_cast<double>(scale);
            if(zoom >= smallestLogoZoom || zooms.empty())
                zooms.push_back(zoom);
        }
        return zooms;
    }

    /// Where the layout puts everything
    struct Placement
    {
        bool logoShown = false;
        double zoom = 1.;
        Rect logo;
        /// The buttons: position and size of the whole block
        Rect block;
        const std::vector<int>* offsets = nullptr;
        /// Size of the buttons
        int buttonWidth = 0;
        int buttonHeight = menuButtonHeight;
        /// Height of the panel (the block is higher than that if the buttons scroll)
        int visibleHeight = 0;
    };

    /// The logo is a control of its own that can be zoomed: it replaces (and hides) the classic logo of the desktop.
    /// nullptr if the desktop has no logo.
    ZoomedImage* replaceLogo(Window& desktop)
    {
        const ITexture* classicLogo = LOADER.getImageN("logo", 0);
        for(ctrlImage* image : desktop.getCtrls<ctrlImage>())
        {
            if(!classicLogo || image->getImage() != classicLogo)
                continue;
            image->setVisible(false);
            return desktop.addCtrl(std::make_unique<ZoomedImage>(&desktop, pageLogoId, image->getPos(),
                                                                 const_cast<ITexture*>(image->getImage()), ""));
        }
        return nullptr;
    }

    /// Place the zoomed logo so that its image covers `target`
    void placeLogo(ZoomedImage& logo, const Rect& target, const double zoom)
    {
        logo.setZoom(static_cast<float>(zoom));
        // The position of the control: the image rectangle (its origin may differ from 0) moves with the zoom
        const Rect imageRect = logo.getImageRect();
        const DrawPoint originOffset(static_cast<int>(std::lround(imageRect.left * zoom)),
                                     static_cast<int>(std::lround(imageRect.top * zoom)));
        place(logo, target.getOrigin() - originOffset, target.getSize());
    }

    /// Widest "Back" button of the intro and the credits (it is alone in its row)
    constexpr unsigned maxSingleBackWidth = 260;
} // namespace

MenuButtonsPage::MenuButtonsPage(dskMenuBase& menu, std::vector<std::pair<unsigned, int>> buttons)
    : menu_(menu), buttons_(std::move(buttons))
{
    std::vector<unsigned> ids;
    for(const auto& button : buttons_)
        ids.push_back(button.first);
    body_.create(menu, pageBodyId, ids);
    // The buttons are the whole column, placed at x = 0, the bar is beside it
    body_.setBarOutside();
    logo_ = replaceLogo(menu);
}

void MenuButtonsPage::layout(Desktop&)
{
    const Rect safe = getSafeArea();
    const int footerTop = layoutMenuFooter(menu_);
    const int areaBottom = std::max(safe.top + 1, std::min(safe.bottom, footerTop - pageGap));
    const Rect area = makeRect(safe.left, safe.top, static_cast<int>(safe.getSize().x), areaBottom - safe.top);
    const int areaWidth = static_cast<int>(area.getSize().x);
    const int barReserve = static_cast<int>(PageBody::barReserve());

    // The buttons that exist with their design position
    std::vector<Window*> buttons;
    std::vector<int> designY;
    unsigned widestText = static_cast<unsigned>(minColumnWidth);
    for(const auto& [id, y] : buttons_)
    {
        if(Window* button = menu_.getCtrl<Window>(id))
        {
            buttons.push_back(button);
            designY.push_back(y);
            if(const auto* textButton = dynamic_cast<const ctrlTextButton*>(button))
                widestText = std::max(widestText, buttonTextWidth(*textButton));
        }
    }

    // The ship of the background: where the screen has room for a column of buttons left of it (landscape phones,
    // small windows, wide screens) logo and buttons stay in that column, the right half of the picture stays free.
    // The column has to be wide enough for the longest text. Where it is not (portrait phone) the layout covers the
    // ship as it always did.
    const int shipLimit = menuShipLeftEdge(menu_.getDrawRect()) - menuShipGap;
    const bool avoidShip = shipLimit - (area.left + pageMargin) >= static_cast<int>(widestText);
    const int limit = avoidShip ? std::min(area.right, shipLimit) : area.right;
    // Everything of the page has to be inside of this
    const Rect column = makeRect(area.left, area.top, limit - area.left, areaBottom - area.top);

    struct Spacing
    {
        std::vector<int> offsets;
        int buttonHeight = menuButtonHeight;
        int logoSpacing = logoGap;
        int topInset = pageTopMargin;
        bool natural = false;

        int height() const { return offsets.empty() ? 0 : offsets.back() + buttonHeight; }
    };

    const auto makeNaturalSpacing = [&](const bool capSections) {
        Spacing s;
        s.buttonHeight = menuButtonHeight;
        s.logoSpacing = logoGap;
        s.topInset = pageTopMargin;
        s.natural = true;
        int designOffset = 0;
        for(std::size_t i = 0; i < designY.size(); ++i)
        {
            if(i > 0)
            {
                const int step = designY[i] - designY[i - 1];
                designOffset += capSections ? std::min(step, designSectionStep) : step;
            }
            s.offsets.push_back(designOffset * menuButtonHeight / designButtonHeight);
        }
        return s;
    };
    const auto makeCompactSpacing = [&](const int btnHeight, const int btnGap, const int secGap, const int logoSp,
                                        const int topIn) {
        Spacing s;
        s.buttonHeight = btnHeight;
        s.logoSpacing = logoSp;
        s.topInset = topIn;
        s.natural = false;
        for(std::size_t i = 0; i < designY.size(); ++i)
        {
            if(i == 0)
                s.offsets.push_back(0);
            else
            {
                const int gap = designY[i] - designY[i - 1] > designSectionGap ? secGap : btnGap;
                s.offsets.push_back(s.offsets.back() + btnHeight + gap);
            }
        }
        return s;
    };

    const Spacing naturalSpacing = makeNaturalSpacing(false);
    const Spacing cappedSpacing = makeNaturalSpacing(true);
    const Spacing compactSpacing =
      makeCompactSpacing(menuButtonHeight, compactGap, compactSectionGap, logoGap, pageTopMargin);
    const Spacing tightSpacing =
      makeCompactSpacing(tightButtonHeight, tightGap, tightSectionGap, tightLogoGap, tightTopMargin);
    const Spacing& denseSpacing = avoidShip ? tightSpacing : compactSpacing;

    const bool centered = areaWidth < centerBelowWidth;
    // Width of the buttons. Next to the ship they use the column up to the ship (the scroll bar only takes room if the
    // buttons scroll), elsewhere the bar always has its space.
    const auto buttonWidthFor = [&](const bool scrolls) {
        if(avoidShip)
            return std::max(1, std::min(menuButtonWidth, limit - area.left - pageMargin - (scrolls ? barReserve : 0)));
        return std::max(1, std::min(menuButtonWidth, areaWidth - 2 * pageMargin - barReserve));
    };

    // The design positions on this screen
    const Extent renderSize = VIDEODRIVER.getRenderSize();
    const DrawPoint scaledLogo = ScaleWindowPropUp::scale(designLogoPos, renderSize);
    const DrawPoint scaledBlock = ScaleWindowPropUp::scale(designBlockOrigin, renderSize);
    const bool portrait = menu_.getSize().x < menu_.getSize().y;

    // The logo: size of its image and the offset of the image from the position of the control
    const bool hasLogo = logo_ && logo_->getImageRect().getSize().x > 0 && logo_->getImageRect().getSize().y > 0;
    const Rect imageRect = logo_ ? logo_->getImageRect() : Rect();
    const auto logoSize = [&](const double zoom) {
        return Extent(static_cast<unsigned>(std::lround(imageRect.getSize().x * zoom)),
                      static_cast<unsigned>(std::lround(imageRect.getSize().y * zoom)));
    };
    const auto logoTopLeft = [&](const double zoom, const Spacing& spacing, const bool pinLogoToTop = false) {
        const Extent size = logoSize(zoom);
        const int width = static_cast<int>(size.x);
        if(avoidShip)
        {
            // Left aligned with the safe area; on a large screen at the place of the design as long as it is left of
            // the ship. Compact layouts start right at the top.
            int x = area.left + pageMargin;
            if(!centered && std::max(scaledLogo.x, x) + width <= limit)
                x = std::max(scaledLogo.x, x);
            const int y = area.top + spacing.topInset;
            return DrawPoint(x, !spacing.natural || centered || pinLogoToTop ? y : std::max(scaledLogo.y, y));
        }
        if(centered)
            return DrawPoint(area.left + (areaWidth - width) / 2, area.top + spacing.topInset);
        DrawPoint pos(std::max(scaledLogo.x, area.left + pageMargin),
                      !spacing.natural || pinLogoToTop ? area.top + spacing.topInset :
                                                         std::max(scaledLogo.y, area.top + spacing.topInset));
        pos.x = std::max(area.left, std::min(pos.x, area.right - width));
        return pos;
    };
    const auto blockXFor = [&](const int buttonWidth, const bool scrolls) {
        const int bar = scrolls ? barReserve : 0;
        const int defaultX = portrait ? logoTopLeft(1., naturalSpacing).x : scaledBlock.x;
        const int x = std::max(defaultX, area.left + pageMargin);
        if(avoidShip)
        {
            // Left aligned with the safe area; on a large screen at the place of the design as long as it is left of
            // the ship
            return !centered && x + buttonWidth + bar <= limit ? x : area.left + pageMargin;
        }
        if(centered)
            return area.left + (areaWidth - buttonWidth) / 2;
        return std::max(area.left, std::min(x, area.right - buttonWidth - barReserve));
    };

    // The attempts, the first one that fits wins
    const std::vector<double> zooms = logoZooms();
    Placement result;
    bool found = false;
    const auto tryStacked = [&](const double zoom, const Spacing& spacing, const bool pinLogoToTop = false) {
        Placement p;
        p.zoom = zoom;
        p.offsets = &spacing.offsets;
        p.buttonWidth = buttonWidthFor(false);
        p.buttonHeight = spacing.buttonHeight;
        p.logoShown = hasLogo;
        if(hasLogo)
            p.logo = Rect(logoTopLeft(zoom, spacing, pinLogoToTop), logoSize(zoom));
        const int logoBottom = hasLogo ? p.logo.bottom : area.top + spacing.topInset - spacing.logoSpacing;
        const int minY = logoBottom + spacing.logoSpacing;
        const int height = spacing.height();
        const int y = spacing.natural ? std::max(std::min(scaledBlock.y, column.bottom - height), minY) : minY;
        p.block = makeRect(blockXFor(p.buttonWidth, false), y, p.buttonWidth, height);
        p.visibleHeight = height;
        const bool fits =
          inside(column, p.block) && (!hasLogo || (inside(column, p.logo) && !overlaps(p.logo, p.block)));
        if(fits)
        {
            result = p;
            found = true;
        }
        return fits;
    };
    const auto tryBeside = [&](const double zoom, const Spacing& spacing) {
        const Extent size = logoSize(zoom);
        const int height = spacing.height();
        Placement p;
        p.zoom = zoom;
        p.offsets = &spacing.offsets;
        p.buttonWidth = buttonWidthFor(false);
        p.buttonHeight = spacing.buttonHeight;
        p.logoShown = true;
        p.logo = Rect(DrawPoint(area.left + pageMargin, area.top + spacing.topInset), size);
        p.block = makeRect(p.logo.right + pageMargin, area.top + spacing.topInset, p.buttonWidth, height);
        p.visibleHeight = height;
        if(!hasLogo || !inside(column, p.block) || !inside(column, p.logo))
            return false;
        result = p;
        found = true;
        return true;
    };

    const auto tryNatural = [&](const Spacing& spacing) {
        return tryStacked(zooms.front(), spacing, false) || tryStacked(zooms.front(), spacing, true);
    };
    if(!tryNatural(naturalSpacing) && !tryNatural(cappedSpacing) && !tryStacked(zooms.front(), compactSpacing))
    {
        for(std::size_t i = 0; i < zooms.size() && !found; ++i)
            tryStacked(zooms[i], denseSpacing);
        for(std::size_t i = 0; i < zooms.size() && !found; ++i)
            tryBeside(zooms[i], denseSpacing);
    }
    if(!found)
    {
        // Last resort: the smallest logo on top and the buttons scroll below it
        Placement p;
        p.zoom = zooms.back();
        p.offsets = &denseSpacing.offsets;
        p.buttonWidth = buttonWidthFor(true);
        p.buttonHeight = denseSpacing.buttonHeight;
        p.logoShown = hasLogo && area.getSize().y >= static_cast<unsigned>(hideLogoBelowHeight);
        if(p.logoShown)
            p.logo = Rect(logoTopLeft(p.zoom, denseSpacing, true), logoSize(p.zoom));
        const int top = p.logoShown ? p.logo.bottom + denseSpacing.logoSpacing : area.top + denseSpacing.topInset;
        p.visibleHeight = std::max(1, area.bottom - top);
        p.block = makeRect(blockXFor(p.buttonWidth, true), top, p.buttonWidth, denseSpacing.height());
        result = p;
    }

    // Apply
    body_.setBounds(
      makeRect(result.block.left, result.block.top, result.buttonWidth + barReserve, result.visibleHeight));
    body_.setContentHeight(result.block.getSize().y);
    const std::vector<int>& offsets = *result.offsets;
    for(std::size_t i = 0; i < buttons.size(); ++i)
    {
        place(*buttons[i], DrawPoint(0, offsets[i]),
              Extent(static_cast<unsigned>(result.buttonWidth), static_cast<unsigned>(result.buttonHeight)));
    }
    if(logo_)
    {
        logo_->setVisible(result.logoShown);
        if(result.logoShown)
            placeLogo(*logo_, result.logo, result.zoom);
    }
}

IntroPage::IntroPage(Desktop& intro) : dsk_(intro), logo_(replaceLogo(intro)) {}

void IntroPage::layout(Desktop&)
{
    const Rect safe = getSafeArea();
    const FooterResult footer = layoutFooter(safe, {ctrls(dsk_, {introBackId})}, true, maxSingleBackWidth);
    if(!logo_)
        return;

    // The logo above the button: the largest sharp zoom that fits, at the place of the design or centered
    const int bottom = footer.top - pageGap;
    const Rect area = makeRect(safe.left, safe.top, static_cast<int>(safe.getSize().x), bottom - safe.top);
    const int areaWidth = static_cast<int>(area.getSize().x);
    const bool centered = areaWidth < centerBelowWidth;
    const DrawPoint scaledLogo = ScaleWindowPropUp::scale(designLogoPos, VIDEODRIVER.getRenderSize());
    const Rect imageRect = logo_->getImageRect();
    bool shown = false;
    if(imageRect.getSize().x > 0 && imageRect.getSize().y > 0)
    {
        for(const double zoom : logoZooms())
        {
            const Extent size(static_cast<unsigned>(std::lround(imageRect.getSize().x * zoom)),
                              static_cast<unsigned>(std::lround(imageRect.getSize().y * zoom)));
            DrawPoint pos;
            if(centered)
                pos = DrawPoint(area.left + (areaWidth - static_cast<int>(size.x)) / 2, area.top + pageTopMargin);
            else
            {
                pos = DrawPoint(std::max(scaledLogo.x, area.left + pageMargin),
                                std::max(scaledLogo.y, area.top + pageTopMargin));
                pos.x = std::max(area.left, std::min(pos.x, area.right - static_cast<int>(size.x)));
            }
            const Rect target(pos, size);
            if(inside(area, target))
            {
                placeLogo(*logo_, target, zoom);
                shown = true;
                break;
            }
        }
    }
    logo_->setVisible(shown);
}

void CreditsPage::layout(Desktop&)
{
    const Rect safe = getSafeArea();
    layoutFooter(safe, {ctrls(dsk_, {creditsBackId})}, true, maxSingleBackWidth);
    // The two headings stay below the notch and in the middle of the safe area
    const int centerX = safe.left + static_cast<int>(safe.getSize().x) / 2;
    int y = safe.top + creditsHeadingTop;
    for(const unsigned id : {creditsHeadingId, creditsSubHeadingId})
    {
        if(auto* heading = dsk_.getCtrl<ctrlText>(id))
        {
            const DrawPoint pos(centerX, y);
            if(heading->getPos() != pos)
                heading->setPos(pos);
        }
        y += creditsHeadingStep;
    }
}

CreditsMetrics computeCreditsMetrics(const Extent& screenSize, const Rect& safeArea, const unsigned largeFontHeight)
{
    if(static_cast<int>(screenSize.x) >= creditsCompactBelowWidth)
        return CreditsMetrics{
          false, 40, 100, {60, 410}, 150, static_cast<int>(screenSize.x), static_cast<int>(screenSize.y)};
    // Narrow screen: everything lies in the safe area, below the two headings
    const int left = safeArea.left + creditsMargin;
    const int right = safeArea.right - creditsMargin;
    const int titleY =
      safeArea.top + creditsHeadingTop + creditsHeadingStep + static_cast<int>(largeFontHeight) + creditsHeadingGap;
    CreditsMetrics metrics;
    metrics.compact = true;
    metrics.titleX = left;
    metrics.titleY = titleY;
    metrics.columnX[0] = left + creditsColumnIndent;
    metrics.columnX[1] = left + (right - left) / 2;
    metrics.lineY = titleY + static_cast<int>(largeFontHeight) + creditsHeadingGap;
    metrics.right = right;
    metrics.bottom = safeArea.bottom - pageBottomMargin - static_cast<int>(pageControlHeight()) - pageGap;
    return metrics;
}

CreditsMetrics getCreditsMetrics()
{
    if(!isTouchDevice() || !LargeFont)
        return CreditsMetrics{false, 40, 100, {60, 410}, 150, 0, 0};
    return computeCreditsMetrics(VIDEODRIVER.getRenderSize(), getSafeArea(), LargeFont->getHeight());
}

std::optional<DrawPoint> placeCreditsPicture(const CreditsMetrics& metrics, const Extent& screenSize,
                                             const int textBottom, const Extent& pictureSize)
{
    if(!metrics.compact)
        return DrawPoint(static_cast<int>(screenSize.x) - 300, 70);
    // Below the text, in the middle, if it fits above the "Back" button
    const int y = textBottom + creditsPictureGap;
    if(y + static_cast<int>(pictureSize.y) > metrics.bottom)
        return std::nullopt;
    return DrawPoint((static_cast<int>(screenSize.x) - static_cast<int>(pictureSize.x)) / 2, y);
}

} // namespace touch
