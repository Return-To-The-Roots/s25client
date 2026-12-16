// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ai/AIResource.h"
#include "helpers/EnumRange.h"
#include "random/Random.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameTypes/MineResourceBehavior.h"
#include "gameTypes/Resource.h"
#include <boost/preprocessor/seq/for_each.hpp>
#include <boost/preprocessor/stringize.hpp>
#include <boost/preprocessor/variadic/to_seq.hpp>
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>
#include <utility>

BOOST_AUTO_TEST_SUITE(GameTypes)

BOOST_AUTO_TEST_CASE(ResourceValues)
{
    {
        Resource res;
        BOOST_TEST(res.getType() == ResourceType::Nothing);
        BOOST_TEST(res.getAmount() == 0u);
    }
    {
        Resource res(ResourceType::Nothing, 5);
        BOOST_TEST(res.getType() == ResourceType::Nothing);
        BOOST_TEST(res.getAmount() == 0u);
    }

    // Basic value
    Resource res(ResourceType::Gold, 10);
    BOOST_TEST(res.getType() == ResourceType::Gold);
    BOOST_TEST(res.getAmount() == 10u);
    // Change type
    res.setType(ResourceType::Iron);
    BOOST_TEST(res.getType() == ResourceType::Iron);
    BOOST_TEST(res.getAmount() == 10u);
    // Amount
    res.setAmount(5);
    BOOST_TEST(res.getType() == ResourceType::Iron);
    BOOST_TEST(res.getAmount() == 5u);
    // Copy value
    Resource res2(res.getValue());
    BOOST_TEST(res.getType() == ResourceType::Iron);
    BOOST_TEST(res.getAmount() == 5u);
    // Set 0
    res2.setAmount(0);
    BOOST_TEST(res2.getType() == ResourceType::Iron);
    BOOST_TEST(res2.getAmount() == 0u);
    // Has
    BOOST_TEST(res.has(ResourceType::Iron));
    BOOST_TEST(!res.has(ResourceType::Gold));
    BOOST_TEST(!res2.has(ResourceType::Iron));
    BOOST_TEST(!res.has(ResourceType::Nothing));
    BOOST_TEST(!res2.has(ResourceType::Nothing));
    // Nothing -> 0
    BOOST_TEST_REQUIRE(res.getAmount() != 0u);
    res.setType(ResourceType::Nothing);
    BOOST_TEST(res.getType() == ResourceType::Nothing);
    BOOST_TEST(res.getAmount() == 0u);
    // And stays 0
    res.setAmount(10);
    BOOST_TEST(res.getType() == ResourceType::Nothing);
    BOOST_TEST(res.getAmount() == 0u);
    BOOST_TEST(!res.has(ResourceType::Iron));
    BOOST_TEST(!res.has(ResourceType::Nothing));
    // Overflow check
    res2.setAmount(15);
    BOOST_TEST(res2.getType() == ResourceType::Iron);
    BOOST_TEST(res2.getAmount() == 15u);
    res2.setAmount(17);
    BOOST_TEST(res2.getType() == ResourceType::Iron);
    // Unspecified
    BOOST_TEST(res2.getAmount() < 17u);
}

BOOST_AUTO_TEST_CASE(ResourceConvertToFromUInt8)
{
    for(const auto type : helpers::enumRange<ResourceType>())
    {
        for(auto amount : {1u, 5u, 15u})
        {
            const Resource res(type, amount);
            const Resource res2(static_cast<uint8_t>(res));
            BOOST_TEST(res2.getType() == type);
            if(type == ResourceType::Nothing)
                amount = 0u;
            BOOST_TEST(res2.getAmount() == amount);
        }
    }
    // Out of bounds -> Validated
    const Resource res(0xFF);
    BOOST_TEST(res.getType() == ResourceType::Nothing);
    BOOST_TEST(res.getAmount() == 0u);
}

BOOST_AUTO_TEST_CASE(AIResourcesMatchValues)
{
    // This simply tests that the convertToNodeResource function works, which is enough to verify the correctness of the
    // enumerator values

#define TEST_AIRESOURCE_SINGLE(s, EnumName, Enumerator)                                      \
    static_assert(convertToNodeResource(EnumName::Enumerator) == AINodeResource::Enumerator, \
                  "Mismatch for " BOOST_PP_STRINGIZE(EnumName) "::" BOOST_PP_STRINGIZE(Enumerator));

    // Generate a static assert for each enumerator
#define TEST_AIRESOURCE(EnumName, ...) \
    BOOST_PP_SEQ_FOR_EACH(TEST_AIRESOURCE_SINGLE, EnumName, BOOST_PP_VARIADIC_TO_SEQ(__VA_ARGS__))

    TEST_AIRESOURCE(AIResource, Gold, Ironore, Coal, Granite, Fish, Wood, Stones, Plantspace, Borderland)

    TEST_AIRESOURCE(AISurfaceResource, Wood, Stones, Blocked, Nothing)

    TEST_AIRESOURCE(AISubSurfaceResource, Gold, Ironore, Coal, Granite, Fish, Nothing)

    BOOST_TEST(true);
}

BOOST_AUTO_TEST_CASE(CanUseBqWOrks)
{
    helpers::EnumArray<helpers::EnumArray<bool, BuildingQuality>, BuildingQuality> bqAllowed{};
    // Mapping: Is, Wanted
    for(const auto bq : helpers::EnumRange<BuildingQuality>{})
    {
        bqAllowed[bq][bq] = true;                       // Can use same BQ
        bqAllowed[bq][BuildingQuality::Nothing] = true; // If nothing required, allow
    }
    // Small spot
    bqAllowed[BuildingQuality::Hut][BuildingQuality::Flag] = true;
    // Medium spot
    bqAllowed[BuildingQuality::House][BuildingQuality::Flag] = true;
    bqAllowed[BuildingQuality::House][BuildingQuality::Hut] = true;
    // Large spot
    bqAllowed[BuildingQuality::Castle][BuildingQuality::Flag] = true;
    bqAllowed[BuildingQuality::Castle][BuildingQuality::Hut] = true;
    bqAllowed[BuildingQuality::Castle][BuildingQuality::House] = true;
    // Harbor spot is a large spot which also allows harbors
    bqAllowed[BuildingQuality::Harbor] = bqAllowed[BuildingQuality::Castle];
    bqAllowed[BuildingQuality::Harbor][BuildingQuality::Harbor] = true;
    // Mine only allows mine and flag
    bqAllowed[BuildingQuality::Mine][BuildingQuality::Flag] = true;
    // Nothing allows nothing, same BQ already set

    for(const auto bqIs : helpers::EnumRange<BuildingQuality>{})
        BOOST_TEST_CONTEXT("bqIs=" << bqIs)
        {
            for(const auto bqWanted : helpers::EnumRange<BuildingQuality>{})
                BOOST_TEST_CONTEXT("bqWanted=" << bqWanted)
                {
                    BOOST_TEST(canUseBq(bqIs, bqWanted) == bqAllowed[bqIs][bqWanted]);
                }
        }
}

BOOST_AUTO_TEST_CASE(OnlySlowDepletionDrawsForMineResourceReduction)
{
    // Existing behaviors must not consume random values, else their replays would desync
    constexpr unsigned objId = 1;
    for(const auto behavior : helpers::EnumRange<MineResourceBehavior>{})
    {
        BOOST_TEST_CONTEXT("Behavior: " << rttr::enumCast(behavior))
        {
            RANDOM.init(0);
            const unsigned checksumBefore = RANDOM.getChecksum();
            const bool reduces = shouldReduceMineResource(behavior, objId);
            const bool isSlowDepletion = behavior >= MineResourceBehavior::SlowDepletion1_5x;
            BOOST_TEST((RANDOM.getChecksum() != checksumBefore) == isSlowDepletion);
            if(!isSlowDepletion)
                BOOST_TEST(reduces);
        }
    }
}

BOOST_AUTO_TEST_CASE(SlowDepletionReducesAtConfiguredRate)
{
    constexpr unsigned numCycles = 10000;
    // At 5 standard deviations a correct rate fails for practically no seed, and the ranges of the options stay apart
    constexpr double toleranceInStdDevs = 5;
    constexpr unsigned objId = 1;
    const std::array<std::pair<MineResourceBehavior, double>, 4> slowdowns{
      {{MineResourceBehavior::SlowDepletion1_5x, 1.5},
       {MineResourceBehavior::SlowDepletion2x, 2},
       {MineResourceBehavior::SlowDepletion3x, 3},
       {MineResourceBehavior::SlowDepletion4x, 4}}};
    RANDOM.init(0);
    for(const auto& [behavior, slowdown] : slowdowns)
    {
        BOOST_TEST_CONTEXT("Depletes " << slowdown << "x slower")
        {
            unsigned numReductions = 0;
            for(unsigned i = 0; i < numCycles; ++i)
            {
                if(shouldReduceMineResource(behavior, objId))
                    ++numReductions;
            }
            const double reduceChance = 1 / slowdown;
            const double expected = numCycles * reduceChance;
            const double tolerance = toleranceInStdDevs * std::sqrt(numCycles * reduceChance * (1 - reduceChance));
            BOOST_TEST(numReductions >= expected - tolerance);
            BOOST_TEST(numReductions <= expected + tolerance);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
