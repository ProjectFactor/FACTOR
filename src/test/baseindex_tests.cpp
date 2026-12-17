// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <index/base.h>
#include <test/util/setup_common.h>
#include <util/system.h>
#include <util/time.h>
#include <validation.h>
#include <validationinterface.h>

#include <boost/test/unit_test.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace {

// Pause historical indexing after the local cursor has passed the last
// committed locator. This makes a reorg during initial sync deterministic.
class PausingIndex final : public BaseIndex
{
    class DB final : public BaseIndex::DB
    {
    public:
        DB() : BaseIndex::DB(gArgs.GetDataDirNet() / "indexes" / "pausing", 1 << 20, true) {}
    };

    const std::unique_ptr<DB> m_db{std::make_unique<DB>()};
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_paused{false};
    bool m_release{false};
    std::atomic<int> m_rewind_from{-1};
    std::atomic<int> m_rewind_to{-1};

    bool WriteBlock(const CBlock&, const CBlockIndex* block) override
    {
        if (block->nHeight == 95) {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_paused = true;
            m_cv.notify_all();
            m_cv.wait(lock, [this] { return m_release; });
        }
        return true;
    }

    bool Rewind(const CBlockIndex* current_tip, const CBlockIndex* new_tip) override
    {
        m_rewind_from = current_tip->nHeight;
        m_rewind_to = new_tip->nHeight;
        return BaseIndex::Rewind(current_tip, new_tip);
    }

    BaseIndex::DB& GetDB() const override { return *m_db; }
    const char* GetName() const override { return "pausing test index"; }

public:
    ~PausingIndex() override
    {
        Release();
        Stop();
    }

    bool WaitForPause()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_cv.wait_for(lock, std::chrono::seconds{30}, [this] { return m_paused; });
    }

    void Release()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_release = true;
        m_cv.notify_all();
    }

    int RewindFrom() const { return m_rewind_from; }
    int RewindTo() const { return m_rewind_to; }
    const CBlockIndex* IndexedTip() { return CurrentIndex(); }

    uint256 PersistedTip() const
    {
        CBlockLocator locator;
        m_db->ReadBestBlock(locator);
        return locator.IsNull() ? uint256::ZERO : locator.vHave.front();
    }
};

// A saved genesis locator is a valid starting point for a new index. The
// restart check must inspect blocks after genesis, not require data at the
// locator itself or stop before comparing the locator.
class LocatorIndex final : public BaseIndex
{
    class DB final : public BaseIndex::DB
    {
    public:
        DB() : BaseIndex::DB(gArgs.GetDataDirNet() / "indexes" / "locator-test", 1 << 20, true) {}
    };

    const std::unique_ptr<DB> m_db{std::make_unique<DB>()};

    BaseIndex::DB& GetDB() const override { return *m_db; }
    const char* GetName() const override { return "locator test index"; }

public:
    bool StoreLocator(const CBlockLocator& locator)
    {
        CDBBatch batch(*m_db);
        m_db->WriteBestBlock(batch, locator);
        return m_db->WriteBatch(batch);
    }

    bool InitFromDB(CChainState& chainstate)
    {
        m_chainstate = &chainstate;
        return BaseIndex::Init();
    }
};

void CheckInitialSyncReorg(TestChain100Setup& setup, bool replacement)
{
    PausingIndex index;
    BOOST_REQUIRE(index.Start(setup.m_node.chainman->ActiveChainstate()));
    BOOST_REQUIRE(index.WaitForPause());
    BOOST_CHECK(!index.GetSummary().synced);

    CBlockIndex* invalidated;
    {
        LOCK(cs_main);
        invalidated = setup.m_node.chainman->ActiveChain()[90];
    }
    BlockValidationState state;
    BOOST_CHECK(setup.m_node.chainman->ActiveChainstate().InvalidateBlock(state, invalidated));
    if (replacement) {
        // Give the old cursor a successor on the new branch. The other case
        // leaves the new chain shorter than the old indexed cursor.
        setup.coinbaseKey.MakeNewKey(true);
        setup.mineBlocks(1);
    }

    uint256 active_hash;
    int active_height;
    {
        LOCK(cs_main);
        const CBlockIndex* active_tip = setup.m_node.chainman->ActiveChain().Tip();
        active_hash = active_tip->GetBlockHash();
        active_height = active_tip->nHeight;
    }
    BOOST_CHECK_EQUAL(active_height, replacement ? 90 : 89);
    index.Release();

    const auto timeout = std::chrono::steady_clock::now() + std::chrono::seconds{30};
    while ((!index.GetSummary().synced || index.PersistedTip() != active_hash) &&
           std::chrono::steady_clock::now() < timeout) {
        UninterruptibleSleep(std::chrono::milliseconds{10});
    }
    BOOST_REQUIRE(index.GetSummary().synced);
    BOOST_REQUIRE(index.PersistedTip() == active_hash);
    BOOST_CHECK_EQUAL(index.RewindFrom(), 95);
    BOOST_CHECK_EQUAL(index.RewindTo(), 89);
    BOOST_REQUIRE(index.IndexedTip());
    BOOST_CHECK(index.IndexedTip()->GetBlockHash() == active_hash);

    index.Stop();
    SyncWithValidationInterfaceQueue();
}

} // namespace

BOOST_AUTO_TEST_SUITE(baseindex_tests)

BOOST_FIXTURE_TEST_CASE(initial_sync_reorg_to_shorter_chain, TestChain100Setup)
{
    CheckInitialSyncReorg(*this, false);
}

BOOST_FIXTURE_TEST_CASE(initial_sync_reorg_to_replacement_branch, TestChain100Setup)
{
    CheckInitialSyncReorg(*this, true);
}

BOOST_FIXTURE_TEST_CASE(genesis_locator_accepts_complete_successor_data, TestChain100Setup)
{
    CBlockLocator locator;
    {
        LOCK(cs_main);
        CChain& chain = m_node.chainman->ActiveChain();
        locator = chain.GetLocator(chain.Genesis());
    }

    LocatorIndex index;
    BOOST_REQUIRE(index.StoreLocator(locator));
    BOOST_CHECK(index.InitFromDB(m_node.chainman->ActiveChainstate()));
    BOOST_CHECK(!index.GetSummary().synced);
    BOOST_CHECK_EQUAL(index.GetSummary().best_block_height, 0);
}

BOOST_FIXTURE_TEST_CASE(genesis_locator_rejects_missing_successor_data, TestChain100Setup)
{
    CBlockLocator locator;
    CBlockIndex* successor;
    uint32_t saved_status;
    {
        LOCK(cs_main);
        CChain& chain = m_node.chainman->ActiveChain();
        locator = chain.GetLocator(chain.Genesis());
        successor = chain[1];
        saved_status = successor->nStatus;
    }

    LocatorIndex index;
    BOOST_REQUIRE(index.StoreLocator(locator));
    {
        LOCK(cs_main);
        successor->nStatus &= ~BLOCK_HAVE_DATA;
    }
    const bool initialized = index.InitFromDB(m_node.chainman->ActiveChainstate());
    {
        LOCK(cs_main);
        successor->nStatus = saved_status;
    }
    BOOST_CHECK(!initialized);
}

BOOST_AUTO_TEST_SUITE_END()
