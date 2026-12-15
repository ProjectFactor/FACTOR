// Copyright (c) 2023 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <index/deadpoolindex.h>

#include <common/args.h>
#include <deadpool/deadpool.h>
#include <deadpool/index_common.h>
#include <interfaces/chain.h>
#include <interfaces/types.h>
#include <logging.h>
#include <node/blockstorage.h>
#include <node/context.h>
#include <node/interface_ui.h>
#include <script/bignum.h>
#include <script/solver.h>
#include <tinyformat.h>
#include <util/check.h>
#include <util/translation.h>
#include <validation.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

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
    bool RollbackToHeight(int height, const std::optional<CBlockLocator>& locator, const uint256& completed_hash);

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
    WriteBatch(batch, true);
    return true;
}

bool DeadpoolIndex::DB::ReadEntryOrAnnounce(const uint8_t type, const uint256& deadpoolId, std::vector<DeadpoolIndexEntry> &list) const
{
  // Note: need to const_cast DB for read operations because leveldb does not provide a
  //       const iterator.
  std::unique_ptr<CDBIterator> iter(const_cast<DeadpoolIndex::DB&>(*this).NewIterator());
  iter->Seek(std::make_pair(type, deadpoolId));

  while (iter->Valid()) {
      std::pair<std::pair<uint8_t, uint256>, COutPoint> key;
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
        std::pair<std::pair<uint8_t, uint256>, COutPoint> key;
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
    WriteBatch(batch, true);
    return true;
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
        std::pair<uint8_t, std::pair<COutPoint, uint256>> key;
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
    Write(DB_DEADPOOL_COMPLETE, hash);
    return true;
}

bool DeadpoolIndex::DB::RollbackToHeight(int height, const std::optional<CBlockLocator>& locator, const uint256& completed_hash)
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
            if (!it->GetKey(type)) { LogError("%s: invalid Deadpool entry prefix", __func__); return false; }
            if (type != DB_DEADPOOL_ENTRY) break;
            EntryKey key;
            if (!it->GetKey(key)) { LogError("%s: invalid Deadpool entry key", __func__); return false; }
            EntryValue value;
            if (!it->GetValue(value)) { LogError("%s: invalid Deadpool entry value", __func__); return false; }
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
            if (!it->GetKey(type)) { LogError("%s: invalid Deadpool announcement prefix", __func__); return false; }
            if (type != DB_DEADPOOL_ANNOUNCE) break;
            EntryKey key;
            if (!it->GetKey(key)) { LogError("%s: invalid Deadpool announcement key", __func__); return false; }
            EntryValue value;
            if (!it->GetValue(value)) { LogError("%s: invalid Deadpool announcement value", __func__); return false; }
            if (height < 0 || value.first > height) batch.Erase(key);
        }
    }

    {
        std::unique_ptr<CDBIterator> it(NewIterator());
        for (it->Seek(DB_DEADPOOL_CLAIMS); it->Valid(); it->Next()) {
            uint8_t type;
            if (!it->GetKey(type)) { LogError("%s: invalid Deadpool claim prefix", __func__); return false; }
            if (type != DB_DEADPOOL_CLAIMS) break;
            ClaimKey key;
            if (!it->GetKey(key)) { LogError("%s: invalid Deadpool claim key", __func__); return false; }
            ClaimValue value;
            if (!it->GetValue(value)) { LogError("%s: invalid Deadpool claim value", __func__); return false; }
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
    if (locator) WriteBestBlock(batch, *locator);
    batch.Write(DB_DEADPOOL_COMPLETE, completed_hash);
    WriteBatch(batch, true);
    return true;
}

bool DeadpoolIndex::DB::InitializeSchema()
{
    uint32_t version{0};
    uint256 completed_hash;
    const bool has_version = Read(DB_DEADPOOL_VERSION, version);
    if (has_version && version > DEADPOOL_INDEX_VERSION) {
        { LogError("%s: unsupported Deadpool discovery index version %u", __func__, version); return false; }
    }
    if (has_version && version == DEADPOOL_INDEX_VERSION && ReadCompletedBlock(completed_hash)) {
        return true;
    }

    // Old index data may include disconnected records. Mark the rebuild as
    // incomplete before deleting anything, so an interrupted upgrade retries.
    LogInfo("Rebuilding Deadpool discovery index for reorg-safe storage");
    CBlockLocator null_locator;
    null_locator.SetNull();
    CDBBatch batch(*this);
    batch.Write(DB_DEADPOOL_VERSION, DEADPOOL_INDEX_REBUILDING);
    WriteBestBlock(batch, null_locator);
    batch.Write(DB_DEADPOOL_COMPLETE, uint256::ZERO);
    WriteBatch(batch, true);
    if (!RollbackToHeight(-1, null_locator, uint256::ZERO)) return false;
    Write(DB_DEADPOOL_VERSION, DEADPOOL_INDEX_VERSION, true);
    return true;
}

DeadpoolIndex::DeadpoolIndex(std::unique_ptr<interfaces::Chain> chain, size_t n_cache_size, bool f_memory, bool f_wipe)
    : BaseIndex(std::move(chain), "deadpoolindex", "deadpoolidx"),
      m_db(std::make_unique<DeadpoolIndex::DB>(n_cache_size, f_memory, f_wipe))
{}

DeadpoolIndex::~DeadpoolIndex() {}

bool DeadpoolIndex::CustomPreInit()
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

    const CBlockLocator persisted_locator{m_db->ReadBestBlock()};
    uint256 completed_hash;
    if (!m_db->ReadCompletedBlock(completed_hash)) return false;

    const CBlockIndex* safe_tip{nullptr};
    CBlockLocator safe_locator;
    {
        LOCK(cs_main);
        CChain& active_chain = m_chainstate->m_chain;
        const CBlockIndex* locator_fork{nullptr};
        for (const uint256& hash : persisted_locator.vHave) {
            const CBlockIndex* candidate = m_chainstate->m_blockman.LookupBlockIndex(hash);
            if (candidate && active_chain.Contains(*candidate)) {
                locator_fork = candidate;
                break;
            }
        }
        const CBlockIndex* completed_index = completed_hash.IsNull() ? nullptr
            : m_chainstate->m_blockman.LookupBlockIndex(completed_hash);
        const CBlockIndex* completed_fork = completed_index ? active_chain.FindFork(*completed_index) : nullptr;
        if (locator_fork && completed_fork) {
            safe_tip = locator_fork->nHeight <= completed_fork->nHeight ? locator_fork : completed_fork;
        }
        if (safe_tip) {
            safe_locator = GetLocator(safe_tip);
        } else {
            safe_locator.SetNull();
        }
    }

    // Crash recovery must run before the base class reads the locator and
    // chooses the replay starting point.
    if (!have_required_blocks(safe_tip)) {
        return InitError(Untranslated("Deadpool discovery index cannot resume because required historical block data is pruned. Restore full block data and reindex."));
    }
    if (!m_db->RollbackToHeight(safe_tip ? safe_tip->nHeight : -1, safe_locator,
                                safe_tip ? safe_tip->GetBlockHash() : uint256::ZERO)) {
        return false;
    }
    return true;
}

bool DeadpoolIndex::CustomRemove(const interfaces::BlockInfo& block)
{
    if (block.height == 0 || !block.prev_hash) return false;
    // Keep the base index's persisted locator at its last flushed position.
    // Repeated rollback is safe after a crash; the next commit advances it.
    return m_db->RollbackToHeight(block.height - 1, std::nullopt, *block.prev_hash);
}

void DeadpoolIndex::BlockDisconnected(const std::shared_ptr<const CBlock>&, const CBlockIndex* pindex)
{
    RewindOnDisconnectedBlock(pindex);
}

bool DeadpoolIndex::CustomAppend(const interfaces::BlockInfo& block_info)
{
    const CBlock& block{*Assert(block_info.data)};
    const int height{block_info.height};
    const uint256& block_hash{block_info.hash};
    // Exclude genesis block transaction because outputs are not spendable.
    if (height == 0) return m_db->WriteCompletedBlock(block_hash);

    size_t nAnns = 0;
    size_t nEntries = 0;
    size_t nClaims = 0;

    for (const auto& tx : block.vtx) {
        for (size_t i = 0; i < tx->vout.size(); i++) {
            std::vector<std::vector<unsigned char>> dummy;
            TxoutType type = Solver(tx->vout[i].scriptPubKey, dummy);

            switch (type) {
                case TxoutType::DEADPOOL_ANNOUNCE: {
                    auto ann = CAnnounce(tx->vout[i], height);
                    uint256 nhash = ann.NHash();
                    if (!m_db->WriteAnnounce(nhash, COutPoint(tx->GetHash(), i), ann)) {
                        return false;
                    }
                    LogDebug(BCLog::COINDB, "DeadpoolIndex found announcement: txid=%s height=%d nHash=%s claim=%s\n",
                        tx->GetHash().ToString(), height, nhash.ToString(), ann.ClaimHash().ToString());
                    nAnns += 1;
                    break;
                }
                case TxoutType::DEADPOOL_ENTRY: {
                    uint256 nhash = GetEntryNHash(tx->vout[i]);
                    // log the entry
                    if (!m_db->WriteEntry(nhash, COutPoint(tx->GetHash(), i), height, tx->vout[i])) {
                        return false;
                    }

                    // log the claim entry (as unclaimed)
                    if (!m_db->WriteUnclaimedEntry(COutPoint(tx->GetHash(), i), nhash)) {
                        return false;
                    }

                    LogDebug(BCLog::COINDB, "DeadpoolIndex found entry: txid=%s height=%d nHash=%s\n",
                        tx->GetHash().ToString(), height, nhash.ToString());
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
                if (!m_db->WriteClaimedEntry(txin.prevout, nhash_prevout, height, block_hash, tx->GetHash().ToUint256(), solution.Serialize())) {
                    return false;
                }

                LogDebug(BCLog::COINDB, "DeadpoolIndex found claim: txid=%s height=%d nHash=%s\n",
                    tx->GetHash().ToString(), height, nhash_prevout.ToString());

                nClaims += 1;
            }
        }
    }

    LogDebug(BCLog::COINDB, "DeadpoolIndex: hash=%s height=%d anns=%d entries=%d claims=%d\n",
        block_hash.ToString(), height, nAnns, nEntries, nClaims);

    // Empty blocks do not change index records. A periodic marker bounds how
    // many of them must be replayed if the locator advances before shutdown.
    if (nAnns || nEntries || nClaims || height % DEADPOOL_COMPLETION_INTERVAL == 0) {
        return m_db->WriteCompletedBlock(block_hash);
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
    m_chain->context()->validation_signals->SyncWithValidationInterfaceQueue();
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
