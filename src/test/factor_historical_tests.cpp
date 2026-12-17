// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <test/data/factor_historical_vectors.json.h>
#include <test/util/setup_common.h>

#include <chain.h>
#include <chainparams.h>
#include <clientversion.h>
#include <deadpool/deadpool.h>
#include <pow.h>
#include <primitives/block.h>
#include <protocol.h>
#include <script/script.h>
#include <streams.h>
#include <util/strencodings.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>
#include <univalue.h>

#include <string>
#include <vector>

struct HistoricalMainnetSetup : public BasicTestingSetup {
    HistoricalMainnetSetup() : BasicTestingSetup(CBaseChainParams::MAIN) {}
};

BOOST_FIXTURE_TEST_SUITE(factor_historical_tests, HistoricalMainnetSetup)

BOOST_AUTO_TEST_CASE(headers_pow_chainwork_and_subsidy)
{
    UniValue vectors;
    const std::string json(json_tests::factor_historical_vectors,
                           json_tests::factor_historical_vectors + sizeof(json_tests::factor_historical_vectors));
    BOOST_REQUIRE(vectors.read(json));
    const UniValue& headers = vectors["headers"];
    BOOST_REQUIRE(headers.isArray());
    BOOST_REQUIRE_GE(headers.size(), 19U);

    const Consensus::Params& consensus = Params().GetConsensus();
    arith_uint256 previous_work;
    uint256 previous_hash;
    int previous_height = -1;
    for (const UniValue& row : headers.getValues()) {
        const int height = row["height"].get_int();
        const std::vector<unsigned char> bytes = ParseHex(row["raw_header"].get_str());
        BOOST_REQUIRE_EQUAL(bytes.size(), 218U);

        CDataStream stream(bytes, SER_NETWORK, PROTOCOL_VERSION);
        CBlockHeader header;
        stream >> header;
        BOOST_CHECK(stream.empty());
        BOOST_CHECK_EQUAL(GetSerializeSize(header, PROTOCOL_VERSION), 218U);
        BOOST_CHECK_EQUAL(header.GetHash().GetHex(), row["hash"].get_str());
        BOOST_CHECK_EQUAL(header.nBits, row["nBits"].get_int());
        BOOST_CHECK_MESSAGE(CheckProofOfWork(header, consensus), "invalid historical PoW at height " << height);

        CBlockIndex index(header);
        const arith_uint256 recorded_work("0x" + row["chainwork"].get_str());
        if (height == 0) {
            BOOST_CHECK(GetBlockProof(index) == recorded_work);
        } else {
            BOOST_CHECK_EQUAL(GetBlockSubsidy(header), row["subsidy_base_units"].get_int64());
            if (height == previous_height + 1) {
                BOOST_CHECK(header.hashPrevBlock == previous_hash);
                BOOST_CHECK(GetBlockProof(index) == recorded_work - previous_work);
            }
        }
        BOOST_CHECK(recorded_work > previous_work);
        previous_work = recorded_work;
        previous_hash = header.GetHash();
        previous_height = height;
    }
}

BOOST_AUTO_TEST_CASE(deadpool_entry_announcement_and_claim)
{
    UniValue vectors;
    const std::string json(json_tests::factor_historical_vectors,
                           json_tests::factor_historical_vectors + sizeof(json_tests::factor_historical_vectors));
    BOOST_REQUIRE(vectors.read(json));
    const UniValue& record = vectors["deadpool_claim"];
    const UniValue& entry_row = record["entry"];
    const UniValue& announcement_row = record["announcement"];
    const UniValue& claim_row = record["claim"];

    const auto read_tx = [](const UniValue& row) {
        CDataStream stream(ParseHex(row["raw_tx"].get_str()), SER_NETWORK, PROTOCOL_VERSION);
        CTransaction tx(deserialize, stream);
        BOOST_CHECK(stream.empty());
        BOOST_CHECK_EQUAL(tx.GetHash().GetHex(), row["txid"].get_str());
        CDataStream serialized(SER_NETWORK, PROTOCOL_VERSION);
        serialized << tx;
        BOOST_CHECK_EQUAL(HexStr(serialized), row["raw_tx"].get_str());
        return tx;
    };

    const CTransaction entry = read_tx(entry_row);
    const CTransaction announcement = read_tx(announcement_row);
    const CTransaction claim = read_tx(claim_row);
    const unsigned entry_vout = entry_row["vout"].get_int();
    const unsigned announcement_vout = announcement_row["vout"].get_int();
    BOOST_REQUIRE_GT(entry.vout.size(), entry_vout);
    BOOST_REQUIRE_GT(announcement.vout.size(), announcement_vout);
    BOOST_REQUIRE_EQUAL(claim.vin.size(), 1U);
    BOOST_REQUIRE_EQUAL(claim.vout.size(), 1U);

    BOOST_CHECK_EQUAL(entry.vout[entry_vout].nValue, entry_row["amount_base_units"].get_int64());
    BOOST_CHECK(IsDeadpoolEntry(entry.vout[entry_vout]));
    BOOST_CHECK_EQUAL(GetEntryNHash(entry.vout[entry_vout]).GetHex(), record["deadpoolid"].get_str());

    BOOST_CHECK_EQUAL(announcement.vout[announcement_vout].nValue, announcement_row["burn_base_units"].get_int64());
    const CAnnounce announce(announcement.vout[announcement_vout], announcement_row["height"].get_int());
    BOOST_CHECK_EQUAL(announce.NHash().GetHex(), record["deadpoolid"].get_str());

    BOOST_CHECK(claim.vin[0].prevout.hash == entry.GetHash());
    BOOST_CHECK_EQUAL(claim.vin[0].prevout.n, entry_vout);
    BOOST_CHECK_EQUAL(claim.vout[0].nValue, claim_row["payout_base_units"].get_int64());
    BOOST_CHECK_EQUAL(claim_row["height"].get_int() - announcement_row["height"].get_int(), 100);

    CScript::const_iterator script_pos = claim.vin[0].scriptSig.begin();
    opcodetype opcode;
    std::vector<unsigned char> claim_hash_bytes;
    BOOST_REQUIRE(claim.vin[0].scriptSig.GetOp(script_pos, opcode, claim_hash_bytes));
    BOOST_REQUIRE_EQUAL(claim_hash_bytes.size(), 32U);
    BOOST_CHECK(announce.ClaimHash() == uint256(claim_hash_bytes));
}

BOOST_AUTO_TEST_SUITE_END()
