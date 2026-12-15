// Copyright (c) 2023 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef FACTORN_INDEX_DEADPOOLINDEX_H
#define FACTORN_INDEX_DEADPOOLINDEX_H

#include <deadpool/index_common.h>
#include <index/base.h>
#include <primitives/transaction.h>

#include <cstddef>
#include <memory>
#include <vector>

/**
 * Deadpool entry / announce result from index lookup
 */
struct DeadpoolIndexEntry {
    uint256 deadpoolId;
    COutPoint locator;
    int height;
    CTxOut txOut;
};

struct DeadpoolIndexClaim {
    COutPoint entryLocator;
    uint256 deadpoolId;
    int claimHeight;
    uint256 claimBlockHash;
    uint256 claimTxHash;
    std::vector<unsigned char> solution;
};

/**
 * DeadpoolIndex is used to look up deadpool entries and announcements.
 * This index is not consensus critical, and could be made optional.
 */
class DeadpoolIndex final : public BaseIndex
{
protected:
    class DB;

private:
    const std::unique_ptr<DB> m_db;

protected:
    bool CustomPreInit() override;
    bool CustomAppend(const interfaces::BlockInfo& block) override;
    bool CustomRemove(const interfaces::BlockInfo& block) override;
    void BlockDisconnected(const std::shared_ptr<const CBlock>& block, const CBlockIndex* pindex) override;
    bool AllowPrune() const override { return true; }

    BaseIndex::DB& GetDB() const override;

public:
    /// Constructs the index, which becomes available to be queried.
    explicit DeadpoolIndex(std::unique_ptr<interfaces::Chain> chain, size_t n_cache_size,
                           bool f_memory = false, bool f_wipe = false);

    // Destructor is declared because this class contains a unique_ptr to an incomplete type.
    virtual ~DeadpoolIndex() override;

    /// Drain validation callbacks before a discovery-index RPC reads records.
    /// Returns false while the initial historical sync is still running.
    bool WaitForCurrentChain() const LOCKS_EXCLUDED(::cs_main);

    /// Find deadpool entries by hash of N.
    ///
    /// @param[in]    deadpoolId   The hash of N to search entries for.
    /// @param[out]   list         A list of transaction outputs for N entries.
    /// @return   true if entries are found.
    bool FindEntries(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const;

    /// Find deadpool announcements by hash of N.
    ///
    /// @param[in]    deadpoolId   The hash of N to search entries for.
    /// @param[out]   list         A list of pairs of block heights and transaction outputs for N announcements.
    /// @return   true if announcements are found.
    bool FindAnnounces(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const;

    /// Find deadpool entries after a specified height.
    /// @param[in]    min_height The minimum height to search entries for.
    /// @param[out]   list       A list of transaction outputs for N entries.
    /// @return   true if entries are found.
    bool FindEntriesSinceHeight(const int min_height, std::vector<DeadpoolIndexEntry> &list) const;

    /// Find deadpool claims by entry outpoint.
    /// @param[in]    outpoint   The txhash and vout index of the entry
    /// @param[out]   claim      The claim data including solution
    /// @return   true if a claim is found.
    bool FindClaim(const COutPoint& outpoint, DeadpoolIndexClaim& claim) const;

};

/// The global deadpool index.
extern std::unique_ptr<DeadpoolIndex> g_deadpoolindex;

#endif // FACTORN_INDEX_DEADPOOLINDEX_H
