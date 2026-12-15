// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <test/data/factor_header_vectors.json.h>

#include <primitives/block.h>
#include <streams.h>
#include <univalue.h>
#include <util/strencodings.h>
#include <validation.h>

#include <boost/test/unit_test.hpp>

#include <cstddef>
#include <cstdint>

BOOST_AUTO_TEST_SUITE(factor_subsidy_tests)

BOOST_AUTO_TEST_CASE(historical_factor_rewards)
{
    UniValue vectors;
    BOOST_REQUIRE(vectors.read(json_tests::factor_header_vectors));
    const auto& headers = vectors["headers"].get_array();
    BOOST_REQUIRE_EQUAL(headers.size(), 23U);

    size_t checked{0};
    for (size_t i = 0; i < headers.size(); ++i) {
        const UniValue& row = headers[i];
        const int height = row["height"].getInt<int>();
        DataStream stream{ParseHex(row["raw_header"].get_str())};
        CBlockHeader header;
        stream >> header;
        BOOST_REQUIRE(stream.empty());

        // Genesis paid zero by construction; its header still has a factor
        // that produces a theoretical subsidy under the historical function.
        if (height == 0) continue;
        BOOST_TEST_CONTEXT("height=" << height) {
            BOOST_CHECK_EQUAL(GetBlockSubsidy(header), row["subsidy_base_units"].getInt<int64_t>());
        }
        ++checked;
    }
    BOOST_CHECK_EQUAL(checked, 22U);
}

BOOST_AUTO_TEST_CASE(template_and_mismatched_factors)
{
    CBlockHeader header;
    header.nBits = 32;
    header.nP1.SetNull();
    BOOST_CHECK_EQUAL(GetBlockSubsidy(header), 0);
    header.nP1 = uint1024S("0x1");
    BOOST_CHECK_EQUAL(GetBlockSubsidy(header), 0);

    header.nP1 = uint1024S("0x1") << 14;
    BOOST_CHECK_EQUAL(GetBlockSubsidy(header), 0);
    header.nP1 = uint1024S("0x1") << 16;
    BOOST_CHECK_EQUAL(GetBlockSubsidy(header), 0);

    header.nP1 = uint1024S("0x1") << 15;
    BOOST_CHECK_GT(GetBlockSubsidy(header), 0);
}

BOOST_AUTO_TEST_SUITE_END()
