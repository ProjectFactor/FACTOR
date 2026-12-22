// Copyright (c) 2015-present The Bitcoin Core developers
// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chainparams.h>
#include <pow.h>
#include <primitives/block.h>
#include <test/util/setup_common.h>
#include <util/chaintype.h>

#include <boost/test/unit_test.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(pow_tests, BasicTestingSetup)

BOOST_AUTO_TEST_CASE(factor_network_parameters)
{
    for (const auto network : {ChainType::MAIN, ChainType::TESTNET, ChainType::REGTEST}) {
        const auto params = CreateChainParams(*m_node.args, network);
        const auto& consensus = params->GetConsensus();
        const auto& genesis = params->GenesisBlock();

        BOOST_CHECK(consensus.hashGenesisBlock == genesis.GetHash());
        BOOST_CHECK_GT(consensus.factorPowLimit, 0U);
        BOOST_CHECK_LE(consensus.factorPowLimit, genesis.nBits);
        BOOST_CHECK_LE(consensus.nBitsMin, genesis.nBits);
        BOOST_CHECK_LE(genesis.nBits, consensus.nBitsMax);
        BOOST_CHECK_GT(consensus.MillerRabinRounds, 0U);
        BOOST_CHECK_GT(consensus.hashRounds, 0U);
        BOOST_CHECK_GT(consensus.nPowTargetSpacing, 0);
        BOOST_CHECK_EQUAL(consensus.nPowTargetTimespan % consensus.nPowTargetSpacing, 0);
        BOOST_CHECK(consensus.powLimit.IsNull());
        BOOST_CHECK(CheckProofOfWork(genesis, consensus));
    }
}

BOOST_AUTO_TEST_CASE(factor_chainwork_equivalent_time)
{
    const auto params = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = params->GetConsensus();
    std::vector<CBlockIndex> blocks(1000);
    for (size_t i = 0; i < blocks.size(); ++i) {
        auto& block = blocks[i];
        block.pprev = i ? &blocks[i - 1] : nullptr;
        block.nHeight = static_cast<int>(i);
        block.nTime = params->GenesisBlock().nTime + i * consensus.nPowTargetSpacing;
        block.nBits = 32;
        // A 16-bit submitted factor yields nonzero FACTOR chainwork.
        block.nP1.u8_begin_write()[1] = 0x80;
        block.nChainWork = i ? blocks[i - 1].nChainWork + GetBlockProof(block) : arith_uint256{0};
    }

    BOOST_CHECK(GetBlockProof(blocks[777]) > arith_uint256{0});
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(blocks[777], blocks[77], blocks[900], consensus),
                      700 * consensus.nPowTargetSpacing);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(blocks[77], blocks[777], blocks[900], consensus),
                      -700 * consensus.nPowTargetSpacing);
}

BOOST_AUTO_TEST_CASE(bitcoin_hash_target_paths_fail_closed)
{
    const auto params = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = params->GetConsensus();
    CBlockIndex genesis{params->GenesisBlock()};
    CBlockHeader candidate;
    candidate.nTime = genesis.nTime + consensus.nPowTargetSpacing;

    // These inherited APIs cannot prove factoring work or calculate FACTOR DAA.
    BOOST_CHECK_EQUAL(GetNextWorkRequired(&genesis, &candidate, consensus), 1024U);
    BOOST_CHECK_EQUAL(CalculateNextWorkRequired(&genesis, genesis.nTime, consensus), 1024U);
    BOOST_CHECK(!PermittedDifficultyTransition(consensus, 1, genesis.nBits, genesis.nBits));
    BOOST_CHECK(!CheckProofOfWork(uint256{}, 0x207fffffU, consensus));
    BOOST_CHECK(!CheckProofOfWorkImpl(uint256{}, 0x207fffffU, consensus));
}

BOOST_AUTO_TEST_SUITE_END()
