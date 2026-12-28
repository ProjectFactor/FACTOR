// Copyright (c) 2023 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <addresstype.h>
#include <chainparams.h>
#include <coins.h>
#include <consensus/amount.h>
#include <consensus/validation.h>
#include <core_io.h>
#include <consensus/params.h>
#include <deadpool/announcedb.h>
#include <deadpool/deadpool.h>
#include <deadpool/index_common.h>
#include <deploymentstatus.h>
#include <index/deadpoolindex.h>
#include <key_io.h>               // For DecodeDestination()
#include <node/context.h>
#include <node/mining_args.h>
#include <policy/feerate.h>
#include <policy/policy.h>
#include <rpc/register.h>
#include <rpc/server.h>
#include <rpc/server_util.h>
#include <rpc/util.h>
#include <script/bignum.h>
#include <streams.h>
#include <sync.h>
#include <txmempool.h>
#include <util/moneystr.h> // For FormatMoney
#include <util/strencodings.h>
#include <gmp.h>
#include <validation.h>

#include <univalue.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using node::NodeContext;

class TxValidationState;

static void MakeClaimHash(const CTxDestination& destination, const CScriptBignum& solution, std::vector<unsigned char>& claim_hash)
{
    const uint256 hash = MakeDeadpoolClaimHash(solution.Serialize(), GetScriptForDestination(destination));
    claim_hash.assign(hash.begin(), hash.end());
}

static CMutableTransaction CreateClaimInputs(const std::vector<COutPoint>& entries,
                                             const CScriptBignum& solution,
                                             const CTxDestination& dest)
{
    CMutableTransaction rawTx;

    // create the claimhash from destination and p
    std::vector<unsigned char> claim_hash(32);
    MakeClaimHash(dest, solution, claim_hash);

    // create "signed" inputs for each entry
    CScript scriptSig = CScript() << claim_hash << solution.Serialize();
    for (auto entry : entries) {
        rawTx.vin.push_back(CTxIn(entry, scriptSig));
    }

    return rawTx;
}

static CTransaction createClaimTx(const std::vector<COutPoint>& entries,
                                  const CAmount& total_value,
                                  const CScriptBignum& solution,
                                  const CTxDestination& dest,
                                  const CAmount& fee_rate)
{
    CMutableTransaction rawTx = CreateClaimInputs(entries, solution, dest);


    CScript claim_script = GetScriptForDestination(dest);

    // calculate size
    DataStream ss{};
    ss << TX_WITH_WITNESS(rawTx);
    size_t tx_size = ss.size() + claim_script.size() + 1 + 8 + 4; // 1, 8 and 4 are for size, amount and locktime

    if (fee_rate <= 0 || tx_size > static_cast<size_t>(MAX_MONEY / fee_rate)) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Legacy claim fee exceeds the bounty value");
    }
    const CAmount legacy_fee = static_cast<CAmount>(tx_size) * fee_rate;
    if (legacy_fee >= total_value) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Legacy claim fee must leave a positive payout");
    }
    CAmount amount_after_fee = total_value - legacy_fee;
    rawTx.vout.push_back(CTxOut(amount_after_fee, claim_script));

    return CTransaction(rawTx);
}

static CTransaction CreateClaimTxWithExactFee(const std::vector<COutPoint>& entries,
                                              CAmount total_value,
                                              const CScriptBignum& solution,
                                              const CTxDestination& dest,
                                              CAmount fee)
{
    if (fee < 0 || !MoneyRange(fee) || total_value <= fee) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Committed fee must leave a positive claim payout");
    }
    CMutableTransaction rawTx = CreateClaimInputs(entries, solution, dest);
    rawTx.vout.emplace_back(total_value - fee, GetScriptForDestination(dest));
    return CTransaction(rawTx);
}

static bool IsFeeSoftForkActive(const ChainstateManager& chainman)
{
    LOCK(cs_main);
    const CBlockIndex* tip = chainman.ActiveChainstate().m_chain.Tip();
    return DeploymentActiveAfter(tip, chainman, Consensus::DEPLOYMENT_DEADPOOL_FEE);
}

static CFeeRate ClaimPolicyFeeRate(const NodeContext& node)
{
    const CTxMemPool& mempool = EnsureMemPool(node);
    const auto mining_options = node::FlattenMiningOptions(node.mining_args);
    return std::max({mempool.m_opts.min_relay_feerate, mempool.GetMinFee(),
                     *mining_options.block_min_fee_rate});
}

static CAmount CheckClaimFee(const NodeContext& node, const std::vector<COutPoint>& entries,
                             CAmount total_value, const CScriptBignum& solution,
                             const CTxDestination& destination, std::optional<CAmount> fee_override)
{
    const CTransaction candidate = CreateClaimTxWithExactFee(entries, total_value, solution, destination, 0);
    const int64_t vsize = GetVirtualTransactionSize(candidate);
    if (vsize <= 0 || vsize > std::numeric_limits<int32_t>::max()) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Claim transaction size is out of range");
    }
    const CAmount policy_fee = ClaimPolicyFeeRate(node).GetFee(static_cast<int32_t>(vsize));
    if (policy_fee < 0 || policy_fee > MAX_MONEY / 4) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Claim fee is out of range");
    }
    const CAmount fee = fee_override.value_or(4 * std::max<CAmount>(1, policy_fee));
    if (fee <= 0 || !MoneyRange(fee) || fee < policy_fee || fee >= total_value) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Claim fee must meet current node policy and leave a positive payout");
    }
    const CTxOut payout(total_value - fee, GetScriptForDestination(destination));
    if (IsDust(payout, EnsureMemPool(node).m_opts.dust_relay_feerate)) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Claim payout would be dust");
    }
    return fee;
}

static CTransaction BuildClaimForCurrentRules(ChainstateManager& chainman, Chainstate& chainstate,
                                              const std::vector<COutPoint>& entries, CAmount total_value,
                                              const std::vector<uint8_t>& entry_n, const CScriptBignum& solution,
                                              const CTxDestination& destination, bool legacy,
                                              std::optional<CAmount> requested_fee,
                                              std::vector<CAnnouncedFee>& eligible_announcements) EXCLUSIVE_LOCKS_REQUIRED(::cs_main)
{
    AssertLockHeld(cs_main);
    eligible_announcements.clear();
    const CBlockIndex* tip = chainstate.m_chain.Tip();
    if (!DeploymentActiveAfter(tip, chainman, Consensus::DEPLOYMENT_DEADPOOL_FEE)) {
        if (requested_fee) {
            throw JSONRPCError(RPC_INVALID_PARAMETER, "claim_fee requires an active fee commitment deployment");
        }
        return createClaimTx(entries, total_value, solution, destination, 10);
    }
    if (requested_fee && legacy) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "claim_fee cannot be used with a legacy claim");
    }

    const int activation_height = chainman.m_versionbitscache.StateSinceHeight(
        tip, chainman.GetConsensus(), Consensus::DEPLOYMENT_DEADPOOL_FEE);
    bool all_old{true};
    for (const COutPoint& entry : entries) {
        const std::optional<Coin> coin = chainstate.CoinsTip().GetCoin(entry);
        if (!coin) throw JSONRPCError(RPC_MISC_ERROR, "Bounty output was spent while building claim");
        if (coin->nHeight >= activation_height) all_old = false;
    }

    const int64_t claim_height = int64_t{tip->nHeight} + 1;
    const Consensus::Params& params = chainman.GetConsensus();
    const int64_t min_height = std::max<int64_t>(1, claim_height - params.DeadpoolAnnounceMaxAge());
    const int64_t max_height = claim_height - params.nDeadpoolAnnounceMaturity;
    const CAnnounceDB* announce_db = chainstate.AnnounceDB();
    if (!announce_db || max_height < min_height) {
        throw JSONRPCError(RPC_MISC_ERROR, "No mature Deadpool announcement is available");
    }
    const uint256 deadpool_id = HashNValue(entry_n);
    const std::vector<uint8_t> factor = solution.Serialize();
    const CScript payout_script = GetScriptForDestination(destination);
    const uint256 claim_hash = MakeDeadpoolClaimHash(factor, payout_script);

    if (legacy) {
        if (!all_old) {
            throw JSONRPCError(RPC_INVALID_PARAMETER, "Legacy claim cannot spend a bounty created after fee-rule activation");
        }
        const int64_t legacy_max_height = std::min<int64_t>(max_height, int64_t{activation_height} - 1);
        if (legacy_max_height < min_height ||
            !announce_db->ClaimExists(deadpool_id, claim_hash, min_height, legacy_max_height)) {
            throw JSONRPCError(RPC_MISC_ERROR, "No mature pre-activation announcement authorizes a legacy claim");
        }
        return createClaimTx(entries, total_value, solution, destination, 10);
    }

    std::vector<CAnnouncedFee> announced_fees;
    const int64_t secure_min_height = std::max<int64_t>(min_height, activation_height);
    if (secure_min_height > max_height ||
        !announce_db->FindFeeAnnouncements(deadpool_id, claim_hash, secure_min_height, max_height, announced_fees)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Unable to find a mature fee-committed announcement");
    }
    for (const CAnnouncedFee& announcement : announced_fees) {
        const CAmount fee = announcement.commitment.fee;
        if (fee <= 0 || !MoneyRange(fee) || fee >= total_value ||
            announcement.commitment.hash != MakeDeadpoolFeeHash(factor, payout_script, fee)) continue;
        eligible_announcements.push_back(announcement);
    }
    if (eligible_announcements.empty()) {
        throw JSONRPCError(RPC_MISC_ERROR, "No mature fee-committed announcement matches this claim");
    }
    std::stable_sort(eligible_announcements.begin(), eligible_announcements.end(),
                     [](const CAnnouncedFee& a, const CAnnouncedFee& b) {
                         return a.commitment.fee < b.commitment.fee;
                     });
    const CAmount chosen_fee = requested_fee.value_or(eligible_announcements.front().commitment.fee);
    if (requested_fee && std::none_of(eligible_announcements.begin(), eligible_announcements.end(),
                                      [&](const CAnnouncedFee& ann) { return ann.commitment.fee == chosen_fee; })) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "No mature fee-committed announcement matches claim_fee");
    }
    return CreateClaimTxWithExactFee(entries, total_value, solution, destination, chosen_fee);
}

static UniValue ClaimResult(const CTransaction& tx, CAmount total_value,
                           const std::vector<CAnnouncedFee>& announcements,
                           const std::string& command_prefix)
{
    const CAmount selected_fee = total_value - tx.vout.at(0).nValue;
    UniValue result(UniValue::VOBJ);
    result.pushKV("hex", EncodeHexTx(tx));
    result.pushKV("selected_fee", ValueFromAmount(selected_fee));

    UniValue choices(UniValue::VARR);
    for (const CAnnouncedFee& ann : announcements) {
        UniValue choice(UniValue::VOBJ);
        choice.pushKV("txid", ann.locator.hash.GetHex());
        choice.pushKV("vout", uint64_t{ann.locator.n});
        choice.pushKV("height", ann.height);
        choice.pushKV("fee", ValueFromAmount(ann.commitment.fee));
        choice.pushKV("selected", ann.commitment.fee == selected_fee);
        choice.pushKV("command", command_prefix + " " + FormatMoney(ann.commitment.fee));
        choices.push_back(choice);
    }
    result.pushKV("announcements", choices);
    if (announcements.size() > 1) {
        result.pushKV("warning", strprintf("%u mature matching announcements are available; listed commands show the committed fee choices. Announcements with the same fee produce the same claim.",
                                           static_cast<unsigned>(announcements.size())));
    }
    return result;
}

static RPCResult ClaimResultDescription()
{
    return RPCResult{RPCResult::Type::OBJ, "", "The claim transaction and eligible fee choices.", {
        {RPCResult::Type::STR_HEX, "hex", "The claim transaction."},
        {RPCResult::Type::STR_AMOUNT, "selected_fee", "The fee paid by the claim, in " + CURRENCY_UNIT},
        {RPCResult::Type::ARR, "announcements", "Mature announcements matching this claim that the RPC can use.", {
            {RPCResult::Type::OBJ, "", "", {
                {RPCResult::Type::STR_HEX, "txid", "The announcement transaction id"},
                {RPCResult::Type::NUM, "vout", "The announcement output number"},
                {RPCResult::Type::NUM, "height", "The announcement block height"},
                {RPCResult::Type::STR_AMOUNT, "fee", "The committed claim fee, in " + CURRENCY_UNIT},
                {RPCResult::Type::BOOL, "selected", "Whether this fee was selected"},
                {RPCResult::Type::STR, "command", "A claim RPC command selecting this fee"},
            }},
        }},
        {RPCResult::Type::STR, "warning", /*optional=*/true, "Present when multiple announcements match"},
    }};
}

static bool IsDeadpoolActivated(const ChainstateManager& chainman) {
    LOCK(cs_main);
    const CBlockIndex* tip = chainman.ActiveChainstate().m_chain.Tip();
    return DeploymentActiveAfter(tip, chainman, Consensus::DEPLOYMENT_DEADPOOL);
}

static RPCMethod getdeadpoolid()
{
    return RPCMethod{
        "getdeadpoolid",
        "Returns the deadpool id (hash) of a semiprime.\n",

        {
            {"n", RPCArg::Type::STR, RPCArg::Optional::NO, "The number to hash"},
        },

        RPCResult{
            RPCResult::Type::STR_HEX, "deadpoolid", "The hex-encoded hash for 'n'"
        },

        RPCExamples{
          HelpExampleCli("getdeadpoolid", "mysemiprime")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{


    CScriptBignum n(request.params[0].get_str());
    if (!n.IsValid()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided");
    }

    TxValidationState state;
    if (!CheckDeadpoolInteger(n, state)) {
        throw JSONRPCError(RPC_MISC_ERROR, strprintf("Invalid integer: %s", state.ToString()));
    }

    std::vector<uint8_t> dataN = n.Serialize();

    // hash it
    uint256 hash = HashNValue(dataN);
    return hash.GetHex();
}
    };
}

static RPCMethod getdeadpoolentry()
{
    return RPCMethod{
        "getdeadpoolentry",
        "Returns the deadpool entry for a given deadpoolid.\n",

        {
            {"deadpoolid", RPCArg::Type::STR_HEX, RPCArg::Optional::NO, "The id (hash) of the deadpool number."},
        },

        RPCResult{
          RPCResult::Type::OBJ, "", "",
          {
              {RPCResult::Type::STR, "n", "The value of N"},
              {RPCResult::Type::NUM, "bits", "Size of N in bits"},
              {RPCResult::Type::STR_HEX, "deadpoolid", "The deadpool id (same as provided)"},
              {RPCResult::Type::STR_AMOUNT, "bounty", "The total bounty in " + CURRENCY_UNIT},
              {RPCResult::Type::ARR, "entries", "",
              {
                  {RPCResult::Type::OBJ, "", "",
                  {
                      {RPCResult::Type::STR_HEX, "txid", "The entry transaction id"},
                      {RPCResult::Type::NUM, "vout", "The entry output number"},
                      {RPCResult::Type::STR_AMOUNT, "amount", "The claimable amount in " + CURRENCY_UNIT},
                      {RPCResult::Type::NUM, "height", "The block height of the entry"},
                      {RPCResult::Type::BOOL, "claimed", "Whether this entry was claimed"},
                      {RPCResult::Type::NUM, "claim_height", /*optional=*/true, "The block height of the claim"},
                      {RPCResult::Type::STR_HEX, "claim_blockhash", /*optional=*/true, "The block the claim transaction was mined in"},
                      {RPCResult::Type::STR_HEX, "claim_txid", /*optional=*/true, "The claim transaction id"},
                      {RPCResult::Type::STR, "solution", /*optional=*/true, "The solution provided"},
                  }},
              }},
              {RPCResult::Type::ARR, "announcements", "",
              {
                  {RPCResult::Type::OBJ, "", "",
                  {
                      {RPCResult::Type::STR_HEX, "txid", "The announcement transaction id"},
                      {RPCResult::Type::NUM, "vout", "The announcement output number"},
                      {RPCResult::Type::STR_AMOUNT, "burn_amount", "The burned amount in " + CURRENCY_UNIT},
                      {RPCResult::Type::NUM, "height", "The block height of the announcement"},
                      {RPCResult::Type::BOOL, "fee_committed", "Whether paired claim fee metadata is indexed"},
                      {RPCResult::Type::STR_AMOUNT, "claim_fee", /*optional=*/true, "The fee committed for a claim, in " + CURRENCY_UNIT},
                      {RPCResult::Type::STR_HEX, "fee_commitment", /*optional=*/true, "The 32-byte fee commitment"},
                  }},
              }},
            },
        },

        RPCExamples{
          HelpExampleCli("getdeadpoolentry", "mydeadpoolid")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{
    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    uint256 deadpoolId = ParseHashV(request.params[0], "parameter 1");

    if (!g_deadpoolindex) {
      throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index not available");
    }
    if (!g_deadpoolindex->WaitForCurrentChain()) {
      throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up");
    }

    LOCK(cs_main);
    if (g_deadpoolindex->GetSummary().best_block_hash != chainman.ActiveChainstate().m_chain.Tip()->GetBlockHash()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up with the active chain");
    }
    const CAnnounceDB* announce_db = chainman.ActiveChainstate().AnnounceDB();

    std::vector<DeadpoolIndexEntry> entries;
    if (!g_deadpoolindex->FindEntries(deadpoolId, entries)) {
      throw JSONRPCError(RPC_MISC_ERROR, "Unable to query deadpool index.");
    }

    if (entries.size() == 0) {
        throw JSONRPCError(RPC_MISC_ERROR, "No entries found.");
    }

    std::vector<DeadpoolIndexEntry> anns;
    if (!g_deadpoolindex->FindAnnounces(deadpoolId, anns)) {
        anns = std::vector<DeadpoolIndexEntry>{};
    }

    auto nTotal = CAmount(0);
    UniValue resEntries(UniValue::VARR);
    std::vector<uint8_t> dataN;
    bool extracted_n = false;
    for (auto entry : entries) {
      if (!extracted_n) {
          GetEntryN(entry.txOut, dataN);
          extracted_n = true;
      }
      UniValue obj(UniValue::VOBJ);
      obj.pushKV("txid", entry.locator.hash.GetHex());
      obj.pushKV("vout", uint64_t(entry.locator.n));
      obj.pushKV("amount", ValueFromAmount(entry.txOut.nValue));
      obj.pushKV("height", entry.height);

      DeadpoolIndexClaim result{COutPoint(), uint256::ZERO, -1, uint256::ZERO, uint256::ZERO, std::vector<unsigned char>({})};
      if (g_deadpoolindex->FindClaim(entry.locator, result) && result.claimHeight > 0) {
          obj.pushKV("claimed", true);
          obj.pushKV("claim_height", result.claimHeight);
          obj.pushKV("claim_blockhash", result.claimBlockHash.GetHex());
          obj.pushKV("claim_txid", result.claimTxHash.GetHex());
          obj.pushKV("solution", CScriptBignum(result.solution).GetDec());
      } else {
          obj.pushKV("claimed", false);
      }

      resEntries.push_back(obj);
      nTotal += entry.txOut.nValue;
    }

    UniValue resAnns(UniValue::VARR);
    for (auto ann : anns) {
      UniValue obj(UniValue::VOBJ);
      obj.pushKV("txid", ann.locator.hash.GetHex());
      obj.pushKV("vout", uint64_t(ann.locator.n));
      obj.pushKV("burn_amount", ValueFromAmount(ann.txOut.nValue));
      obj.pushKV("height", ann.height);
      CDeadpoolFeeCommitment fee_commitment{};
      const bool fee_committed = announce_db && announce_db->GetFeeCommitment(ann.locator, fee_commitment);
      obj.pushKV("fee_committed", fee_committed);
      if (fee_committed) {
          obj.pushKV("claim_fee", ValueFromAmount(fee_commitment.fee));
          obj.pushKV("fee_commitment", fee_commitment.hash.GetHex());
      }
      resAnns.push_back(obj);
    }

    UniValue result(UniValue::VOBJ);

    CScriptBignum n(dataN);

    result.pushKV("n", n.GetDec());
    result.pushKV("bits", (uint64_t)n.bits());
    result.pushKV("deadpoolid", deadpoolId.GetHex());
    result.pushKV("bounty", ValueFromAmount(nTotal));
    result.pushKV("entries", resEntries);
    result.pushKV("announcements", resAnns);

    return result;
}
    };
}

static RPCMethod listdeadpoolentries()
{
  return RPCMethod{
      "listdeadpoolentries",
      "Returns a list of deadpool entries and their stats.\n",

      {
          {"num_blocks", RPCArg::Type::NUM, RPCArg::Default{1000}, "The number of blocks to crawl back"},
          {"limit", RPCArg::Type::NUM, RPCArg::Default{1000}, "The maximum number of results"},
          {"include_claimed", RPCArg::Type::BOOL, RPCArg::Default{false}, "Include entries that have been claimed"},
          {"include_announced", RPCArg::Type::BOOL, RPCArg::Default{true}, "Include entries that have an announcement"}
      },
      RPCResult{
        RPCResult::Type::ARR, "results", "",
        {
            {RPCResult::Type::OBJ, "", "",
            {
                {RPCResult::Type::STR_HEX, "deadpoolid", "The deadpool id."},
                {RPCResult::Type::STR_AMOUNT, "bounty", "The total bounty in " + CURRENCY_UNIT},
                {RPCResult::Type::NUM, "entries", "The number of entries to this deadpoolid."},
                {RPCResult::Type::NUM, "announcements", "The total number of announcements to this entry."}
            }}
        }
      },
      RPCExamples{
        HelpExampleCli("listdeadpoolentries", "") +
        HelpExampleCli("listdeadpoolentries", "100 1000 0")
      },

      [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{

    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    int num_blocks = 1000;
    if (!request.params[0].isNull()) {
        num_blocks = request.params[0].getInt<int>();
    }

    int num_results = 1000;
    if (!request.params[1].isNull()) {
        num_results = request.params[1].getInt<int>();
    }

    bool include_claimed = false;
    if (!request.params[2].isNull()) {
        include_claimed = request.params[2].get_bool();
    }

    bool include_announced = true;
    if (!request.params[3].isNull()) {
        include_announced = request.params[3].get_bool();
    }

    if (!g_deadpoolindex) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index not available");
    }
    if (!g_deadpoolindex->WaitForCurrentChain()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up");
    }

    int target_height;
    {
        LOCK(cs_main);
        Chainstate& active_chainstate = chainman.ActiveChainstate();
        CCoinsViewCache* coins_view = &active_chainstate.CoinsTip();
        CBlockIndex* pindex = active_chainstate.m_blockman.LookupBlockIndex(coins_view->GetBestBlock());
        target_height = std::max(pindex->nHeight - num_blocks, 1);
    }

    std::vector<DeadpoolIndexEntry> foundEntries;
    if (!g_deadpoolindex->FindEntriesSinceHeight(target_height, foundEntries)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Unable to query deadpool index.");
    }

    size_t results = 0;
    UniValue res(UniValue::VARR);
    UniqueDeadpoolIds processed_ids;
    for (auto entry : foundEntries) {

      if (results >= static_cast<size_t>(std::max(num_results, 0))) break;

      auto nTotal = CAmount(0);
      uint64_t num_entries = 0;
      uint64_t num_anns{0};

      // only process each entry once;
      auto searchId = processed_ids.find(entry.deadpoolId);
      if (searchId != processed_ids.end()) {
          continue;
      }

      processed_ids.insert(entry.deadpoolId);

      // first check announcements, in case this is filtered
      std::vector<DeadpoolIndexEntry> anns;
      if (g_deadpoolindex->FindAnnounces(entry.deadpoolId, anns)) {
          if (!include_announced && anns.size() > 0) {
              continue;
          }
          num_anns = anns.size();
      }

      // query the index again for all relevant entries to a crawled deadpoolid
      std::vector<DeadpoolIndexEntry> all_entries;
      if (g_deadpoolindex->FindEntries(entry.deadpoolId, all_entries)) {
          for (auto other_entry : all_entries) {
              if (!include_claimed) {
                  DeadpoolIndexClaim result{COutPoint(), uint256::ZERO, -1, uint256::ZERO, uint256::ZERO, std::vector<unsigned char>({})};
                  if (g_deadpoolindex->FindClaim(other_entry.locator, result) && result.claimHeight > 0) {
                      continue;
                  }
              }

              nTotal += other_entry.txOut.nValue;
              num_entries += 1;

          }
      }

      if (num_entries > 0) {
          UniValue obj(UniValue::VOBJ);
          obj.pushKV("deadpoolid", entry.deadpoolId.GetHex());
          obj.pushKV("bounty", ValueFromAmount(nTotal));
          obj.pushKV("entries", num_entries);
          obj.pushKV("announcements", num_anns);
          res.push_back(obj);
          results += 1;
      }
    }

    return res;
}
    };
}

static RPCMethod createdeadpoolentry()
{
    return RPCMethod{
        "createdeadpoolentry",
        "Creates a transaction template for a deadpool entry.\n"
        "This template can subsequently be funded with fundrawtransaction\n",
        {
            {"amount", RPCArg::Type::AMOUNT, RPCArg::Optional::NO, "The amount in " + CURRENCY_UNIT + " to be claimed with the entry."},
            {"n", RPCArg::Type::STR, RPCArg::Optional::NO, "The number to create the entry for, in decimal notation."}
        },
        RPCResult{
            RPCResult::Type::STR_HEX, "tx", "The unfunded transaction template."
        },
        RPCExamples{
            "\nCreate a deadpool entry for 1.0 " + CURRENCY_UNIT + "\n"
            + HelpExampleCli("createdeadpoolentry", "1.0 \"yoursemiprime\"") +
            "\nAdd sufficient unsigned inputs to meet the output value\n"
            + HelpExampleCli("fundrawtransaction", "\"entrytransactionhex\"") +
            "\nSign the transaction\n"
            + HelpExampleCli("signrawtransactionwithwallet", "\"fundedtransactionhex\"") +
            "\nSend the transaction\n"
            + HelpExampleCli("sendrawtransaction", "\"signedtransactionhex\"")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{

    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    CAmount amount = AmountFromValue(request.params[0]);
    CScriptBignum n(request.params[1].get_str());

    if (!n.IsValid()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided");
    }

    TxValidationState state;
    if (!CheckDeadpoolInteger(n, state)) {
        throw JSONRPCError(RPC_MISC_ERROR, strprintf("Invalid integer: %s", state.ToString()));
    }

    CMutableTransaction rawTx;
    CScript outscript = CScript() << n.Serialize();
    outscript << OP_CHECKDIVVERIFY << OP_DROP << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE;
    CTxOut out(amount, outscript);
    rawTx.vout.push_back(out);

    return EncodeHexTx(CTransaction(rawTx));
}
    };
}

static RPCMethod announcedeadpoolclaim()
{
    return RPCMethod{
        "announcedeadpoolclaim",
        "Creates a transaction template for a deadpool announcement of a future claim.\n"
        "This template can subsequently be funded with fundrawtransaction\n",
        {
            {"burn_amount", RPCArg::Type::AMOUNT, RPCArg::Optional::NO, "The amount in " + CURRENCY_UNIT + " to be burned with the announcement."},
            {"address", RPCArg::Type::STR, RPCArg::Optional::NO, "The address to claim to in the future." },
            {"entry_n", RPCArg::Type::STR, RPCArg::Optional::NO, "The number to claim, in decimal notation."},
            {"solution", RPCArg::Type::STR, RPCArg::Optional::NO, "The solution, in decimal notation."},
            {"fee", RPCArg::Type::AMOUNT, RPCArg::Optional::OMITTED, "Exact claim fee in " + CURRENCY_UNIT + ". After the fee soft fork activates, omitted means four times the current node policy cost of the complete claim."}
        },
        RPCResult{
            RPCResult::Type::STR_HEX, "tx", "The unfunded transaction template."
        },
        RPCExamples{
            "\nGenerate a new address (write this down)\n"
            + HelpExampleCli("getnewaddress", "") +
            "\nCreate a deadpool announcement burning 0.1 " + CURRENCY_UNIT + "\n"
            + HelpExampleCli("announcedeadpoolclaim", "0.1 \"address\" \"entry number\" \"solution\"") +
            "\nAdd sufficient unsigned inputs to meet the output value\n"
            + HelpExampleCli("fundrawtransaction", "\"entrytransactionhex\"") +
            "\nSign the transaction\n"
            + HelpExampleCli("signrawtransactionwithwallet", "\"fundedtransactionhex\"") +
            "\nSend the transaction\n"
            + HelpExampleCli("sendrawtransaction", "\"signedtransactionhex\"")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{

    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    CAmount amount = AmountFromValue(request.params[0]);
    CAmount minBurn = CAmount(Params().GetConsensus().nDeadpoolAnnounceMinBurn);
    if (amount < minBurn) {
        throw JSONRPCError(RPC_MISC_ERROR, strprintf("Burn amount should be at least %s", FormatMoney(minBurn)));
    }

    // check address input
    const std::string address = request.params[1].get_str();
    CTxDestination destination = DecodeDestination(address);

    if (!IsValidDestination(destination)) {
        throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, std::string("Invalid address: ") + address);
    }

    // check n
    CScriptBignum n(request.params[2].get_str());

    if (!n.IsValid()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided for entry_n");
    }

    TxValidationState state;
    if (!CheckDeadpoolInteger(n, state)) {
        throw JSONRPCError(RPC_MISC_ERROR, strprintf("Invalid entry_n integer: %s", state.ToString()));
    }

    // check p
    CScriptBignum p(request.params[3].get_str());

    if (!p.IsValid() || p == 0 || p == 1 || p.sign()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided for solution");
    }

    // check solution
    if (p == n || (n % p) != 0) {
        throw JSONRPCError(RPC_MISC_ERROR, "Solution is not valid for given entry");
    }

    // create the claimhash from destination and p
    std::vector<unsigned char> claim_hash(32);
    MakeClaimHash(destination, p, claim_hash);

    CMutableTransaction rawTx;
    CScript outscript = CScript() << OP_ANNOUNCE << claim_hash << n.Serialize();
    CTxOut out(amount, outscript);
    rawTx.vout.push_back(out);

    if (IsFeeSoftForkActive(chainman)) {
        if (!g_deadpoolindex || !g_deadpoolindex->WaitForCurrentChain()) {
            throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is not available at the active chain tip");
        }
        LOCK(cs_main);
        Chainstate& chainstate = chainman.ActiveChainstate();
        const CBlockIndex* tip = chainstate.m_chain.Tip();
        if (!DeploymentActiveAfter(tip, chainman, Consensus::DEPLOYMENT_DEADPOOL_FEE) ||
            g_deadpoolindex->GetSummary().best_block_hash != tip->GetBlockHash()) {
            throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up with the active chain");
        }

        std::vector<DeadpoolIndexEntry> indexed_entries;
        const uint256 deadpool_id = HashNValue(n.Serialize());
        if (!g_deadpoolindex->FindEntries(deadpool_id, indexed_entries)) {
            throw JSONRPCError(RPC_MISC_ERROR, "No confirmed bounty outputs found for entry_n");
        }
        std::vector<COutPoint> entries;
        CAmount total_bounty{0};
        for (const DeadpoolIndexEntry& indexed : indexed_entries) {
            const std::optional<Coin> coin = chainstate.CoinsTip().GetCoin(indexed.locator);
            if (!coin || !IsDeadpoolEntry(coin->out)) continue;
            std::vector<uint8_t> entry_n;
            GetEntryN(coin->out, entry_n);
            if (entry_n != n.Serialize()) continue;
            if (coin->out.nValue > MAX_MONEY - total_bounty) {
                throw JSONRPCError(RPC_INVALID_PARAMETER, "Total bounty value is out of range");
            }
            entries.push_back(indexed.locator);
            total_bounty += coin->out.nValue;
        }
        if (entries.empty()) {
            throw JSONRPCError(RPC_MISC_ERROR, "No unspent bounty outputs found for entry_n");
        }
        std::optional<CAmount> fee_override;
        if (!request.params[4].isNull()) fee_override = AmountFromValue(request.params[4]);
        const CAmount fee = CheckClaimFee(node, entries, total_bounty, p, destination, fee_override);
        const CDeadpoolFeeCommitment commitment{fee,
            MakeDeadpoolFeeHash(p.Serialize(), GetScriptForDestination(destination), fee)};
        rawTx.vout.emplace_back(0, MakeDeadpoolFeeScript(commitment));
    } else if (!request.params[4].isNull()) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Fee commitment is not active for the next block");
    } else {
        LOCK(cs_main);
        if (DeploymentActiveAfter(chainman.ActiveChainstate().m_chain.Tip(), chainman,
                                  Consensus::DEPLOYMENT_DEADPOOL_FEE)) {
            throw JSONRPCError(RPC_MISC_ERROR, "Fee-rule activation changed while building announcement; retry");
        }
    }

    return EncodeHexTx(CTransaction(rawTx));
}
    };
}

static RPCMethod claimdeadpooltxs()
{
    return RPCMethod{
        "claimdeadpooltxs",
        "Creates a transaction for a deadpool claim.\n",
        {
            {"inputs", RPCArg::Type::ARR, RPCArg::Optional::NO, "The inputs",
                {
                    {"", RPCArg::Type::OBJ, RPCArg::Optional::OMITTED, "",
                        {
                            {"txid", RPCArg::Type::STR_HEX, RPCArg::Optional::NO, "The transaction id"},
                            {"vout", RPCArg::Type::NUM, RPCArg::Optional::NO, "The output number"},
                        },
                    },
                },
            },
            {"to_address", RPCArg::Type::STR, RPCArg::Optional::NO, "The address to claim to." },
            {"solution", RPCArg::Type::STR, RPCArg::Optional::NO, "The solution, in decimal notation."},
            {"legacy", RPCArg::Type::BOOL, RPCArg::Default{false}, "Use a still-valid pre-activation announcement to claim only pre-activation bounties under legacy fee rules."},
            {"claim_fee", RPCArg::Type::AMOUNT, RPCArg::Optional::OMITTED, "Select this exact fee in " + CURRENCY_UNIT + " from a mature fee-committed announcement. Unavailable before activation or with legacy=true."},
        },
        ClaimResultDescription(),
        RPCExamples{
            HelpExampleCli("claimdeadpooltxs", "[{\"txid\": \"entry_txid\", \"vout\": entry_vout}] \"your_address\" \"solution\"")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{

    LOCK(cs_main);
    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    Chainstate& active_chainstate = chainman.ActiveChainstate();
    CCoinsViewCache* coins_view = &active_chainstate.CoinsTip();
    // check address input
    const std::string address = request.params[1].get_str();
    CTxDestination destination = DecodeDestination(address);

    if (!IsValidDestination(destination)) {
        throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, std::string("Invalid address: ") + address);
    }

    // check p
    CScriptBignum p(request.params[2].get_str());
    const bool legacy = !request.params[3].isNull() && request.params[3].get_bool();
    std::optional<CAmount> requested_fee;
    if (!request.params[4].isNull()) requested_fee = AmountFromValue(request.params[4]);

    if (!p.IsValid() || p == 0 || p == 1 || p.sign()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided for solution");
    }

    // parse and lookup inputs
    if (request.params[0].isNull()) {
        throw JSONRPCError(RPC_INVALID_PARAMETER, "Invalid parameter, inputs argument must be non-null");
    }

    UniValue inputs = request.params[0].get_array();
    std::vector<uint8_t> entry_n;
    std::vector<COutPoint> entries;
    CAmount total_bounty = 0;
    bool have_n = false;
    for (size_t idx = 0; idx < inputs.size(); ++idx) {
        const UniValue& p = inputs[idx];

        UniValue entry = p.get_obj();
        RPCTypeCheckObj(entry,
            {
                {"txid", UniValueType(UniValue::VSTR)},
                {"vout", UniValueType(UniValue::VNUM)}
            });

        Txid txid = Txid::FromUint256(ParseHashO(entry, "txid"));

        int nOut = entry["vout"].getInt<int>();
        if (nOut < 0) {
            throw JSONRPCError(RPC_DESERIALIZATION_ERROR, "vout cannot be negative");
        }

        COutPoint locator(txid, nOut);
        const std::optional<Coin> coin{coins_view->GetCoin(locator)};
        if (!coin) {
            throw JSONRPCError(RPC_DESERIALIZATION_ERROR, strprintf("Unable to find entry for %s:%d", txid.GetHex(), nOut));
        }

        CTxOut entry_out = coin->out;

        if (!IsDeadpoolEntry(entry_out)) {
            throw JSONRPCError(RPC_DESERIALIZATION_ERROR, strprintf("TxOut %s:%d is not a deadpool entry", txid.GetHex(), nOut));
        }

        if (!have_n) {
            GetEntryN(entry_out, entry_n);
            have_n = true;
        } else {
            std::vector<uint8_t> this_n;
            GetEntryN(entry_out, this_n);
            if (this_n != entry_n) {
                throw JSONRPCError(RPC_DESERIALIZATION_ERROR, strprintf("Entry %s:%d mismatches other entries", txid.GetHex(), nOut));
            }
        }

        if (entry_out.nValue > MAX_MONEY - total_bounty) {
            throw JSONRPCError(RPC_INVALID_PARAMETER, "Total bounty value is out of range");
        }
        entries.push_back(locator);
        total_bounty += entry_out.nValue;
    }

    if (!have_n) throw JSONRPCError(RPC_INVALID_PARAMETER, "No bounty inputs provided");

    // read n
    CScriptBignum n(entry_n);

    // check solution
    if (p == n || (n % p) != 0) {
        throw JSONRPCError(RPC_MISC_ERROR, "Solution is not valid for given entry");
    }

    std::vector<CAnnouncedFee> announcements;
    CTransaction tx = BuildClaimForCurrentRules(chainman, active_chainstate, entries, total_bounty,
                                                entry_n, p, destination, legacy, requested_fee, announcements);
    UniValue command_inputs(UniValue::VARR);
    for (const COutPoint& entry : entries) {
        UniValue input(UniValue::VOBJ);
        input.pushKV("txid", entry.hash.GetHex());
        input.pushKV("vout", uint64_t{entry.n});
        command_inputs.push_back(input);
    }
    const std::string command_prefix = strprintf("factorn-cli claimdeadpooltxs '%s' \"%s\" \"%s\" false",
                                                 command_inputs.write(), address, p.GetDec());
    return ClaimResult(tx, total_bounty, announcements, command_prefix);
}
    };
}

static RPCMethod claimdeadpoolid()
{
    return RPCMethod{
        "claimdeadpoolid",
        "Creates a transaction for a deadpool claim by entry id.\n",
        {
            {"deadpoolid", RPCArg::Type::STR_HEX, RPCArg::Optional::NO, "The deadpool entry id to claim."},
            {"to_address", RPCArg::Type::STR, RPCArg::Optional::NO, "The address to claim to." },
            {"solution", RPCArg::Type::STR, RPCArg::Optional::NO, "The solution, in decimal notation."},
            {"legacy", RPCArg::Type::BOOL, RPCArg::Default{false}, "Use a still-valid pre-activation announcement to claim only pre-activation bounties under legacy fee rules."},
            {"claim_fee", RPCArg::Type::AMOUNT, RPCArg::Optional::OMITTED, "Select this exact fee in " + CURRENCY_UNIT + " from a mature fee-committed announcement. Unavailable before activation or with legacy=true."},
        },
        ClaimResultDescription(),
        RPCExamples{
            HelpExampleCli("claimdeadpoolid", "\"deadpoolid\" \"your_address\" \"solution\"")
        },

        [&](const RPCMethod& self, const JSONRPCRequest& request) -> UniValue
{

    const NodeContext& node = EnsureAnyNodeContext(request.context);
    ChainstateManager& chainman = EnsureChainman(node);

    if (!g_deadpoolindex) {
      throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index not available");
    }
    if (!g_deadpoolindex->WaitForCurrentChain()) {
      throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up");
    }

    LOCK(cs_main);

    if (g_deadpoolindex->GetSummary().best_block_hash != chainman.ActiveChainstate().m_chain.Tip()->GetBlockHash()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool index is catching up with the active chain");
    }

    if (!IsDeadpoolActivated(chainman)) {
        throw JSONRPCError(RPC_MISC_ERROR, "Deadpool feature is not yet activated");
    }

    Chainstate& active_chainstate = chainman.ActiveChainstate();
    CCoinsViewCache* coins_view = &active_chainstate.CoinsTip();
    // check address input
    const std::string address = request.params[1].get_str();
    CTxDestination destination = DecodeDestination(address);

    if (!IsValidDestination(destination)) {
        throw JSONRPCError(RPC_INVALID_ADDRESS_OR_KEY, std::string("Invalid address: ") + address);
    }

    // check p
    CScriptBignum p(request.params[2].get_str());
    const bool legacy = !request.params[3].isNull() && request.params[3].get_bool();
    std::optional<CAmount> requested_fee;
    if (!request.params[4].isNull()) requested_fee = AmountFromValue(request.params[4]);

    if (!p.IsValid() || p == 0 || p == 1 || p.sign()) {
        throw JSONRPCError(RPC_MISC_ERROR, "Invalid decimal number provided for solution");
    }

    // fetch deadpoolid
    uint256 deadpoolId = ParseHashV(request.params[0], "parameter 1");

    // query the index for all entries
    std::vector<DeadpoolIndexEntry> entries;
    if (!g_deadpoolindex->FindEntries(deadpoolId, entries)) {
      throw JSONRPCError(RPC_MISC_ERROR, "Unable to query deadpool index");
    }

    if (entries.size() == 0) {
        throw JSONRPCError(RPC_MISC_ERROR, "No entries found");
    }


    std::vector<uint8_t> entry_n;
    std::vector<COutPoint> unclaimed_entries;
    CAmount total_bounty = 0;
    bool have_n = false;
    for (auto entry : entries) {
        const std::optional<Coin> coin{coins_view->GetCoin(entry.locator)};
        if (!coin) {
            // indexed entry does not exist (already claimed), move on to the next
            continue;
        }

        if (!IsDeadpoolEntry(coin->out)) continue;
        std::vector<uint8_t> current_n;
        GetEntryN(coin->out, current_n);
        if (!have_n) {
            entry_n = current_n;
            have_n = true;
        } else if (current_n != entry_n) {
            throw JSONRPCError(RPC_DESERIALIZATION_ERROR, "Indexed bounties have inconsistent integers");
        }
        if (coin->out.nValue > MAX_MONEY - total_bounty) {
            throw JSONRPCError(RPC_INVALID_PARAMETER, "Total bounty value is out of range");
        }
        unclaimed_entries.push_back(entry.locator);
        total_bounty += coin->out.nValue;
    }

    if (unclaimed_entries.size() < 1 || !have_n) {
        throw JSONRPCError(RPC_MISC_ERROR, "No entries found");
    }

    // read n
    CScriptBignum n(entry_n);

    // check solution
    if (p == n || (n % p) != 0) {
        throw JSONRPCError(RPC_MISC_ERROR, "Solution is not valid for given entry");
    }

    std::vector<CAnnouncedFee> announcements;
    CTransaction tx = BuildClaimForCurrentRules(chainman, active_chainstate, unclaimed_entries, total_bounty,
                                                entry_n, p, destination, legacy, requested_fee, announcements);
    const std::string command_prefix = strprintf("factorn-cli claimdeadpoolid \"%s\" \"%s\" \"%s\" false",
                                                 deadpoolId.GetHex(), address, p.GetDec());
    return ClaimResult(tx, total_bounty, announcements, command_prefix);
}
    };
}

void RegisterDeadpoolRPCCommands(CRPCTable &t)
{
// clang-format off
static const CRPCCommand commands[] =
{ //  category                 actor (function)
  //  ---------------------    -----------------------
    { "deadpool",              &getdeadpoolid,              },
    { "deadpool",              &getdeadpoolentry,           },
    { "deadpool",              &listdeadpoolentries,        },
    { "deadpool",              &createdeadpoolentry,        },
    { "deadpool",              &announcedeadpoolclaim,      },
    { "deadpool",              &claimdeadpooltxs,           },
    { "deadpool",              &claimdeadpoolid,            },
};
// clang-format on
    for (const auto& c : commands) {
        t.appendCommand(c.name, &c);
    }
}
