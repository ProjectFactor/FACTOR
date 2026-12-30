// Copyright (c) 2011-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <addresstype.h>
#include <chain.h>
#include <coins.h>
#include <consensus/amount.h>
#include <consensus/consensus.h>
#include <consensus/merkle.h>
#include <consensus/tx_verify.h>
#include <deadpool/deadpool.h>
#include <interfaces/mining.h>
#include <interfaces/types.h>
#include <kernel/chainparams.h>
#include <node/miner.h>
#include <node/mining_args.h>
#include <node/mining_types.h>
#include <policy/feerate.h>
#include <policy/policy.h>
#include <pow.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <random.h>
#include <script/script.h>
#include <serialize.h>
#include <sync.h>
#include <test/util/common.h>
#include <test/util/mining.h>
#include <test/util/setup_common.h>
#include <test/util/transaction_utils.h>
#include <test/util/time.h>
#include <test/util/txmempool.h>
#include <txmempool.h>
#include <uint256.h>
#include <util/check.h>
#include <util/feefrac.h>
#include <util/strencodings.h>
#include <util/translation.h>
#include <validation.h>
#include <versionbits.h>

#include <boost/test/unit_test.hpp>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace util::hex_literals;
using interfaces::BlockTemplate;
using interfaces::Mining;
using node::BlockAssembler;
using node::BlockCreateOptions;

namespace miner_tests {
struct MinerTestingSetup : public RegTestingSetup {
    void TestPackageSelection(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    void TestBasicMining(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst, int baseheight) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    void TestPrioritisedMining(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    void TestBurnPriority(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    void TestDuplicateAnnouncements(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    void TestSigOpsAdjustedWeightChunkLimit(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst) EXCLUSIVE_LOCKS_REQUIRED(::cs_main);
    bool TestSequenceLocks(const CTransaction& tx, CTxMemPool& tx_mempool) EXCLUSIVE_LOCKS_REQUIRED(::cs_main)
    {
        CCoinsViewMemPool view_mempool{&m_node.chainman->ActiveChainstate().CoinsTip(), tx_mempool};
        CBlockIndex* tip{m_node.chainman->ActiveChain().Tip()};
        const std::optional<LockPoints> lock_points{CalculateLockPointsAtTip(tip, view_mempool, tx)};
        return lock_points.has_value() && CheckSequenceLocksAtTip(tip, *lock_points);
    }
    CTxMemPool& MakeMempool()
    {
        // Delete the previous mempool to ensure with valgrind that the old
        // pointer is not accessed, when the new one should be accessed
        // instead.
        m_node.mempool.reset();
        bilingual_str error;
        auto opts = MemPoolOptionsForTest(m_node);
        // The FACTOR sigops limit fixture has a large sigops-adjusted
        // cluster, so allow it through the test mempool's graph limits.
        opts.limits.cluster_size_vbytes = 6'500'000;
        // The large transaction fixture builds a 63-transaction ancestor chain.
        opts.limits.ancestor_count = 64;
        opts.limits.descendant_count = 64;
        m_node.mempool = std::make_unique<CTxMemPool>(opts, error);
        Assert(error.empty());
        return *m_node.mempool;
    }
    std::unique_ptr<Mining> MakeMining()
    {
        return interfaces::MakeMining(m_node, /*wait_loaded=*/false);
    }
};
} // namespace miner_tests

BOOST_FIXTURE_TEST_SUITE(miner_tests, MinerTestingSetup)

static CFeeRate blockMinFeeRate = CFeeRate(DEFAULT_BLOCK_MIN_TX_FEE);

constexpr int FACTOR_MATURITY_BLOCKS{110};
constexpr unsigned int SIGOPS_CHILD_OUTPUTS{
    static_cast<unsigned int>(MAX_BLOCK_SIGOPS_COST / (50 * 20 * WITNESS_SCALE_FACTOR) + 1)};
constexpr int64_t CLUSTER_LEGACY_SIGOPS{50 * 20 * SIGOPS_CHILD_OUTPUTS + 1};

static std::unique_ptr<CBlockIndex> CreateBlockIndex(int nHeight, CBlockIndex* active_chain_tip) EXCLUSIVE_LOCKS_REQUIRED(cs_main)
{
    auto index{std::make_unique<CBlockIndex>()};
    index->nHeight = nHeight;
    index->pprev = active_chain_tip;
    return index;
}

// Test suite for ancestor feerate transaction selection.
// Implemented as an additional function, rather than a separate test case,
// to allow reusing the blockchain created in CreateNewBlock_validity.
void MinerTestingSetup::TestPackageSelection(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst)
{
    CTxMemPool& tx_mempool{MakeMempool()};
    auto mining{MakeMining()};
    const CAmount COINBASE_VALUE{txFirst[0]->vout[0].nValue};
    const CAmount SPLIT_VALUE{COINBASE_VALUE / 10};
    BlockCreateOptions options{
        .coinbase_output_script = scriptPubKey,
    };

    LOCK(tx_mempool.cs);
    BOOST_CHECK(tx_mempool.size() == 0);

    // Block template should only have a coinbase when there's nothing in the mempool
    std::unique_ptr<BlockTemplate> block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    CBlock block{block_template->getBlock()};
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 1U);

    // waitNext() on an empty mempool should return nullptr because there is no better template
    auto should_be_nullptr = block_template->waitNext({.timeout = MillisecondsDouble{0}, .fee_threshold = 1});
    BOOST_REQUIRE(should_be_nullptr == nullptr);

    // Unless fee_threshold is 0
    block_template = block_template->waitNext({.timeout = MillisecondsDouble{0}, .fee_threshold = 0});
    BOOST_REQUIRE(block_template);

    // Test the ancestor feerate transaction selection.
    TestMemPoolEntryHelper entry;

    // Test that a medium fee transaction will be selected after a higher fee
    // rate package with a low fee rate parent.
    CMutableTransaction tx;
    tx.vin.resize(1);
    tx.vin[0].scriptSig = CScript() << OP_1;
    tx.vin[0].prevout.hash = txFirst[0]->GetHash();
    tx.vin[0].prevout.n = 0;
    tx.vout.resize(1);
    tx.vout[0].nValue = COINBASE_VALUE - 1000;
    // This tx has a low fee: 1000 base units
    Txid hashParentTx = tx.GetHash(); // save this txid for later use
    const auto parent_tx{entry.Fee(1000).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx)};
    TryAddToMempool(tx_mempool, parent_tx);

    // This tx has a medium fee: 10000 base units
    tx.vin[0].prevout.hash = txFirst[1]->GetHash();
    tx.vout[0].nValue = COINBASE_VALUE - 10000;
    Txid hashMediumFeeTx = tx.GetHash();
    const auto medium_fee_tx{entry.Fee(10000).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx)};
    TryAddToMempool(tx_mempool, medium_fee_tx);

    // This tx has a high fee, but depends on the first transaction
    tx.vin[0].prevout.hash = hashParentTx;
    tx.vout[0].nValue = COINBASE_VALUE - 1000 - 50000; // 50k base-unit fee
    Txid hashHighFeeTx = tx.GetHash();
    const auto high_fee_tx{entry.Fee(50000).Time(Now<NodeSeconds>()).SpendsCoinbase(false).FromTx(tx)};
    TryAddToMempool(tx_mempool, high_fee_tx);

    // Test getTransactionsByTxID()
    const std::vector<Txid> tx_id_list{
        hashParentTx,
        Txid::FromUint256(uint256::ZERO) // non-existing tx
    };
    auto raw_txs = mining->getTransactionsByTxID(tx_id_list);
    BOOST_REQUIRE_EQUAL(raw_txs.size(), tx_id_list.size());
    BOOST_CHECK(raw_txs[0]);
    BOOST_CHECK(raw_txs[0]->GetHash() == hashParentTx);
    BOOST_CHECK(!raw_txs[1]);
    // Test getTransactionsByWitnessID()
    // tx has no witness, so just cast to Wtxid
    const std::vector<Wtxid> wtx_id_list{
        Wtxid::FromUint256(hashParentTx.ToUint256()),
        Wtxid::FromUint256(uint256::ZERO)
    };
    raw_txs = mining->getTransactionsByWitnessID(wtx_id_list);
    BOOST_REQUIRE_EQUAL(raw_txs.size(), tx_id_list.size());
    BOOST_CHECK(raw_txs[0]);
    BOOST_CHECK(raw_txs[0]->GetHash() == hashParentTx);
    BOOST_CHECK(!raw_txs[1]);
    block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    block = block_template->getBlock();
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 4U);
    BOOST_CHECK(block.vtx[1]->GetHash() == hashParentTx);
    BOOST_CHECK(block.vtx[2]->GetHash() == hashHighFeeTx);
    BOOST_CHECK(block.vtx[3]->GetHash() == hashMediumFeeTx);

    // Test the inclusion of package feerates in the block template and ensure they are sequential.
    // Can't use the Mining interface because it needs access to m_package_feerates.
    const auto block_package_feerates = BlockAssembler{
        m_node.chainman->ActiveChainstate(),
        &tx_mempool,
        MergeMiningOptions(options, m_node.mining_args),
    }.CreateNewBlock()->m_package_feerates;
    BOOST_CHECK(block_package_feerates.size() == 2);

    // parent_tx and high_fee_tx are added to the block as a package.
    const auto combined_txs_fee = parent_tx.GetFee() + high_fee_tx.GetFee();
    const auto combined_txs_size = parent_tx.GetTxSize() + high_fee_tx.GetTxSize();
    FeeFrac package_feefrac{combined_txs_fee, combined_txs_size};
    // The package should be added first.
    BOOST_CHECK(block_package_feerates[0] == package_feefrac);

    // The medium_fee_tx should be added next.
    FeeFrac medium_tx_feefrac{medium_fee_tx.GetFee(), medium_fee_tx.GetTxSize()};
    BOOST_CHECK(block_package_feerates[1] == medium_tx_feefrac);

    // Test that a package below the block min tx fee doesn't get included
    tx.vin[0].prevout.hash = hashHighFeeTx;
    tx.vout[0].nValue = COINBASE_VALUE - 1000 - 50000; // 0 fee
    Txid hashFreeTx = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).FromTx(tx));
    uint64_t freeTxSize{::GetSerializeSize(TX_WITH_WITNESS(tx))};

    // Calculate a fee on child transaction that will put the package just
    // below the block min tx fee (assuming 1 child tx of the same size).
    CAmount feeToUse = blockMinFeeRate.GetFee(2*freeTxSize) - 1;

    tx.vin[0].prevout.hash = hashFreeTx;
    tx.vout[0].nValue = COINBASE_VALUE - 1000 - 50000 - feeToUse;
    Txid hashLowFeeTx = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(feeToUse).FromTx(tx));

    // waitNext() should return nullptr because there is no better template
    should_be_nullptr = block_template->waitNext({.timeout = MillisecondsDouble{0}, .fee_threshold = 1});
    BOOST_REQUIRE(should_be_nullptr == nullptr);

    block = block_template->getBlock();
    // Verify that the free tx and the low fee tx didn't get selected
    for (size_t i=0; i<block.vtx.size(); ++i) {
        BOOST_CHECK(block.vtx[i]->GetHash() != hashFreeTx);
        BOOST_CHECK(block.vtx[i]->GetHash() != hashLowFeeTx);
    }

    // Test that packages above the min relay fee do get included, even if one
    // of the transactions is below the min relay fee
    // Remove the low fee transaction and replace with a higher fee transaction
    tx_mempool.removeRecursive(CTransaction(tx), MemPoolRemovalReason::REPLACED);
    tx.vout[0].nValue -= 2; // Now we should be just over the min relay fee
    hashLowFeeTx = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(feeToUse + 2).FromTx(tx));

    // waitNext() should return if fees for the new template are at least 1 sat up
    block_template = block_template->waitNext({.fee_threshold = 1});
    BOOST_REQUIRE(block_template);
    block = block_template->getBlock();
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 6U);
    BOOST_CHECK(block.vtx[4]->GetHash() == hashFreeTx);
    BOOST_CHECK(block.vtx[5]->GetHash() == hashLowFeeTx);

    // Test that transaction selection properly updates ancestor fee
    // calculations as ancestor transactions get included in a block.
    // Add a 0-fee transaction that has 2 outputs.
    tx.vin[0].prevout.hash = txFirst[2]->GetHash();
    tx.vout.resize(2);
    tx.vout[0].nValue = COINBASE_VALUE - SPLIT_VALUE;
    tx.vout[1].nValue = SPLIT_VALUE;
    // Give the parent and child enough weight to exercise package selection
    // around FACTOR's existing 1000-base-unit/kvB mining floor.
    BulkTransaction(tx, 4000);
    Txid hashFreeTx2 = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).SpendsCoinbase(true).FromTx(tx));

    // This tx can't be mined by itself
    tx.vin[0].prevout.hash = hashFreeTx2;
    tx.vout.resize(1);
    feeToUse = blockMinFeeRate.GetFee(GetVirtualTransactionSize(CTransaction(tx)));
    tx.vout[0].nValue = COINBASE_VALUE - SPLIT_VALUE - feeToUse;
    Txid hashLowFeeTx2 = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(feeToUse).SpendsCoinbase(false).FromTx(tx));
    block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    block = block_template->getBlock();

    // Verify that this tx isn't selected.
    for (size_t i=0; i<block.vtx.size(); ++i) {
        BOOST_CHECK(block.vtx[i]->GetHash() != hashFreeTx2);
        BOOST_CHECK(block.vtx[i]->GetHash() != hashLowFeeTx2);
    }

    // This tx will be mineable, and should cause hashLowFeeTx2 to be selected
    // as well.
    tx.vin[0].prevout.n = 1;
    tx.vout[0].nValue = SPLIT_VALUE - 10000; // 10k base-unit fee
    TryAddToMempool(tx_mempool, entry.Fee(10000).FromTx(tx));
    block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    block = block_template->getBlock();
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 9U);
    BOOST_CHECK(block.vtx[8]->GetHash() == hashLowFeeTx2);
}

// One sigop-dense tx spending `input`: num_outputs bare CHECKMULTISIG outputs,
// i.e. 20 * num_outputs legacy sigops (OP_NOP forces the inaccurate max-20 count).
static CMutableTransaction CreateBigSigOpsTx(const COutPoint& input, unsigned int num_outputs)
{
    CMutableTransaction tx;
    tx.vin.resize(1);
    tx.vin[0].prevout = input;
    tx.vin[0].scriptSig = CScript() << OP_1;
    tx.vout.resize(num_outputs);
    for (auto& out : tx.vout) {
        out.nValue = 0;
        out.scriptPubKey = CScript() << OP_0 << OP_0 << OP_0 << OP_NOP << OP_CHECKMULTISIG << OP_1;
    }
    return tx;
}

std::vector<CTransactionRef> CreateBigSigOpsCluster(const CTransactionRef& first_tx, CAmount fee)
{
    std::vector<CTransactionRef> ret;

    CMutableTransaction tx;
    // Fifty children exceed FACTOR's block sigops limit together.
    tx.vin.resize(1);
    // NOTE: OP_NOP is used to force 20 SigOps for the CHECKMULTISIG
    tx.vin[0].scriptSig = CScript() << OP_0 << OP_0 << OP_CHECKSIG << OP_1;
    tx.vin[0].prevout.hash = first_tx->GetHash();
    tx.vin[0].prevout.n = 0;
    tx.vout.resize(50);
    for (auto &out : tx.vout) {
        out.nValue = first_tx->vout[0].nValue / 50;
        out.scriptPubKey = CScript() << OP_1;
    }

    tx.vout[0].nValue -= fee;
    CTransactionRef parent_tx = MakeTransactionRef(tx);
    ret.push_back(parent_tx);
    assert(GetLegacySigOpCount(*parent_tx) == 1);

    // Tx1 has 1 sigop, 1 input, 50 outputs.
    // Tx2-51 have SIGOPS_CHILD_OUTPUTS CHECKMULTISIG outputs each.
    for (unsigned int i = 0; i < 50; ++i) {
        ret.push_back(MakeTransactionRef(CreateBigSigOpsTx(COutPoint{parent_tx->GetHash(), i}, SIGOPS_CHILD_OUTPUTS)));
    }
    return ret;
}

void MinerTestingSetup::TestSigOpsAdjustedWeightChunkLimit(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst)
{
    auto mining{MakeMining()};
    BOOST_REQUIRE(mining);

    CTxMemPool& tx_mempool{MakeMempool()};
    LOCK(tx_mempool.cs);
    TestMemPoolEntryHelper entry;

    const auto tx{CreateBigSigOpsTx(COutPoint{txFirst[0]->GetHash(), 0}, /*num_outputs=*/50)};
    const auto sigop_entry{entry.Fee(txFirst[0]->vout[0].nValue).SpendsCoinbase(true).SigOpsCost(GetLegacySigOpCount(CTransaction(tx)) * WITNESS_SCALE_FACTOR).FromTx(tx)};
    BOOST_REQUIRE(sigop_entry.GetAdjustedWeight() > sigop_entry.GetTxWeight());
    BOOST_REQUIRE(sigop_entry.GetSigOpCost() < MAX_BLOCK_SIGOPS_COST);
    TryAddToMempool(tx_mempool, sigop_entry);

    BlockCreateOptions options{
        // +1 because TestChunkBlockLimits rejects on >= (exact fit doesn't count).
        .block_max_weight = DEFAULT_BLOCK_RESERVED_WEIGHT + sigop_entry.GetTxWeight() + 1,
        .coinbase_output_script = scriptPubKey,
    };
    const CBlock block{mining->createNewBlock(options, /*cooldown=*/false)->getBlock()};
    BOOST_CHECK_EQUAL(block.vtx.size(), 2U);
    BOOST_CHECK(block.vtx[1]->GetHash() == tx.GetHash());
}

void MinerTestingSetup::TestBasicMining(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst, int baseheight)
{
    FakeNodeClock clock{};

    Txid hash;
    CMutableTransaction tx;
    TestMemPoolEntryHelper entry;
    entry.nFee = 11;
    entry.nHeight = 11;

    const CAmount BLOCKSUBSIDY{txFirst[0]->vout[0].nValue};
    const CAmount LOWFEE{BLOCKSUBSIDY / 256};
    const CAmount HIGHFEE{BLOCKSUBSIDY / 16};
    const CAmount HIGHERFEE{BLOCKSUBSIDY / 4};

    auto mining{MakeMining()};
    BOOST_REQUIRE(mining);

    BlockCreateOptions options{
        .coinbase_output_script = scriptPubKey,
    };

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // Just to make sure we can still make simple blocks
        auto block_template{mining->createNewBlock(options, /*cooldown=*/false)};
        BOOST_REQUIRE(block_template);
        CBlock block{block_template->getBlock()};

        auto txs = CreateBigSigOpsCluster(txFirst[0], LOWFEE);

        int64_t legacy_sigops = 0;
        for (auto& t : txs) {
            // If we don't set the number of sigops in the CTxMemPoolEntry,
            // template creation fails during sanity checks.
            TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(t));
            legacy_sigops += GetLegacySigOpCount(*t);
            BOOST_CHECK(tx_mempool.GetIter(t->GetHash()).has_value());
        }
        assert(tx_mempool.mapTx.size() == 51);
        assert(legacy_sigops == CLUSTER_LEGACY_SIGOPS);
        BOOST_REQUIRE_GT(legacy_sigops * WITNESS_SCALE_FACTOR, MAX_BLOCK_SIGOPS_COST);
        BOOST_CHECK_EXCEPTION(mining->createNewBlock(options, /*cooldown=*/false), std::runtime_error, HasReason("bad-blk-sigops"));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // Check that the mempool is empty.
        assert(tx_mempool.mapTx.empty());

        // Just to make sure we can still make simple blocks
        auto block_template{mining->createNewBlock(options, /*cooldown=*/false)};
        BOOST_REQUIRE(block_template);
        CBlock block{block_template->getBlock()};

        auto txs = CreateBigSigOpsCluster(txFirst[0], LOWFEE);

        int64_t legacy_sigops = 0;
        for (auto& t : txs) {
            TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).SigOpsCost(GetLegacySigOpCount(*t)*WITNESS_SCALE_FACTOR).FromTx(t));
            legacy_sigops += GetLegacySigOpCount(*t);
            BOOST_CHECK(tx_mempool.GetIter(t->GetHash()).has_value());
        }
        assert(tx_mempool.mapTx.size() == 51);
        assert(legacy_sigops == CLUSTER_LEGACY_SIGOPS);

        BOOST_REQUIRE(mining->createNewBlock(options, /*cooldown=*/false));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // A large chain of transactions exercises template assembly.
        entry.SigOpsCost(4); // Reset the per-entry estimate after the sigops fixture.
        tx.vin.resize(1);
        tx.vout.resize(1);
        tx.vout[0].nValue = BLOCKSUBSIDY;
        // 36 * (520char + DROP) + OP_1 = 18757 bytes
        std::vector<unsigned char> vchData(520);
        for (unsigned int i = 0; i < 18; ++i) {
            tx.vin[0].scriptSig << vchData << OP_DROP;
            tx.vout[0].scriptPubKey << vchData << OP_DROP;
        }
        tx.vin[0].scriptSig << OP_1;
        tx.vout[0].scriptPubKey << OP_1;
        tx.vin[0].prevout.hash = txFirst[0]->GetHash();
        tx.vin[0].prevout.n = 0;
        tx.vout[0].nValue = BLOCKSUBSIDY;
        for (unsigned int i = 0; i < 63; ++i) {
            tx.vout[0].nValue -= LOWFEE;
            hash = tx.GetHash();
            bool spendsCoinbase = i == 0; // only first tx spends coinbase
            TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(spendsCoinbase).FromTx(tx));
            BOOST_REQUIRE_MESSAGE(tx_mempool.GetIter(hash).has_value(),
                                  "large transaction chain rejected at entry " << i
                                  << " (mempool size " << tx_mempool.size()
                                  << ", tx bytes " << GetSerializeSize(TX_WITH_WITNESS(tx))
                                  << ", cluster count " << tx_mempool.m_opts.limits.cluster_count
                                  << ", cluster vbytes " << tx_mempool.m_opts.limits.cluster_size_vbytes << ")");
            tx.vin[0].prevout.hash = hash;
        }
        BOOST_REQUIRE(mining->createNewBlock(options, /*cooldown=*/false));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // orphan in tx_mempool, template creation fails
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).FromTx(tx));
        BOOST_CHECK_EXCEPTION(mining->createNewBlock(options, /*cooldown=*/false), std::runtime_error, HasReason("bad-txns-inputs-missingorspent"));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // child with higher feerate than parent
        tx.vin[0].scriptSig = CScript() << OP_1;
        tx.vin[0].prevout.hash = txFirst[1]->GetHash();
        tx.vout[0].nValue = BLOCKSUBSIDY - HIGHFEE;
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(HIGHFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
        tx.vin[0].prevout.hash = hash;
        tx.vin.resize(2);
        tx.vin[1].scriptSig = CScript() << OP_1;
        tx.vin[1].prevout.hash = txFirst[0]->GetHash();
        tx.vin[1].prevout.n = 0;
        tx.vout[0].nValue = tx.vout[0].nValue + BLOCKSUBSIDY - HIGHERFEE; // First txn output + fresh coinbase - new txn fee
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(HIGHERFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
        BOOST_REQUIRE(mining->createNewBlock(options, /*cooldown=*/false));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // coinbase in tx_mempool, template creation fails
        tx.vin.resize(1);
        tx.vin[0].prevout.SetNull();
        tx.vin[0].scriptSig = CScript() << OP_0 << OP_1;
        tx.vout[0].nValue = 0;
        hash = tx.GetHash();
        // give it a fee so it'll get mined
        TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(false).FromTx(tx));
        // Should throw bad-cb-multiple
        BOOST_CHECK_EXCEPTION(mining->createNewBlock(options, /*cooldown=*/false), std::runtime_error, HasReason("bad-cb-multiple"));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // double spend txn pair in tx_mempool, template creation fails
        tx.vin[0].prevout.hash = txFirst[0]->GetHash();
        tx.vin[0].scriptSig = CScript() << OP_1;
        tx.vout[0].nValue = BLOCKSUBSIDY - HIGHFEE;
        tx.vout[0].scriptPubKey = CScript() << OP_1;
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(HIGHFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
        tx.vout[0].scriptPubKey = CScript() << OP_2;
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(HIGHFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
        BOOST_CHECK_EXCEPTION(mining->createNewBlock(options, /*cooldown=*/false), std::runtime_error, HasReason("bad-txns-inputs-missingorspent"));
    }

    {
        CTxMemPool& tx_mempool{MakeMempool()};
        LOCK(tx_mempool.cs);

        // invalid p2sh txn in tx_mempool, template creation fails
        tx.vin[0].prevout.hash = txFirst[0]->GetHash();
        tx.vin[0].prevout.n = 0;
        tx.vin[0].scriptSig = CScript() << OP_1;
        tx.vout[0].nValue = BLOCKSUBSIDY - LOWFEE;
        CScript script = CScript() << OP_0;
        tx.vout[0].scriptPubKey = GetScriptForDestination(ScriptHash(script));
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
        tx.vin[0].prevout.hash = hash;
        tx.vin[0].scriptSig = CScript() << std::vector<unsigned char>(script.begin(), script.end());
        tx.vout[0].nValue -= LOWFEE;
        hash = tx.GetHash();
        TryAddToMempool(tx_mempool, entry.Fee(LOWFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(false).FromTx(tx));
        BOOST_CHECK_EXCEPTION(mining->createNewBlock(options, /*cooldown=*/false), std::runtime_error, HasReason("block-script-verify-flag-failed"));

    }

    CTxMemPool& tx_mempool{MakeMempool()};
    LOCK(tx_mempool.cs);

    // non-final txs in mempool
    clock.set(std::chrono::seconds{m_node.chainman->ActiveChain().Tip()->GetMedianTimePast() + 1});
    const int flags{LOCKTIME_VERIFY_SEQUENCE};
    // height map
    std::vector<int> prevheights;

    // relative height locked
    tx.version = 2;
    tx.vin.resize(1);
    prevheights.resize(1);
    tx.vin[0].prevout.hash = txFirst[0]->GetHash(); // only 1 transaction
    tx.vin[0].prevout.n = 0;
    tx.vin[0].scriptSig = CScript() << OP_1;
    tx.vin[0].nSequence = m_node.chainman->ActiveChain().Tip()->nHeight + 1; // txFirst[0] is the 2nd block
    prevheights[0] = baseheight + 1;
    tx.vout.resize(1);
    tx.vout[0].nValue = BLOCKSUBSIDY-HIGHFEE;
    tx.vout[0].scriptPubKey = CScript() << OP_1;
    tx.nLockTime = 0;
    hash = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(HIGHFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
    const CTransactionRef height_locked_tx{MakeTransactionRef(tx)};
    BOOST_CHECK(CheckFinalTxAtTip(*Assert(m_node.chainman->ActiveChain().Tip()), CTransaction{tx})); // Locktime passes
    BOOST_CHECK(!TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks fail

    {
        CBlockIndex* active_chain_tip = m_node.chainman->ActiveChain().Tip();
        BOOST_CHECK(SequenceLocks(CTransaction(tx), flags, prevheights, *CreateBlockIndex(active_chain_tip->nHeight + 2, active_chain_tip))); // Sequence locks pass on 2nd block
    }

    // relative time locked
    tx.vin[0].prevout.hash = txFirst[1]->GetHash();
    tx.vin[0].nSequence = CTxIn::SEQUENCE_LOCKTIME_TYPE_FLAG | (((m_node.chainman->ActiveChain().Tip()->GetMedianTimePast()+1-m_node.chainman->ActiveChain()[1]->GetMedianTimePast()) >> CTxIn::SEQUENCE_LOCKTIME_GRANULARITY) + 1); // txFirst[1] is the 3rd block
    prevheights[0] = baseheight + 2;
    hash = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Time(Now<NodeSeconds>()).FromTx(tx));
    const CTransactionRef time_locked_tx{MakeTransactionRef(tx)};
    BOOST_CHECK(CheckFinalTxAtTip(*Assert(m_node.chainman->ActiveChain().Tip()), CTransaction{tx})); // Locktime passes
    BOOST_CHECK(!TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks fail

    const int SEQUENCE_LOCK_TIME = 512; // Sequence locks pass 512 seconds later
    for (int i = 0; i < CBlockIndex::nMedianTimeSpan; ++i)
        m_node.chainman->ActiveChain().Tip()->GetAncestor(m_node.chainman->ActiveChain().Tip()->nHeight - i)->nTime += SEQUENCE_LOCK_TIME; // Trick the MedianTimePast
    {
        CBlockIndex* active_chain_tip = m_node.chainman->ActiveChain().Tip();
        BOOST_CHECK(SequenceLocks(CTransaction(tx), flags, prevheights, *CreateBlockIndex(active_chain_tip->nHeight + 1, active_chain_tip)));
    }

    for (int i = 0; i < CBlockIndex::nMedianTimeSpan; ++i) {
        CBlockIndex* ancestor{Assert(m_node.chainman->ActiveChain().Tip()->GetAncestor(m_node.chainman->ActiveChain().Tip()->nHeight - i))};
        ancestor->nTime -= SEQUENCE_LOCK_TIME; // undo tricked MTP
    }

    // absolute height locked
    tx.vin[0].prevout.hash = txFirst[2]->GetHash();
    tx.vin[0].nSequence = CTxIn::MAX_SEQUENCE_NONFINAL;
    prevheights[0] = baseheight + 3;
    tx.nLockTime = m_node.chainman->ActiveChain().Tip()->nHeight + 1;
    hash = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Time(Now<NodeSeconds>()).FromTx(tx));
    BOOST_CHECK(!CheckFinalTxAtTip(*Assert(m_node.chainman->ActiveChain().Tip()), CTransaction{tx})); // Locktime fails
    BOOST_CHECK(TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks pass
    BOOST_CHECK(IsFinalTx(CTransaction(tx), m_node.chainman->ActiveChain().Tip()->nHeight + 2, m_node.chainman->ActiveChain().Tip()->GetMedianTimePast())); // Locktime passes on 2nd block

    // ensure tx is final for a specific case where there is no locktime and block height is zero
    tx.nLockTime = 0;
    BOOST_CHECK(IsFinalTx(CTransaction(tx), /*nBlockHeight=*/0, m_node.chainman->ActiveChain().Tip()->GetMedianTimePast()));

    // absolute time locked
    tx.vin[0].prevout.hash = txFirst[3]->GetHash();
    tx.nLockTime = m_node.chainman->ActiveChain().Tip()->GetMedianTimePast();
    prevheights.resize(1);
    prevheights[0] = baseheight + 4;
    hash = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Time(Now<NodeSeconds>()).FromTx(tx));
    BOOST_CHECK(!CheckFinalTxAtTip(*Assert(m_node.chainman->ActiveChain().Tip()), CTransaction{tx})); // Locktime fails
    BOOST_CHECK(TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks pass
    BOOST_CHECK(IsFinalTx(CTransaction(tx), m_node.chainman->ActiveChain().Tip()->nHeight + 2, m_node.chainman->ActiveChain().Tip()->GetMedianTimePast() + 1)); // Locktime passes 1 second later

    // mempool-dependent transactions (not added)
    tx.vin[0].prevout.hash = hash;
    prevheights[0] = m_node.chainman->ActiveChain().Tip()->nHeight + 1;
    tx.nLockTime = 0;
    tx.vin[0].nSequence = 0;
    BOOST_CHECK(CheckFinalTxAtTip(*Assert(m_node.chainman->ActiveChain().Tip()), CTransaction{tx})); // Locktime passes
    BOOST_CHECK(TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks pass
    tx.vin[0].nSequence = 1;
    BOOST_CHECK(!TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks fail
    tx.vin[0].nSequence = CTxIn::SEQUENCE_LOCKTIME_TYPE_FLAG;
    BOOST_CHECK(TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks pass
    tx.vin[0].nSequence = CTxIn::SEQUENCE_LOCKTIME_TYPE_FLAG | 1;
    BOOST_CHECK(!TestSequenceLocks(CTransaction{tx}, tx_mempool)); // Sequence locks fail

    // These entries were inserted directly into the mempool to exercise
    // SequenceLocks. Regtest activates BIP68 at height 1, so remove them
    // before asking the miner to self-validate a block template.
    tx_mempool.removeRecursive(*height_locked_tx, MemPoolRemovalReason::REPLACED);
    tx_mempool.removeRecursive(*time_locked_tx, MemPoolRemovalReason::REPLACED);

    auto block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);

    // Neither absolute height nor time locked transactions enter the template.
    CBlock block{block_template->getBlock()};
    BOOST_CHECK_EQUAL(block.vtx.size(), 1U);
    // After advancing height and time, all four entries are mineable.
    for (int i = 0; i < CBlockIndex::nMedianTimeSpan; ++i) {
        CBlockIndex* ancestor{Assert(m_node.chainman->ActiveChain().Tip()->GetAncestor(m_node.chainman->ActiveChain().Tip()->nHeight - i))};
        ancestor->nTime += SEQUENCE_LOCK_TIME; // Trick the MedianTimePast
    }
    m_node.chainman->ActiveChain().Tip()->nHeight++;
    clock.set(std::chrono::seconds{m_node.chainman->ActiveChain().Tip()->GetMedianTimePast() + 1});
    TryAddToMempool(tx_mempool, entry.Fee(HIGHFEE).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(height_locked_tx));
    TryAddToMempool(tx_mempool, entry.Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(time_locked_tx));

    block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    block = block_template->getBlock();
    BOOST_CHECK_EQUAL(block.vtx.size(), 5U);
}

void MinerTestingSetup::TestPrioritisedMining(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst)
{
    auto mining{MakeMining()};
    BOOST_REQUIRE(mining);
    const CAmount COINBASE_VALUE{txFirst[0]->vout[0].nValue};

    BlockCreateOptions options{
        .coinbase_output_script = scriptPubKey,
    };

    CTxMemPool& tx_mempool{MakeMempool()};
    LOCK(tx_mempool.cs);

    TestMemPoolEntryHelper entry;

    // Test that a tx below min fee but prioritised is included
    CMutableTransaction tx;
    tx.vin.resize(1);
    tx.vin[0].prevout.hash = txFirst[0]->GetHash();
    tx.vin[0].prevout.n = 0;
    tx.vin[0].scriptSig = CScript() << OP_1;
    tx.vout.resize(1);
    tx.vout[0].nValue = COINBASE_VALUE; // 0 fee
    Txid hashFreePrioritisedTx = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
    tx_mempool.PrioritiseTransaction(hashFreePrioritisedTx, 5 * COIN);

    tx.vin[0].prevout.hash = txFirst[1]->GetHash();
    tx.vin[0].prevout.n = 0;
    tx.vout[0].nValue = COINBASE_VALUE - 1000;
    // This tx has a low fee: 1000 base units
    Txid hashParentTx = tx.GetHash(); // save this txid for later use
    TryAddToMempool(tx_mempool, entry.Fee(1000).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));

    // This tx has a medium fee: 10000 base units
    tx.vin[0].prevout.hash = txFirst[2]->GetHash();
    tx.vout[0].nValue = COINBASE_VALUE - 10000;
    Txid hashMediumFeeTx = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(10000).Time(Now<NodeSeconds>()).SpendsCoinbase(true).FromTx(tx));
    tx_mempool.PrioritiseTransaction(hashMediumFeeTx, -5 * COIN);

    // This tx also has a low fee, but is prioritised
    tx.vin[0].prevout.hash = hashParentTx;
    tx.vout[0].nValue = COINBASE_VALUE - 1000 - 1000; // 1000 base-unit fee
    Txid hashPrioritsedChild = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(1000).Time(Now<NodeSeconds>()).SpendsCoinbase(false).FromTx(tx));
    tx_mempool.PrioritiseTransaction(hashPrioritsedChild, 2 * COIN);

    // Test that transaction selection properly updates ancestor fee calculations as prioritised
    // parents get included in a block. Create a transaction with two prioritised ancestors, each
    // included by itself: FreeParent <- FreeChild <- FreeGrandchild.
    // When FreeParent is added, a modified entry will be created for FreeChild + FreeGrandchild
    // FreeParent's prioritisation should not be included in that entry.
    // When FreeChild is included, FreeChild's prioritisation should also not be included.
    tx.vin[0].prevout.hash = txFirst[3]->GetHash();
    tx.vout[0].nValue = COINBASE_VALUE; // 0 fee
    Txid hashFreeParent = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).SpendsCoinbase(true).FromTx(tx));
    tx_mempool.PrioritiseTransaction(hashFreeParent, 10 * COIN);

    tx.vin[0].prevout.hash = hashFreeParent;
    tx.vout[0].nValue = COINBASE_VALUE; // 0 fee
    Txid hashFreeChild = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).SpendsCoinbase(false).FromTx(tx));
    tx_mempool.PrioritiseTransaction(hashFreeChild, 1 * COIN);

    tx.vin[0].prevout.hash = hashFreeChild;
    tx.vout[0].nValue = COINBASE_VALUE; // 0 fee
    Txid hashFreeGrandchild = tx.GetHash();
    TryAddToMempool(tx_mempool, entry.Fee(0).SpendsCoinbase(false).FromTx(tx));

    auto block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);
    CBlock block{block_template->getBlock()};
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 6U);
    BOOST_CHECK(block.vtx[1]->GetHash() == hashFreeParent);
    BOOST_CHECK(block.vtx[2]->GetHash() == hashFreePrioritisedTx);
    BOOST_CHECK(block.vtx[3]->GetHash() == hashParentTx);
    BOOST_CHECK(block.vtx[4]->GetHash() == hashPrioritsedChild);
    BOOST_CHECK(block.vtx[5]->GetHash() == hashFreeChild);
    for (size_t i=0; i<block.vtx.size(); ++i) {
        // The FreeParent and FreeChild's prioritisations should not impact the child.
        BOOST_CHECK(block.vtx[i]->GetHash() != hashFreeGrandchild);
        // De-prioritised transaction should not be included.
        BOOST_CHECK(block.vtx[i]->GetHash() != hashMediumFeeTx);
    }
}

void MinerTestingSetup::TestBurnPriority(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst)
{
    CTxMemPool& pool{MakeMempool()};
    auto mining{MakeMining()};
    const CAmount burn{Params().GetConsensus().nDeadpoolAnnounceMinBurn};
    BOOST_REQUIRE(burn > 0);
    const auto spend = [&](const COutPoint& prevout, CAmount input, CAmount fee, CAmount announce_burn, unsigned char marker) {
        CMutableTransaction tx;
        tx.vin.resize(1);
        tx.vin[0].prevout = prevout;
        tx.vin[0].scriptSig = CScript() << OP_1;
        if (announce_burn > 0) {
            std::vector<unsigned char> n(21, 0);
            n.front() = marker;
            n.back() = 1; // Canonical 161-bit Deadpool integer.
            const std::vector<unsigned char> claim_hash(32, marker);
            tx.vout.emplace_back(announce_burn, CScript() << OP_ANNOUNCE << claim_hash << n);
            tx.vout.emplace_back(0, MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{1, uint256::ONE}));
        }
        tx.vout.emplace_back(input - fee - announce_burn, CScript() << OP_TRUE);
        return tx;
    };
    TestMemPoolEntryHelper entry;
    const CAmount value{txFirst[0]->vout[0].nValue};

    const auto independent = spend({txFirst[0]->GetHash(), 0}, value, 10'000, burn, 1);
    const Txid independent_id{independent.GetHash()};
    TryAddToMempool(pool, entry.Fee(10'000).Burn(burn).SpendsCoinbase(true).FromTx(independent));

    const auto high_fee = spend({txFirst[1]->GetHash(), 0}, value, 50'000, 0, 0);
    const Txid high_fee_id{high_fee.GetHash()};
    TryAddToMempool(pool, entry.Fee(50'000).Burn(0).SpendsCoinbase(true).FromTx(high_fee));

    const auto parent = spend({txFirst[2]->GetHash(), 0}, value, 10'000, 0, 0);
    const Txid parent_id{parent.GetHash()};
    TryAddToMempool(pool, entry.Fee(10'000).Burn(0).SpendsCoinbase(true).FromTx(parent));
    const auto child = spend({parent_id, 0}, parent.vout[0].nValue, 10'000, 2 * burn, 2);
    const Txid child_id{child.GetHash()};
    TryAddToMempool(pool, entry.Fee(10'000).Burn(2 * burn).SpendsCoinbase(false).FromTx(child));

    // A larger burn never bypasses the ordinary mining fee floor.
    const auto below_floor = spend({txFirst[3]->GetHash(), 0}, value, 0, 3 * burn, 3);
    const Txid below_floor_id{below_floor.GetHash()};
    TryAddToMempool(pool, entry.Fee(0).Burn(3 * burn).SpendsCoinbase(true).FromTx(below_floor));

    auto nonfinal = spend({txFirst[4]->GetHash(), 0}, value, 10'000, 4 * burn, 4);
    nonfinal.vin[0].nSequence = CTxIn::MAX_SEQUENCE_NONFINAL;
    nonfinal.nLockTime = m_node.chainman->ActiveChain().Tip()->nHeight + 1;
    const Txid nonfinal_id{nonfinal.GetHash()};
    TryAddToMempool(pool, entry.Fee(10'000).Burn(4 * burn).SpendsCoinbase(true).FromTx(nonfinal));

    const auto over_sigops = spend({txFirst[5]->GetHash(), 0}, value, 10'000, 5 * burn, 5);
    const Txid over_sigops_id{over_sigops.GetHash()};
    TryAddToMempool(pool, entry.Fee(10'000).Burn(5 * burn).SigOpsCost(MAX_BLOCK_SIGOPS_COST).SpendsCoinbase(true).FromTx(over_sigops));

    {
        LOCK(pool.cs);
        BOOST_REQUIRE(pool.GetEntry(nonfinal_id));
        BOOST_REQUIRE(pool.GetEntry(over_sigops_id));
        BOOST_CHECK_EQUAL(pool.CalculateAncestorBurn(*pool.GetEntry(child_id)), 2 * burn);
        BOOST_CHECK_EQUAL(pool.CalculateDescendantBurn(*pool.GetEntry(parent_id)), 2 * burn);
        BOOST_CHECK_EQUAL(pool.CalculateAncestorBurn(*pool.GetEntry(independent_id)), burn);
    }

    const BlockCreateOptions options{.coinbase_output_script = scriptPubKey};
    const auto block_template{mining->createNewBlock(options, /*cooldown=*/false)};
    BOOST_REQUIRE(block_template);
    const CBlock block{block_template->getBlock()};
    BOOST_REQUIRE_EQUAL(block.vtx.size(), 5U);
    BOOST_CHECK(block.vtx[1]->GetHash() == parent_id);
    BOOST_CHECK(block.vtx[2]->GetHash() == child_id);
    BOOST_CHECK(block.vtx[3]->GetHash() == independent_id);
    BOOST_CHECK(block.vtx[4]->GetHash() == high_fee_id);
    for (const auto& tx : block.vtx) BOOST_CHECK(tx->GetHash() != below_floor_id);
    for (const auto& tx : block.vtx) BOOST_CHECK(tx->GetHash() != nonfinal_id);
    for (const auto& tx : block.vtx) BOOST_CHECK(tx->GetHash() != over_sigops_id);

    // The higher-burn package fits, while the independent transaction does not.
    const BlockCreateOptions small_options{
        .block_max_weight = DEFAULT_BLOCK_RESERVED_WEIGHT +
                            GetTransactionWeight(CTransaction(parent)) +
                            GetTransactionWeight(CTransaction(child)) + 1,
        .coinbase_output_script = scriptPubKey,
    };
    const CBlock small_block{mining->createNewBlock(small_options, /*cooldown=*/false)->getBlock()};
    BOOST_REQUIRE_EQUAL(small_block.vtx.size(), 3U);
    BOOST_CHECK(small_block.vtx[1]->GetHash() == parent_id);
    BOOST_CHECK(small_block.vtx[2]->GetHash() == child_id);
}

void MinerTestingSetup::TestDuplicateAnnouncements(const CScript& scriptPubKey, const std::vector<CTransactionRef>& txFirst)
{
    const CAmount min_burn{Params().GetConsensus().nDeadpoolAnnounceMinBurn};
    BOOST_REQUIRE(min_burn > 1);
    const CAmount value{txFirst[0]->vout[0].nValue};
    const auto spend = [&](const CTransactionRef& coinbase, CAmount fee, CAmount output_burn,
                           int output_count, unsigned char marker) {
        CMutableTransaction tx;
        tx.vin.resize(1);
        tx.vin[0].prevout = {coinbase->GetHash(), 0};
        tx.vin[0].scriptSig = CScript() << OP_1;
        std::vector<unsigned char> n(21, 0);
        n.front() = marker;
        n.back() = 1;
        const std::vector<unsigned char> claim_hash(32, marker);
        for (int i = 0; i < output_count; ++i) {
            tx.vout.emplace_back(output_burn, CScript() << OP_ANNOUNCE << claim_hash << n);
        }
        tx.vout.emplace_back(0, MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{1, uint256::ONE}));
        tx.vout.emplace_back(value - fee - output_count * output_burn, CScript() << OP_TRUE);
        return tx;
    };

    // Below-minimum announcements have zero priority burn, but duplicate IDs
    // still make a block invalid after Deadpool activation.
    CTxMemPool& pool{MakeMempool()};
    auto mining{MakeMining()};
    TestMemPoolEntryHelper entry;
    const auto first = spend(txFirst[0], 50'000, min_burn - 1, 1, 7);
    const auto second = spend(txFirst[1], 50'000, min_burn - 1, 1, 7);
    const auto repeated = spend(txFirst[2], 200'000, min_burn - 1, 2, 7);
    TryAddToMempool(pool, entry.Fee(50'000).Burn(0).SpendsCoinbase(true).FromTx(first));
    TryAddToMempool(pool, entry.Fee(50'000).Burn(0).SpendsCoinbase(true).FromTx(second));
    TryAddToMempool(pool, entry.Fee(200'000).Burn(0).SpendsCoinbase(true).FromTx(repeated));
    {
        LOCK(pool.cs);
        BOOST_REQUIRE(pool.GetEntry(first.GetHash()));
        BOOST_REQUIRE(pool.GetEntry(second.GetHash()));
        BOOST_REQUIRE(pool.GetEntry(repeated.GetHash()));
    }
    const BlockCreateOptions options{.coinbase_output_script = scriptPubKey};
    const CBlock no_burn_block{mining->createNewBlock(options, /*cooldown=*/false)->getBlock()};
    BOOST_REQUIRE_EQUAL(no_burn_block.vtx.size(), 2U);
    BOOST_CHECK(no_burn_block.vtx[1]->GetHash() == first.GetHash() ||
                no_burn_block.vtx[1]->GetHash() == second.GetHash());

    // The burn-priority selector must also reject a repeated ID in one tx.
    CTxMemPool& burn_pool{MakeMempool()};
    const auto repeated_burn = spend(txFirst[0], 200'000, min_burn, 2, 8);
    const auto valid_burn = spend(txFirst[1], 50'000, min_burn, 1, 9);
    TryAddToMempool(burn_pool, entry.Fee(200'000).Burn(2 * min_burn).SpendsCoinbase(true).FromTx(repeated_burn));
    TryAddToMempool(burn_pool, entry.Fee(50'000).Burn(min_burn).SpendsCoinbase(true).FromTx(valid_burn));
    const CBlock burn_block{mining->createNewBlock(options, /*cooldown=*/false)->getBlock()};
    BOOST_REQUIRE_EQUAL(burn_block.vtx.size(), 2U);
    BOOST_CHECK(burn_block.vtx[1]->GetHash() == valid_burn.GetHash());
}

// NOTE: These tests rely on CreateNewBlock doing its own self-validation!
BOOST_AUTO_TEST_CASE(CreateNewBlock_validity)
{
    auto mining{MakeMining()};
    BOOST_REQUIRE(mining);

    // Note that by default, these tests run with size accounting enabled.
    CScript scriptPubKey = CScript() << "04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f"_hex << OP_CHECKSIG;
    BlockCreateOptions options{
        .coinbase_output_script = scriptPubKey,
    };

    // Create and check a simple template
    std::unique_ptr<BlockTemplate> block_template = mining->createNewBlock(options, /*cooldown=*/false);
    BOOST_REQUIRE(block_template);

    BlockCreateOptions invalid_options{options};
    invalid_options.block_max_weight = DEFAULT_BLOCK_RESERVED_WEIGHT - 1;
    BOOST_CHECK_EXCEPTION(mining->createNewBlock(invalid_options, /*cooldown=*/false),
                          std::runtime_error,
                          HasReason("block_reserved_weight (8000) exceeds block_max_weight (7999)"));

    {
        CBlock block{block_template->getBlock()};
        {
            std::string reason;
            std::string debug;
            BOOST_REQUIRE(!mining->checkBlock(block, {.check_pow = false}, reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "bad-txnmrklroot");
            BOOST_REQUIRE_EQUAL(debug, "hashMerkleRoot mismatch");
        }

        block.hashMerkleRoot = BlockMerkleRoot(block);

        {
            std::string reason;
            std::string debug;
            BOOST_REQUIRE(mining->checkBlock(block, {.check_pow = false}, reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "");
            BOOST_REQUIRE_EQUAL(debug, "");
        }

        {
            // A zero submitted factor is always invalid under FACTOR PoW.
            block.nP1.SetNull();
            block.wOffset = 0;
            block.fChecked = false;
            BOOST_REQUIRE(!CheckProofOfWork(block, Assert(m_node.chainman)->GetParams().GetConsensus()));

            std::string reason;
            std::string debug;
            BOOST_REQUIRE(!mining->checkBlock(block, {.check_pow = true}, reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "high-hash");
            BOOST_REQUIRE_EQUAL(debug, "proof of work failed");
        }
    }

    // Mature the first coinbases so the transaction selection checks can spend them.
    int baseheight = 0;
    std::vector<CTransactionRef> txFirst;
    for (int i = 0; i < FACTOR_MATURITY_BLOCKS; ++i) {
        const int current_height{mining->getTip()->height};

        /**
         * Simple block creation, nothing special yet.
         * If current_height is odd, block_template will have already been
         * set at the end of the previous loop.
         */
        if (current_height % 2 == 0) {
            block_template = mining->createNewBlock(options, /*cooldown=*/false);
            BOOST_REQUIRE(block_template);
        }

        CBlock block{block_template->getBlock()};
        CMutableTransaction txCoinbase(*block.vtx[0]);
        txCoinbase.vin[0].scriptSig = CScript{} << (current_height + 1) << (i + 1);
        txCoinbase.vout[0].scriptPubKey = CScript();
        block.vtx[0] = MakeTransactionRef(txCoinbase);
        if (txFirst.empty()) baseheight = current_height;
        if (txFirst.size() < 6) txFirst.push_back(block.vtx[0]);
        block.hashMerkleRoot = BlockMerkleRoot(block);
        SolveBlock(block, Assert(m_node.chainman)->GetConsensus());
        BOOST_REQUIRE(CheckProofOfWork(block, Assert(m_node.chainman)->GetConsensus()));
        BOOST_REQUIRE_EQUAL(block.vtx[0]->vout[0].nValue, GetBlockSubsidy(block));

        // Alternate calls between submitBlock and submitFactorSolution via the
        // Mining interface.
        std::string reason{"stale reason"};
        std::string debug{"stale debug"};
        if (current_height % 2 == 0) {
            BOOST_REQUIRE(mining->submitBlock(block, reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "");
            BOOST_REQUIRE_EQUAL(debug, "");

            reason = "stale reason";
            debug = "stale debug";
            BOOST_REQUIRE(!mining->submitBlock(block, reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "duplicate");
            BOOST_REQUIRE_EQUAL(debug, "");
        } else {
            reason = "stale reason";
            debug = "stale debug";
            BOOST_REQUIRE(block_template->submitFactorSolution(block.nVersion, block.nTime,
                                                               block.nNonce, block.nP1, block.wOffset,
                                                               block.vtx[0], reason, debug));
            BOOST_REQUIRE_EQUAL(reason, "");
            BOOST_REQUIRE_EQUAL(debug, "");
            BOOST_CHECK_THROW(block_template->submitSolutionOld7(block.nVersion, block.nTime, block.nNonce,
                                                                 MakeTransactionRef(txCoinbase)),
                              std::runtime_error);
        }
        {
            LOCK(cs_main);
            // The above calls don't guarantee the tip is actually updated, so
            // we explicitly check this.
            auto maybe_new_tip{Assert(m_node.chainman)->ActiveChain().Tip()};
            BOOST_REQUIRE_EQUAL(maybe_new_tip->GetBlockHash(), block.GetHash());
        }
        if (current_height % 2 == 0) {
            block_template = block_template->waitNext();
            BOOST_REQUIRE(block_template);
        } else {
            // This just adds coverage
            mining->waitTipChanged(block.hashPrevBlock);
        }
    }

    LOCK(cs_main);

    TestBasicMining(scriptPubKey, txFirst, baseheight);

    m_node.chainman->ActiveChain().Tip()->nHeight--;

    TestPackageSelection(scriptPubKey, txFirst);

    m_node.chainman->ActiveChain().Tip()->nHeight--;

    TestPrioritisedMining(scriptPubKey, txFirst);

    TestBurnPriority(scriptPubKey, txFirst);

    TestDuplicateAnnouncements(scriptPubKey, txFirst);

    TestSigOpsAdjustedWeightChunkLimit(scriptPubKey, txFirst);
}

BOOST_AUTO_TEST_SUITE_END()

// Exercise proof submission failures independently of the block assembly tests.
BOOST_FIXTURE_TEST_SUITE(miner_tests_factor, RegTestingSetup)

BOOST_AUTO_TEST_CASE(submit_factor_solution)
{
    auto mining{interfaces::MakeMining(m_node, /*wait_loaded=*/false)};
    BOOST_REQUIRE(mining);
    auto block_template{mining->createNewBlock({.use_mempool = false}, /*cooldown=*/false)};
    BOOST_REQUIRE(block_template);

    CBlock solved{block_template->getBlock()};
    BOOST_REQUIRE_EQUAL(solved.vtx.size(), 1U);
    solved.hashMerkleRoot = BlockMerkleRoot(solved);
    SolveBlock(solved, m_node.chainman->GetConsensus());
    BOOST_REQUIRE(CheckProofOfWork(solved, m_node.chainman->GetConsensus()));

    std::string reason;
    std::string debug;
    BOOST_CHECK_THROW(block_template->submitSolution(solved.nVersion, solved.nTime,
                                                    static_cast<uint32_t>(solved.nNonce), solved.vtx[0], reason, debug),
                      std::runtime_error);

    // A nonce above the Bitcoin 32-bit limit must survive intact, even when
    // the proof is rejected. The zero factor makes the rejection deterministic.
    uint1024 zero_factor;
    zero_factor.SetNull();
    const uint64_t high_nonce{(uint64_t{1} << 40) | solved.nNonce};
    BOOST_CHECK(!block_template->submitFactorSolution(solved.nVersion, solved.nTime,
                                                     high_nonce, zero_factor, solved.wOffset,
                                                     solved.vtx[0], reason, debug));
    BOOST_CHECK_EQUAL(block_template->getBlock().nNonce, high_nonce);
    BOOST_CHECK_EQUAL(reason, "high-hash");
    BOOST_CHECK_EQUAL(debug, "proof of work failed");

    BOOST_CHECK(!block_template->submitFactorSolution(solved.nVersion, solved.nTime,
                                                     solved.nNonce, solved.nP1, solved.wOffset,
                                                     CTransactionRef{}, reason, debug));
    BOOST_CHECK_EQUAL(reason, "invalid-coinbase");

    reason.clear();
    debug.clear();
    BOOST_REQUIRE(block_template->submitFactorSolution(solved.nVersion, solved.nTime,
                                                       solved.nNonce, solved.nP1, solved.wOffset,
                                                       solved.vtx[0], reason, debug));
    BOOST_CHECK(reason.empty());
    BOOST_CHECK(debug.empty());
    const auto tip{mining->getTip()};
    BOOST_REQUIRE(tip);
    BOOST_CHECK_EQUAL(tip->height, 1);
    BOOST_CHECK(tip->hash == solved.GetHash());
}

BOOST_AUTO_TEST_SUITE_END()
