// Copyright (c) 2024 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef FACTOR_DEADPOOL_ANNOUNCEDB_H
#define FACTOR_DEADPOOL_ANNOUNCEDB_H

#include <deadpool/deadpool.h>
#include <deadpool/index_common.h>
#include <primitives/transaction.h> // for COutPoint
#include <dbwrapper.h>
#include <uint256.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

//! maximum cache for announcedb in MiB
static const int64_t nMaxAnnounceDbCache = 16;

class CClaimValue {
public:
  int32_t height;
  uint256 claimHash;

  SERIALIZE_METHODS(CClaimValue, obj) {
    READWRITE(obj.height);
    READWRITE(obj.claimHash);
  }
};

struct CAnnouncedFee {
    COutPoint locator;
    int32_t height;
    CDeadpoolFeeCommitment commitment;
};

class CAnnounceDB : public CDBWrapper
{
public:
    static constexpr uint32_t REBUILDING_VERSION{1};
    static constexpr uint32_t CURRENT_VERSION{2};

    explicit CAnnounceDB(const fs::path& data_dir, size_t nCacheSize, bool fMemory = false, bool fWipe = false);

    bool AddAnnouncements(const std::vector<CLocdAnnouncement> &list);
    bool RemoveAnnouncements(const std::vector<CLocdAnnouncement> &list);
    bool ClaimExists(const uint256 &hash, const uint256 &claim, const int32_t minHeight, const int32_t maxHeight) const;
    /** Return true when at least one matching mature announcement has paired fee metadata. */
    bool FindFeeAnnouncements(const uint256& n_hash, const uint256& claim_hash,
                              int32_t min_height, int32_t max_height,
                              std::vector<CAnnouncedFee>& result) const;
    bool GetFeeCommitment(const COutPoint& locator, CDeadpoolFeeCommitment& commitment) const;

    /** The marker identifies the last block whose announcement changes were
     * atomically applied. A null marker means replay starts at genesis. */
    bool ReadVersion(uint32_t& version) const;
    bool ReadTip(uint256& hash) const;
    bool ReadFeeTip(uint256& hash) const;

    /** Erase a legacy/incomplete index. The rebuilding version persists before
     * any deletion, so an interrupted rebuild is retried on startup. */
    bool ResetForRebuild();

    /** Apply one block's eligible announcements and marker in one DB batch.
     * No-op connects can omit the marker except at periodic checkpoints;
     * disconnects always move it to the new active ancestor. */
    bool CommitBlock(const uint256& hash, const std::vector<CLocdAnnouncement>& list,
                     bool connect, bool checkpoint = false);
    bool SetTip(const uint256& hash);
    bool SetFeeTip(const uint256& hash);
};

#endif // FACTOR_DEADPOOL_ANNOUNCEDB_H
