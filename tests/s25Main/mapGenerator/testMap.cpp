// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "mapGenFixtures.h"
#include "mapGenerator/Map.h"
#include "mapGenerator/TextureHelper.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/enumTypes.h"
#include <boost/test/unit_test.hpp>
#include <vector>

using namespace rttr::mapGenerator;

BOOST_FIXTURE_TEST_SUITE(MapTests, MapGenFixture)

BOOST_AUTO_TEST_CASE(Constructor_resizes_all_maps)
{
    const Map map = createMap(MapExtent(14, 6));
    BOOST_TEST(map.z.getSize() == map.size);
    BOOST_TEST(map.getTextures().getSize() == map.size);
    BOOST_TEST(map.objectTypes.getSize() == map.size);
    BOOST_TEST(map.objectInfos.getSize() == map.size);
    BOOST_TEST(map.resources.getSize() == map.size);
    BOOST_TEST(map.animals.getSize() == map.size);
}

BOOST_AUTO_TEST_CASE(CreateArchiv_stores_harbor_positions_on_non_square_map)
{
    // Wider than high, so that swapping width and height moves the harbors instead of writing outside the layer
    Map map = createMap(MapExtent(14, 6), 0);
    // createArchiv needs a valid texture on every triangle
    map.getTextures().resize(map.size, TexturePair(map.textureMap.find(isBuildableCoast)));

    const MapPoint harbor(3, 2);
    map.harbors.push_back(harbor);

    const libsiedler2::Archiv archive = map.createArchiv();
    const auto* mapItem = dynamic_cast<const libsiedler2::ArchivItem_Map*>(archive[0]);
    BOOST_TEST_REQUIRE(mapItem);

    std::vector<MapPoint> storedHarbors;
    RTTR_FOREACH_PT(MapPoint, map.size)
    {
        if(mapItem->getMapDataAt(libsiedler2::MapLayer::Terrain1, pt.x, pt.y) & libsiedler2::HARBOR_MASK)
            storedHarbors.push_back(pt);
    }
    BOOST_TEST(storedHarbors == map.harbors, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_SUITE_END()
