// Copyright (c) 2025-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chainparams.h>
#include <interfaces/mining.h>
#include <node/mining_types.h>
#include <primitives/block.h>
#include <sync.h>
#include <test/util/common.h>
#include <test/util/setup_common.h>
#include <test/util/time.h>
#include <util/time.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>

#include <memory>

using interfaces::BlockTemplate;
using interfaces::Mining;
using node::BlockWaitOptions;

namespace factor_testnet_miner_tests {

struct TestnetMinerTestingSetup : public TestingSetup {
    TestnetMinerTestingSetup() : TestingSetup{ChainType::TESTNET} {}

    std::unique_ptr<Mining> MakeMining()
    {
        return interfaces::MakeMining(m_node, /*wait_loaded=*/false);
    }
};
} // namespace factor_testnet_miner_tests

BOOST_FIXTURE_TEST_SUITE(factor_testnet_miner_tests, TestnetMinerTestingSetup)

BOOST_AUTO_TEST_CASE(MiningInterface)
{
    auto mining{MakeMining()};
    BOOST_REQUIRE(mining);

    std::unique_ptr<BlockTemplate> block_template;

    const auto min_difficulty_delay{2 * Params().GetConsensus().PowTargetSpacing()};
    BOOST_CHECK(min_difficulty_delay == 10min); // FACTOR testnet has 5-minute spacing.

    // Set node time a few minutes past the FACTOR testnet genesis block.
    const auto template_time{3min + WITH_LOCK(cs_main, return m_node.chainman->ActiveChain().Tip()->Time())};
    FakeNodeClock clock{template_time};

    block_template = mining->createNewBlock({}, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);

    // The template should use the mocked system time
    BOOST_REQUIRE_EQUAL(block_template->getBlockHeader().Time(), template_time);

    const BlockWaitOptions wait_options{.timeout = MillisecondsDouble{0}, .fee_threshold = 1};

    // waitNext() should return nullptr because there is no better template
    auto should_be_nullptr = block_template->waitNext(wait_options);
    BOOST_REQUIRE(should_be_nullptr == nullptr);

    // At exactly twice target spacing, the strict consensus time boundary has
    // not passed and the existing template remains usable.
    clock += min_difficulty_delay - 3min;
    should_be_nullptr = block_template->waitNext(wait_options);
    BOOST_REQUIRE(should_be_nullptr == nullptr);

    // One second later, refresh the template. ASERT is always active on this
    // testnet, so this checks template timing rather than an nBits change.
    clock += 1s;
    block_template = block_template->waitNext(wait_options);
    BOOST_REQUIRE(block_template);
}

BOOST_AUTO_TEST_SUITE_END()
