// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chain.h>
#include <consensus/params.h>
#include <script/interpreter.h>
#include <test/util/setup_common.h>
#include <uint256.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>

namespace {
struct DelayedTaprootSetup : TestingSetup {
    DelayedTaprootSetup()
        : TestingSetup{ChainType::REGTEST, TestOpts{.extra_args = {"-testactivationheight=taproot@10"}}}
    {
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(factor_deployment_flags_tests, DelayedTaprootSetup)

BOOST_AUTO_TEST_CASE(taproot_regtest_override_boundary)
{
    BOOST_REQUIRE_EQUAL(m_node.chainman->GetConsensus().TaprootHeight, 10);

    uint256 block_hash{};
    CBlockIndex candidate;
    candidate.phashBlock = &block_hash;
    candidate.nHeight = 9;
    const auto before = GetBlockScriptFlags(candidate, *m_node.chainman);
    BOOST_CHECK(static_cast<bool>(before & SCRIPT_VERIFY_P2SH));
    BOOST_CHECK(static_cast<bool>(before & SCRIPT_VERIFY_WITNESS));
    BOOST_CHECK(!static_cast<bool>(before & SCRIPT_VERIFY_TAPROOT));

    candidate.nHeight = 10;
    const auto at_activation = GetBlockScriptFlags(candidate, *m_node.chainman);
    BOOST_CHECK(static_cast<bool>(at_activation & SCRIPT_VERIFY_TAPROOT));
}

BOOST_AUTO_TEST_SUITE_END()
