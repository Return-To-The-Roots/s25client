// Copyright (C) 2026 Settlers Freaks
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ogl/ProjectedShadow.h"
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_CASE(ProjectedShadowGroundProjection)
{
    libsiedler2::PixelBufferBGRA input(10, 20);
    for(unsigned x = 4; x <= 6; ++x)
        for(unsigned y = 5; y <= 18; ++y)
            input.set(x, y, libsiedler2::ColorBGRA(200, 160, 100, 255));
    glArchivItem_Bitmap_Raw source;
    BOOST_REQUIRE_EQUAL(source.create(input), 0);
    source.setNx(6);
    source.setNy(18);
    auto shadow = MakeProjectedShadow(source, nullptr);
    BOOST_REQUIRE(shadow);
    BOOST_TEST(shadow->getNx() == source.getNx());
    BOOST_TEST(shadow->getNy() == source.getNy() + 6);
    // Foot contact remains fixed in world coordinates; a tall wall casts right/up.
    BOOST_TEST(shadow->getPixel(6, 24).getAlpha() == 255u);
    BOOST_TEST(shadow->getPixel(12, 22).getAlpha() == 255u);
    unsigned opaque = 0;
    for(unsigned y = 0; y < shadow->getHeight(); ++y)
        for(unsigned x = 0; x < shadow->getWidth(); ++x)
            if(shadow->getPixel(x, y).getAlpha())
            {
                ++opaque;
                BOOST_TEST(x >= 4u);
                BOOST_TEST(y <= 24u); // Never underneath/front of the contact line.
            }
    BOOST_TEST(opaque > 3u);
    // Input is immutable; cache generation must not recolour the building.
    BOOST_TEST(source.getPixel(4, 5).getRed() == 100u);
}

BOOST_AUTO_TEST_CASE(ProjectedShadowEmptyInput)
{
    glArchivItem_Bitmap_Raw empty;
    auto zero = MakeProjectedShadow(empty, nullptr);
    BOOST_TEST(zero->getWidth() == 0u);
    libsiedler2::PixelBufferBGRA transparent(8, 8);
    BOOST_REQUIRE_EQUAL(empty.create(transparent), 0);
    auto shadow = MakeProjectedShadow(empty, nullptr);
    for(unsigned y = 0; y < shadow->getHeight(); ++y)
        for(unsigned x = 0; x < shadow->getWidth(); ++x)
            BOOST_TEST(shadow->getPixel(x, y).getAlpha() == 0u);
}
