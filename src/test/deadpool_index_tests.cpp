// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chain.h>
#include <common/args.h>
#include <dbwrapper.h>
#include <deadpool/deadpool.h>
#include <index/deadpoolindex.h>
#include <interfaces/chain.h>
#include <primitives/transaction.h>
#include <script/script.h>
#include <sync.h>
#include <test/util/setup_common.h>
#include <uint256.h>
#include <util/byte_units.h>
#include <util/check.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>

#include <cstdint>
#include <utility>
#include <vector>

BOOST_AUTO_TEST_SUITE(deadpool_index_tests)

BOOST_FIXTURE_TEST_CASE(legacy_migration_precedes_locator_read_and_requires_blocks, TestChain100Setup)
{
    ChainstateManager& chainman = *Assert(m_node.chainman);
    const uint256 deadpool_id{HashNValue(std::vector<uint8_t>{1, 2, 3})};
    const COutPoint stale_outpoint{Txid::FromUint256(uint256::ONE), 0};
    const fs::path index_path{gArgs.GetDataDirNet() / "indexes" / "deadpool"};
    const CBlockLocator old_locator{WITH_LOCK(cs_main, return GetLocator(chainman.ActiveChain().Tip()))};

    // A pre-v2 index may contain a valid-looking locator and records from a
    // disconnected branch. The v32 base class must not trust that locator.
    {
        CDBWrapper old_db{DBParams{.path = index_path, .cache_bytes = 1_MiB}};
        old_db.Write(uint8_t{'B'}, old_locator);
        old_db.Write(std::pair{std::pair{uint8_t{'d'}, deadpool_id}, stale_outpoint},
                     std::pair{999, CTxOut{1'000'000, CScript() << OP_TRUE}});
    }

    // Without a required historical block, migration must leave the old DB
    // intact so an operator can restore full block data and retry.
    CBlockIndex* withheld_block;
    {
        LOCK(cs_main);
        withheld_block = chainman.ActiveChain()[50];
        BOOST_REQUIRE(withheld_block->nStatus & BLOCK_HAVE_DATA);
        withheld_block->nStatus &= ~BLOCK_HAVE_DATA;
    }
    {
        DeadpoolIndex index{interfaces::MakeChain(m_node), 1_MiB};
        BOOST_CHECK(!index.Init());
        std::vector<DeadpoolIndexEntry> rows;
        BOOST_CHECK(index.FindEntries(deadpool_id, rows));
        BOOST_CHECK_EQUAL(rows.size(), 1U);
    }
    {
        LOCK(cs_main);
        withheld_block->nStatus |= BLOCK_HAVE_DATA;
    }

    DeadpoolIndex index{interfaces::MakeChain(m_node), 1_MiB};
    BOOST_REQUIRE(index.Init());
    const IndexSummary summary{index.GetSummary()};
    BOOST_CHECK(!summary.synced);
    BOOST_CHECK_EQUAL(summary.best_block_height, 0);
    std::vector<DeadpoolIndexEntry> rows;
    BOOST_CHECK(index.FindEntries(deadpool_id, rows));
    BOOST_CHECK(rows.empty());
}

BOOST_AUTO_TEST_SUITE_END()
