// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chain.h>
#include <deploymentstatus.h>
#include <pow.h>
#include <primitives/block.h>
#include <versionbits.h>

#include <boost/test/unit_test.hpp>

#include <cstdint>
#include <vector>

BOOST_AUTO_TEST_SUITE(factor_daa_tests)

BOOST_AUTO_TEST_CASE(retarget_bands_preserve_factor_rules)
{
    // The float suffixes in the implementation are consensus relevant.
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 0.89, false), 1);
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 1.00, false), 0);
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 1.10, false), -1);

    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 0.40, true), 3);
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 1.00, true), -1);
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(455, 2.10, true), -3);
    BOOST_CHECK_EQUAL(CalculateDifficultyDelta(454, 0.40, true), 4);

    BOOST_CHECK_EQUAL(CalculateInterimDifficultyDelta(455, 0.40), 5);
    BOOST_CHECK_EQUAL(CalculateInterimDifficultyDelta(455, 1.00), -1);
    BOOST_CHECK_EQUAL(CalculateInterimDifficultyDelta(455, 1.60), -5);
    BOOST_CHECK_EQUAL(CalculateInterimDifficultyDelta(454, 2.10), -6);
}

BOOST_AUTO_TEST_CASE(asert_table_and_circuit_breaker)
{
    constexpr FACTORASERTParams mainnet{1800, 172800, 2, 1022};
    for (const int anchor : {2, 32, 230, 394, 500, 1022}) {
        const auto result = CalculateFACTORASERT(mainnet, anchor, 180000, 100);
        BOOST_CHECK_EQUAL(result.nBits, anchor);
        BOOST_CHECK(!result.clampedHigh);
    }
    BOOST_CHECK_LT(CalculateFACTORASERT(mainnet, 500, 180000 + 172800, 100).nBits, 500);
    BOOST_CHECK_GT(CalculateFACTORASERT(mainnet, 500, 180000 - 172800, 100).nBits, 500);
    const auto high = CalculateFACTORASERT(mainnet, 1020, 1800 - 10 * 172800, 1);
    BOOST_CHECK_EQUAL(high.nBits, 1022);
    BOOST_CHECK(high.clampedHigh);
    const auto low = CalculateFACTORASERT(mainnet, 4, 1800 + 10 * 172800, 1);
    BOOST_CHECK_EQUAL(low.nBits, 2);
    BOOST_CHECK(!low.clampedHigh);
}

BOOST_AUTO_TEST_CASE(interim_lifetime_and_asert_anchor)
{
    Consensus::Params params{};
    params.factorPowLimit = 32;
    params.nPowTargetSpacing = 300;
    params.nPowTargetTimespan = 42 * 300;
    params.nASERTHalfLife = 3600;
    params.nBitsMin = 32;
    params.nBitsMax = 1022;
    params.fPowAllowMinDifficultyBlocks = true;
    params.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_ASERT].period = 42;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].period = 42;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].max_active_blocks = Consensus::INTERIM_DAA_MAX_ACTIVE;

    std::vector<CBlockIndex> chain(Consensus::INTERIM_DAA_MAX_ACTIVE + 1);
    for (size_t i = 0; i < chain.size(); ++i) {
        chain[i].nHeight = static_cast<int>(i);
        chain[i].nTime = 1650443545 + static_cast<int64_t>(i) * 300;
        chain[i].nBits = 32;
        chain[i].pprev = i ? &chain[i - 1] : nullptr;
        chain[i].BuildSkip();
    }
    VersionBitsCache versionbits;
    CBlockHeader candidate;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain[0], &candidate, params, versionbits), 32);
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain[1], &candidate, params, versionbits), 32);
    BOOST_CHECK(TimeLimitedDeploymentActive(&chain[Consensus::INTERIM_DAA_MAX_ACTIVE - 2], params,
                                           Consensus::DEPLOYMENT_INTERIM_DAA, versionbits));
    BOOST_CHECK(!TimeLimitedDeploymentActive(&chain[Consensus::INTERIM_DAA_MAX_ACTIVE - 1], params,
                                            Consensus::DEPLOYMENT_INTERIM_DAA, versionbits));

    // A late candidate cannot trigger the old testnet min-difficulty escape
    // once ASERT is active; it uses the block-1 anchor and elapsed height.
    for (size_t i = 2; i < 15; ++i) chain[i].nTime = chain[i - 1].nTime + 150;
    candidate.nTime = chain[14].nTime + 3000;
    BOOST_CHECK_GT(GetNextWorkRequired(&chain[14], &candidate, params, versionbits), 32);
}

BOOST_AUTO_TEST_CASE(interim_42_block_retarget)
{
    Consensus::Params params{};
    params.factorPowLimit = 230;
    params.nPowTargetSpacing = 1800;
    params.nPowTargetTimespan = 14 * 24 * 60 * 60;
    params.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].period = Consensus::INTERIM_DAA_PERIOD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].threshold = Consensus::INTERIM_DAA_THRESHOLD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].max_active_blocks = Consensus::INTERIM_DAA_MAX_ACTIVE;

    std::vector<CBlockIndex> chain(Consensus::INTERIM_DAA_PERIOD);
    for (size_t i = 0; i < chain.size(); ++i) {
        chain[i].nHeight = static_cast<int>(i);
        chain[i].nTime = 1650449340 + static_cast<int64_t>(i) * 1800;
        chain[i].nBits = 455;
        chain[i].pprev = i ? &chain[i - 1] : nullptr;
        chain[i].BuildSkip();
    }
    VersionBitsCache versionbits;
    CBlockHeader candidate;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain[40], &candidate, params, versionbits), 455);
    // The first 42-block window took exactly 41 target spacings. The odd
    // difficulty is rounded down to the next even value, as on FACTOR v22.
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain[41], &candidate, params, versionbits), 454);
}

BOOST_AUTO_TEST_CASE(interim_retarget_band_boundaries)
{
    Consensus::Params params{};
    params.factorPowLimit = 230;
    params.nBitsMin = 2;
    params.nBitsMax = 1022;
    params.nPowTargetSpacing = 1800;
    params.nPowTargetTimespan = 672 * params.nPowTargetSpacing;
    params.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].period = Consensus::INTERIM_DAA_PERIOD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].threshold = Consensus::INTERIM_DAA_THRESHOLD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].max_active_blocks = Consensus::INTERIM_DAA_MAX_ACTIVE;

    const struct {
        uint16_t bits;
        int64_t spacing;
        int delta;
    } cases[] = {
        {100, 1800, 0},
        {100, 15 * 60 - 1, 6}, {100, 15 * 60, 4}, {100, 15 * 60 + 1, 4},
        // The 0.6667f threshold leaves exactly 20 minutes in the faster band.
        {100, 20 * 60 - 1, 4}, {100, 20 * 60, 4}, {100, 20 * 60 + 1, 2},
        {100, 27 * 60 - 1, 2}, {100, 27 * 60, 0}, {100, 27 * 60 + 1, 0},
        // The 1.0333f threshold puts exactly 31 minutes in the slower band.
        {100, 31 * 60 - 1, 0}, {100, 31 * 60, -2}, {100, 31 * 60 + 1, -2},
        {100, 45 * 60 - 1, -2}, {100, 45 * 60, -2}, {100, 45 * 60 + 1, -4},
        {100, 60 * 60 - 1, -4}, {100, 60 * 60, -4}, {100, 60 * 60 + 1, -6},
        {101, 1800, -1}, {101, 15 * 60 - 1, 5}, {101, 60 * 60 + 1, -7},
    };

    for (const auto& test : cases) {
        std::vector<CBlockIndex> chain(Consensus::INTERIM_DAA_PERIOD);
        for (size_t height = 0; height < chain.size(); ++height) {
            chain[height].nHeight = static_cast<int>(height);
            chain[height].nTime = static_cast<uint32_t>(1650449340 + static_cast<int64_t>(height) * test.spacing);
            chain[height].nBits = test.bits;
            chain[height].pprev = height ? &chain[height - 1] : nullptr;
            chain[height].BuildSkip();
        }
        VersionBitsCache versionbits;
        CBlockHeader candidate;
        candidate.nTime = static_cast<uint32_t>(static_cast<int64_t>(chain.back().nTime) + test.spacing);
        BOOST_TEST_CONTEXT("bits=" << test.bits << " spacing=" << test.spacing) {
            BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain.back(), &candidate, params, versionbits),
                              test.bits + test.delta);
        }
    }
}

BOOST_AUTO_TEST_CASE(post_interim_uses_normal_daa_at_672_block_boundary)
{
    Consensus::Params params{};
    params.factorPowLimit = 230;
    params.nBitsMin = 2;
    params.nBitsMax = 1022;
    params.nPowTargetSpacing = 1800;
    params.nPowTargetTimespan = 672 * params.nPowTargetSpacing;
    params.HardDiffRemovalHeight = 0;
    params.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].nStartTime = Consensus::BIP9Deployment::ALWAYS_ACTIVE;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].period = Consensus::INTERIM_DAA_PERIOD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].threshold = Consensus::INTERIM_DAA_THRESHOLD;
    params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].max_active_blocks = Consensus::INTERIM_DAA_MAX_ACTIVE;

    // The interim DAA expires at height 1344. Both the 42-block and normal
    // 672-block windows end at 2016, so their answers would differ here.
    std::vector<CBlockIndex> chain(2016);
    for (size_t height = 0; height < chain.size(); ++height) {
        chain[height].nHeight = static_cast<int>(height);
        const int64_t h{static_cast<int64_t>(height)};
        chain[height].nTime = static_cast<uint32_t>(1650449340 + (h <= 1344
            ? h * 1800 : 1344 * 1800 + (h - 1344) * 3610));
        chain[height].nBits = 100;
        chain[height].pprev = height ? &chain[height - 1] : nullptr;
        chain[height].BuildSkip();
    }

    VersionBitsCache versionbits;
    BOOST_CHECK(!TimeLimitedDeploymentActive(&chain.back(), params,
                                             Consensus::DEPLOYMENT_INTERIM_DAA, versionbits));
    CBlockHeader candidate;
    candidate.nTime = chain.back().nTime + 3610;
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&chain.back(), &candidate, params, versionbits), 96);
    BOOST_CHECK_EQUAL(CalculateNextFACTORWorkRequired(&chain.back(), chain[2015 - 41].nTime,
                                                      params, versionbits, 41 * 1800, true), 94);
}

BOOST_AUTO_TEST_SUITE_END()
