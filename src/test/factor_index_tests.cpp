// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <test/data/factor_header_vectors.json.h>

#include <arith_uint256.h>
#include <chain.h>
#include <headerssync.h>
#include <primitives/block.h>
#include <streams.h>
#include <util/strencodings.h>

#include <boost/test/unit_test.hpp>
#include <univalue.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

BOOST_AUTO_TEST_SUITE(factor_index_tests)

BOOST_AUTO_TEST_CASE(historical_index_and_chainwork)
{
    UniValue vectors;
    BOOST_REQUIRE(vectors.read(json_tests::factor_header_vectors));
    const UniValue& rows{vectors["headers"]};
    BOOST_REQUIRE(rows.isArray());
    BOOST_REQUIRE_EQUAL(rows.size(), 23U);

    // Fixed work values from the v22 factor-size formula. Adjacent sampled
    // heights also have observed chainwork deltas in the historical fixture.
    constexpr std::array<std::pair<int, uint64_t>, 23> expected_work{{
        {0, 0xab70000000ULL}, {1, 0xab70000000ULL},
        {14000, 0x2bb00000000ULL}, {157247, 0xa6f000000000000ULL},
        {157248, 0xb0e000000000000ULL}, {157249, 0xb0e000000000000ULL},
        {167691, 0x144a000000000000ULL}, {167723, 0x144a000000000000ULL},
        {167823, 0x144a000000000000ULL}, {168671, 0x1310000000000000ULL},
        {168672, 0x1310000000000000ULL}, {168673, 0x1310000000000000ULL},
        {172157, 0xb0e000000000000ULL}, {172158, 0x930000000000000ULL},
        {172159, 0x930000000000000ULL}, {173500, 0x59980000000000ULL},
        {173501, 0x59980000000000ULL}, {173502, 0x59980000000000ULL},
        {173503, 0x59980000000000ULL}, {176063, 0x59980000000000ULL},
        {176064, 0x59980000000000ULL}, {176065, 0x59980000000000ULL},
        {185627, 0x4bc0000000000ULL},
    }};

    int previous_height{-1};
    arith_uint256 previous_chainwork;
    for (size_t i{0}; i < rows.size(); ++i) {
        const UniValue& row{rows[i]};
        const int height{row["height"].getInt<int>()};
        BOOST_REQUIRE_EQUAL(height, expected_work[i].first);
        DataStream raw{ParseHex(row["raw_header"].get_str())};
        CBlockHeader header;
        raw >> header;
        BOOST_REQUIRE(raw.empty());

        CBlockIndex index{header};
        index.nHeight = height;
        CBlockIndex parent;
        if (height != 0) {
            parent.phashBlock = &header.hashPrevBlock;
            index.pprev = &parent;
        }

        BOOST_CHECK(index.GetBlockHeader().GetHash() == header.GetHash());
        const CompressedHeader buffered{header};
        DataStream buffered_wire;
        buffered_wire << buffered.GetFullHeader(header.hashPrevBlock);
        BOOST_CHECK_EQUAL(HexStr(buffered_wire), row["raw_header"].get_str());
        BOOST_CHECK_EQUAL(index.nBits, row["nBits"].getInt<int>());
        BOOST_CHECK_EQUAL(index.nNonce, header.nNonce);
        BOOST_CHECK_EQUAL(index.wOffset, header.wOffset);
        BOOST_CHECK_EQUAL(index.nP1.ToString(), header.nP1.ToString());

        CDiskBlockIndex disk{&index};
        DataStream encoded;
        encoded << disk;
        CDiskBlockIndex decoded;
        encoded >> decoded;
        BOOST_REQUIRE(encoded.empty());
        BOOST_CHECK_EQUAL(decoded.nHeight, height);
        BOOST_CHECK_EQUAL(decoded.nBits, header.nBits);
        BOOST_CHECK_EQUAL(decoded.nNonce, header.nNonce);
        BOOST_CHECK_EQUAL(decoded.wOffset, header.wOffset);
        BOOST_CHECK_EQUAL(decoded.nP1.ToString(), header.nP1.ToString());
        BOOST_CHECK(decoded.ConstructBlockHash() == header.GetHash());

        const auto recorded_hex{uint256::FromHex(row["chainwork"].get_str())};
        BOOST_REQUIRE(recorded_hex.has_value());
        const arith_uint256 recorded_work{UintToArith256(*recorded_hex)};
        const arith_uint256 block_work{GetBlockProof(index)};
        BOOST_CHECK(block_work == GetBlockProof(header));
        BOOST_CHECK(block_work == arith_uint256{expected_work[i].second});
        if (height == 0) {
            BOOST_CHECK(block_work == recorded_work);
        } else if (height == previous_height + 1) {
            BOOST_CHECK(block_work == recorded_work - previous_chainwork);
        }
        previous_height = height;
        previous_chainwork = recorded_work;
    }
}

BOOST_AUTO_TEST_SUITE_END()
