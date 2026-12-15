// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <coins.h>
#include <compressor.h>
#include <consensus/amount.h>
#include <script/script.h>
#include <streams.h>
#include <undo.h>
#include <util/strencodings.h>

#include <cstdint>
#include <ios>
#include <limits>

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(factor_amount_tests)

BOOST_AUTO_TEST_CASE(money_range_and_historical_legacy_bytes)
{
    static_assert(COIN == 100'000'000);
    static_assert(MAX_MONEY == 4'611'686'018'400'000'000LL);
    BOOST_CHECK(!MoneyRange(-1));
    BOOST_CHECK(MoneyRange(0));
    BOOST_CHECK(MoneyRange(MAX_MONEY));
    BOOST_CHECK(!MoneyRange(MAX_MONEY + 1));

    struct Vector {
        CAmount amount;
        uint64_t code;
        const char* disk_hex;
    };
    // Includes the largest output observed in the fixed December 9 chain copy.
    const Vector vectors[]{
        {0, 0, "00"},
        {1, 1, "01"},
        {COIN, 9, "09"},
        {50 * COIN, 50, "32"},
        {11'695'199'992'500LL, 1'052'567'999'323ULL, "9dd08ec3a55b"},
        {MAX_MONEY, 415'051'741'659ULL, "8b89978af25b"},
        {2'049'638'230'412'172'402LL, std::numeric_limits<uint64_t>::max() - 4, "80fefefefefefefefe7b"},
    };

    for (const auto& vector : vectors) {
        uint64_t code{};
        uint64_t amount{};
        BOOST_REQUIRE(TryCompressAmount(vector.amount, code));
        BOOST_CHECK_EQUAL(code, vector.code);
        BOOST_REQUIRE(TryDecompressAmount(code, amount));
        BOOST_CHECK_EQUAL(amount, static_cast<uint64_t>(vector.amount));

        DataStream stream{};
        stream << Using<AmountCompression>(vector.amount);
        BOOST_CHECK_EQUAL(HexStr(stream), vector.disk_hex);
        CAmount decoded{-1};
        stream >> Using<AmountCompression>(decoded);
        BOOST_CHECK_EQUAL(decoded, vector.amount);
    }
}

BOOST_AUTO_TEST_CASE(extended_amount_coin_and_undo)
{
    constexpr CAmount first_extended{2'049'638'230'412'172'403LL};
    DataStream first_extended_bytes{};
    first_extended_bytes << Using<AmountCompression>(first_extended);
    BOOST_CHECK_EQUAL(HexStr(first_extended_bytes), "80aae59ce11e731cc7711cc7711c");
    CAmount first_extended_decoded{-1};
    first_extended_bytes >> Using<AmountCompression>(first_extended_decoded);
    BOOST_CHECK_EQUAL(first_extended_decoded, first_extended);

    constexpr CAmount amount{MAX_MONEY - 1};
    uint64_t legacy_code{};
    BOOST_CHECK(!TryCompressAmount(amount, legacy_code));
    BOOST_CHECK_THROW(CompressAmount(amount), std::ios_base::failure);

    DataStream encoded{};
    encoded << Using<AmountCompression>(amount);
    BOOST_CHECK_EQUAL(HexStr(encoded), "80aae59ce11eff175efeffffff3f");
    CAmount decoded{-1};
    encoded >> Using<AmountCompression>(decoded);
    BOOST_CHECK_EQUAL(decoded, amount);

    const CScript script = CScript{} << OP_TRUE;
    const Coin original{CTxOut{amount, script}, 123, true};
    DataStream coin_bytes{};
    coin_bytes << original;
    Coin restored;
    coin_bytes >> restored;
    BOOST_CHECK_EQUAL(restored.out.nValue, amount);
    BOOST_CHECK(restored.out.scriptPubKey == script);
    BOOST_CHECK_EQUAL(restored.nHeight, 123U);
    BOOST_CHECK(restored.fCoinBase);

    CTxUndo undo;
    undo.vprevout.push_back(original);
    DataStream undo_bytes{};
    undo_bytes << undo;
    CTxUndo restored_undo;
    undo_bytes >> restored_undo;
    BOOST_REQUIRE_EQUAL(restored_undo.vprevout.size(), 1U);
    BOOST_CHECK_EQUAL(restored_undo.vprevout[0].out.nValue, amount);
    BOOST_CHECK(restored_undo.vprevout[0].out.scriptPubKey == script);
    BOOST_CHECK_EQUAL(restored_undo.vprevout[0].nHeight, 123U);
    BOOST_CHECK(restored_undo.vprevout[0].fCoinBase);
}

BOOST_AUTO_TEST_CASE(reject_invalid_amount_encodings)
{
    const auto read_amount = [](DataStream& stream) {
        CAmount amount{-1};
        stream >> Using<AmountCompression>(amount);
    };

    DataStream truncated{};
    truncated << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    BOOST_CHECK_THROW(read_amount(truncated), std::ios_base::failure);

    DataStream out_of_range{};
    out_of_range << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    out_of_range << static_cast<uint64_t>(MAX_MONEY) + 1;
    BOOST_CHECK_THROW(read_amount(out_of_range), std::ios_base::failure);

    DataStream duplicate_form{};
    duplicate_form << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    duplicate_form << static_cast<uint64_t>(MAX_MONEY);
    BOOST_CHECK_THROW(read_amount(duplicate_form), std::ios_base::failure);

    DataStream invalid_legacy{};
    invalid_legacy << VARINT(AMOUNT_COMPRESSION_ESCAPE + 10);
    BOOST_CHECK_THROW(read_amount(invalid_legacy), std::ios_base::failure);
    BOOST_CHECK_THROW(DecompressAmount(AMOUNT_COMPRESSION_ESCAPE), std::ios_base::failure);

    uint64_t code{};
    BOOST_CHECK(!TryCompressAmount(static_cast<uint64_t>(MAX_MONEY) + 1, code));
    BOOST_CHECK(!TryCompressAmount(2'049'638'230'412'172'403ULL, code));
    CAmount negative{-1};
    DataStream output{};
    BOOST_CHECK_THROW(output << Using<AmountCompression>(negative), std::ios_base::failure);
}

BOOST_AUTO_TEST_SUITE_END()
