// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chainparamsbase.h>
#include <common/args.h>
#include <consensus/params.h>
#include <kernel/chainparams.h>
#include <kernel/mempool_options.h>
#include <node/mempool_args.h>
#include <policy/policy.h>
#include <serialize.h>
#include <util/chaintype.h>

#include <boost/test/unit_test.hpp>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>

BOOST_AUTO_TEST_SUITE(factor_chainparams_tests)

BOOST_AUTO_TEST_CASE(network_identity_and_deployments)
{
    const auto main = CChainParams::Main();
    const auto test = CChainParams::TestNet();
    const auto regtest = CChainParams::RegTest();

    const uint256 main_genesis{"79cb40f8075b0e3dc2bc468c5ce2a7acbe0afd36c6c3d3a134ea692edac7de49"};
    const uint256 test_genesis{"38039464f800f026086985e81e6af3ceb35c2b93f042d79ab637d692eb002136"};
    BOOST_CHECK(main->GenesisBlock().GetHash() == main_genesis);
    BOOST_CHECK(test->GenesisBlock().GetHash() == test_genesis);
    BOOST_CHECK(regtest->GenesisBlock().GetHash() == test_genesis);
    BOOST_CHECK_EQUAL(GetSerializeSize(static_cast<const CBlockHeader&>(main->GenesisBlock())), 218U);

    BOOST_CHECK(main->MessageStart() == (std::array<uint8_t, 4>{0xca, 0xfe, 0xca, 0xfe}));
    BOOST_CHECK(test->MessageStart() == (std::array<uint8_t, 4>{0xfa, 0xc7, 0x02, 0x88}));
    BOOST_CHECK(regtest->MessageStart() == (std::array<uint8_t, 4>{0xbe, 0xdb, 0xed, 0xbe}));
    BOOST_CHECK_EQUAL(main->GetDefaultPort(), 30030);
    BOOST_CHECK_EQUAL(test->GetDefaultPort(), 42069);
    BOOST_CHECK_EQUAL(regtest->GetDefaultPort(), 18444);
    BOOST_CHECK_EQUAL(main->Bech32HRP(), "fact");
    BOOST_CHECK_EQUAL(test->Bech32HRP(), "tfact");
    BOOST_CHECK_EQUAL(regtest->Bech32HRP(), "bcrt");
    BOOST_CHECK_EQUAL(main->FixedSeeds().size(), 180U);
    BOOST_CHECK_EQUAL(test->FixedSeeds().size(), 136U);
    BOOST_CHECK(regtest->FixedSeeds().empty());
    BOOST_CHECK_EQUAL(main->DNSSeeds().size(), 10U);
    BOOST_CHECK(test->DNSSeeds().empty());
    BOOST_CHECK(regtest->DNSSeeds().empty());

    const auto& m = main->GetConsensus();
    const auto& t = test->GetConsensus();
    const auto& r = regtest->GetConsensus();
    BOOST_CHECK_EQUAL(m.factorPowLimit, 230);
    BOOST_CHECK_EQUAL(t.factorPowLimit, 32);
    BOOST_CHECK_EQUAL(r.factorPowLimit, 32);
    BOOST_CHECK_EQUAL(m.DeadpoolHeight, 157248);
    BOOST_CHECK_EQUAL(m.HardDiffRemovalHeight, 168672);
    BOOST_CHECK_EQUAL(t.DeadpoolHeight, 1);
    BOOST_CHECK_EQUAL(r.DeadpoolHeight, 1);
    BOOST_CHECK_EQUAL(m.nPowTargetSpacing, 1800);
    BOOST_CHECK_EQUAL(t.nPowTargetSpacing, 300);
    BOOST_CHECK_EQUAL(r.nPowTargetSpacing, 1800);
    BOOST_CHECK_EQUAL(m.nASERTHalfLife, 172800);
    BOOST_CHECK_EQUAL(t.nASERTHalfLife, 3600);
    BOOST_CHECK_EQUAL(r.nASERTHalfLife, 3600);
    BOOST_CHECK_EQUAL(m.nDeadpoolAnnounceMaturity, 100);
    BOOST_CHECK_EQUAL(m.nDeadpoolAnnounceValidity, 672);
    BOOST_CHECK_EQUAL(t.nDeadpoolAnnounceMaturity, 5);
    BOOST_CHECK_EQUAL(r.nDeadpoolAnnounceValidity, 100);
    BOOST_CHECK_EQUAL(main->HeadersSync().max_future_block_time, 30);
    BOOST_CHECK_EQUAL(test->HeadersSync().max_future_block_time, 30);
    BOOST_CHECK_EQUAL(regtest->HeadersSync().max_future_block_time, 24 * 60 * 60);
    BOOST_REQUIRE_EQUAL(main->Checkpoints().size(), 2U);
    BOOST_CHECK(main->Checkpoints().at(0) == main_genesis);
    BOOST_CHECK(main->Checkpoints().at(14000) ==
                uint256{"7da5b7fb59a8b8aa645e89f7efb154a70237ee462b91933edbd877de5bf08e92"});
    BOOST_CHECK(test->Checkpoints().empty());
    BOOST_REQUIRE_EQUAL(regtest->Checkpoints().size(), 1U);
    BOOST_CHECK(regtest->Checkpoints().at(0) == test_genesis);

    const auto& interim = m.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA];
    BOOST_CHECK_EQUAL(interim.bit, 25);
    BOOST_CHECK_EQUAL(interim.period, 42U);
    BOOST_CHECK_EQUAL(interim.threshold, 40U);
    BOOST_CHECK_EQUAL(interim.max_active_blocks, 1344);
    BOOST_CHECK_EQUAL(interim.nStartTime, 1767225600LL);
    BOOST_CHECK_EQUAL(interim.nTimeout, 1784505600LL);
    BOOST_CHECK_EQUAL(m.vDeployments[Consensus::DEPLOYMENT_ASERT].bit, 24);
    BOOST_CHECK_EQUAL(m.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime, 1772323200LL);
    BOOST_CHECK_EQUAL(t.vDeployments[Consensus::DEPLOYMENT_ASERT].nStartTime,
                      Consensus::BIP9Deployment::ALWAYS_ACTIVE);
    BOOST_CHECK_EQUAL(r.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA].nStartTime, 0);

    const auto& main_fee = m.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
    const auto& test_fee = t.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
    const auto& regtest_fee = r.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
    BOOST_CHECK_EQUAL(main_fee.bit, 23);
    BOOST_CHECK_EQUAL(main_fee.period, 672U);
    BOOST_CHECK_EQUAL(main_fee.threshold, 639U);
    BOOST_CHECK_EQUAL(main_fee.nStartTime, 1798078712LL);
    BOOST_CHECK_EQUAL(main_fee.nTimeout, Consensus::BIP9Deployment::NO_TIMEOUT);
    BOOST_CHECK_EQUAL(main_fee.min_activation_height, 186450);
    BOOST_CHECK_EQUAL(test_fee.bit, 23);
    BOOST_CHECK_EQUAL(test_fee.period, 288U);
    BOOST_CHECK_EQUAL(test_fee.threshold, 274U);
    BOOST_CHECK_EQUAL(test_fee.nStartTime, 1798089431LL);
    BOOST_CHECK_EQUAL(test_fee.nTimeout, Consensus::BIP9Deployment::NO_TIMEOUT);
    BOOST_CHECK_EQUAL(test_fee.min_activation_height, 22);
    BOOST_CHECK_EQUAL(regtest_fee.bit, 23);
    BOOST_CHECK_EQUAL(regtest_fee.period, 32U);
    BOOST_CHECK_EQUAL(regtest_fee.threshold, 31U);
    BOOST_CHECK_EQUAL(regtest_fee.nStartTime, 0);
    BOOST_CHECK_EQUAL(regtest_fee.nTimeout, Consensus::BIP9Deployment::NO_TIMEOUT);

    for (const auto* params : {main.get(), test.get(), regtest.get()}) {
        BOOST_CHECK(params->GetAvailableSnapshotHeights().empty());
        BOOST_CHECK_EQUAL(params->GetConsensus().nSubsidyHalvingInterval, 0);
        BOOST_CHECK(params->GetConsensus().powLimit.IsNull());
        BOOST_CHECK_GT(params->HeadersSync().commitment_period, 0U);
        BOOST_CHECK_GT(params->HeadersSync().redownload_buffer_size, 0U);
    }
}

BOOST_AUTO_TEST_CASE(bitcoin_networks_rejected)
{
    BOOST_CHECK_THROW(CChainParams::SigNet(), std::runtime_error);
    BOOST_CHECK_THROW(CChainParams::TestNet4(), std::runtime_error);
    BOOST_CHECK_THROW(CreateBaseChainParams(ChainType::SIGNET), std::runtime_error);
    BOOST_CHECK_THROW(CreateBaseChainParams(ChainType::TESTNET4), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(factor_mining_policy_bounds)
{
    // Preserve FACTOR's v22 policy limits while upstream mining changes land.
    BOOST_CHECK_EQUAL(MAX_BLOCK_WEIGHT, 80'000'000U);
    BOOST_CHECK_EQUAL(DEFAULT_BLOCK_MAX_WEIGHT, 20'000'000U);
    BOOST_CHECK_EQUAL(MAX_BLOCK_SIGOPS_COST, 1'200'000U);
    BOOST_CHECK_EQUAL(MAX_STANDARD_TX_SIGOPS_COST, 75'000U);
}

BOOST_AUTO_TEST_CASE(factor_testnet_relay_policy)
{
    ArgsManager args;
    const auto main = CChainParams::Main();
    const auto test = CChainParams::TestNet();
    const auto regtest = CChainParams::RegTest();
    for (const auto& [params, accepts_nonstandard] :
         {std::pair{main.get(), false}, std::pair{test.get(), true},
          std::pair{regtest.get(), false}}) {
        kernel::MemPoolOptions options;
        const auto result = ApplyArgsManOptions(args, *params, options);
        BOOST_REQUIRE(static_cast<bool>(result));
        BOOST_CHECK_EQUAL(options.require_standard, !accepts_nonstandard);
    }
}

BOOST_AUTO_TEST_SUITE_END()
