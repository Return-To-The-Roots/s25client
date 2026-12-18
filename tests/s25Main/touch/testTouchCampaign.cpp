// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Touch pages of the campaign selection and the mission selection (step 09 of the menu plan)

#include "PointOutput.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlImageButton.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/Desktop.h"
#include "desktops/dskCampaignMissionSelection.h"
#include "desktops/dskCampaignSelection.h"
#include "drivers/VideoDriverWrapper.h"
#include "layoutSizes.h"
#include "lua/CampaignDataLoader.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "network/CreateServerInfo.h"
#include "ogl/glFont.h"
#include "touch/CampaignMissionPage.h"
#include "touch/CampaignSelectionPage.h"
#include "touch/MenuPage.h"
#include "touch/PageTools.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameData/CampaignDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>
#include <vector>

namespace {
/// An empty desktop to switch to at the end, so the campaign desktops are destroyed before the screen changes back
class EmptyDesktop : public Desktop
{
public:
    EmptyDesktop() : Desktop(nullptr) {}
};

struct CampaignFixture : uiHelper::Fixture
{
    touch::TouchDeviceOverride touchDevice{true};
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;
    const CreateServerInfo csi{ServerType::Local, 3665, "Campaign"};
    rttr::test::TmpFolder tmp;
    rttr::test::LogAccessor logAcc;
    CampaignDescription campaign;

    CampaignFixture()
    {
        // 12 maps of the game (2 pages), no selection map: the mission list
        {
            boost::nowide::ofstream file(tmp / "campaign.lua");
            file << R"(campaign = {
                version = "1", author = "Test", name = "Test campaign", shortDescription = "Short",
                longDescription = "Long", maxHumanPlayers = 1, difficulty = "easy",
                mapFolder = "<RTTR_RTTR>/MAPS/OTHER", luaFolder = "<RTTR_RTTR>/MAPS/OTHER",
                maps = {"Bergruft.swd", "DEUTSCHN.SWD", "DASBLATT.SWD", "CALANDRA.SWD", "SIEDLE7.SWD", "Oase2.swd",
                        "INSEL6-6.SWD", "ALASKA.SWD", "ARCTIC.SWD", "ATLANTIS.SWD", "ATOLL.SWD", "BANANA.SWD"}
            }
            function getRequiredLuaVersion() return )"
                 << CampaignDataLoader::getVersion() << R"( end
            )";
        }
        CampaignDataLoader loader(campaign, tmp);
        BOOST_TEST_REQUIRE(loader.load());
    }

    ~CampaignFixture()
    {
        WINDOWMANAGER.switchTo(std::make_unique<EmptyDesktop>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
    }

    static void setScreen(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        uiHelper::getVideoDriver()->screenInsets_ = insets;
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }

    dskCampaignSelection* showCampaigns(const layoutSizes::Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        setScreen(size, insets);
        auto* desktop =
          static_cast<dskCampaignSelection*>(WINDOWMANAGER.switchTo(std::make_unique<dskCampaignSelection>(csi)));
        // The table is filled by a timer
        WINDOWMANAGER.draw();
        WINDOWMANAGER.draw();
        return desktop;
    }

    dskCampaignMissionSelection* showMissions(const layoutSizes::Size& size,
                                              const ScreenInsets& insets = ScreenInsets{})
    {
        setScreen(size, insets);
        auto* desktop = static_cast<dskCampaignMissionSelection*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskCampaignMissionSelection>(csi, campaign)));
        WINDOWMANAGER.draw();
        return desktop;
    }
};

struct ScreenCase
{
    layoutSizes::Size size;
    ScreenInsets insets;
};
std::vector<ScreenCase> allScreens()
{
    std::vector<ScreenCase> cases;
    for(const auto& size : layoutSizes::sizes)
        cases.push_back({size, ScreenInsets{}});
    for(const auto& inset : layoutSizes::insetCases)
        cases.push_back({inset.size, inset.insets});
    return cases;
}

bool inside(const Rect& inner, const Rect& outer)
{
    return inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right
           && inner.bottom <= outer.bottom;
}

bool overlap(const Rect& a, const Rect& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

/// The visible buttons of the shown mission page
std::vector<const ctrlButton*> missionButtons(const dskCampaignMissionSelection& desktop)
{
    std::vector<const ctrlButton*> result;
    for(const ctrlGroup* group : desktop.getCtrls<ctrlGroup>())
    {
        if(group->getID() < 9 || !group->isVisible())
            continue;
        for(const ctrlButton* button : group->getCtrls<ctrlButton>())
            result.push_back(button);
    }
    return result;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchCampaign, CampaignFixture)

BOOST_AUTO_TEST_CASE(CampaignIdsMatch)
{
    // The pages know these ids (see PageCampaign.cpp)
    auto* campaigns = showCampaigns({1194, 834, "iPad landscape"});
    BOOST_TEST(campaigns->getCtrl<ctrlText>(0) != nullptr);
    BOOST_TEST(campaigns->getCtrl<ctrlTable>(1) != nullptr);
    BOOST_TEST(campaigns->getCtrl<ctrlText>(2) != nullptr);
    BOOST_TEST(campaigns->getCtrl<ctrlMultiline>(3) != nullptr);
    BOOST_TEST(campaigns->getCtrl<ctrlTextButton>(4) != nullptr);
    BOOST_TEST(campaigns->getCtrl<ctrlTextButton>(5) != nullptr);
    BOOST_TEST(dynamic_cast<touch::CampaignSelectionPage*>(touch::getMenuPage(*campaigns)) != nullptr);

    auto* missions = showMissions({1194, 834, "iPad landscape"});
    BOOST_TEST(missions->getCtrl<ctrlTextButton>(0) != nullptr);
    for(const unsigned id : {3u, 4u, 6u, 7u})
        BOOST_TEST(missions->getCtrl<ctrlImageButton>(id) != nullptr);
    BOOST_TEST(missions->getCtrl<ctrlText>(5) != nullptr);
    BOOST_TEST(missions->getCtrl<ctrlText>(8) != nullptr);
    BOOST_TEST(missions->getCtrl<ctrlGroup>(9) != nullptr);
    BOOST_TEST(missionButtons(*missions).size() == 10u);
    BOOST_TEST(dynamic_cast<touch::CampaignMissionPage*>(touch::getMenuPage(*missions)) != nullptr);
}

BOOST_AUTO_TEST_CASE(CampaignSelectionUsesTheWidth)
{
    {
        auto* menu = showCampaigns({1194, 834, "iPad landscape"});
        const Rect table = menu->getCtrl<ctrlTable>(1)->getDrawRect();
        const Rect description = menu->getCtrl<ctrlMultiline>(3)->getDrawRect();
        BOOST_TEST(description.left >= table.right);
        BOOST_TEST(description.top < table.bottom);
        // The preview is right of the table as well
        const auto image = touch::getMenuPage(*menu)->imageRect();
        BOOST_TEST_REQUIRE(image.has_value());
        BOOST_TEST(image->first.left >= table.right);
        BOOST_TEST(image->first.bottom <= description.top);
    }
    {
        auto* menu = showCampaigns({375, 812, "iPhone portrait"});
        const Rect table = menu->getCtrl<ctrlTable>(1)->getDrawRect();
        const Rect description = menu->getCtrl<ctrlMultiline>(3)->getDrawRect();
        const auto image = touch::getMenuPage(*menu)->imageRect();
        BOOST_TEST_REQUIRE(image.has_value());
        BOOST_TEST(image->first.top >= table.bottom);
        BOOST_TEST(description.top >= image->first.bottom);
        BOOST_TEST(description.left == table.left);
    }
    for(const ScreenCase& c : allScreens())
    {
        auto* menu = showCampaigns(c.size, c.insets);
        const Rect safe = touch::getSafeArea();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            const Rect back = menu->getCtrl<Window>(4)->getDrawRect();
            const Rect next = menu->getCtrl<Window>(5)->getDrawRect();
            BOOST_TEST(inside(back, safe));
            BOOST_TEST(inside(next, safe));
            BOOST_TEST(!overlap(back, next));
            BOOST_TEST(back.left < next.left);
        }
    }
}

BOOST_AUTO_TEST_CASE(CampaignContentHasTheSameMarginOnBothSides)
{
    // The scroll bar lies in the margin: the margin left and right of the table, the preview and the texts is the same
    // (bar visible or not) and wide enough for the bar
    for(const ScreenCase& c : allScreens())
    {
        auto* menu = showCampaigns(c.size, c.insets);
        auto* page = dynamic_cast<touch::CampaignSelectionPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        const Rect box = page->panel().getDrawRect();
        const Rect table = menu->getCtrl<ctrlTable>(1)->getDrawRect();
        const Rect description = menu->getCtrl<ctrlMultiline>(3)->getDrawRect();
        const auto image = page->imageRect();
        BOOST_TEST_REQUIRE(image.has_value());
        const int right = std::max({table.right, description.right, image->first.right});
        const int left = std::min({table.left, description.left, image->first.left});
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            BOOST_TEST(std::abs((left - box.left) - (box.right - right)) <= 1);
            BOOST_TEST(left - box.left >= static_cast<int>(touch::ScrollPanel::scrollBarWidth));
        }
    }
}

/// Scrolling is the last resort: on the screens of phones and iPads the page of the campaigns fits (the table takes
/// no more height than its few campaigns need, or fills the height beside the preview) and does not scroll
BOOST_AUTO_TEST_CASE(CampaignSelectionDoesNotScrollWhereItFits)
{
    for(const ScreenCase& c : allScreens())
    {
        // Screens lower than 400 points or narrower than 400 points with little height are too small for it
        if(c.size.y < 400 && c.size.x < 800)
            continue;
        auto* menu = showCampaigns(c.size, c.insets);
        auto* page = dynamic_cast<touch::CampaignSelectionPage*>(touch::getMenuPage(*menu));
        BOOST_TEST_REQUIRE(page);
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            BOOST_TEST(page->panel().getContentHeight() <= page->panel().getViewport().getSize().y);
        }
    }
}

/// With one campaign (or none, as in the test) the table is as high as one row (card): the height goes to the
/// description
BOOST_AUTO_TEST_CASE(NarrowCampaignTableIsNoHigherThanItsRows)
{
    auto* menu = showCampaigns({375, 812, "iPhone portrait"});
    const auto* table = menu->getCtrl<ctrlTable>(1);
    BOOST_TEST(table->getNumRows() <= 1u);
    // A card row is at most 56 points high (plus the border of the table)
    BOOST_TEST(table->getSize().y <= 56u + 4u);
    BOOST_TEST(menu->getCtrl<ctrlMultiline>(3)->getSize().y >= 100u);
}

BOOST_AUTO_TEST_CASE(CampaignSelectionFollowsALiveResize)
{
    auto* menu = showCampaigns({1194, 834, "iPad landscape"});
    const auto* table = menu->getCtrl<ctrlTable>(1);
    const auto* description = menu->getCtrl<ctrlMultiline>(3);
    setScreen({375, 812, "iPhone portrait"});
    WINDOWMANAGER.draw();
    BOOST_TEST(description->getDrawRect().top >= table->getDrawRect().bottom);
    setScreen({1194, 834, "iPad landscape"});
    WINDOWMANAGER.draw();
    BOOST_TEST(description->getDrawRect().left >= table->getDrawRect().right);
}

BOOST_AUTO_TEST_CASE(CampaignDescriptionWrapsAfterTurning)
{
    // The text of the description is wrapped anew when the device is turned and the box gets narrower
    auto* menu = showCampaigns({375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0});
    auto* description = menu->getCtrl<ctrlMultiline>(3);
    description->addString("The original world campaign from the gold edition.", 0xFFFFFF00);
    description->addString("", 0xFFFFFF00);
    description->addString("You have to conquer the whole earth.", 0xFFFFFF00);
    description->setVisible(true);
    WINDOWMANAGER.draw();
    // The system reports the new size before the new insets
    setScreen({812, 375, "iPhone landscape"}, ScreenInsets{47, 0, 34, 0});
    WINDOWMANAGER.draw();
    setScreen({812, 375, "iPhone landscape"}, ScreenInsets{0, 47, 21, 47});
    WINDOWMANAGER.draw();
    BOOST_TEST(description->getContentSize().x <= description->getSize().x);
    setScreen({375, 812, "iPhone portrait"}, ScreenInsets{47, 0, 34, 0});
    WINDOWMANAGER.draw();
    BOOST_TEST(description->getContentSize().x <= description->getSize().x);
}

BOOST_AUTO_TEST_CASE(CampaignImageRectFollowsTheScroll)
{
    // The smallest iPad window: the middle is higher than its viewport
    auto* menu = showCampaigns({375, 375, "smallest window"});
    auto* page = dynamic_cast<touch::CampaignSelectionPage*>(touch::getMenuPage(*menu));
    BOOST_TEST_REQUIRE(page);
    touch::ScrollPanel& panel = page->panel();
    BOOST_TEST_REQUIRE(panel.getContentHeight() > panel.getSize().y + 50u);
    const auto before = page->imageRect();
    BOOST_TEST_REQUIRE(before.has_value());
    panel.scrollTo(50);
    const auto after = page->imageRect();
    BOOST_TEST_REQUIRE(after.has_value());
    BOOST_TEST(after->first.top == before->first.top - 50);
    BOOST_TEST(after->first.getSize() == before->first.getSize());
    // The image is clipped to the visible part of the middle
    BOOST_TEST((after->second == panel.getViewport()));
}

BOOST_AUTO_TEST_CASE(MissionListFitsEveryScreen)
{
    for(const ScreenCase& c : allScreens())
    {
        auto* menu = showMissions(c.size, c.insets);
        const Rect safe = touch::getSafeArea();
        BOOST_TEST_CONTEXT(c.size.name << " " << c.size.x << "x" << c.size.y)
        {
            // Navigation and "Back" are fixed at the bottom, inside of the safe area, square and apart
            std::vector<const Window*> footer;
            for(const unsigned id : {0u, 3u, 6u, 4u, 7u})
                footer.push_back(menu->getCtrl<Window>(id));
            for(std::size_t i = 0; i < footer.size(); ++i)
            {
                const Rect rect = footer[i]->getDrawRect();
                BOOST_TEST(inside(rect, safe));
                BOOST_TEST(rect.getSize().y >= touch::pageControlHeight());
                for(std::size_t j = i + 1; j < footer.size(); ++j)
                    BOOST_TEST(!overlap(rect, footer[j]->getDrawRect()));
            }
            for(const unsigned id : {3u, 6u, 4u, 7u})
            {
                const Extent size = menu->getCtrl<Window>(id)->getSize();
                BOOST_TEST(size.x == size.y);
            }
            // Order: first, previous, label, next, last
            BOOST_TEST(menu->getCtrl<Window>(3)->getDrawRect().right <= menu->getCtrl<Window>(6)->getDrawRect().left);
            BOOST_TEST(menu->getCtrl<Window>(6)->getDrawRect().right <= menu->getCtrl<Window>(4)->getDrawRect().left);
            BOOST_TEST(menu->getCtrl<Window>(4)->getDrawRect().right <= menu->getCtrl<Window>(7)->getDrawRect().left);
            // The mission buttons show their names in full and are below each other
            const auto buttons = missionButtons(*menu);
            BOOST_TEST_REQUIRE(buttons.size() == 10u);
            for(std::size_t i = 0; i < buttons.size(); ++i)
            {
                const auto* text = dynamic_cast<const ctrlTextButton*>(buttons[i]);
                BOOST_TEST_REQUIRE(text);
                BOOST_TEST(text->getFont()->getWidth(text->getText()) + 4 <= buttons[i]->getSize().x);
                BOOST_TEST(buttons[i]->getSize().y >= touch::pageControlHeight());
                if(i > 0)
                    BOOST_TEST(buttons[i]->getDrawRect().top >= buttons[i - 1]->getDrawRect().bottom);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(MissionPagesShareTheirPlace)
{
    auto* menu = showMissions({375, 812, "iPhone portrait"});
    const DrawPoint firstPos = missionButtons(*menu).front()->getDrawRect().getOrigin();
    // Next page: its group is created and taken into the middle, the buttons start at the same place
    static_cast<Window*>(menu)->msgButtonClick(4);
    WINDOWMANAGER.draw();
    const auto buttons = missionButtons(*menu);
    BOOST_TEST_REQUIRE(buttons.size() == 2u);
    BOOST_TEST(buttons.front()->getDrawRect().getOrigin() == firstPos);
    BOOST_TEST(menu->getCtrl<ctrlText>(5)->getText() == "2/2");
}

BOOST_AUTO_TEST_SUITE_END()
