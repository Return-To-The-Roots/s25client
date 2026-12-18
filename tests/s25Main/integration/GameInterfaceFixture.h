// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PointOutput.h"
#include "WindowManager.h"
#include "desktops/dskGameInterface.h"
#include "driver/MouseCoords.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <ostream>

// LCOV_EXCL_START
inline std::ostream& operator<<(std::ostream& os, const Cursor& cursor)
{
    return os << static_cast<unsigned>(cursor);
}
// LCOV_EXCL_STOP

struct dskGameInterfaceMock : public dskGameInterface
{
    dskGameInterfaceMock(std::shared_ptr<Game> game)
        : dskGameInterface(std::move(game), std::shared_ptr<NWFInfo>(), 0, false)
    {}
    void msgPaintBefore() override {}
    void msgPaintAfter() override {}
    using dskGameInterface::actionwindow;
    using dskGameInterface::CI_Error;
    using dskGameInterface::msgKeyDown;
    using dskGameInterface::msgLeftDown;
    using dskGameInterface::msgWheelDown;
    using dskGameInterface::msgWheelUp;
    /// Continues scrolling after a touch fling (nothing happens without touch UI)
    void updateScrollMomentum() { touchMap_.update(); }
};
struct GameInterfaceFixture : uiHelper::Fixture
{
    WorldFixture<CreateEmptyWorld, 1> worldFixture;
    dskGameInterfaceMock* gameDesktop;
    const GameWorldView* view;
    GameInterfaceFixture()
    {
        gameDesktop = static_cast<dskGameInterfaceMock*>(
          WINDOWMANAGER.switchTo(std::make_unique<dskGameInterfaceMock>(worldFixture.game)));
        WINDOWMANAGER.draw();
        view = &gameDesktop->getView();
    }
};
inline void checkNotScrolling(const GameWorldView& view, Cursor cursor = Cursor::Hand)
{
    const DrawPoint pos = view.getOffset();
    MouseCoords mouse(Position(40, 11));
    WINDOWMANAGER.msgMouseMove(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == cursor);
    BOOST_TEST_REQUIRE(view.getOffset() == pos);
    mouse.pos += Position(-20, 30);
    WINDOWMANAGER.msgMouseMove(mouse);
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCursor() == cursor);
    BOOST_TEST_REQUIRE(view.getOffset() == pos);
}
