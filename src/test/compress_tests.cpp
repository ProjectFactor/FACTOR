// Copyright (c) 2012-2020 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <amount.h>
#include <clientversion.h>
#include <coins.h>
#include <compressor.h>
#include <script/standard.h>
#include <streams.h>
#include <test/util/setup_common.h>
#include <undo.h>
#include <util/strencodings.h>

#include <stdint.h>

#include <algorithm>

#include <boost/test/unit_test.hpp>

// amounts 0.00000001 .. 0.00100000
#define NUM_MULTIPLES_UNIT 100000

// amounts 0.01 .. 100.00
#define NUM_MULTIPLES_CENT 10000

// amounts 1 .. 10000
#define NUM_MULTIPLES_1BTC 10000

// amounts 50 .. 21000000
#define NUM_MULTIPLES_50BTC 420000

BOOST_FIXTURE_TEST_SUITE(compress_tests, BasicTestingSetup)

bool static TestEncode(uint64_t in) {
    return in == DecompressAmount(CompressAmount(in));
}

bool static TestDecode(uint64_t in) {
    return in == CompressAmount(DecompressAmount(in));
}

bool static TestPair(uint64_t dec, uint64_t enc) {
    return CompressAmount(dec) == enc &&
           DecompressAmount(enc) == dec;
}

bool static TestLegacyBytes(CAmount amount, uint64_t legacy_code)
{
    CDataStream encoded(SER_DISK, CLIENT_VERSION);
    encoded << Using<AmountCompression>(amount);
    CDataStream legacy(SER_DISK, CLIENT_VERSION);
    legacy << VARINT(legacy_code);
    return encoded.size() == legacy.size() &&
           std::equal(encoded.begin(), encoded.end(), legacy.begin());
}

bool static TestAmountRoundtrip(CAmount amount)
{
    CDataStream stream(SER_DISK, CLIENT_VERSION);
    stream << Using<AmountCompression>(amount);
    CAmount decoded{-1};
    stream >> Using<AmountCompression>(decoded);
    return decoded == amount;
}

BOOST_AUTO_TEST_CASE(compress_amounts)
{
    BOOST_CHECK(TestPair(            0,       0x0));
    BOOST_CHECK(TestPair(            1,       0x1));
    BOOST_CHECK(TestPair(         CENT,       0x7));
    BOOST_CHECK(TestPair(         COIN,       0x9));
    BOOST_CHECK(TestPair(      50*COIN,      0x32));
    BOOST_CHECK(TestPair(21000000*COIN, 0x1406f40));
    // Direct legacy codes stop fitting before MAX_MONEY; the disk formatter
    // extends the encoding for those valid FACTOR amounts.
    BOOST_REQUIRE(MoneyRange(MAX_MONEY - 1));
    uint64_t compressed;
    BOOST_CHECK(TestPair(2049638230412172402ULL, 18446744073709551611ULL));
    BOOST_CHECK(!TryCompressAmount(2049638230412172403ULL, compressed));
    BOOST_CHECK_THROW(CompressAmount(MAX_MONEY - 1), std::ios_base::failure);
    BOOST_CHECK(TestEncode(MAX_MONEY));
    BOOST_CHECK(TestLegacyBytes(0, 0));
    BOOST_CHECK(TestLegacyBytes(1, 1));
    BOOST_CHECK(TestLegacyBytes(COIN, 9));
    BOOST_CHECK(TestLegacyBytes(50 * COIN, 0x32));
    BOOST_CHECK(TestLegacyBytes(MAX_MONEY, 415051741659ULL));
    BOOST_CHECK(TestLegacyBytes(2049638230412172402ULL, 18446744073709551611ULL));
    BOOST_CHECK(TestAmountRoundtrip(2049638230412172403ULL));
    BOOST_CHECK(TestAmountRoundtrip(MAX_MONEY - 1));

    for (uint64_t i = 1; i <= NUM_MULTIPLES_UNIT; i++)
        BOOST_CHECK(TestEncode(i));

    for (uint64_t i = 1; i <= NUM_MULTIPLES_CENT; i++)
        BOOST_CHECK(TestEncode(i * CENT));

    for (uint64_t i = 1; i <= NUM_MULTIPLES_1BTC; i++)
        BOOST_CHECK(TestEncode(i * COIN));

    for (uint64_t i = 1; i <= NUM_MULTIPLES_50BTC; i++)
        BOOST_CHECK(TestEncode(i * 50 * COIN));

    for (uint64_t i = 0; i < 100000; i++)
        BOOST_CHECK(TestDecode(i));
}

BOOST_AUTO_TEST_CASE(extended_amount_storage)
{
    const CAmount amount = MAX_MONEY - 1;
    CDataStream encoded(SER_DISK, CLIENT_VERSION);
    encoded << Using<AmountCompression>(amount);
    // Pinned disk bytes: escape VARINT followed by the raw little-endian amount.
    BOOST_CHECK_EQUAL(HexStr(encoded), "80aae59ce11eff175efeffffff3f");

    const CScript script = CScript() << OP_TRUE;
    const Coin original{CTxOut{amount, script}, 123, true};
    CDataStream coin_bytes(SER_DISK, CLIENT_VERSION);
    coin_bytes << original;
    Coin restored;
    coin_bytes >> restored;
    BOOST_CHECK_EQUAL(restored.out.nValue, amount);
    BOOST_CHECK(restored.out.scriptPubKey == script);
    BOOST_CHECK_EQUAL(restored.nHeight, 123U);
    BOOST_CHECK(restored.fCoinBase);

    CTxUndo undo;
    undo.vprevout.push_back(original);
    CDataStream undo_bytes(SER_DISK, CLIENT_VERSION);
    undo_bytes << undo;
    CTxUndo restored_undo;
    undo_bytes >> restored_undo;
    BOOST_REQUIRE_EQUAL(restored_undo.vprevout.size(), 1U);
    BOOST_CHECK_EQUAL(restored_undo.vprevout[0].out.nValue, amount);
    BOOST_CHECK(restored_undo.vprevout[0].out.scriptPubKey == script);
    BOOST_CHECK_EQUAL(restored_undo.vprevout[0].nHeight, 123U);
    BOOST_CHECK(restored_undo.vprevout[0].fCoinBase);
}

BOOST_AUTO_TEST_CASE(reject_invalid_amount_storage)
{
    const auto read_amount = [](CDataStream& stream) {
        CAmount amount{-1};
        stream >> Using<AmountCompression>(amount);
    };

    CDataStream truncated(SER_DISK, CLIENT_VERSION);
    truncated << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    BOOST_CHECK_THROW(read_amount(truncated), std::ios_base::failure);

    CDataStream out_of_range(SER_DISK, CLIENT_VERSION);
    out_of_range << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    out_of_range << static_cast<uint64_t>(MAX_MONEY) + 1;
    BOOST_CHECK_THROW(read_amount(out_of_range), std::ios_base::failure);

    CDataStream duplicate_form(SER_DISK, CLIENT_VERSION);
    duplicate_form << VARINT(AMOUNT_COMPRESSION_ESCAPE);
    duplicate_form << static_cast<uint64_t>(MAX_MONEY);
    BOOST_CHECK_THROW(read_amount(duplicate_form), std::ios_base::failure);

    CDataStream invalid_legacy(SER_DISK, CLIENT_VERSION);
    invalid_legacy << VARINT(AMOUNT_COMPRESSION_ESCAPE + 10);
    BOOST_CHECK_THROW(read_amount(invalid_legacy), std::ios_base::failure);

    CAmount negative{-1};
    CDataStream output(SER_DISK, CLIENT_VERSION);
    BOOST_CHECK_THROW(output << Using<AmountCompression>(negative), std::ios_base::failure);
    BOOST_CHECK_THROW(DecompressAmount(AMOUNT_COMPRESSION_ESCAPE), std::ios_base::failure);
}

BOOST_AUTO_TEST_CASE(compress_script_to_ckey_id)
{
    // case CKeyID
    CKey key;
    key.MakeNewKey(true);
    CPubKey pubkey = key.GetPubKey();

    CScript script = CScript() << OP_DUP << OP_HASH160 << ToByteVector(pubkey.GetID()) << OP_EQUALVERIFY << OP_CHECKSIG;
    BOOST_CHECK_EQUAL(script.size(), 25U);

    CompressedScript out;
    bool done = CompressScript(script, out);
    BOOST_CHECK_EQUAL(done, true);

    // Check compressed script
    BOOST_CHECK_EQUAL(out.size(), 21U);
    BOOST_CHECK_EQUAL(out[0], 0x00);
    BOOST_CHECK_EQUAL(memcmp(out.data() + 1, script.data() + 3, 20), 0); // compare the 20 relevant chars of the CKeyId in the script
}

BOOST_AUTO_TEST_CASE(compress_script_to_cscript_id)
{
    // case CScriptID
    CScript script, redeemScript;
    script << OP_HASH160 << ToByteVector(CScriptID(redeemScript)) << OP_EQUAL;
    BOOST_CHECK_EQUAL(script.size(), 23U);

    CompressedScript out;
    bool done = CompressScript(script, out);
    BOOST_CHECK_EQUAL(done, true);

    // Check compressed script
    BOOST_CHECK_EQUAL(out.size(), 21U);
    BOOST_CHECK_EQUAL(out[0], 0x01);
    BOOST_CHECK_EQUAL(memcmp(out.data() + 1, script.data() + 2, 20), 0); // compare the 20 relevant chars of the CScriptId in the script
}

BOOST_AUTO_TEST_CASE(compress_script_to_compressed_pubkey_id)
{
    CKey key;
    key.MakeNewKey(true); // case compressed PubKeyID

    CScript script = CScript() << ToByteVector(key.GetPubKey()) << OP_CHECKSIG; // COMPRESSED_PUBLIC_KEY_SIZE (33)
    BOOST_CHECK_EQUAL(script.size(), 35U);

    CompressedScript out;
    bool done = CompressScript(script, out);
    BOOST_CHECK_EQUAL(done, true);

    // Check compressed script
    BOOST_CHECK_EQUAL(out.size(), 33U);
    BOOST_CHECK_EQUAL(memcmp(out.data(), script.data() + 1, 1), 0);
    BOOST_CHECK_EQUAL(memcmp(out.data() + 1, script.data() + 2, 32), 0); // compare the 32 chars of the compressed CPubKey
}

BOOST_AUTO_TEST_CASE(compress_script_to_uncompressed_pubkey_id)
{
    CKey key;
    key.MakeNewKey(false); // case uncompressed PubKeyID
    CScript script =  CScript() << ToByteVector(key.GetPubKey()) << OP_CHECKSIG; // PUBLIC_KEY_SIZE (65)
    BOOST_CHECK_EQUAL(script.size(), 67U);                   // 1 char code + 65 char pubkey + OP_CHECKSIG

    CompressedScript out;
    bool done = CompressScript(script, out);
    BOOST_CHECK_EQUAL(done, true);

    // Check compressed script
    BOOST_CHECK_EQUAL(out.size(), 33U);
    BOOST_CHECK_EQUAL(memcmp(out.data() + 1, script.data() + 2, 32), 0); // first 32 chars of CPubKey are copied into out[1:]
    BOOST_CHECK_EQUAL(out[0], 0x04 | (script[65] & 0x01)); // least significant bit (lsb) of last char of pubkey is mapped into out[0]
}

BOOST_AUTO_TEST_SUITE_END()
