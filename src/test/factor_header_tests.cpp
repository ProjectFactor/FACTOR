// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <test/data/factor_header_vectors.json.h>

#include <crypto/common.h>
#include <primitives/block.h>
#include <streams.h>
#include <univalue.h>
#include <util/strencodings.h>

#include <boost/test/unit_test.hpp>

#include <bit>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

BOOST_AUTO_TEST_SUITE(factor_header_tests)

BOOST_AUTO_TEST_CASE(historical_wire_headers_and_hashes)
{
    UniValue vectors;
    BOOST_REQUIRE(vectors.read(json_tests::factor_header_vectors));
    BOOST_REQUIRE(vectors.isObject());
    const auto& headers = vectors["headers"].get_array();
    BOOST_REQUIRE_EQUAL(headers.size(), 23U);
    BOOST_CHECK_EQUAL(headers[0]["hash"].get_str(), "79cb40f8075b0e3dc2bc468c5ce2a7acbe0afd36c6c3d3a134ea692edac7de49");
    BOOST_CHECK_EQUAL(headers[headers.size() - 1]["height"].getInt<int>(), 185627);

    for (size_t i = 0; i < headers.size(); ++i) {
        const UniValue& vector = headers[i];
        BOOST_TEST_CONTEXT("height=" << vector["height"].getInt<int>()) {
            const std::string raw_hex = vector["raw_header"].get_str();
            const std::vector<unsigned char> raw = ParseHex(raw_hex);
            BOOST_REQUIRE_EQUAL(raw.size(), 218U);

            DataStream input{raw};
            CBlockHeader header;
            input >> header;
            BOOST_CHECK(input.empty());

            BOOST_CHECK_EQUAL(GetSerializeSize(header), 218U);
            BOOST_CHECK_EQUAL(header.GetHash().ToString(), vector["hash"].get_str());
            BOOST_CHECK_EQUAL(header.nBits, vector["nBits"].getInt<int>());

            // Check each field boundary and signed offset independently of the round trip.
            BOOST_CHECK_EQUAL(HexStr(std::span{header.nP1.u8_begin(), 128}), raw_hex.substr(0, 256));
            BOOST_CHECK_EQUAL(HexStr(std::span{header.hashPrevBlock.begin(), 32}), raw_hex.substr(256, 64));
            BOOST_CHECK_EQUAL(HexStr(std::span{header.hashMerkleRoot.begin(), 32}), raw_hex.substr(320, 64));
            BOOST_CHECK_EQUAL(header.nNonce, ReadLE64(raw.data() + 192));
            BOOST_CHECK_EQUAL(header.wOffset, std::bit_cast<int64_t>(ReadLE64(raw.data() + 200)));
            BOOST_CHECK_EQUAL(header.nVersion, std::bit_cast<int32_t>(ReadLE32(raw.data() + 208)));
            BOOST_CHECK_EQUAL(header.nTime, ReadLE32(raw.data() + 212));
            BOOST_CHECK_EQUAL(header.nBits, ReadLE16(raw.data() + 216));

            DataStream output;
            output << header;
            BOOST_CHECK_EQUAL(HexStr(std::span{output.data(), output.size()}), raw_hex);

            uint1024 parsed_factor = uint1024S(header.nP1.ToString());
            BOOST_CHECK_EQUAL(HexStr(std::span{parsed_factor.u8_begin(), 128}), raw_hex.substr(0, 256));
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
