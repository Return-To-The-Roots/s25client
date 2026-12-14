// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#define BOOST_TEST_MODULE RTTR_Touch

#include "touch/PageMapGenerator.h"
#include "libsiedler2/ArchivItem_Map.h"
#include <rttr/test/Fixture.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>

#if RTTR_HAS_VLD
#    include <vld.h>
#endif

struct Fixture : rttr::test::Fixture
{};

BOOST_GLOBAL_FIXTURE(Fixture);

/// The map generator of the touch UI makes its first map on its own: the tests must not run the real generator (slow,
/// writes into the folders of the user), so every test starts with a maker that makes nothing
struct NoMapMaker
{
    NoMapMaker()
    {
        touch::setMapMaker([](const boost::filesystem::path&, const rttr::mapGenerator::MapSettings&) noexcept {
            return std::unique_ptr<libsiedler2::ArchivItem_Map>();
        });
    }
    ~NoMapMaker() { touch::setMapMaker(nullptr); }
};

BOOST_GLOBAL_FIXTURE(NoMapMaker);
