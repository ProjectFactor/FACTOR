// Copyright (c) 2023-2024 FactorN Developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <deadpool/deadpool.h>

#include <consensus/validation.h>
#include <crypto/sha256.h>
#include <script/bignum.h>
#include <script/script.h>
#include <script/solver.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

std::array<uint8_t, 8> FeeBytes(CAmount fee)
{
    std::array<uint8_t, 8> bytes{};
    const uint64_t value{static_cast<uint64_t>(fee)};
    for (size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<uint8_t>(value >> (8 * i));
    }
    return bytes;
}

bool IsAnnouncementOpcode(const CTxOut& output)
{
    return !output.scriptPubKey.empty() && output.scriptPubKey[0] == OP_ANNOUNCE;
}

bool ParseFeeScript(const CTxOut& output, CDeadpoolFeeCommitment& commitment)
{
    if (output.nValue != 0) return false;
    const CScript& script{output.scriptPubKey};
    CScript::const_iterator it{script.begin()};
    opcodetype opcode;
    std::vector<uint8_t> data;
    if (!script.GetOp(it, opcode) || opcode != OP_RETURN ||
        !script.GetOp(it, opcode, data) || data.size() != 40 || it != script.end()) {
        return false;
    }
    if (script != (CScript() << OP_RETURN << data)) return false;

    uint64_t raw_fee{0};
    for (size_t i = 0; i < 8; ++i) {
        raw_fee |= uint64_t{data[i]} << (8 * i);
    }
    if (raw_fee == 0 || raw_fee > static_cast<uint64_t>(MAX_MONEY)) return false;
    commitment.fee = static_cast<CAmount>(raw_fee);
    std::copy_n(data.begin() + 8, 32, commitment.hash.begin());
    return true;
}

bool IsCanonicalAnnouncement(const CTxOut& output)
{
    const CScript& script{output.scriptPubKey};
    CScript::const_iterator it{script.begin()};
    opcodetype opcode;
    std::vector<uint8_t> claim_hash;
    std::vector<uint8_t> n;
    if (!script.GetOp(it, opcode) || opcode != OP_ANNOUNCE ||
        !script.GetOp(it, opcode, claim_hash) || claim_hash.size() != 32 ||
        !script.GetOp(it, opcode, n) || it != script.end()) {
        return false;
    }
    if (script != (CScript() << OP_ANNOUNCE << claim_hash << n)) return false;
    if (!IsDeadpoolAnnouncement(output)) return false;
    TxValidationState state;
    return CheckTxOutDeadpoolIntegers(output, state);
}

bool ParsePairedFeeCommitment(const CTransaction& tx, CDeadpoolFeeCommitment& commitment)
{
    const CTxOut* announcement{nullptr};
    const CTxOut* data_output{nullptr};
    for (const CTxOut& output : tx.vout) {
        if (IsAnnouncementOpcode(output)) {
            if (announcement) return false;
            announcement = &output;
        }
        if (!output.scriptPubKey.empty() && output.scriptPubKey[0] == OP_RETURN) {
            if (data_output) return false;
            data_output = &output;
        }
    }
    return announcement && data_output && IsCanonicalAnnouncement(*announcement) &&
           ParseFeeScript(*data_output, commitment);
}

} // namespace

uint256 MakeDeadpoolClaimHash(const std::vector<uint8_t>& factor, const CScript& payout_script)
{
    uint256 factor_hash;
    uint256 script_hash;
    uint256 claim_hash;
    CSHA256().Write(factor.data(), factor.size()).Finalize(factor_hash.begin());
    CSHA256().Write(payout_script.data(), payout_script.size()).Finalize(script_hash.begin());
    CSHA256().Write(factor_hash.begin(), factor_hash.size())
            .Write(script_hash.begin(), script_hash.size()).Finalize(claim_hash.begin());
    return claim_hash;
}

uint256 MakeDeadpoolFeeHash(const std::vector<uint8_t>& factor, const CScript& payout_script, CAmount fee)
{
    uint256 factor_hash;
    uint256 script_hash;
    uint256 fee_hash;
    const auto fee_bytes{FeeBytes(fee)};
    CSHA256().Write(factor.data(), factor.size()).Finalize(factor_hash.begin());
    CSHA256().Write(payout_script.data(), payout_script.size()).Finalize(script_hash.begin());
    CSHA256().Write(factor_hash.begin(), factor_hash.size())
            .Write(script_hash.begin(), script_hash.size())
            .Write(fee_bytes.data(), fee_bytes.size()).Finalize(fee_hash.begin());
    return fee_hash;
}

CScript MakeDeadpoolFeeScript(const CDeadpoolFeeCommitment& commitment)
{
    const auto fee_bytes{FeeBytes(commitment.fee)};
    std::vector<uint8_t> data(fee_bytes.begin(), fee_bytes.end());
    data.insert(data.end(), commitment.hash.begin(), commitment.hash.end());
    return CScript() << OP_RETURN << data;
}

bool CheckDeadpoolAnnouncementFormat(const CTransaction& tx, TxValidationState& state)
{
    const bool has_announcement{std::any_of(tx.vout.begin(), tx.vout.end(), IsAnnouncementOpcode)};
    if (!has_announcement) return true;
    CDeadpoolFeeCommitment commitment;
    if (!ParsePairedFeeCommitment(tx, commitment)) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-deadpool-announcement-format");
    }
    return true;
}

/** Hashes whatever data is in the scriptPubKey from pos 34 to end */
uint256 CAnnounce::NHash() const
{
    std::vector<uint8_t> dataN;
    if(!ReadN(dataN)) {
        return uint256(0);
    }
    return HashNValue(dataN);
}

bool CAnnounce::ReadN(std::vector<unsigned char> &n) const
{
  if (out.scriptPubKey.size() < 35) return false;
  CScript::const_iterator it = out.scriptPubKey.begin()+34;
  opcodetype opcode;
  return (out.scriptPubKey.GetOp(it, opcode, n) && n.size() <= MAX_SCRIPT_ELEMENT_SIZE);
}

/** Returns the contents of scriptPubKey position 2 to 34 */
uint256 CAnnounce::ClaimHash() const
{
    if (out.scriptPubKey.size() < 34) return uint256::ZERO;
    CScript::const_iterator it = out.scriptPubKey.begin()+1;
    std::vector<uint8_t> claimHash;
    opcodetype opcode;
    if (!out.scriptPubKey.GetOp(it, opcode, claimHash) || claimHash.size() != 32) return uint256::ZERO;
    return uint256(claimHash);
}

std::pair<uint256, uint256> CAnnounce::GetCompact() const
{
    return std::make_pair<uint256, uint256>(NHash(), ClaimHash());
}

bool ExtractAnnouncements(const CTransaction& tx, const int32_t nHeight, std::vector<CLocdAnnouncement> &anns) {
    bool fHasAnnouncement = false;
    std::vector<std::vector<unsigned char>> dummy;

    CDeadpoolFeeCommitment commitment;
    const bool has_fee_commitment{ParsePairedFeeCommitment(tx, commitment)};

    for (size_t i = 0; i < tx.vout.size(); i++) {
        TxoutType type = Solver(tx.vout[i].scriptPubKey, dummy);
        if (type == TxoutType::DEADPOOL_ANNOUNCE) {
            fHasAnnouncement = true;
            CLocdAnnouncement found{COutPoint(tx.GetHash(), i), CAnnounce(tx.vout[i], nHeight), std::nullopt};
            if (has_fee_commitment) found.fee_commitment = commitment;
            anns.push_back(std::move(found));
        }
    }

    return fHasAnnouncement;
}

bool ExtractDeadpoolAnnounceIds(const std::vector<CTxOut>& txouts, UniqueDeadpoolIds &ids) {
    bool fHasAnnouncement = false;
    for (auto txout : txouts) {
        if (IsDeadpoolAnnouncement(txout)) {
          fHasAnnouncement = true;
          CAnnounce ann(txout, 0);
          ids.emplace(ann.NHash());
        }
    }

    return fHasAnnouncement;
}

bool ExtractDeadpoolEntryIds(const std::vector<CTxOut>& txouts, UniqueDeadpoolIds &ids) {
    bool fHasEntries = false;
    for (auto txout : txouts) {
        if (IsDeadpoolEntry(txout)) {
          fHasEntries = true;
          ids.emplace(GetEntryNHash(txout));
        }
    }

    return fHasEntries;
}

/** Solve a script and compare against the expected type */
bool IsScriptOfType(const CScript script, const TxoutType expected) {
    std::vector<std::vector<unsigned char>> dummy;
    TxoutType type = Solver(script, dummy);
    return type == expected;
}

bool IsDeadpoolEntry(const CTxOut& txout) {
    return IsScriptOfType(txout.scriptPubKey, TxoutType::DEADPOOL_ENTRY);
}

bool IsDeadpoolAnnouncement(const CTxOut& txout) {
    return IsScriptOfType(txout.scriptPubKey, TxoutType::DEADPOOL_ANNOUNCE);
}

uint256 GetClaimHashFromScriptSig(const CTxIn& txin) {
    CScript::const_iterator it = txin.scriptSig.begin();
    opcodetype opcode;
    std::vector<uint8_t> firstPushdata;
    txin.scriptSig.GetOp(it, opcode, firstPushdata);

    if (firstPushdata.size() == 32) {
      return uint256(firstPushdata);
    }

    return uint256::ZERO;
}

CScriptBignum GetSolutionFromScriptSig(const CTxIn& txin) {
    if (txin.scriptSig.size() < 34) return CScriptBignum(std::vector<unsigned char>{});
    CScript::const_iterator it = txin.scriptSig.begin()+33;
    opcodetype opcode;
    std::vector<unsigned char> secondPushdata;
    txin.scriptSig.GetOp(it, opcode, secondPushdata);
    return CScriptBignum(secondPushdata);
}

void GetEntryN(const CTxOut& txout, std::vector<uint8_t>& dataN) {
  CScript::const_iterator it = txout.scriptPubKey.begin();
  opcodetype opcode;
  txout.scriptPubKey.GetOp(it, opcode, dataN);
}

uint256 GetEntryNHash(const CTxOut& txout)
{
  std::vector<uint8_t> dataN;
  GetEntryN(txout, dataN);
  return HashNValue(dataN);
}

uint256 HashNValue(std::vector<uint8_t> dataN) {
  uint256 hashOfN;
  CSHA256 hasher;
  hasher.Write(dataN.data(), dataN.size()).Finalize(hashOfN.begin());
  return hashOfN;
}

namespace {
bool CheckDeadpoolInteger(const std::vector<uint8_t>& dataN, bool fCheckEncoding, TxValidationState& state)
{
    // zero bytes is invalid
    if (dataN.size() == 0) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-zero");
    }

    CScriptBignum n(dataN);
    size_t bitsz = n.bits();

    // Must have a valid internal state
    if (!n.IsValid()) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-invalid-number");
    }

    // cannot be 0 or 1
    if (n == 0 || n == 1) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-zero");
    }

    // cannot be negative
    if (n.sign()) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-negative");
    }

    // cannot be under 160 bits
    if (bitsz < 160) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-too-small");
    }

    // cannot be over 4159 bits (520 max script element byte size (*8 = 4160) minus the signing bit (=4159))
    if (bitsz > (520 * 8) - 1) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-too-large");
    }

    // We don't need to check encoding if we've constructed the number from a CScriptBignum
    if (!fCheckEncoding) {
        return true;
    }

    std::vector<uint8_t> canonicalN = n.Serialize();

    // if the given byte vector has a different size, fail early (cheaper)
    if (dataN.size() != canonicalN.size()) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-non-canonical-size");
    }

    // byte vector data must match exactly with the gmp LE encoded byte array
    if (dataN != canonicalN) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-bigint-non-canonical");
    }

    return true;
}
}// anon namespace

bool CheckDeadpoolInteger(const CScriptBignum& n, TxValidationState& state) {
    return CheckDeadpoolInteger(n.Serialize(), false, state);
}

bool CheckTxOutDeadpoolIntegers(const CTxOut& txout, TxValidationState& state)
{
    std::vector<std::vector<unsigned char>> dummy;
    TxoutType type = Solver(txout.scriptPubKey, dummy);

    // Check deadpool entries and announces
    std::vector<uint8_t> entry_n;
    if (type == TxoutType::DEADPOOL_ENTRY) {
        GetEntryN(txout, entry_n);
    } else if (type == TxoutType::DEADPOOL_ANNOUNCE) {
        // v22 reads N at fixed byte 34, even for alternate claim-hash pushes.
        // Keep that parsing behavior while avoiding an out-of-range iterator.
        if (txout.scriptPubKey.size() < 35) {
            return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-deadpool-announcement");
        }
        CAnnounce ann = CAnnounce(txout, 0); // use dummy height
        if (!ann.ReadN(entry_n)) {
            return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-deadpool-announcement");
        }
    } else {
        return true;
    }

    // Bigints must be within range and canonically encoded
    return CheckDeadpoolInteger(entry_n, true, state);
}
