// Copyright (c) 2023 AUTHOR
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <test/data/factor_historical_vectors.json.h>

#include <deadpool/deadpool.h>
#include <deadpool/announcedb.h>
#include <chain.h>
#include <chainparams.h>
#include <consensus/amount.h>
#include <crypto/sha256.h>
#include <consensus/validation.h>
#include <node/miner.h>
#include <primitives/block.h>
#include <script/bignum.h>
#include <script/interpreter.h>
#include <script/script.h>
#include <streams.h>
#include <sync.h>
#include <test/util/mining.h>
#include <util/strencodings.h>
#include <script/solver.h>
#include <validation.h>

#include <test/util/setup_common.h>
#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <memory>
#include <optional>
#include <tuple>
#include <vector>
#include <util/check.h>
#include <univalue.h>

BOOST_FIXTURE_TEST_SUITE(deadpool_tests, BasicTestingSetup)

const std::vector<uint8_t> valid_N = ParseHex("000000000000000000000000000000000000013f");
const std::vector<uint8_t> canonical_161_bit_N = [] {
  std::vector<uint8_t> n(21, 0);
  n.front() = 1;
  n.back() = 1;
  return n;
}();
const uint256 valid_N_hash{"d634e2a1705d474f5e9a84dfed0ec631b92a630716da83b2943762acd2be202e"};
const uint256 padded_N_hash{"f420a33d1d42b28791c03e9a14e04d6b6f7dafa03e45cecc5292ff6559c9663a"};
const uint256 unpadded_N_hash{"cadb7d0d071506edc955a377b26875136bd74bbaa48eb85bf3f090dfeddb17b3"};

BOOST_AUTO_TEST_CASE(historical_entry_announcement_and_claim)
{
  UniValue vectors;
  BOOST_REQUIRE(vectors.read(json_tests::factor_historical_vectors));
  const UniValue& record{vectors["deadpool_claim"]};
  const UniValue& entry_row{record["entry"]};
  const UniValue& announcement_row{record["announcement"]};
  const UniValue& claim_row{record["claim"]};

  const auto read_tx = [](const UniValue& row) {
    DataStream input{ParseHex(row["raw_tx"].get_str())};
    CMutableTransaction mutable_tx;
    input >> TX_WITH_WITNESS(mutable_tx);
    const CTransaction tx{mutable_tx};
    BOOST_CHECK(input.empty());
    BOOST_CHECK_EQUAL(tx.GetHash().GetHex(), row["txid"].get_str());
    DataStream output;
    output << TX_WITH_WITNESS(tx);
    BOOST_CHECK_EQUAL(HexStr(output), row["raw_tx"].get_str());
    return tx;
  };

  const CTransaction entry{read_tx(entry_row)};
  const CTransaction announcement{read_tx(announcement_row)};
  const CTransaction claim{read_tx(claim_row)};
  const unsigned entry_vout{static_cast<unsigned>(entry_row["vout"].getInt<int>())};
  const unsigned announcement_vout{static_cast<unsigned>(announcement_row["vout"].getInt<int>())};
  BOOST_REQUIRE_GT(entry.vout.size(), entry_vout);
  BOOST_REQUIRE_GT(announcement.vout.size(), announcement_vout);
  BOOST_REQUIRE_EQUAL(claim.vin.size(), 1U);
  BOOST_REQUIRE_EQUAL(claim.vout.size(), 1U);

  const CTxOut& entry_out{entry.vout[entry_vout]};
  BOOST_CHECK_EQUAL(entry_out.nValue, entry_row["amount_base_units"].getInt<int64_t>());
  BOOST_CHECK(IsDeadpoolEntry(entry_out));
  BOOST_CHECK_EQUAL(GetEntryNHash(entry_out).GetHex(), record["deadpoolid"].get_str());
  const CScriptBignum recorded_n{record["n"].get_str()};
  const CScriptBignum recorded_divisor{record["divisor"].get_str()};
  BOOST_REQUIRE(recorded_n.IsValid());
  BOOST_REQUIRE(recorded_divisor.IsValid());
  BOOST_REQUIRE(recorded_divisor > 1);
  std::vector<unsigned char> entry_n_bytes;
  GetEntryN(entry_out, entry_n_bytes);
  const CScriptBignum entry_n{entry_n_bytes};
  BOOST_REQUIRE(entry_n.IsValid());
  BOOST_CHECK(entry_n == recorded_n);

  const CTxOut& announcement_out{announcement.vout[announcement_vout]};
  BOOST_CHECK_EQUAL(announcement_out.nValue, announcement_row["burn_base_units"].getInt<int64_t>());
  const CAnnounce parsed{announcement_out, announcement_row["height"].getInt<int>()};
  BOOST_CHECK_EQUAL(parsed.NHash().GetHex(), record["deadpoolid"].get_str());

  BOOST_CHECK(claim.vin[0].prevout.hash == entry.GetHash());
  BOOST_CHECK_EQUAL(claim.vin[0].prevout.n, entry_vout);
  BOOST_CHECK_EQUAL(claim.vout[0].nValue, claim_row["payout_base_units"].getInt<int64_t>());
  BOOST_CHECK_EQUAL(claim_row["height"].getInt<int>() - announcement_row["height"].getInt<int>(), 100);

  CScript::const_iterator position{claim.vin[0].scriptSig.begin()};
  opcodetype opcode;
  std::vector<unsigned char> claim_hash;
  BOOST_REQUIRE(claim.vin[0].scriptSig.GetOp(position, opcode, claim_hash));
  BOOST_REQUIRE_EQUAL(claim_hash.size(), 32U);
  BOOST_CHECK(parsed.ClaimHash() == uint256{claim_hash});
  std::vector<unsigned char> factor_bytes;
  BOOST_REQUIRE(claim.vin[0].scriptSig.GetOp(position, opcode, factor_bytes));
  BOOST_CHECK(position == claim.vin[0].scriptSig.end());
  const CScriptBignum submitted_divisor{factor_bytes};
  BOOST_REQUIRE(submitted_divisor.IsValid());
  BOOST_CHECK(factor_bytes == recorded_divisor.Serialize());
  BOOST_CHECK(submitted_divisor == recorded_divisor);
  BOOST_CHECK(GetSolutionFromScriptSig(claim.vin[0]) == recorded_divisor);
  BOOST_CHECK((entry_n % submitted_divisor) == 0);
}

BOOST_AUTO_TEST_CASE(deadpool_entry)
{
  std::vector<CTxOut> vout;
  UniqueDeadpoolIds ids;

  // sunny case
  auto s = CScript();
  s << valid_N;
  s << OP_CHECKDIVVERIFY << OP_DROP << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE;

  const auto valid_out = CTxOut(CAmount(1000), s);

  BOOST_CHECK_EQUAL("14000000000000000000000000000000000000013fb975b8757551", HexStr(valid_out.scriptPubKey));
  std::vector<std::vector<unsigned char>> dummy;
  auto type_valid = Solver(valid_out.scriptPubKey, dummy);
  BOOST_CHECK(type_valid == TxoutType::DEADPOOL_ENTRY);
  BOOST_CHECK(IsDeadpoolEntry(valid_out));
  BOOST_CHECK_EQUAL(HashNValue(valid_N).GetHex(), valid_N_hash.GetHex());
  BOOST_CHECK(GetEntryNHash(valid_out).GetHex() == valid_N_hash.GetHex());

  vout.clear();
  ids.clear();
  vout.push_back(valid_out);
  BOOST_CHECK(ExtractDeadpoolEntryIds(vout, ids));
  BOOST_CHECK(ids.count(valid_N_hash) == 1);

  // extra padding
  const std::vector<uint8_t> extrapadded_N = ParseHex("0000000000000000000000000000000000000000013f");
  s.clear();
  s << extrapadded_N;
  s << OP_CHECKDIVVERIFY << OP_DROP << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE;
  const auto padded_out = CTxOut(CAmount(1000), s);

  auto type_padded = Solver(padded_out.scriptPubKey, dummy);
  BOOST_CHECK(type_padded == TxoutType::DEADPOOL_ENTRY);
  BOOST_CHECK(IsDeadpoolEntry(padded_out));
  BOOST_CHECK_EQUAL(HashNValue(extrapadded_N).GetHex(), padded_N_hash.GetHex());
  BOOST_CHECK(GetEntryNHash(padded_out).GetHex() == padded_N_hash.GetHex());
  BOOST_CHECK(padded_N_hash != valid_N_hash);

  vout.clear();
  ids.clear();
  vout.push_back(padded_out);
  BOOST_CHECK(ExtractDeadpoolEntryIds(vout, ids));
  BOOST_CHECK(ids.count(padded_N_hash) == 1);

  // rainy case
  s.clear();
  s << OP_CHECKDIVVERIFY << OP_DROP << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE; // No N
  const auto invalid_out = CTxOut(CAmount(1000), s);

  BOOST_CHECK_EQUAL("b975b8757551", HexStr(invalid_out.scriptPubKey));
  auto type_invalid = Solver(invalid_out.scriptPubKey, dummy);
  BOOST_CHECK(type_invalid == TxoutType::NONSTANDARD);
  BOOST_CHECK(!IsDeadpoolEntry(invalid_out));

  vout.clear();
  ids.clear();
  vout.push_back(invalid_out);
  BOOST_CHECK(!ExtractDeadpoolEntryIds(vout, ids));
  BOOST_CHECK(ids.size() == 0);

  // insufficient padding
  const std::vector<uint8_t> unpadded_N = ParseHex("013f");
  s.clear();
  s << unpadded_N;
  s << OP_CHECKDIVVERIFY << OP_DROP << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE;
  const auto unpadded_out = CTxOut(CAmount(1000), s);

  auto type_unpadded = Solver(unpadded_out.scriptPubKey, dummy);
  BOOST_CHECK(type_unpadded == TxoutType::NONSTANDARD);                    // fails standard check
  BOOST_CHECK(!IsDeadpoolEntry(unpadded_out));
  BOOST_CHECK_EQUAL(HashNValue(unpadded_N).GetHex(), unpadded_N_hash.GetHex());
  BOOST_CHECK(GetEntryNHash(unpadded_out).GetHex() == unpadded_N_hash.GetHex());

  vout.clear();
  ids.clear();
  vout.push_back(invalid_out);
  BOOST_CHECK(!ExtractDeadpoolEntryIds(vout, ids));
  BOOST_CHECK(ids.size() == 0);

}

BOOST_AUTO_TEST_CASE(deadpool_announce)
{
  std::vector<CTxOut> vout;
  UniqueDeadpoolIds ids;

  auto dummy_hash = ParseHex("0100000000000000000000000000000000000000000000000000000000000001");
  auto s = CScript();
  s << OP_ANNOUNCE;
  s << dummy_hash;
  s << valid_N; // add N=319;

  // check that this is an announcement
  std::vector<std::vector<unsigned char>> dummy;
  auto type = Solver(s, dummy);
  BOOST_CHECK(type == TxoutType::DEADPOOL_ANNOUNCE);

  //announcements must be unspendable
  BOOST_CHECK(s.IsUnspendable());

  //well-formed announcements must have valid ops
  BOOST_CHECK(s.HasValidOps());

  const auto valid_burn = CTxOut(CAmount(1000), s);
  auto valid_announce = CAnnounce(valid_burn, 1);

  BOOST_CHECK(uint256(dummy_hash) == valid_announce.ClaimHash());

  std::vector<unsigned char> nFromScript;
  BOOST_CHECK(valid_announce.ReadN(nFromScript));
  BOOST_CHECK(nFromScript == valid_N);

  BOOST_CHECK(valid_N_hash == valid_announce.NHash());

  vout.clear();
  ids.clear();
  vout.push_back(valid_burn);
  BOOST_CHECK(ExtractDeadpoolAnnounceIds(vout, ids));
  BOOST_CHECK(ids.count(valid_N_hash) == 1);

}

BOOST_AUTO_TEST_CASE(deadpool_announcement_database_window)
{
  const auto claim_bytes = ParseHex("0100000000000000000000000000000000000000000000000000000000000001");
  std::vector<unsigned char> n(21, 0);
  n.front() = 1;
  n.back() = 1;
  const uint256 n_hash{HashNValue(n)};
  CScript script;
  script << OP_ANNOUNCE << claim_bytes << n;
  CAnnounceDB db(m_args.GetDataDirNet(), /*cache_bytes=*/1 << 20, /*memory_only=*/true, /*wipe=*/true);
  const CLocdAnnouncement announcement{COutPoint(Txid::FromUint256(uint256::ONE), 0), CAnnounce(CTxOut(1'000'000, script), 100), std::nullopt};
  const std::vector<CLocdAnnouncement> list{announcement};
  const uint256 claim_hash{claim_bytes};
  TxValidationState integer_state;
  BOOST_REQUIRE(CheckTxOutDeadpoolIntegers(announcement.announcement.out, integer_state));

  BOOST_REQUIRE(db.AddAnnouncements(list));
  BOOST_CHECK(db.ClaimExists(n_hash, claim_hash, 100, 100));
  BOOST_CHECK(!db.ClaimExists(n_hash, claim_hash, 101, 200));
  BOOST_CHECK(!db.ClaimExists(n_hash, uint256::ZERO, 100, 100));
  BOOST_REQUIRE(db.RemoveAnnouncements(list));
  BOOST_CHECK(!db.ClaimExists(n_hash, claim_hash, 100, 100));
}

BOOST_AUTO_TEST_CASE(deadpool_fee_commitment_hash_and_encoding)
{
  const std::vector<uint8_t> factor{3};
  const CScript payout{CScript() << OP_TRUE};
  constexpr CAmount fee{0x0102030405060708LL};
  const uint256 claim_hash{MakeDeadpoolClaimHash(factor, payout)};
  const uint256 fee_hash{MakeDeadpoolFeeHash(factor, payout, fee)};

  BOOST_CHECK_EQUAL(HexStr(std::vector<uint8_t>(claim_hash.begin(), claim_hash.end())),
                    "dcb35f4ecf65cd2d4d26101c2fe8e94ed34283a4ef512e0a41c439cb9cbf05b6");
  BOOST_CHECK_EQUAL(HexStr(std::vector<uint8_t>(fee_hash.begin(), fee_hash.end())),
                    "bfb6f10fcdf056904476daed77172e642bf797f5e7ff71e44feb7ee0738c4a29");
  BOOST_CHECK_EQUAL(HexStr(MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{fee, fee_hash})),
                    "6a280807060504030201bfb6f10fcdf056904476daed77172e642bf797f5e7ff71e44feb7ee0738c4a29");
  BOOST_CHECK(MakeDeadpoolFeeHash(factor, payout, fee + 1) != fee_hash);
  BOOST_CHECK(MakeDeadpoolFeeHash(factor, CScript() << OP_FALSE, fee) != fee_hash);
}

BOOST_AUTO_TEST_CASE(deadpool_fee_announcement_format)
{
  const std::vector<uint8_t> factor{3};
  const CScript payout{CScript() << OP_TRUE};
  const uint256 claim_hash{MakeDeadpoolClaimHash(factor, payout)};
  const CAmount fee{1'234'567};
  const uint256 fee_hash{MakeDeadpoolFeeHash(factor, payout, fee)};
  const std::vector<uint8_t> claim_bytes(claim_hash.begin(), claim_hash.end());
  const CTxOut announcement{1'000'000, CScript() << OP_ANNOUNCE << claim_bytes << canonical_161_bit_N};

  CMutableTransaction complete;
  complete.vout.push_back(announcement);
  complete.vout.emplace_back(0, MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{fee, fee_hash}));
  TxValidationState accepted;
  BOOST_CHECK(CheckDeadpoolAnnouncementFormat(CTransaction{complete}, accepted));

  const auto rejects_format = [](const CMutableTransaction& tx) {
    TxValidationState state;
    BOOST_CHECK(!CheckDeadpoolAnnouncementFormat(CTransaction{tx}, state));
    BOOST_CHECK_EQUAL(state.GetRejectReason(), "bad-deadpool-announcement-format");
  };

  CMutableTransaction bare{complete};
  bare.vout.pop_back();
  rejects_format(bare);
  bare.vout.front().nValue = 1; // The format is mandatory even below the recognized burn.
  rejects_format(bare);

  CMutableTransaction nonzero_data{complete};
  nonzero_data.vout.back().nValue = 1;
  rejects_format(nonzero_data);

  CMutableTransaction zero_fee{complete};
  zero_fee.vout.back().scriptPubKey = MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{0, fee_hash});
  rejects_format(zero_fee);

  CMutableTransaction duplicate_data{complete};
  duplicate_data.vout.push_back(complete.vout.back());
  rejects_format(duplicate_data);

  CMutableTransaction duplicate_announcement{complete};
  duplicate_announcement.vout.push_back(announcement);
  rejects_format(duplicate_announcement);

  CScript nonminimal_announcement;
  nonminimal_announcement << OP_ANNOUNCE;
  nonminimal_announcement.push_back(OP_PUSHDATA1);
  nonminimal_announcement.push_back(32);
  nonminimal_announcement.insert(nonminimal_announcement.end(), claim_bytes.begin(), claim_bytes.end());
  nonminimal_announcement << valid_N;
  CMutableTransaction nonminimal{complete};
  nonminimal.vout.front().scriptPubKey = nonminimal_announcement;
  rejects_format(nonminimal);
}

BOOST_AUTO_TEST_CASE(deadpool_fee_announcement_database_pairing)
{
  const std::vector<uint8_t> factor{3};
  const CScript payout{CScript() << OP_TRUE};
  const uint256 claim_hash{MakeDeadpoolClaimHash(factor, payout)};
  const CAmount fee{1'234'567};
  const uint256 fee_hash{MakeDeadpoolFeeHash(factor, payout, fee)};
  const uint256 n_hash{HashNValue(canonical_161_bit_N)};
  const CTxOut announcement{1'000'000, CScript() << OP_ANNOUNCE
                                                   << std::vector<uint8_t>(claim_hash.begin(), claim_hash.end()) << canonical_161_bit_N};
  CMutableTransaction mutable_tx;
  mutable_tx.vout.push_back(announcement);
  mutable_tx.vout.emplace_back(0, MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{fee, fee_hash}));
  const CTransaction tx{mutable_tx};
  std::vector<CLocdAnnouncement> paired;
  BOOST_REQUIRE(ExtractAnnouncements(tx, 100, paired));
  BOOST_REQUIRE_EQUAL(paired.size(), 1U);
  BOOST_REQUIRE(paired.front().fee_commitment.has_value());
  BOOST_CHECK_EQUAL(paired.front().fee_commitment->fee, fee);
  BOOST_CHECK(paired.front().fee_commitment->hash == fee_hash);

  CAnnounceDB db(m_args.GetDataDirNet(), /*cache_bytes=*/1 << 20, /*memory_only=*/true, /*wipe=*/true);
  BOOST_REQUIRE(db.CommitBlock(uint256::ONE, paired, /*connect=*/true, /*checkpoint=*/true));
  uint256 fee_tip;
  BOOST_REQUIRE(db.ReadFeeTip(fee_tip));
  BOOST_CHECK(fee_tip == uint256::ONE);
  BOOST_CHECK(db.ClaimExists(n_hash, claim_hash, 100, 100));
  CDeadpoolFeeCommitment stored;
  BOOST_REQUIRE(db.GetFeeCommitment(paired.front().locator, stored));
  BOOST_CHECK_EQUAL(stored.fee, fee);
  BOOST_CHECK(stored.hash == fee_hash);
  std::vector<CAnnouncedFee> found;
  BOOST_REQUIRE(db.FindFeeAnnouncements(n_hash, claim_hash, 100, 100, found));
  BOOST_REQUIRE_EQUAL(found.size(), 1U);
  BOOST_CHECK(found.front().locator == paired.front().locator);
  BOOST_CHECK_EQUAL(found.front().height, 100);
  BOOST_CHECK_EQUAL(found.front().commitment.fee, fee);
  BOOST_CHECK(found.front().commitment.hash == fee_hash);
  BOOST_CHECK(!db.FindFeeAnnouncements(n_hash, claim_hash, 101, 101, found));
  BOOST_CHECK(found.empty());

  BOOST_REQUIRE(db.CommitBlock(uint256::ZERO, paired, /*connect=*/false, /*checkpoint=*/true));
  BOOST_REQUIRE(db.ReadFeeTip(fee_tip));
  BOOST_CHECK(fee_tip == uint256::ZERO);
  BOOST_CHECK(!db.ClaimExists(n_hash, claim_hash, 100, 100));
  BOOST_CHECK(!db.GetFeeCommitment(paired.front().locator, stored));
  BOOST_CHECK(!db.FindFeeAnnouncements(n_hash, claim_hash, 100, 100, found));

  CMutableTransaction bare_tx;
  bare_tx.vout.push_back(announcement);
  std::vector<CLocdAnnouncement> legacy;
  BOOST_REQUIRE(ExtractAnnouncements(CTransaction{bare_tx}, 101, legacy));
  BOOST_REQUIRE_EQUAL(legacy.size(), 1U);
  BOOST_CHECK(!legacy.front().fee_commitment.has_value());
  BOOST_REQUIRE(db.CommitBlock(uint256::ONE, legacy, /*connect=*/true, /*checkpoint=*/true));
  BOOST_CHECK(db.ClaimExists(n_hash, claim_hash, 101, 101));
  BOOST_CHECK(!db.FindFeeAnnouncements(n_hash, claim_hash, 101, 101, found));
}

BOOST_AUTO_TEST_CASE(deadpool_fee_announcement_database_multiple_fees)
{
  const std::vector<uint8_t> factor{3};
  const CScript payout{CScript() << OP_TRUE};
  const uint256 claim_hash{MakeDeadpoolClaimHash(factor, payout)};
  const uint256 n_hash{HashNValue(canonical_161_bit_N)};
  const CTxOut output{1'000'000, CScript() << OP_ANNOUNCE
                         << std::vector<uint8_t>(claim_hash.begin(), claim_hash.end()) << canonical_161_bit_N};
  constexpr CAmount low_fee{1'000};
  constexpr CAmount high_fee{2'000};
  const CLocdAnnouncement high_first{
      COutPoint(Txid::FromUint256(uint256::ZERO), 0), CAnnounce(output, 100),
      CDeadpoolFeeCommitment{high_fee, MakeDeadpoolFeeHash(factor, payout, high_fee)}};
  const CLocdAnnouncement low_second{
      COutPoint(Txid::FromUint256(uint256::ONE), 0), CAnnounce(output, 101),
      CDeadpoolFeeCommitment{low_fee, MakeDeadpoolFeeHash(factor, payout, low_fee)}};

  CAnnounceDB db(m_args.GetDataDirNet(), /*cache_bytes=*/1 << 20, /*memory_only=*/true, /*wipe=*/true);
  BOOST_REQUIRE(db.CommitBlock(uint256::ONE, {high_first}, /*connect=*/true, /*checkpoint=*/true));
  BOOST_REQUIRE(db.CommitBlock(uint256::ZERO, {low_second}, /*connect=*/true, /*checkpoint=*/true));
  std::vector<CAnnouncedFee> found;
  BOOST_REQUIRE(db.FindFeeAnnouncements(n_hash, claim_hash, 100, 101, found));
  BOOST_REQUIRE_EQUAL(found.size(), 2U);
  BOOST_CHECK(found[0].locator == high_first.locator);
  BOOST_CHECK_EQUAL(found[0].commitment.fee, high_fee);
  BOOST_CHECK(found[1].locator == low_second.locator);
  BOOST_CHECK_EQUAL(found[1].commitment.fee, low_fee);

  BOOST_REQUIRE(db.FindFeeAnnouncements(n_hash, claim_hash, 101, 101, found));
  BOOST_REQUIRE_EQUAL(found.size(), 1U);
  BOOST_CHECK(found.front().locator == low_second.locator);

  // A damaged row after a valid match must still fail the complete scan.
  const DeadpoolIndexKey damaged_key{uint8_t{'a'}, n_hash,
      COutPoint(Txid::FromUint256(uint256::ONE), 1)};
  db.Write(damaged_key, uint8_t{0});
  BOOST_CHECK(!db.FindFeeAnnouncements(n_hash, claim_hash, 100, 101, found));
}

BOOST_AUTO_TEST_CASE(deadpool_rejects_short_announcement)
{
  const CTxOut malformed{1000, CScript() << OP_ANNOUNCE << OP_TRUE};
  BOOST_CHECK(IsDeadpoolAnnouncement(malformed));
  TxValidationState state;
  BOOST_CHECK(!CheckTxOutDeadpoolIntegers(malformed, state));
  BOOST_CHECK_EQUAL(state.GetRejectReason(), "bad-deadpool-announcement");
}

BOOST_AUTO_TEST_CASE(deadpool_alternate_claim_push_keeps_v22_offset)
{
  std::vector<unsigned char> claim_bytes(32, 1);
  claim_bytes.back() = 21;
  std::vector<unsigned char> encoded_n(21, 0);
  encoded_n[19] = 1;
  encoded_n[20] = 1;
  CScript script;
  script.push_back(OP_ANNOUNCE);
  script.push_back(OP_PUSHDATA1);
  script.push_back(32);
  script.insert(script.end(), claim_bytes.begin(), claim_bytes.end());
  script << encoded_n;

  const CTxOut announcement{1000, script};
  BOOST_REQUIRE(IsDeadpoolAnnouncement(announcement));
  const CAnnounce parsed{announcement, 100};
  std::vector<unsigned char> parsed_n;
  BOOST_REQUIRE(parsed.ReadN(parsed_n));
  BOOST_REQUIRE_EQUAL(parsed_n.size(), 21U);
  BOOST_CHECK_EQUAL(parsed_n.front(), 21U); // The v22 parser includes the N-push opcode.
  BOOST_CHECK_EQUAL(parsed_n.back(), 1U);
  BOOST_CHECK(parsed.ClaimHash() == uint256{claim_bytes});
  BOOST_CHECK(parsed.NHash() == HashNValue(parsed_n));
  TxValidationState state;
  BOOST_CHECK(CheckTxOutDeadpoolIntegers(announcement, state));
}

BOOST_AUTO_TEST_CASE(deadpool_integer_encoding)
{
  const auto entry = [](const std::vector<unsigned char>& n) {
    return CTxOut(1000, CScript() << n << OP_CHECKDIVVERIFY << OP_DROP
                                << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE);
  };
  std::vector<unsigned char> canonical(21, 0);
  canonical.front() = 1;
  canonical.back() = 1; // 161-bit positive integer, little-endian.
  TxValidationState good;
  BOOST_CHECK(CheckTxOutDeadpoolIntegers(entry(canonical), good));

  auto noncanonical = canonical;
  noncanonical.push_back(0);
  TxValidationState noncanonical_state;
  BOOST_CHECK(!CheckTxOutDeadpoolIntegers(entry(noncanonical), noncanonical_state));
  BOOST_CHECK_EQUAL(noncanonical_state.GetRejectReason(), "bad-bigint-non-canonical-size");

  auto negative = canonical;
  negative.push_back(0x80);
  TxValidationState negative_state;
  BOOST_CHECK(!CheckTxOutDeadpoolIntegers(entry(negative), negative_state));
  BOOST_CHECK_EQUAL(negative_state.GetRejectReason(), "bad-bigint-negative");
}

BOOST_AUTO_TEST_CASE(deadpool_script_division_and_claim)
{
  const std::vector<unsigned char> factor{3};
  const std::vector<unsigned char> divisible{6};
  const std::vector<unsigned char> nondivisible{7};
  BaseSignatureChecker base_checker;
  std::vector<std::vector<unsigned char>> stack;
  ScriptError error{SCRIPT_ERR_UNKNOWN_ERROR};

  const CScript valid_division{CScript() << factor << divisible << OP_CHECKDIVVERIFY << OP_DROP << OP_DROP << OP_TRUE};
  BOOST_CHECK(EvalScript(stack, valid_division, SCRIPT_VERIFY_DEADPOOL, base_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_OK);

  stack.clear();
  const CScript invalid_division{CScript() << factor << nondivisible << OP_CHECKDIVVERIFY};
  BOOST_CHECK(!EvalScript(stack, invalid_division, SCRIPT_VERIFY_DEADPOOL, base_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_UNSATISFIED_DIVISION_CHECK);

  stack.clear();
  const CScript repeated_division{CScript() << factor << divisible << OP_CHECKDIVVERIFY << OP_CHECKDIVVERIFY};
  BOOST_CHECK(!EvalScript(stack, repeated_division, SCRIPT_VERIFY_DEADPOOL, base_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_OP_CHECKDIVVERIFY_COUNT);

  stack.clear();
  BOOST_CHECK(!EvalScript(stack, CScript() << OP_ANNOUNCE, SCRIPT_VERIFY_NONE, base_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_BAD_OPCODE);
  stack.clear();
  BOOST_CHECK(!EvalScript(stack, CScript() << OP_ANNOUNCE, SCRIPT_VERIFY_DEADPOOL, base_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_OP_RETURN);

  CMutableTransaction claim_tx;
  claim_tx.vout.emplace_back(0, CScript() << OP_TRUE);
  std::vector<unsigned char> factor_hash(32), output_hash(32), claim_hash(32);
  CSHA256().Write(factor.data(), factor.size()).Finalize(factor_hash.data());
  const CScript& output_script = claim_tx.vout.front().scriptPubKey;
  CSHA256().Write(output_script.data(), output_script.size()).Finalize(output_hash.data());
  CSHA256().Write(factor_hash.data(), factor_hash.size())
      .Write(output_hash.data(), output_hash.size()).Finalize(claim_hash.data());
  MutableTransactionSignatureChecker claim_checker(&claim_tx, 0, 0, MissingDataBehavior::FAIL);
  const CScript claim_script{CScript() << claim_hash << factor << OP_ANNOUNCEVERIFY << OP_DROP << OP_DROP << OP_TRUE};
  stack.clear();
  BOOST_CHECK(EvalScript(stack, claim_script, SCRIPT_VERIFY_DEADPOOL, claim_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_OK);

  claim_tx.vout.emplace_back(0, CScript() << OP_TRUE);
  stack.clear();
  BOOST_CHECK(!EvalScript(stack, claim_script, SCRIPT_VERIFY_DEADPOOL, claim_checker, SigVersion::BASE, &error));
  BOOST_CHECK(error == SCRIPT_ERR_INVALID_CLAIMHASH);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(deadpool_tests_chainstate, TestChain100Setup)

BOOST_AUTO_TEST_CASE(announcement_pruned_active_prefix_recovery)
{
  ChainstateManager& chainman = *Assert(m_node.chainman);
  Chainstate& chainstate = chainman.ActiveChainstate();
  const CAnnounceDB* db = chainstate.AnnounceDB();
  BOOST_REQUIRE(db);

  // The 100-block fixture has no announcements. The last persisted v2 marker
  // is the height-64 checkpoint; emulate a pruned no-op prefix after it.
  uint256 marker;
  BOOST_REQUIRE(db->ReadTip(marker));
  const uint256 checkpoint_hash{WITH_LOCK(cs_main, return chainman.ActiveChain()[64]->GetBlockHash())};
  BOOST_REQUIRE(marker == checkpoint_hash);
  bool recovered{false};
  {
    LOCK(cs_main);
    for (int height = 65; height <= 80; ++height) {
      BOOST_REQUIRE(chainman.ActiveChain()[height]->nStatus & BLOCK_HAVE_DATA);
      chainman.ActiveChain()[height]->nStatus &= ~BLOCK_HAVE_DATA;
    }
    recovered = chainstate.ReconcileAnnouncements();
    for (int height = 65; height <= 80; ++height) {
      chainman.ActiveChain()[height]->nStatus |= BLOCK_HAVE_DATA;
    }
  }
  BOOST_REQUIRE(recovered);
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == WITH_LOCK(cs_main, return chainman.ActiveChain().Tip()->GetBlockHash()));

  // A hole after available blocks is not a pruned prefix and must fail closed.
  CAnnounceDB* writable_db = const_cast<CAnnounceDB*>(db);
  BOOST_REQUIRE(writable_db->SetTip(checkpoint_hash));
  bool gap_reconciled{false};
  {
    LOCK(cs_main);
    CBlockIndex* gap{chainman.ActiveChain()[90]};
    BOOST_REQUIRE(gap->nStatus & BLOCK_HAVE_DATA);
    gap->nStatus &= ~BLOCK_HAVE_DATA;
    gap_reconciled = chainstate.ReconcileAnnouncements();
    gap->nStatus |= BLOCK_HAVE_DATA;
  }
  BOOST_CHECK(!gap_reconciled);
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == checkpoint_hash);
}

BOOST_AUTO_TEST_CASE(announcement_noop_disconnect_and_pruned_stale_branch)
{
  ChainstateManager& chainman = *Assert(m_node.chainman);
  Chainstate& chainstate = chainman.ActiveChainstate();
  const CAnnounceDB* db = chainstate.AnnounceDB();
  BOOST_REQUIRE(db);
  CAnnounceDB* writable_db = const_cast<CAnnounceDB*>(db);
  const uint256 checkpoint_hash{WITH_LOCK(cs_main, return chainman.ActiveChain()[64]->GetBlockHash())};
  uint256 marker;
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_REQUIRE(marker == checkpoint_hash);

  const CScript coinbase_script{CScript() << ToByteVector(coinbaseKey.GetPubKey()) << OP_CHECKSIG};
  const CBlock old_tip{CreateAndProcessBlock({}, coinbase_script)};
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == checkpoint_hash);
  CBlockIndex* old_index{WITH_LOCK(cs_main, return chainman.m_blockman.LookupBlockIndex(old_tip.GetHash()))};
  BOOST_REQUIRE(old_index);
  BlockValidationState state;
  BOOST_REQUIRE(chainstate.InvalidateBlock(state, old_index));
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == old_tip.hashPrevBlock);

  const CBlock new_tip{CreateAndProcessBlock({}, CScript() << OP_TRUE)};
  BOOST_REQUIRE(new_tip.GetHash() != old_tip.GetHash());
  BOOST_REQUIRE(WITH_LOCK(cs_main, return chainman.ActiveChain().Tip()->GetBlockHash()) == new_tip.GetHash());
  BOOST_REQUIRE(writable_db->SetTip(old_tip.GetHash()));
  bool reconciled{false};
  {
    LOCK(cs_main);
    CBlockIndex* withheld_active{chainman.ActiveChain()[50]};
    BOOST_REQUIRE(withheld_active->nStatus & BLOCK_HAVE_DATA);
    BOOST_REQUIRE(old_index->nStatus & BLOCK_HAVE_DATA);
    withheld_active->nStatus &= ~BLOCK_HAVE_DATA;
    old_index->nStatus &= ~BLOCK_HAVE_DATA;
    reconciled = chainstate.ReconcileAnnouncements();
    withheld_active->nStatus |= BLOCK_HAVE_DATA;
    old_index->nStatus |= BLOCK_HAVE_DATA;
  }
  BOOST_CHECK(!reconciled);
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == old_tip.GetHash());
}

BOOST_AUTO_TEST_CASE(announcement_unversioned_pruned_rejects_without_erasure)
{
  ChainstateManager& chainman = *Assert(m_node.chainman);
  Chainstate& chainstate = chainman.ActiveChainstate();
  const CAnnounceDB* db = chainstate.AnnounceDB();
  BOOST_REQUIRE(db);
  CAnnounceDB* writable_db = const_cast<CAnnounceDB*>(db);
  uint256 original_marker;
  BOOST_REQUIRE(db->ReadTip(original_marker));
  writable_db->Erase(uint8_t{'v'});

  bool reconciled{false};
  std::vector<int> failed_progress;
  {
    LOCK(cs_main);
    CBlockIndex* withheld{chainman.ActiveChain()[1]};
    BOOST_REQUIRE(withheld->nStatus & BLOCK_HAVE_DATA);
    withheld->nStatus &= ~BLOCK_HAVE_DATA;
    reconciled = chainstate.ReconcileAnnouncements([&](int basis_points) { failed_progress.push_back(basis_points); });
    withheld->nStatus |= BLOCK_HAVE_DATA;
  }
  BOOST_CHECK(!reconciled);
  BOOST_REQUIRE(!failed_progress.empty());
  BOOST_CHECK_EQUAL(failed_progress.front(), 0);
  BOOST_CHECK_LT(failed_progress.back(), 10000);
  uint32_t version;
  BOOST_CHECK(!db->ReadVersion(version));
  uint256 marker;
  BOOST_REQUIRE(db->ReadTip(marker));
  BOOST_CHECK(marker == original_marker);
}

BOOST_AUTO_TEST_CASE(announcement_connect_reject_and_disconnect)
{
  ChainstateManager& chainman = *Assert(m_node.chainman);
  Chainstate& chainstate = chainman.ActiveChainstate();
  const CAnnounceDB* announce_db = chainstate.AnnounceDB();
  BOOST_REQUIRE(announce_db);
  CAnnounceDB* writable_announce_db = const_cast<CAnnounceDB*>(announce_db);
  BOOST_REQUIRE(WITH_LOCK(cs_main, return chainstate.ReconcileAnnouncements()));
  uint32_t announce_db_version{};
  BOOST_REQUIRE(announce_db->ReadVersion(announce_db_version));
  BOOST_CHECK_EQUAL(announce_db_version, CAnnounceDB::CURRENT_VERSION);
  const CAmount burn = Params().GetConsensus().nDeadpoolAnnounceMinBurn;
  const CScript coinbase_script = CScript() << ToByteVector(coinbaseKey.GetPubKey()) << OP_CHECKSIG;

  const auto announcement_tx = [&](size_t coinbase_index, unsigned char marker) {
    std::vector<unsigned char> n(21, 0);
    n.front() = marker;
    n.back() = 1; // Canonical 161-bit integer.
    const std::vector<unsigned char> claim_hash_bytes(32, marker);
    const CTxOut announcement{burn, CScript() << OP_ANNOUNCE << claim_hash_bytes << n};
    const CTxOut fee_metadata{0, MakeDeadpoolFeeScript(CDeadpoolFeeCommitment{10'000, uint256::ONE})};
    const CTransactionRef& coinbase = m_coinbase_txns.at(coinbase_index);
    const CAmount change = coinbase->vout.at(0).nValue - burn - 10'000;
    const auto [tx, fee] = CreateValidTransaction(
        {coinbase}, {COutPoint{coinbase->GetHash(), 0}}, static_cast<int>(coinbase_index + 1),
        {coinbaseKey}, {announcement, fee_metadata, CTxOut{change, CScript() << OP_TRUE}},
        std::nullopt, std::nullopt);
    return std::tuple{tx, fee, HashNValue(n), uint256{claim_hash_bytes}};
  };

  // An announcement in a connected non-coinbase transaction enters the DB.
  const auto [accepted_tx, accepted_fee, accepted_n_hash, accepted_claim_hash] = announcement_tx(0, 1);
  BOOST_REQUIRE_EQUAL(accepted_fee, 10'000);
  const CBlock accepted = CreateAndProcessBlock({accepted_tx}, coinbase_script);
  BOOST_REQUIRE_EQUAL(WITH_LOCK(cs_main, return chainman.ActiveChain().Height()), 101);
  BOOST_CHECK(announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));
  std::vector<CLocdAnnouncement> accepted_announcements;
  BOOST_REQUIRE(ExtractAnnouncements(CTransaction{accepted_tx}, 101, accepted_announcements));

  // Model a crash after the removal reached the announcement DB but before
  // the UTXO tip changed. The active block must restore its row.
  BOOST_REQUIRE(writable_announce_db->CommitBlock(accepted.hashPrevBlock,
                                                  accepted_announcements, /*connect=*/false, /*checkpoint=*/true));
  BOOST_CHECK(!announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));
  std::vector<int> catchup_progress;
  BOOST_REQUIRE(WITH_LOCK(cs_main, return chainstate.ReconcileAnnouncements([&](int basis_points) { catchup_progress.push_back(basis_points); })));
  BOOST_REQUIRE(!catchup_progress.empty());
  BOOST_CHECK_EQUAL(catchup_progress.front(), 0);
  BOOST_CHECK_EQUAL(catchup_progress.back(), 10000);
  BOOST_CHECK(std::adjacent_find(catchup_progress.begin(), catchup_progress.end(),
                                [](int left, int right) { return left >= right; }) == catchup_progress.end());
  BOOST_CHECK(announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));

  // Coinbase overpayment fails at the end of ConnectBlock, after the
  // announcement has been collected. A failed block must not write its row.
  const auto [rejected_tx, rejected_fee, rejected_n_hash, rejected_claim_hash] = announcement_tx(1, 2);
  // v22 databases were unversioned and may contain stale rows. Migration
  // clears those rows and rebuilds only from active blocks.
  std::vector<CLocdAnnouncement> stale_announcements;
  BOOST_REQUIRE(ExtractAnnouncements(CTransaction{rejected_tx}, 102, stale_announcements));
  BOOST_REQUIRE(writable_announce_db->AddAnnouncements(stale_announcements));
  writable_announce_db->Erase(uint8_t{'v'});
  writable_announce_db->Erase(uint8_t{'T'});
  std::vector<int> rebuild_progress;
  BOOST_REQUIRE(WITH_LOCK(cs_main, return chainstate.ReconcileAnnouncements([&](int basis_points) { rebuild_progress.push_back(basis_points); })));
  BOOST_REQUIRE(!rebuild_progress.empty());
  BOOST_CHECK_EQUAL(rebuild_progress.front(), 0);
  BOOST_CHECK_EQUAL(rebuild_progress.back(), 10000);
  BOOST_CHECK(std::any_of(rebuild_progress.begin(), rebuild_progress.end(), [](int basis_points) {
    return basis_points > 0 && basis_points < 10000 && basis_points % 100 != 0;
  }));
  BOOST_CHECK(std::adjacent_find(rebuild_progress.begin(), rebuild_progress.end(),
                                [](int left, int right) { return left >= right; }) == rebuild_progress.end());
  BOOST_CHECK(announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));
  BOOST_CHECK(!announce_db->ClaimExists(rejected_n_hash, rejected_claim_hash, 102, 102));
  CBlock rejected = CreateBlock({rejected_tx}, coinbase_script);
  CMutableTransaction overpaid_coinbase{*rejected.vtx.at(0)};
  overpaid_coinbase.vout.at(0).nValue += rejected_fee + 1;
  rejected.vtx.at(0) = MakeTransactionRef(overpaid_coinbase);
  node::RegenerateCommitments(rejected, chainman);
  SolveBlock(rejected, Params().GetConsensus());
  BOOST_REQUIRE(rejected.vtx.at(0)->GetValueOut() > GetBlockSubsidy(rejected) + rejected_fee);
  BlockValidationState early_state;
  BOOST_REQUIRE(CheckBlock(rejected, early_state, Params().GetConsensus()));
  chainman.ProcessNewBlock(std::make_shared<const CBlock>(rejected), true, true, nullptr);
  BOOST_CHECK(WITH_LOCK(cs_main, return chainman.ActiveChain().Tip()->GetBlockHash()) == accepted.GetHash());
  BOOST_CHECK(!announce_db->ClaimExists(rejected_n_hash, rejected_claim_hash, 102, 102));

  // Disconnecting the accepted block removes its announcement.
  CBlockIndex* accepted_index = WITH_LOCK(cs_main, return chainman.m_blockman.LookupBlockIndex(accepted.GetHash()));
  BOOST_REQUIRE(accepted_index);
  BlockValidationState disconnect_state;
  BOOST_REQUIRE(chainstate.InvalidateBlock(disconnect_state, accepted_index));
  BOOST_CHECK_EQUAL(WITH_LOCK(cs_main, return chainman.ActiveChain().Height()), 100);
  BOOST_CHECK(!announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));

  // Model a crash after an announcement write but before the UTXO tip moved
  // forward. The saved tip is still the parent, so the row must be removed.
  BOOST_REQUIRE(writable_announce_db->CommitBlock(accepted.GetHash(), accepted_announcements,
                                                  /*connect=*/true, /*checkpoint=*/true));
  BOOST_CHECK(announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));
  BOOST_REQUIRE(WITH_LOCK(cs_main, return chainstate.ReconcileAnnouncements()));
  BOOST_CHECK(!announce_db->ClaimExists(accepted_n_hash, accepted_claim_hash, 101, 101));
}

BOOST_AUTO_TEST_SUITE_END()
