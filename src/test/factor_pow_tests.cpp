// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <test/data/factor_header_vectors.json.h>

#include <pow.h>
#include <primitives/block.h>
#include <streams.h>
#include <univalue.h>
#include <util/strencodings.h>

#include <boost/test/unit_test.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>

BOOST_AUTO_TEST_SUITE(factor_pow_tests)

BOOST_AUTO_TEST_CASE(historical_factoring_proofs)
{
    UniValue vectors;
    BOOST_REQUIRE(vectors.read(json_tests::factor_header_vectors));
    const auto& headers = vectors["headers"].get_array();
    BOOST_REQUIRE_EQUAL(headers.size(), 23U);

    Consensus::Params params{};
    params.hashRounds = 1;
    params.MillerRabinRounds = 50;

    size_t checked{0};
    CBlockHeader tip;
    bool found_tip{false};
    for (size_t i = 0; i < headers.size(); ++i) {
        const UniValue& row = headers[i];
        const int height = row["height"].getInt<int>();
        DataStream input{ParseHex(row["raw_header"].get_str())};
        CBlockHeader block;
        input >> block;
        BOOST_REQUIRE(input.empty());
        BOOST_TEST_CONTEXT("height=" << height) {
            BOOST_CHECK(CheckProofOfWork(block, params));
        }
        ++checked;
        if (height == 185627) {
            tip = block;
            found_tip = true;
        }
    }
    BOOST_REQUIRE_EQUAL(checked, 23U);
    BOOST_REQUIRE(found_tip);

    CBlockHeader invalid{tip};
    invalid.nBits = 0;
    BOOST_CHECK(!CheckProofOfWork(invalid, params));
    BOOST_CHECK_EQUAL(gHash(invalid, params).bits(), 0U);
    invalid.nBits = 1024;
    BOOST_CHECK(!CheckProofOfWork(invalid, params));
    BOOST_CHECK_EQUAL(gHash(invalid, params).bits(), 0U);

    invalid = tip;
    invalid.nP1.SetNull();
    BOOST_CHECK(!CheckProofOfWork(invalid, params));

    invalid = tip;
    invalid.nP1.u8_begin_write()[0] ^= 0x02;
    BOOST_CHECK(!CheckProofOfWork(invalid, params));

    invalid = tip;
    invalid.wOffset = 16 * invalid.nBits + 1;
    BOOST_CHECK(!CheckProofOfWork(invalid, params));

    invalid = tip;
    invalid.wOffset = std::numeric_limits<int64_t>::min();
    BOOST_CHECK(!CheckProofOfWork(invalid, params));
}

BOOST_AUTO_TEST_SUITE_END()
