// Copyright (c) 2024 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <deadpool/announcedb.h>

#include <deadpool/deadpool.h>
#include <deadpool/index_common.h>
#include <logging.h>
#include <uint256.h>

#include <vector>
#include <stdint.h>

static constexpr uint8_t DB_DEADPOOL_ANN{'a'};
static constexpr uint8_t DB_ANNOUNCE_VERSION{'v'};
static constexpr uint8_t DB_ANNOUNCE_TIP{'T'};
static constexpr size_t REBUILD_BATCH_SIZE{4 * 1024 * 1024};

CAnnounceDB::CAnnounceDB(const fs::path& data_dir, size_t nCacheSize, bool fMemory, bool fWipe)
    : CDBWrapper(DBParams{.path = data_dir / "announcedb",
                          .cache_bytes = nCacheSize,
                          .memory_only = fMemory,
                          .wipe_data = fWipe,
                          .obfuscate = false}) {}

bool CAnnounceDB::AddAnnouncements(const std::vector<CLocdAnnouncement> &list) {
    CDBBatch batch(*this);
    size_t count{0};

    for (std::vector<CLocdAnnouncement>::const_iterator it=list.begin(); it != list.end(); it++) {
        const uint256 entry = it->announcement.NHash();
        LogDebug(BCLog::COINDB, "Added announcement (%s:%u) at height %d for entry %s to db.\n", it->locator.hash.GetHex(), it->locator.n, it->announcement.nHeight, entry.GetHex());
        const DeadpoolIndexKey key({DB_DEADPOOL_ANN, entry, it->locator});
        const CClaimValue value({it->announcement.nHeight, it->announcement.ClaimHash()});
        batch.Write(key, value);
        count++;
    }

    try {
        WriteBatch(batch);
    } catch (const dbwrapper_error& e) {
        LogError("Failed to commit Deadpool announcements: %s", e.what());
        return false;
    }
    LogDebug(BCLog::COINDB, "Committed %u announcements to db.\n", count);
    return true;
}

bool CAnnounceDB::RemoveAnnouncements(const std::vector<CLocdAnnouncement> &list) {
    CDBBatch batch(*this);
    size_t count{0};

    for (std::vector<CLocdAnnouncement>::const_iterator it=list.begin(); it != list.end(); it++) {
        const uint256 entry = it->announcement.NHash();
        LogDebug(BCLog::COINDB, "Removed announcement (%s:%u) for entry %s from db.\n", it->locator.hash.GetHex(), it->locator.n, entry.GetHex());
        const DeadpoolIndexKey key({DB_DEADPOOL_ANN, entry, it->locator});
        batch.Erase(key);
        count++;
    }

    try {
        WriteBatch(batch);
    } catch (const dbwrapper_error& e) {
        LogError("Failed to remove Deadpool announcements: %s", e.what());
        return false;
    }
    LogDebug(BCLog::COINDB, "Removed %u announcements from db.\n", count);
    return true;
}

bool CAnnounceDB::ClaimExists(const uint256 &hash, const uint256 &claim, const int32_t minHeight, const int32_t maxHeight) const
{
    std::unique_ptr<CDBIterator> pcursor(const_cast<CAnnounceDB&>(*this).NewIterator());

    const DeadpoolIndexSearchKey searchKey({DB_DEADPOOL_ANN, hash});
    pcursor->Seek(searchKey);

    while (pcursor->Valid()) {
        DeadpoolIndexKey key = {};
        CClaimValue value = {};

        if (pcursor->GetKey(key) && key.type == DB_DEADPOOL_ANN && key.deadpoolId == hash) {
            if (pcursor->GetValue(value)) {
                if (value.height <= maxHeight && value.height >= minHeight && value.claimHash == claim) {
                    LogDebug(BCLog::COINDB, "Found claim %s for entry %s: %s:%u.\n", claim.GetHex(), hash.GetHex(), key.locator.hash.GetHex(), key.locator.n);
                    return true;
                }
            }
            pcursor->Next();
        } else {
            break;
        }
    }

    return false;
}

bool CAnnounceDB::ReadVersion(uint32_t& version) const
{
    return Read(DB_ANNOUNCE_VERSION, version);
}

bool CAnnounceDB::ReadTip(uint256& hash) const
{
    return Read(DB_ANNOUNCE_TIP, hash);
}

bool CAnnounceDB::ResetForRebuild()
{
    try {
        // An interrupted clear must not be mistaken for a complete database.
        CDBBatch start(*this);
        start.Write(DB_ANNOUNCE_VERSION, REBUILDING_VERSION);
        start.Write(DB_ANNOUNCE_TIP, uint256::ZERO);
        WriteBatch(start, /*fSync=*/true);

        CDBBatch erase(*this);
        std::unique_ptr<CDBIterator> it(NewIterator());
        for (it->Seek(DB_DEADPOOL_ANN); it->Valid(); it->Next()) {
            uint8_t prefix{};
            if (!it->GetKey(prefix)) {
                LogError("Failed to read Deadpool announcement key during rebuild\n");
                return false;
            }
            if (prefix != DB_DEADPOOL_ANN) break;
            DeadpoolIndexKey key{};
            if (!it->GetKey(key)) {
                LogError("Failed to parse Deadpool announcement key during rebuild\n");
                return false;
            }
            erase.Erase(key);
            if (erase.ApproximateSize() >= REBUILD_BATCH_SIZE) {
                WriteBatch(erase, /*fSync=*/true);
                erase.Clear();
            }
        }

        // Make the empty database replayable only after every old row is gone.
        erase.Write(DB_ANNOUNCE_TIP, uint256::ZERO);
        erase.Write(DB_ANNOUNCE_VERSION, CURRENT_VERSION);
        WriteBatch(erase, /*fSync=*/true);
        return true;
    } catch (const dbwrapper_error& e) {
        LogError("Failed to rebuild Deadpool announcement database: %s\n", e.what());
        return false;
    }
}

bool CAnnounceDB::CommitBlock(const uint256& hash, const std::vector<CLocdAnnouncement>& list,
                              bool connect, bool checkpoint)
{
    // A disconnect must always move the marker to its parent, including when
    // it removes no rows; otherwise a reorg can leave a stale-branch marker.
    if (list.empty() && connect && !checkpoint) return true;
    CDBBatch batch(*this);
    for (const CLocdAnnouncement& item : list) {
        const DeadpoolIndexKey key{DB_DEADPOOL_ANN, item.announcement.NHash(), item.locator};
        if (connect) {
            batch.Write(key, CClaimValue{item.announcement.nHeight, item.announcement.ClaimHash()});
        } else {
            batch.Erase(key);
        }
    }
    batch.Write(DB_ANNOUNCE_TIP, hash);
    try {
        WriteBatch(batch, /*fSync=*/true);
        return true;
    } catch (const dbwrapper_error& e) {
        LogError("Failed to update Deadpool announcements at block %s: %s\n", hash.ToString(), e.what());
        return false;
    }
}

bool CAnnounceDB::SetTip(const uint256& hash)
{
    return CommitBlock(hash, {}, /*connect=*/true, /*checkpoint=*/true);
}
