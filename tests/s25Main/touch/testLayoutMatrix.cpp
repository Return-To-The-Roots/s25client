// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Survey of the layouts of all menus at many window sizes (plan "any window size"). It finds overlapping controls,
// controls outside of the screen, cut off texts and controls that are too small for a finger. It writes a report to the
// file named by the environment variable RTTR_LAYOUT_AUDIT_FILE (if set). Screens listed in strictScreens must be free
// of problems at every size, for them the test fails otherwise. Run it with e.g.
//   RTTR_LAYOUT_AUDIT_FILE=/tmp/audit.txt build/macos-touch/bin/Test_Touch --run_test=TouchLayoutMatrix

#include "GameLobby.h"
#include "ILobbyClient.hpp"
#include "JoinPlayerInfo.h"
#include "Loader.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlEdit.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlList.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "desktops/Desktop.h"
#include "desktops/dskCampaignMissionSelection.h"
#include "desktops/dskCampaignSelection.h"
#include "desktops/dskDirectIP.h"
#include "desktops/dskGameLobby.h"
#include "desktops/dskIntro.h"
#include "desktops/dskLAN.h"
#include "desktops/dskLobby.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskMultiPlayer.h"
#include "desktops/dskOptions.h"
#include "desktops/dskSelectMap.h"
#include "desktops/dskSinglePlayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "ingameWindows/iwDirectIPConnect.h"
#include "ingameWindows/iwDirectIPCreate.h"
#include "ingameWindows/iwLobbyConnect.h"
#include "ingameWindows/iwMapGenerator.h"
#include "ingameWindows/iwMusicPlayer.h"
#include "ingameWindows/iwPlayReplay.h"
#include "ingameWindows/iwSave.h"
#include "layoutSizes.h"
#include "lua/CampaignDataLoader.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "stubLogo.h"
#include "touch/ControlState.h"
#include "touch/ScrollPanel.h"
#include "touch/TouchLayout.h"
#include "touch/TouchUi.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameTypes/AIInfo.h"
#include "gameData/CampaignDescription.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <libsiedler2/ArchivItem_Ini.h>
#include <libsiedler2/ArchivItem_Text.h>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {
struct AuditItem
{
    const Window* wnd;
    Rect rect;
    std::string kind;
    std::string text;
    /// Controls in a scroll panel are only compared with the ones of the same panel and may leave the screen
    const Window* panel;
    bool interactive;
};

struct AuditResult
{
    unsigned overlaps = 0, outside = 0, cutTexts = 0, tooSmall = 0;
    /// Problems of the line at the bottom of the menus (version, address, copyright), counted separately
    unsigned footer = 0;
    /// Scroll panels whose content is not centered (the margin left and right differ) or whose margin is narrower than
    /// the scrollbar that lies in it
    unsigned margins = 0;
    /// Scroll panels whose content is higher than the panel (informational, no problem by itself)
    unsigned scrolls = 0;
    std::vector<std::string> examples;
    bool ok() const { return overlaps + outside + cutTexts + tooSmall + footer + margins == 0; }
};

/// The labels of the line at the bottom of every menu
bool isFooterLabel(const std::string& text)
{
    return text.rfind("Return To The Roots -", 0) == 0 || text.rfind("http://", 0) == 0
           || text.rfind("\xC2\xA9", 0) == 0;
}

constexpr int tolerance = 2;
constexpr unsigned minTouchSize = 40;

std::string describe(const AuditItem& item)
{
    std::ostringstream os;
    os << item.kind;
    if(!item.text.empty())
        os << " \"" << item.text.substr(0, 18) << "\"";
    os << " [" << item.rect.left << "," << item.rect.top << " " << item.rect.getSize().x << "x" << item.rect.getSize().y
       << "]";
    return os.str();
}

void collect(const Window& parent, std::vector<AuditItem>& out, const Window* panel)
{
    // Controls that a scroll panel took over are listed by their owner as well, but they are part of the panel
    const std::vector<Window*> adopted = touch::adoptedCtrls(parent);
    for(const Window* child : parent.getCtrls<Window>())
    {
        if(!child->isVisible() || std::find(adopted.begin(), adopted.end(), child) != adopted.end())
            continue;
        const auto* text = dynamic_cast<const ctrlBaseText*>(child);
        const std::string label = text ? text->getText() : std::string();
        // The frame rate display is a debug overlay at the top right, not part of the layout of a screen
        if(dynamic_cast<const ctrlText*>(child) && label.size() > 4 && label.compare(label.size() - 4, 4, " fps") == 0)
            continue;
        if(const auto* scroll = dynamic_cast<const touch::ScrollPanel*>(child))
        {
            out.push_back({child, child->getDrawRect(), "panel", "", panel, false});
            collect(scroll->content(), out, child);
            continue;
        }
        if(dynamic_cast<const ctrlGroup*>(child))
        {
            collect(*child, out, panel);
            continue;
        }
        const bool button = dynamic_cast<const ctrlButton*>(child);
        const bool edit = dynamic_cast<const ctrlEdit*>(child);
        const bool combo = dynamic_cast<const ctrlComboBox*>(child);
        const bool check = dynamic_cast<const ctrlCheck*>(child);
        const bool progress = dynamic_cast<const ctrlProgress*>(child);
        const bool isLabel = dynamic_cast<const ctrlText*>(child);
        const bool list = dynamic_cast<const ctrlList*>(child) || dynamic_cast<const ctrlTable*>(child)
                          || dynamic_cast<const ctrlMultiline*>(child);
        std::string kind;
        if(button)
            kind = "button";
        else if(edit)
            kind = "edit";
        else if(combo)
            kind = "combo";
        else if(check)
            kind = "check";
        else if(progress)
            kind = "slider";
        else if(isLabel)
            kind = "label";
        else if(list)
            kind = "list";
        else
        {
            // Other containers (tabs, images in a group) are looked into, plain images are not part of the audit. In a
            // scroll panel they still count for its margins (e.g. the preview of a map).
            if(!child->getCtrls<Window>().empty())
                collect(*child, out, panel);
            else if(panel)
                out.push_back({child, child->getBoundaryRect(), "extent", "", panel, false});
            continue;
        }
        out.push_back(
          {child, child->getBoundaryRect(), kind, label, panel, button || edit || combo || check || progress});
    }
}

AuditResult audit(const Window& root, const Rect& usable)
{
    AuditResult result;
    std::vector<AuditItem> items;
    collect(root, items, nullptr);
    const auto note = [&result](const std::string& what) {
        if(result.examples.size() < 4)
            result.examples.push_back(what);
    };

    for(const AuditItem& item : items)
    {
        const Rect& r = item.rect;
        // The footer texts sit at the very bottom of the screen (above the home indicator), so they may reach into the
        // bottom inset; at the sides the insets count
        const bool isFooter = item.kind == "label" && isFooterLabel(item.text);
        const int usableBottom =
          isFooter ? std::max(usable.bottom, static_cast<int>(VIDEODRIVER.getRenderSize().y)) : usable.bottom;
        // Outside of the screen (inside a scroll panel the position is the business of the panel)
        if(!item.panel && item.kind != "panel"
           && (r.left < usable.left - tolerance || r.top < usable.top - tolerance || r.right > usable.right + tolerance
               || r.bottom > usableBottom + tolerance))
        {
            if(item.kind == "label" && isFooterLabel(item.text))
            {
                ++result.footer;
                note("footer outside: " + describe(item));
            } else
            {
                ++result.outside;
                note("outside: " + describe(item));
            }
        }
        if(item.kind == "panel" && (r.left < usable.left - tolerance || r.right > usable.right + tolerance))
        {
            ++result.outside;
            note("outside: " + describe(item));
        }
        // Too small for a finger
        if(item.interactive && (r.getSize().y < minTouchSize || r.getSize().x < minTouchSize))
        {
            ++result.tooSmall;
            note("small: " + describe(item));
        }
        // Text wider than its button
        if(item.interactive && !item.text.empty())
        {
            const auto* text = dynamic_cast<const ctrlBaseText*>(item.wnd);
            if(text && text->getFont() && text->getFont()->getWidth(item.text) + 4 > r.getSize().x)
            {
                ++result.cutTexts;
                note("text cut: " + describe(item));
            }
        }
    }
    // Scroll panels: the content has the same margin left and right (whether the bar is visible or not), and the margin
    // holds the bar, which then never covers or moves the content
    for(const AuditItem& panelItem : items)
    {
        const auto* panel = dynamic_cast<const touch::ScrollPanel*>(panelItem.wnd);
        // Informational: a panel that scrolls (scrolling is the last resort, rearranging comes first)
        if(panel && panel->getContentHeight() > panel->getSize().y)
            ++result.scrolls;
        // A panel without inset is the column of the main menu buttons: the buttons are the column, centered on the
        // screen or left of the ship, and the bar beside them (the panel is as wide as the column plus the bar).
        // The campaign page draws its preview itself (no control) and the map selection has no map at first (its
        // preview is hidden), so not all of their content can be seen here: they have own tests
        if(!panel || panel->getSideInset() == 0 || dynamic_cast<const dskCampaignSelection*>(&root)
           || dynamic_cast<const dskSelectMap*>(&root))
            continue;
        int left = std::numeric_limits<int>::max(), right = std::numeric_limits<int>::min();
        for(const AuditItem& item : items)
        {
            if(item.panel != panel || item.kind == "panel")
                continue;
            left = std::min(left, item.rect.left);
            right = std::max(right, item.rect.right);
        }
        if(left > right)
            continue;
        const Rect box = panel->getDrawRect();
        const int marginLeft = left - box.left;
        const int marginRight = box.right - right;
        if(std::abs(marginLeft - marginRight) > tolerance
           || std::min(marginLeft, marginRight) < static_cast<int>(touch::ScrollPanel::scrollBarWidth))
        {
            ++result.margins;
            note("margins " + std::to_string(marginLeft) + "/" + std::to_string(marginRight) + ": "
                 + describe(panelItem));
        }
    }
    for(std::size_t i = 0; i < items.size(); ++i)
    {
        for(std::size_t j = i + 1; j < items.size(); ++j)
        {
            if(items[i].panel != items[j].panel || items[i].kind == "panel" || items[j].kind == "panel"
               || items[i].kind == "extent" || items[j].kind == "extent")
                continue;
            const Rect& a = items[i].rect;
            const Rect& b = items[j].rect;
            const int w = std::min(a.right, b.right) - std::max(a.left, b.left);
            const int h = std::min(a.bottom, b.bottom) - std::max(a.top, b.top);
            if(w > tolerance && h > tolerance)
            {
                const auto footer = [](const AuditItem& item) {
                    return item.kind == "label" && isFooterLabel(item.text);
                };
                if(footer(items[i]) || footer(items[j]))
                {
                    ++result.footer;
                    note("footer overlap: " + describe(items[i]) + " / " + describe(items[j]));
                } else
                {
                    ++result.overlaps;
                    note("overlap: " + describe(items[i]) + " / " + describe(items[j]));
                }
            }
        }
    }
    return result;
}

using layoutSizes::InsetCase;
using layoutSizes::insetCases;
using layoutSizes::Size;
using layoutSizes::sizes;

struct MatrixFixture : uiHelper::Fixture
{
    /// The menus have their logo, which the test setup lacks
    StubLogoScope stubLogo;
    const Extent oldSize = VIDEODRIVER.getRenderSize();
    const unsigned oldScale = VIDEODRIVER.getGuiScale().percent();
    const ScreenInsets oldInsets = uiHelper::getVideoDriver()->screenInsets_;
    /// Windows remember their position and whether they are open (a game reopens them), also when they are only
    /// destroyed together with their desktop
    const decltype(SETTINGS.windows.persistentSettings) oldWindowSettings = SETTINGS.windows.persistentSettings;
    ~MatrixFixture()
    {
        SETTINGS.windows.persistentSettings = oldWindowSettings;
        uiHelper::getVideoDriver()->screenInsets_ = oldInsets;
        VIDEODRIVER.resizeScreen(VideoMode(oldSize.x, oldSize.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(oldScale);
    }

    static void resize(const Size& size, const ScreenInsets& insets = ScreenInsets{})
    {
        uiHelper::getVideoDriver()->screenInsets_ = insets;
        VIDEODRIVER.resizeScreen(VideoMode(size.x, size.y), DisplayMode::Windowed);
        VIDEODRIVER.setGuiScalePercent(100);
    }
};

/// Screens whose touch layout is finished: every size must be free of problems (checked even without the env var)
const std::set<std::string> strictScreens = {"dskMainMenu",
                                             "dskSinglePlayer",
                                             "dskMultiPlayer",
                                             "dskDirectIP",
                                             "dskOptions",
                                             "dskSelectMap",
                                             "iwMapGenerator",
                                             "iwLoad",
                                             "iwSave",
                                             "iwPlayReplay",
                                             "dskGameLobby",
                                             "dskGameLobbyNetwork",
                                             "dskGameLobbySavegame",
                                             "dskCampaignSelection",
                                             "dskCampaignMissionSelection",
                                             "dskLAN",
                                             "dskLobby",
                                             "dskIntro",
                                             "iwLobbyConnect",
                                             "iwDirectIPCreate",
                                             "iwDirectIPConnect"};

using SurveyResults = std::vector<std::pair<std::string, AuditResult>>;

std::string row(const std::string& name, const char* how, const Size& size, const AuditResult& result)
{
    std::ostringstream os;
    os << name << " | " << size.name << " " << size.x << "x" << size.y << " | " << how << " | overlap "
       << result.overlaps << ", outside " << result.outside << ", cut " << result.cutTexts << ", small "
       << result.tooSmall << ", footer " << result.footer << ", margins " << result.margins << ", scrolls "
       << result.scrolls;
    for(const auto& example : result.examples)
        os << "\n      " << example;
    return os.str();
}

void report(const std::string& line)
{
    const char* path = std::getenv("RTTR_LAYOUT_AUDIT_FILE");
    if(!path)
        return;
    std::ofstream(path, std::ios::app) << line << "\n";
}

/// A desktop is built at every size (fresh) and once at the largest size and then dragged to every size (live), which
/// is what the user does with an iPad window
using DesktopFactory = std::function<std::unique_ptr<::Desktop>()>;
using WindowFactory = std::function<std::unique_ptr<IngameWindow>()>;

class SurveyDesktop : public ::Desktop
{
public:
    SurveyDesktop() : ::Desktop(nullptr) {}
};

/// Replace the surveyed desktop and its windows by an empty desktop: they may refer to objects of the test case (e.g.
/// the map settings of the generator) that are destroyed when the test case ends
void clearScreen()
{
    WINDOWMANAGER.switchTo(std::make_unique<SurveyDesktop>());
    // The first frame does the switch and marks the windows as closed, the second one removes them
    WINDOWMANAGER.draw();
    WINDOWMANAGER.draw();
    VIDEODRIVER.swapBuffers();
    VIDEODRIVER.swapBuffers();
}

/// Report one result and keep it for the strict check
void record(SurveyResults& results, const std::string& name, const char* how, const Size& size,
            const AuditResult& result)
{
    report(row(name, how, size, result));
    results.emplace_back(std::string(how) + " " + size.name, result);
}

/// Screens in strictScreens must have no problem at any size
void conclude(const std::string& name, const SurveyResults& results)
{
    if(!strictScreens.count(name))
        return;
    for(const auto& [key, result] : results)
    {
        std::string examples;
        for(const auto& example : result.examples)
            examples += "\n      " + example;
        BOOST_TEST(result.ok(), name << " " << key << ": overlap " << result.overlaps << ", outside " << result.outside
                                     << ", cut " << result.cutTexts << ", small " << result.tooSmall << ", footer "
                                     << result.footer << ", margins " << result.margins << examples);
    }
}

/// The usable area: the whole screen or, with insets, the safe area
Rect usableArea(const bool withInsets)
{
    return withInsets ? touch::getSafeArea() : Rect(DrawPoint(0, 0), VIDEODRIVER.getRenderSize());
}

/// A desktop is built at every size (fresh) and once at the largest size and then dragged to every size (live), which
/// is what the user does with an iPad window. Then it is built with the screen insets of some devices (fresh, usable
/// area is the safe area).
/// @param drawsAfterBuild Number of frames drawn after building (desktops filling their controls by a timer need two)
SurveyResults surveyDesktopWith(const std::string& name, const DesktopFactory& make, const unsigned drawsAfterBuild = 1)
{
    SurveyResults results;
    const touch::TouchDeviceOverride touchDevice(true);
    const auto build = [&] {
        WINDOWMANAGER.switchTo(make());
        for(unsigned i = 0; i < drawsAfterBuild; ++i)
            WINDOWMANAGER.draw();
    };
    for(const Size& size : sizes)
    {
        MatrixFixture::resize(size);
        build();
        record(results, name, "fresh", size, audit(*WINDOWMANAGER.getCurrentDesktop(), usableArea(false)));
    }
    MatrixFixture::resize(sizes.front());
    build();
    for(const Size& size : sizes)
    {
        MatrixFixture::resize(size);
        WINDOWMANAGER.draw();
        record(results, name, "live", size, audit(*WINDOWMANAGER.getCurrentDesktop(), usableArea(false)));
    }
    for(const InsetCase& inset : insetCases)
    {
        MatrixFixture::resize(inset.size, inset.insets);
        build();
        record(results, name, "fresh", inset.size, audit(*WINDOWMANAGER.getCurrentDesktop(), usableArea(true)));
    }
    clearScreen();
    conclude(name, results);
    return results;
}

template<class D>
SurveyResults surveyDesktop(const std::string& name)
{
    return surveyDesktopWith(name, [] { return std::make_unique<D>(); });
}

/// A window is opened at the largest size and then the screen is dragged to every size (live), and it is opened
/// again at every size (fresh). The window itself has to stay inside of the screen as well. Then it is opened with the
/// screen insets of some devices (fresh): the controls have to be inside of the safe area, the window inside of the
/// screen.
SurveyResults surveyWindowWith(const std::string& name, const WindowFactory& make)
{
    SurveyResults results;
    const touch::TouchDeviceOverride touchDevice(true);
    const auto check = [&](const char* how, const Size& size, const bool withInsets) {
        const Rect screen(DrawPoint(0, 0), VIDEODRIVER.getRenderSize());
        const IngameWindow* wnd = WINDOWMANAGER.getTopMostWindow();
        AuditResult result = audit(*wnd, usableArea(withInsets));
        const Rect box(wnd->getPos(), wnd->getSize());
        if(box.left < -tolerance || box.top < -tolerance || box.right > screen.right + tolerance
           || box.bottom > screen.bottom + tolerance)
        {
            ++result.outside;
            result.examples.insert(result.examples.begin(),
                                   "window outside: [" + std::to_string(box.left) + "," + std::to_string(box.top) + " "
                                     + std::to_string(box.getSize().x) + "x" + std::to_string(box.getSize().y) + "]");
        }
        record(results, name, how, size, result);
    };
    for(const Size& size : sizes)
    {
        MatrixFixture::resize(size);
        WINDOWMANAGER.switchTo(std::make_unique<SurveyDesktop>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.show(make());
        WINDOWMANAGER.draw();
        check("fresh", size, false);
    }
    MatrixFixture::resize(sizes.front());
    WINDOWMANAGER.switchTo(std::make_unique<SurveyDesktop>());
    WINDOWMANAGER.draw();
    WINDOWMANAGER.show(make());
    for(const Size& size : sizes)
    {
        MatrixFixture::resize(size);
        WINDOWMANAGER.draw();
        check("live", size, false);
    }
    for(const InsetCase& inset : insetCases)
    {
        MatrixFixture::resize(inset.size, inset.insets);
        WINDOWMANAGER.switchTo(std::make_unique<SurveyDesktop>());
        WINDOWMANAGER.draw();
        WINDOWMANAGER.show(make());
        WINDOWMANAGER.draw();
        check("fresh", inset.size, true);
    }
    clearScreen();
    conclude(name, results);
    return results;
}

template<class W>
SurveyResults surveyWindow(const std::string& name)
{
    return surveyWindowWith(name, [] { return std::make_unique<W>(); });
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(TouchLayoutMatrix, MatrixFixture)

BOOST_AUTO_TEST_CASE(MusicPlayerWindow)
{
    surveyWindow<iwMusicPlayer>("iwMusicPlayer");
}

BOOST_AUTO_TEST_CASE(MainMenu)
{
    surveyDesktop<dskMainMenu>("dskMainMenu");
}
BOOST_AUTO_TEST_CASE(SinglePlayer)
{
    surveyDesktop<dskSinglePlayer>("dskSinglePlayer");
}
BOOST_AUTO_TEST_CASE(MultiPlayer)
{
    surveyDesktop<dskMultiPlayer>("dskMultiPlayer");
}
BOOST_AUTO_TEST_CASE(DirectIP)
{
    surveyDesktop<dskDirectIP>("dskDirectIP");
}
BOOST_AUTO_TEST_CASE(Lan)
{
    surveyDesktop<dskLAN>("dskLAN");
}
BOOST_AUTO_TEST_CASE(SelectMap)
{
    const CreateServerInfo csi(ServerType::Local, 3665, "Unlimited Play");
    surveyDesktopWith("dskSelectMap", [&csi] { return std::make_unique<dskSelectMap>(csi); });
}

BOOST_AUTO_TEST_CASE(CampaignSelection)
{
    const CreateServerInfo csi(ServerType::Local, 3665, "Campaign");
    // The table fills itself by a timer, so it is drawn twice before the audit
    surveyDesktopWith(
      "dskCampaignSelection", [&csi] { return std::make_unique<dskCampaignSelection>(csi); }, 2);
}

BOOST_AUTO_TEST_CASE(CampaignMissionSelection)
{
    rttr::test::TmpFolder tmp;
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
    CampaignDescription desc;
    CampaignDataLoader loader(desc, tmp);
    rttr::test::LogAccessor logAcc;
    BOOST_TEST_REQUIRE(loader.load());
    const CreateServerInfo csi(ServerType::Local, 3665, "Campaign");
    surveyDesktopWith("dskCampaignMissionSelection",
                      [&] { return std::make_unique<dskCampaignMissionSelection>(csi, desc); });
}

BOOST_AUTO_TEST_CASE(GameLobbyScreen)
{
    // Four slots as in a local game: host, computer player, free, locked. The lobby must outlive all desktops.
    auto gameLobby = std::make_shared<GameLobby>(false, true, 4);
    gameLobby->getPlayer(0).ps = PlayerState::Occupied;
    gameLobby->getPlayer(0).name = "Player";
    gameLobby->getPlayer(0).isHost = true;
    gameLobby->getPlayer(1).ps = PlayerState::AI;
    gameLobby->getPlayer(1).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    gameLobby->getPlayer(2).ps = PlayerState::Free;
    gameLobby->getPlayer(3).ps = PlayerState::Locked;
    surveyDesktopWith("dskGameLobby", [&gameLobby] {
        return std::make_unique<dskGameLobby>(ServerType::Local, gameLobby, 0, nullptr);
    });
}

BOOST_AUTO_TEST_CASE(GameLobbyNetworkScreen)
{
    // A game over the network with the host and a guest, eight slots: with the columns for ready and ping and the chat
    auto gameLobby = std::make_shared<GameLobby>(false, true, 8);
    gameLobby->getPlayer(0).ps = PlayerState::Occupied;
    gameLobby->getPlayer(0).name = "Player";
    gameLobby->getPlayer(0).isHost = true;
    gameLobby->getPlayer(1).ps = PlayerState::Occupied;
    gameLobby->getPlayer(1).name = "Guest";
    gameLobby->getPlayer(2).ps = PlayerState::AI;
    gameLobby->getPlayer(2).name = "Computer";
    gameLobby->getPlayer(2).aiInfo = AI::Info(AI::Type::Default, AI::Level::Easy);
    for(unsigned i = 3; i < 8; ++i)
        gameLobby->getPlayer(i).ps = i % 2 ? PlayerState::Free : PlayerState::Locked;
    surveyDesktopWith("dskGameLobbyNetwork", [&gameLobby] {
        return std::make_unique<dskGameLobby>(ServerType::Direct, gameLobby, 0, nullptr);
    });
}

BOOST_AUTO_TEST_CASE(GameLobbySavegameScreen)
{
    // A savegame: the players choose which of the former players they are (the combo box of each row)
    auto gameLobby = std::make_shared<GameLobby>(true, true, 4);
    for(unsigned i = 0; i < 3; ++i)
    {
        gameLobby->getPlayer(i).ps = PlayerState::Occupied;
        gameLobby->getPlayer(i).name = "Player " + std::to_string(i);
        gameLobby->getPlayer(i).originName = "Origin " + std::to_string(i);
        gameLobby->getPlayer(i).isHost = i == 0;
    }
    gameLobby->getPlayer(3).ps = PlayerState::Locked;
    surveyDesktopWith("dskGameLobbySavegame", [&gameLobby] {
        return std::make_unique<dskGameLobby>(ServerType::Direct, gameLobby, 0, nullptr);
    });
}

BOOST_AUTO_TEST_CASE(Intro)
{
    surveyDesktop<dskIntro>("dskIntro");
}

// dskCredits is not part of the survey: it loads resources (credits graphics) that the test setup does not have and
// crashes without them

BOOST_AUTO_TEST_CASE(LobbyScreen)
{
    surveyDesktop<dskLobby>("dskLobby");
}

BOOST_AUTO_TEST_CASE(LoadWindow)
{
    const CreateServerInfo csi(ServerType::Local, 3665, "Unlimited Play");
    surveyWindowWith("iwLoad", [&csi] { return std::make_unique<iwLoad>(csi); });
}

BOOST_AUTO_TEST_CASE(SaveWindow)
{
    surveyWindow<iwSave>("iwSave");
}

BOOST_AUTO_TEST_CASE(PlayReplayWindow)
{
    surveyWindow<iwPlayReplay>("iwPlayReplay");
}

BOOST_AUTO_TEST_CASE(LobbyConnectWindow)
{
    // The login window of the online lobby (nothing is sent: the Connect button is not pressed)
    surveyWindow<iwLobbyConnect>("iwLobbyConnect");
}

BOOST_AUTO_TEST_CASE(DirectIPCreateWindow)
{
    surveyWindowWith("iwDirectIPCreate", [] { return std::make_unique<iwDirectIPCreate>(ServerType::Direct); });
}

BOOST_AUTO_TEST_CASE(DirectIPConnectWindow)
{
    surveyWindowWith("iwDirectIPConnect", [] { return std::make_unique<iwDirectIPConnect>(ServerType::Direct); });
}

BOOST_AUTO_TEST_CASE(MapGeneratorWindow)
{
    rttr::mapGenerator::MapSettings settings;
    surveyWindowWith("iwMapGenerator", [&settings] { return std::make_unique<iwMapGenerator>(settings); });
}

BOOST_AUTO_TEST_CASE(Options)
{
    // The options list the languages, which the test loader does not know
    auto& archive = LOADER.getArchive("languages");
    if(!archive.find("Languages"))
    {
        auto info = std::make_unique<libsiedler2::ArchivItem_Ini>();
        info->setName("Languages");
        for(const auto& [code, name] : {std::pair<const char*, const char*>{"en", "English"}, {"de", "German"}})
        {
            auto entry = std::make_unique<libsiedler2::ArchivItem_Text>();
            entry->setName(code);
            entry->setText(name);
            info->push(std::move(entry));
        }
        archive.push(std::move(info));
    }
    surveyDesktop<dskOptions>("dskOptions");
}

BOOST_AUTO_TEST_SUITE_END()
