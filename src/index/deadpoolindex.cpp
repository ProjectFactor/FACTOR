// Copyright (c) 2023 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <index/deadpoolindex.h>

#include <deadpool/deadpool.h>
#include <deadpool/index_common.h>
#include <logging.h>
#include <node/ui_interface.h>
#include <script/standard.h>
#include <script/bignum.h>
#include <shutdown.h>
#include <tinyformat.h>
#include <util/translation.h>
#include <validation.h>
#include <warnings.h>

#include <set>

constexpr uint8_t DB_DEADPOOL_ENTRY{'d'};
constexpr uint8_t DB_DEADPOOL_ANNOUNCE{'a'};
constexpr uint8_t DB_DEADPOOL_CLAIMS{'c'};
constexpr uint8_t DB_DEADPOOL_COMPLETE{'F'};
constexpr uint8_t DB_DEADPOOL_VERSION{'v'};
constexpr uint32_t DEADPOOL_INDEX_REBUILDING{1};
constexpr uint32_t DEADPOOL_INDEX_VERSION{2};
constexpr int DEADPOOL_COMPLETION_INTERVAL{256};

std::unique_ptr<DeadpoolIndex> g_deadpoolindex;

/** Access to the deadpool index database (indexes/deadpool/) */
class DeadpoolIndex::DB : public BaseIndex::DB
{
public:
    explicit DB(size_t n_cache_size, bool f_memory = false, bool f_wipe = false);

    // Read all entry txOut data for a given hash of N. Returns false if the
    // given N is not indexed.
    bool ReadEntries(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const;

    // Write a deadpool entry to the index.
    bool WriteEntry(const uint256& deadpoolId, const COutPoint& outPoint, const int height, const CTxOut& txOut);

    // Read all announcement txOut and blockheight pairs for a deadpool entry hash. Returns false if the
    // given N does not have any indexed announcements.
    bool ReadAnnounces(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const;

    // Write a deadpool announcement to the index
    bool WriteAnnounce(const uint256& deadpoolId, const COutPoint& outPoint, const CAnnounce& ann);

    bool FindEntriesSinceHeight(const int min_height, std::vector<DeadpoolIndexEntry> &list) const;

    // Write a locator-indexed entry to the index
    bool WriteUnclaimedEntry(const COutPoint& outpoint, const uint256& deadpoolId);

    // Rewrite the locator-indexed entry with claim details
    bool WriteClaimedEntry(const COutPoint& outpoint,
                           const uint256& deadpoolId,
                           const int claimHeight,
                           const uint256& claimBlockHash,
                           const uint256& claimTxHash,
                           const std::vector<unsigned char> solution);

    // return a claim record based on entry outpoint
    bool ReadClaimRecord(const COutPoint& outpoint, DeadpoolIndexClaim& claim_record) const;

    // determine whether an entry remains unclaimed
    bool IsUnclaimedEntry(const COutPoint& outpoint, uint256& deadpoolId) const;

    // The completion marker is written only after all records for a block.
    bool ReadCompletedBlock(uint256& hash) const;
    bool WriteCompletedBlock(const uint256& hash);

    // Old databases have no rollback support; rebuild them once from blocks.
    bool NeedsRebuild() const;
    bool InitializeSchema();

    // Remove records above height and atomically persist the fork locator.
    bool RollbackToHeight(int height, const CBlockLocator& locator, const uint256& completed_hash);

private:

    // generic writer and reader for entries and announcements as these store the same data
    bool WriteEntryOrAnnounce(const uint8_t type, const uint256& deadpoolId, const COutPoint& outPoint, const int height, const CTxOut& txOut);
    bool ReadEntryOrAnnounce(const uint8_t type, const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const;

    // specific writer for claims
    bool WriteClaimRecord(const COutPoint& outpoint,
                          const uint256& deadpoolId,
                          const int claimHeight,
                          const uint256& claimBlockHash,
                          const uint256& claimTxHash,
                          const std::vector<unsigned char> solution);
};

DeadpoolIndex::DB::DB(size_t n_cache_size, bool f_memory, bool f_wipe) :
    BaseIndex::DB(gArgs.GetDataDirNet() / "indexes" / "deadpool", n_cache_size, f_memory, f_wipe)
{}

bool DeadpoolIndex::DB::ReadEntries(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
    return ReadEntryOrAnnounce(DB_DEADPOOL_ENTRY, deadpoolId, list);
}

bool DeadpoolIndex::DB::WriteEntry(const uint256& deadpoolId, const COutPoint& outPoint, const int height, const CTxOut& txOut)
{
    return WriteEntryOrAnnounce(DB_DEADPOOL_ENTRY, deadpoolId, outPoint, height, txOut);
}

bool DeadpoolIndex::DB::ReadAnnounces(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
    return ReadEntryOrAnnounce(DB_DEADPOOL_ANNOUNCE, deadpoolId, list);
}

bool DeadpoolIndex::DB::WriteAnnounce(const uint256& deadpoolId, const COutPoint& outPoint, const CAnnounce& ann)
{
    return WriteEntryOrAnnounce(DB_DEADPOOL_ANNOUNCE, deadpoolId, outPoint, ann.nHeight, ann.out);
}

bool DeadpoolIndex::DB::WriteEntryOrAnnounce(const uint8_t type, const uint256& deadpoolId, const COutPoint& outPoint, const int height, const CTxOut& txOut)
{
    CDBBatch batch(*this);

    // store entries and announcements as:
    //    key = ((type, deadpoolId), COutPoint)
    //    value = (blockHeight, CTxOut)
    batch.Write(std::make_pair(std::make_pair(type, deadpoolId), outPoint), std::make_pair(height, txOut));
    return WriteBatch(batch, true);
}

bool DeadpoolIndex::DB::ReadEntryOrAnnounce(const uint8_t type, const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
  // Note: need to const_cast DB for read operations because leveldb does not provide a
  //       const iterator.
  std::unique_ptr<CDBIterator> iter(const_cast<DeadpoolIndex::DB&>(*this).NewIterator());
  iter->Seek(std::make_pair(type, deadpoolId));

  while (iter->Valid()) {
      std::pair<std::pair<char, uint256>, COutPoint> key;
      std::pair<int, CTxOut> value;
      if (iter->GetKey(key) && key.first.first == type && key.first.second == deadpoolId) {
          if (iter->GetValue(value)) {
              list.push_back(DeadpoolIndexEntry({ key.first.second, key.second, value.first, value.second }));
          }
      } else {
          break;
      }
      iter->Next();
  }
  return true;
}

bool DeadpoolIndex::DB::FindEntriesSinceHeight(const int min_height, std::vector<DeadpoolIndexEntry> &list) const
{
    std::unique_ptr<CDBIterator> iter(const_cast<DeadpoolIndex::DB&>(*this).NewIterator());
    iter->Seek(DB_DEADPOOL_ENTRY);

    while (iter->Valid()) {
        std::pair<std::pair<char, uint256>, COutPoint> key;
        std::pair<int, CTxOut> value;
        if (iter->GetKey(key) && key.first.first == DB_DEADPOOL_ENTRY) {
            if (iter->GetValue(value)) {
                if (value.first < min_height) {
                    iter->Next();
                    continue;
                }
                list.push_back(DeadpoolIndexEntry({ key.first.second, key.second, value.first, value.second }));
            }
        } else {
            break;
        }
        iter->Next();
    }
    return true;
}

bool DeadpoolIndex::DB::WriteClaimRecord(const COutPoint& outpoint,
                                         const uint256& deadpoolId,
                                         const int claimHeight,
                                         const uint256& claimBlockHash,
                                         const uint256& claimTxHash,
                                         const std::vector<unsigned char> solution)
{
    CDBBatch batch(*this);
    const auto key = std::make_pair(DB_DEADPOOL_CLAIMS, std::make_pair(outpoint, deadpoolId));
    const auto value = std::make_pair(std::make_pair(claimHeight, claimBlockHash), std::make_pair(claimTxHash, solution));
    batch.Write(key, value);
    return WriteBatch(batch, true);
}

bool DeadpoolIndex::DB::WriteUnclaimedEntry(const COutPoint& outpoint, const uint256& deadpoolId)
{
    return WriteClaimRecord(outpoint, deadpoolId, 0, uint256::ZERO, uint256::ZERO, std::vector<unsigned char>({}));
}

bool DeadpoolIndex::DB::WriteClaimedEntry(const COutPoint& outpoint,
                                          const uint256& deadpoolId,
                                          const int claimHeight,
                                          const uint256& claimBlockHash,
                                          const uint256& claimTxHash,
                                          const std::vector<unsigned char> solution)
{
    return WriteClaimRecord(outpoint, deadpoolId, claimHeight, claimBlockHash, claimTxHash, solution);
}

bool DeadpoolIndex::DB::ReadClaimRecord(const COutPoint& outpoint, DeadpoolIndexClaim& claim_record) const
{
    std::unique_ptr<CDBIterator> iter(const_cast<DeadpoolIndex::DB&>(*this).NewIterator());
    iter->Seek(std::make_pair(DB_DEADPOOL_CLAIMS, outpoint));

    if (iter->Valid()) {
        std::pair<char, std::pair<COutPoint, uint256>> key;
        std::pair<std::pair<int, uint256>, std::pair<uint256, std::vector<unsigned char>>> value;

        if (iter->GetKey(key) && key.first == DB_DEADPOOL_CLAIMS && key.second.first.hash == outpoint.hash && key.second.first.n == outpoint.n) {
            if (!iter->GetValue(value)) {
                return false;
            }

            claim_record = {
                key.second.first, // Entry Locator
                key.second.second, // Deadpool ID
                value.first.first, // Claim Height
                value.first.second, // Claim blockhash
                value.second.first, // Claim txhash
                value.second.second // Solution
            };

            return true;
        }
    }

    return false;
}

bool DeadpoolIndex::DB::IsUnclaimedEntry(const COutPoint& outpoint, uint256& deadpoolId) const
{
    DeadpoolIndexClaim result{COutPoint(), uint256::ZERO, -1, uint256::ZERO, uint256::ZERO, std::vector<unsigned char>({})};

    if (ReadClaimRecord(outpoint, result)) {
        if (result.claimHeight == 0 && result.deadpoolId != uint256::ZERO) {
            deadpoolId = result.deadpoolId;
            return true;
        }
    }

    return false;
}

bool DeadpoolIndex::DB::ReadCompletedBlock(uint256& hash) const
{
    return Read(DB_DEADPOOL_COMPLETE, hash);
}

bool DeadpoolIndex::DB::NeedsRebuild() const
{
    uint32_t version{0};
    uint256 completed_hash;
    return !Read(DB_DEADPOOL_VERSION, version) || version != DEADPOOL_INDEX_VERSION || !ReadCompletedBlock(completed_hash);
}

bool DeadpoolIndex::DB::WriteCompletedBlock(const uint256& hash)
{
    return Write(DB_DEADPOOL_COMPLETE, hash);
}

bool DeadpoolIndex::DB::RollbackToHeight(int height, const CBlockLocator& locator, const uint256& completed_hash)
{
    using EntryKey = std::pair<std::pair<uint8_t, uint256>, COutPoint>;
    using EntryValue = std::pair<int, CTxOut>;
    using ClaimKey = std::pair<uint8_t, std::pair<COutPoint, uint256>>;
    using ClaimValue = std::pair<std::pair<int, uint256>, std::pair<uint256, std::vector<unsigned char>>>;

    CDBBatch batch(*this);
    std::set<COutPoint> removed_entries;

    // An entry and its claim record have different keys. Remember entries
    // removed at this fork so their claim records can be removed as well.
    {
        std::unique_ptr<CDBIterator> it(NewIterator());
        for (it->Seek(DB_DEADPOOL_ENTRY); it->Valid(); it->Next()) {
            uint8_t type;
            if (!it->GetKey(type)) return error("%s: invalid Deadpool entry prefix", __func__);
            if (type != DB_DEADPOOL_ENTRY) break;
            EntryKey key;
            if (!it->GetKey(key)) return error("%s: invalid Deadpool entry key", __func__);
            EntryValue value;
            if (!it->GetValue(value)) return error("%s: invalid Deadpool entry value", __func__);
            if (height < 0 || value.first > height) {
                batch.Erase(key);
                removed_entries.insert(key.second);
            }
        }
    }

    {
        std::unique_ptr<CDBIterator> it(NewIterator());
        for (it->Seek(DB_DEADPOOL_ANNOUNCE); it->Valid(); it->Next()) {
            uint8_t type;
            if (!it->GetKey(type)) return error("%s: invalid Deadpool announcement prefix", __func__);
            if (type != DB_DEADPOOL_ANNOUNCE) break;
            EntryKey key;
            if (!it->GetKey(key)) return error("%s: invalid Deadpool announcement key", __func__);
            EntryValue value;
            if (!it->GetValue(value)) return error("%s: invalid Deadpool announcement value", __func__);
            if (height < 0 || value.first > height) batch.Erase(key);
        }
    }

    {
        std::unique_ptr<CDBIterator> it(NewIterator());
        for (it->Seek(DB_DEADPOOL_CLAIMS); it->Valid(); it->Next()) {
            uint8_t type;
            if (!it->GetKey(type)) return error("%s: invalid Deadpool claim prefix", __func__);
            if (type != DB_DEADPOOL_CLAIMS) break;
            ClaimKey key;
            if (!it->GetKey(key)) return error("%s: invalid Deadpool claim key", __func__);
            ClaimValue value;
            if (!it->GetValue(value)) return error("%s: invalid Deadpool claim value", __func__);
            if (height < 0 || removed_entries.count(key.second.first)) {
                batch.Erase(key);
            } else if (value.first.first > height) {
                const ClaimValue unclaimed{{0, uint256::ZERO}, {uint256::ZERO, {}}};
                batch.Write(key, unclaimed);
            }
        }
    }

    // Persist the fork and the data changes in one LevelDB batch. The base
    // index writes the locator again after this method returns.
    WriteBestBlock(batch, locator);
    batch.Write(DB_DEADPOOL_COMPLETE, completed_hash);
    return WriteBatch(batch, true);
}

bool DeadpoolIndex::DB::InitializeSchema()
{
    uint32_t version{0};
    uint256 completed_hash;
    const bool has_version = Read(DB_DEADPOOL_VERSION, version);
    if (has_version && version > DEADPOOL_INDEX_VERSION) {
        return error("%s: unsupported Deadpool discovery index version %u", __func__, version);
    }
    if (has_version && version == DEADPOOL_INDEX_VERSION && ReadCompletedBlock(completed_hash)) {
        return true;
    }

    // Old index data may include disconnected records. Mark the rebuild as
    // incomplete before deleting anything, so an interrupted upgrade retries.
    LogPrintf("Rebuilding Deadpool discovery index for reorg-safe storage\n");
    CBlockLocator null_locator;
    null_locator.SetNull();
    CDBBatch batch(*this);
    batch.Write(DB_DEADPOOL_VERSION, DEADPOOL_INDEX_REBUILDING);
    WriteBestBlock(batch, null_locator);
    batch.Write(DB_DEADPOOL_COMPLETE, uint256::ZERO);
    if (!WriteBatch(batch, true)) return false;
    if (!RollbackToHeight(-1, null_locator, uint256::ZERO)) return false;
    return Write(DB_DEADPOOL_VERSION, DEADPOOL_INDEX_VERSION, true);
}

DeadpoolIndex::DeadpoolIndex(size_t n_cache_size, bool f_memory, bool f_wipe)
    : m_db(std::make_unique<DeadpoolIndex::DB>(n_cache_size, f_memory, f_wipe))
{}

DeadpoolIndex::~DeadpoolIndex() {}

bool DeadpoolIndex::Init()
{
    const auto have_required_blocks = [this](const CBlockIndex* indexed_tip) {
        LOCK(cs_main);
        for (const CBlockIndex* block = m_chainstate->m_chain.Tip(); block != indexed_tip; block = block->pprev) {
            if (!block || !(block->nStatus & BLOCK_HAVE_DATA)) return false;
        }
        return true;
    };

    // An old discovery index cannot be upgraded in place: its records have
    // heights but no block hashes, and an earlier reorg may have left records
    // from another branch. Preserve a pruned node's database if the blocks
    // needed for a deterministic rebuild are unavailable.
    if (m_db->NeedsRebuild() && !have_required_blocks(nullptr)) {
        return InitError(Untranslated("Deadpool discovery index needs a full rebuild, but historical block data is pruned. Restore full block data and reindex."));
    }
    if (!m_db->InitializeSchema()) return false;

    CBlockLocator persisted_locator;
    m_db->ReadBestBlock(persisted_locator);
    uint256 completed_hash;
    if (!m_db->ReadCompletedBlock(completed_hash)) return false;

    const CBlockIndex* safe_tip{nullptr};
    CBlockLocator safe_locator;
    {
        LOCK(cs_main);
        CChain& active_chain = m_chainstate->m_chain;
        const CBlockIndex* locator_fork = persisted_locator.IsNull() ? nullptr
            : m_chainstate->m_blockman.FindForkInGlobalIndex(active_chain, persisted_locator);
        const CBlockIndex* completed_index = completed_hash.IsNull() ? nullptr
            : m_chainstate->m_blockman.LookupBlockIndex(completed_hash);
        const CBlockIndex* completed_fork = completed_index ? active_chain.FindFork(completed_index) : nullptr;
        if (locator_fork && completed_fork) {
            safe_tip = locator_fork->nHeight <= completed_fork->nHeight ? locator_fork : completed_fork;
        }
        if (safe_tip) {
            safe_locator = active_chain.GetLocator(safe_tip);
        } else {
            safe_locator.SetNull();
        }
    }

    // The base index may commit its locator before WriteBlock completes.
    // Rewind to the earlier of that locator and the last completed block, and
    // discard any partial or disconnected records before normal replay.
    if (!have_required_blocks(safe_tip)) {
        return InitError(Untranslated("Deadpool discovery index cannot resume because required historical block data is pruned. Restore full block data and reindex."));
    }
    if (!m_db->RollbackToHeight(safe_tip ? safe_tip->nHeight : -1, safe_locator,
                                safe_tip ? safe_tip->GetBlockHash() : uint256::ZERO)) {
        return false;
    }
    return BaseIndex::Init();
}

bool DeadpoolIndex::Rewind(const CBlockIndex* current_tip, const CBlockIndex* new_tip)
{
    CBlockLocator locator;
    {
        LOCK(cs_main);
        locator = m_chainstate->m_chain.GetLocator(new_tip);
    }
    if (!m_db->RollbackToHeight(new_tip->nHeight, locator, new_tip->GetBlockHash())) return false;
    return BaseIndex::Rewind(current_tip, new_tip);
}

void DeadpoolIndex::BlockDisconnected(const std::shared_ptr<const CBlock>&, const CBlockIndex* pindex)
{
    if (!GetSummary().synced) return;
    const CBlockIndex* indexed_tip = CurrentIndex();
    // The historical sync thread may have advanced past queued notifications.
    // Rewind only if the disconnected block is in the indexed branch.
    if (!indexed_tip || indexed_tip->GetAncestor(pindex->nHeight) != pindex) return;
    if (!Rewind(indexed_tip, pindex->pprev)) {
        const std::string message = strprintf("%s: Failed to rewind Deadpool index after disconnecting block %s",
                                              __func__, pindex->GetBlockHash().ToString());
        SetMiscWarning(Untranslated(message));
        LogPrintf("*** %s\n", message);
        AbortError(_("A fatal internal error occurred, see debug.log for details"));
        StartShutdown();
    }
}

bool DeadpoolIndex::WriteBlock(const CBlock& block, const CBlockIndex* pindex)
{
    // Exclude genesis block transaction because outputs are not spendable.
    if (pindex->nHeight == 0) return m_db->WriteCompletedBlock(pindex->GetBlockHash());

    size_t nAnns = 0;
    size_t nEntries = 0;
    size_t nClaims = 0;

    for (const auto& tx : block.vtx) {
        for (size_t i = 0; i < tx->vout.size(); i++) {
            std::vector<std::vector<unsigned char>> dummy;
            TxoutType type = Solver(tx->vout[i].scriptPubKey, dummy);

            switch (type) {
                case TxoutType::DEADPOOL_ANNOUNCE: {
                    auto ann = CAnnounce(tx->vout[i], pindex->nHeight);
                    uint256 nhash = ann.NHash();
                    if (!m_db->WriteAnnounce(nhash, COutPoint(tx->GetHash(), i), ann)) {
                        return false;
                    }
                    LogPrint(BCLog::IDX, "DeadpoolIndex found announcement: txid=%s height=%d nHash=%s claim=%s\n",
                        tx->GetHash().ToString(), pindex->nHeight, nhash.ToString(), ann.ClaimHash().ToString());
                    nAnns += 1;
                    break;
                }
                case TxoutType::DEADPOOL_ENTRY: {
                    uint256 nhash = GetEntryNHash(tx->vout[i]);
                    // log the entry
                    if (!m_db->WriteEntry(nhash, COutPoint(tx->GetHash(), i), pindex->nHeight, tx->vout[i])) {
                        return false;
                    }

                    // log the claim entry (as unclaimed)
                    if (!m_db->WriteUnclaimedEntry(COutPoint(tx->GetHash(), i), nhash)) {
                        return false;
                    }

                    LogPrint(BCLog::IDX, "DeadpoolIndex found entry: txid=%s height=%d nHash=%s\n",
                        tx->GetHash().ToString(), pindex->nHeight, nhash.ToString());
                    nEntries += 1;
                    break;
                }
                default:
                    break;
            }
        }

        for (const auto& txin : tx->vin) {
            uint256 nhash_prevout;
            if (m_db->IsUnclaimedEntry(txin.prevout, nhash_prevout)) {

                const CScriptBignum solution = GetSolutionFromScriptSig(txin);
                if (!m_db->WriteClaimedEntry(txin.prevout, nhash_prevout, pindex->nHeight, pindex->GetBlockHash(), tx->GetHash(), solution.Serialize())) {
                    return false;
                }

                LogPrint(BCLog::IDX, "DeadpoolIndex found claim: txid=%s height=%d nHash=%s\n",
                    tx->GetHash().ToString(), pindex->nHeight, nhash_prevout.ToString());

                nClaims += 1;
            }
        }
    }

    LogPrint(BCLog::IDX, "DeadpoolIndex: hash=%s height=%d anns=%d entries=%d claims=%d\n",
        pindex->GetBlockHash().ToString(), pindex->nHeight, nAnns, nEntries, nClaims);

    // Empty blocks do not change index records. A periodic marker bounds how
    // many of them must be replayed if the locator advances before shutdown.
    if (nAnns || nEntries || nClaims || pindex->nHeight % DEADPOOL_COMPLETION_INTERVAL == 0) {
        return m_db->WriteCompletedBlock(pindex->GetBlockHash());
    }
    return true;
}

BaseIndex::DB& DeadpoolIndex::GetDB() const { return *m_db; }

bool DeadpoolIndex::WaitForCurrentChain() const
{
    AssertLockNotHeld(cs_main);
    if (!GetSummary().synced) return false;
    // A reorg can leave the old indexed tip ahead of the active tip. The
    // BaseIndex fast path would return before its queued rewind is processed.
    SyncWithValidationInterfaceQueue();
    return GetSummary().synced;
}

bool DeadpoolIndex::FindEntries(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
  return m_db->ReadEntries(deadpoolId, list);
}

bool DeadpoolIndex::FindAnnounces(const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
  return m_db->ReadAnnounces(deadpoolId, list);
}

bool DeadpoolIndex::FindEntriesSinceHeight(const int min_height, std::vector<DeadpoolIndexEntry> &list) const
{
    return m_db->FindEntriesSinceHeight(min_height, list);
}

bool DeadpoolIndex::FindClaim(const COutPoint& outpoint, DeadpoolIndexClaim& claim) const
{
    return m_db->ReadClaimRecord(outpoint, claim);
}
