// Copyright (c) 2012-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <common/bloom.h>

#include <chainparams.h>
#include <clientversion.h>
#include <common/system.h>
#include <key.h>
#include <key_io.h>
#include <merkleblock.h>
#include <primitives/block.h>
#include <random.h>
#include <serialize.h>
#include <span.h>
#include <streams.h>
#include <test/util/common.h>
#include <test/util/factor_merkle.h>
#include <test/util/random.h>
#include <test/util/setup_common.h>
#include <uint256.h>
#include <util/strencodings.h>

#include <initializer_list>
#include <vector>

#include <boost/test/unit_test.hpp>

using namespace util::hex_literals;

namespace bloom_tests {
struct BloomTest : public BasicTestingSetup {
    std::vector<unsigned char> RandomData();
};
} // namespace bloom_tests

BOOST_FIXTURE_TEST_SUITE(bloom_tests, BloomTest)

BOOST_AUTO_TEST_CASE(bloom_create_insert_serialize)
{
    CBloomFilter filter(3, 0.01, 0, BLOOM_UPDATE_ALL);

    BOOST_CHECK_MESSAGE( !filter.contains("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter should be empty!");
    filter.insert("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8);
    BOOST_CHECK_MESSAGE( filter.contains("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter doesn't contain just-inserted object!");
    // One bit different in first byte
    BOOST_CHECK_MESSAGE(!filter.contains("19108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter contains something it shouldn't!");

    filter.insert("b5a2c786d9ef4658287ced5914b37a1b4aa32eee"_hex_u8);
    BOOST_CHECK_MESSAGE(filter.contains("b5a2c786d9ef4658287ced5914b37a1b4aa32eee"_hex_u8), "Bloom filter doesn't contain just-inserted object (2)!");

    filter.insert("b9300670b4c5366e95b2699e8b18bc75e5f729c5"_hex_u8);
    BOOST_CHECK_MESSAGE(filter.contains("b9300670b4c5366e95b2699e8b18bc75e5f729c5"_hex_u8), "Bloom filter doesn't contain just-inserted object (3)!");

    DataStream stream{};
    stream << filter;

    constexpr auto expected{"03614e9b050000000000000001"_hex};
    BOOST_CHECK_EQUAL_COLLECTIONS(stream.begin(), stream.end(), expected.begin(), expected.end());

    BOOST_CHECK_MESSAGE( filter.contains("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter doesn't contain just-inserted object!");
}

BOOST_AUTO_TEST_CASE(bloom_create_insert_serialize_with_tweak)
{
    // Same test as bloom_create_insert_serialize, but we add a nTweak of 100
    CBloomFilter filter(3, 0.01, 2147483649UL, BLOOM_UPDATE_ALL);

    filter.insert("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8);
    BOOST_CHECK_MESSAGE( filter.contains("99108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter doesn't contain just-inserted object!");
    // One bit different in first byte
    BOOST_CHECK_MESSAGE(!filter.contains("19108ad8ed9bb6274d3980bab5a85c048f0950c8"_hex_u8), "Bloom filter contains something it shouldn't!");

    filter.insert("b5a2c786d9ef4658287ced5914b37a1b4aa32eee"_hex_u8);
    BOOST_CHECK_MESSAGE(filter.contains("b5a2c786d9ef4658287ced5914b37a1b4aa32eee"_hex_u8), "Bloom filter doesn't contain just-inserted object (2)!");

    filter.insert("b9300670b4c5366e95b2699e8b18bc75e5f729c5"_hex_u8);
    BOOST_CHECK_MESSAGE(filter.contains("b9300670b4c5366e95b2699e8b18bc75e5f729c5"_hex_u8), "Bloom filter doesn't contain just-inserted object (3)!");

    DataStream stream{};
    stream << filter;

    constexpr auto expected{"03ce4299050000000100008001"_hex};
    BOOST_CHECK_EQUAL_COLLECTIONS(stream.begin(), stream.end(), expected.begin(), expected.end());
}

BOOST_AUTO_TEST_CASE(bloom_create_insert_key)
{
    std::string strSecret = std::string("5Kg1gnAjaLfKiwhhPpGS3QfRg2m6awQvaj98JCZBZQ5SuS2F15C");
    CKey key = DecodeSecret(strSecret);
    CPubKey pubkey = key.GetPubKey();
    std::vector<unsigned char> vchPubKey(pubkey.begin(), pubkey.end());

    CBloomFilter filter(2, 0.001, 0, BLOOM_UPDATE_ALL);
    filter.insert(vchPubKey);
    uint160 hash = pubkey.GetID();
    filter.insert(hash);

    DataStream stream{};
    stream << filter;

    constexpr auto expected{"038fc16b080000000000000001"_hex};
    BOOST_CHECK_EQUAL_COLLECTIONS(stream.begin(), stream.end(), expected.begin(), expected.end());
}

BOOST_AUTO_TEST_CASE(bloom_match)
{
    // Synthetic FACTOR transaction data exercises each Bloom match route.
    const std::vector<unsigned char> signature(71, 0x30);
    const std::vector<unsigned char> pubkey{FactorMerkleGenerationKey()};
    const std::vector<unsigned char> first_address(20, 0x11);
    const std::vector<unsigned char> second_address(20, 0x22);
    const COutPoint prevout{Txid::FromUint256(uint256::ONE), 0};

    CMutableTransaction mutable_tx;
    mutable_tx.version = 2;
    mutable_tx.vin.emplace_back(prevout, CScript{} << signature << pubkey);
    mutable_tx.vout.emplace_back(1000000, CScript{} << OP_DUP << OP_HASH160 << first_address
                                                      << OP_EQUALVERIFY << OP_CHECKSIG);
    mutable_tx.vout.emplace_back(1000000, CScript{} << OP_DUP << OP_HASH160 << second_address
                                                      << OP_EQUALVERIFY << OP_CHECKSIG);
    const CTransaction tx{mutable_tx};
    const Txid txid{tx.GetHash()};

    CMutableTransaction mutable_spend;
    mutable_spend.version = 2;
    mutable_spend.vin.emplace_back(COutPoint{txid, 0});
    mutable_spend.vout.emplace_back(999000, CScript{} << OP_TRUE);
    const CTransaction spending_tx{mutable_spend};

    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(txid.ToUint256());
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(MakeUCharSpan(txid));
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(signature);
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(pubkey);
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(first_address);
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));
    BOOST_CHECK(filter.IsRelevantAndUpdate(spending_tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(second_address);
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(prevout);
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    DataStream encoded_prevout;
    encoded_prevout << prevout;
    filter.insert(MakeUCharSpan(encoded_prevout));
    BOOST_CHECK(filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(uint256::ZERO);
    BOOST_CHECK(!filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(std::vector<unsigned char>(20, 0x7f));
    BOOST_CHECK(!filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(COutPoint{prevout.hash, 1});
    BOOST_CHECK(!filter.IsRelevantAndUpdate(tx));

    filter = CBloomFilter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(COutPoint{Txid::FromUint256(uint256::ZERO), 0});
    BOOST_CHECK(!filter.IsRelevantAndUpdate(tx));
}

// Exercise Bloom matching with FACTOR-format headers and deterministic
// transactions. The header's factoring proof is outside these Merkle tests.
static void CheckFactorMerkleMatches(CMerkleBlock& proof, const CBlock& block,
                                     std::initializer_list<unsigned int> expected)
{
    BOOST_CHECK(proof.header.GetHash() == block.GetHash());
    std::vector<Txid> matches;
    std::vector<unsigned int> indexes;
    BOOST_CHECK(proof.txn.ExtractMatches(matches, indexes) == block.hashMerkleRoot);
    BOOST_REQUIRE_EQUAL(matches.size(), expected.size());
    BOOST_REQUIRE_EQUAL(indexes.size(), expected.size());
    BOOST_REQUIRE_EQUAL(proof.vMatchedTxn.size(), expected.size());
    size_t i{0};
    for (const unsigned int index : expected) {
        BOOST_CHECK_EQUAL(indexes[i], index);
        BOOST_CHECK(matches[i] == block.vtx[index]->GetHash());
        BOOST_CHECK_EQUAL(proof.vMatchedTxn[i].first, index);
        BOOST_CHECK(proof.vMatchedTxn[i].second == matches[i]);
        ++i;
    }
}

BOOST_AUTO_TEST_CASE(merkle_block_1)
{
    const CBlock block{MakeFactorMerkleTestBlock()};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(block.vtx[8]->GetHash().ToUint256());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {8});

    filter.insert(block.vtx[7]->GetHash().ToUint256());
    proof = CMerkleBlock(block, filter);
    CheckFactorMerkleMatches(proof, block, {7, 8});
}

BOOST_AUTO_TEST_CASE(merkle_block_2)
{
    const CBlock block{MakeFactorMerkleTestBlock(4)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(block.vtx[0]->GetHash().ToUint256());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {0});

    // The shared pay-to-pubkey output matches transactions 1 and 3.
    // BLOOM_UPDATE_ALL adds transaction 1's outpoint, matching its spend at 2.
    filter.insert(FactorMerkleSharedKey());
    proof = CMerkleBlock(block, filter);
    CheckFactorMerkleMatches(proof, block, {0, 1, 2, 3});
    BOOST_CHECK(filter.contains(COutPoint{block.vtx[1]->GetHash(), 0}));
}

BOOST_AUTO_TEST_CASE(merkle_block_2_with_update_none)
{
    const CBlock block{MakeFactorMerkleTestBlock(4)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_NONE);
    filter.insert(block.vtx[0]->GetHash().ToUint256());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {0});

    // Without updates, the spend at index 2 is not matched.
    filter.insert(FactorMerkleSharedKey());
    proof = CMerkleBlock(block, filter);
    CheckFactorMerkleMatches(proof, block, {0, 1, 3});
    BOOST_CHECK(!filter.contains(COutPoint{block.vtx[1]->GetHash(), 0}));
}

BOOST_AUTO_TEST_CASE(merkle_block_3_and_serialize)
{
    const CBlock block{MakeFactorMerkleTestBlock(1)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(block.vtx[0]->GetHash().ToUint256());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {0});
    BOOST_CHECK_EQUAL(GetSerializeSize(proof.header), 218U);

    DataStream encoded;
    encoded << proof;
    DataStream decoded_stream{encoded};
    CMerkleBlock decoded;
    decoded_stream >> decoded;
    BOOST_CHECK(decoded_stream.empty());
    BOOST_CHECK(decoded.header.GetHash() == block.GetHash());

    std::vector<Txid> matches;
    std::vector<unsigned int> indexes;
    BOOST_CHECK(decoded.txn.ExtractMatches(matches, indexes) == block.hashMerkleRoot);
    BOOST_REQUIRE_EQUAL(matches.size(), 1U);
    BOOST_REQUIRE_EQUAL(indexes.size(), 1U);
    BOOST_CHECK(matches[0] == block.vtx[0]->GetHash());
    BOOST_CHECK_EQUAL(indexes[0], 0U);
}

BOOST_AUTO_TEST_CASE(merkle_block_4)
{
    const CBlock block{MakeFactorMerkleTestBlock(7)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_ALL);
    filter.insert(block.vtx[6]->GetHash().ToUint256());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {6});

    filter.insert(block.vtx[3]->GetHash().ToUint256());
    proof = CMerkleBlock(block, filter);
    CheckFactorMerkleMatches(proof, block, {3, 6});
}

BOOST_AUTO_TEST_CASE(merkle_block_4_test_p2pubkey_only)
{
    const CBlock block{MakeFactorMerkleTestBlock(7)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_P2PUBKEY_ONLY);
    filter.insert(FactorMerkleGenerationKey());
    filter.insert(FactorMerkleAddressHash());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {0, 3});

    // The generation output is pay-to-pubkey; transaction 3's matched
    // address output is pay-to-pubkey-hash and must not update this filter.
    BOOST_CHECK(filter.contains(COutPoint{block.vtx[0]->GetHash(), 0}));
    BOOST_CHECK(!filter.contains(COutPoint{block.vtx[3]->GetHash(), 1}));
}

BOOST_AUTO_TEST_CASE(merkle_block_4_test_update_none)
{
    const CBlock block{MakeFactorMerkleTestBlock(7)};
    CBloomFilter filter(10, 0.000001, 0, BLOOM_UPDATE_NONE);
    filter.insert(FactorMerkleGenerationKey());
    filter.insert(FactorMerkleAddressHash());

    CMerkleBlock proof(block, filter);
    CheckFactorMerkleMatches(proof, block, {0, 3});
    BOOST_CHECK(!filter.contains(COutPoint{block.vtx[0]->GetHash(), 0}));
    BOOST_CHECK(!filter.contains(COutPoint{block.vtx[3]->GetHash(), 1}));
}

std::vector<unsigned char> BloomTest::RandomData()
{
    uint256 r = m_rng.rand256();
    return std::vector<unsigned char>(r.begin(), r.end());
}

BOOST_AUTO_TEST_CASE(rolling_bloom)
{
    SeedRandomForTest(SeedRand::ZEROS);

    // last-100-entry, 1% false positive:
    CRollingBloomFilter rb1(100, 0.01);

    // Overfill:
    static const int DATASIZE=399;
    std::vector<unsigned char> data[DATASIZE];
    for (int i = 0; i < DATASIZE; i++) {
        data[i] = RandomData();
        rb1.insert(data[i]);
    }
    // Last 100 guaranteed to be remembered:
    for (int i = 299; i < DATASIZE; i++) {
        BOOST_CHECK(rb1.contains(data[i]));
    }

    // false positive rate is 1%, so we should get about 100 hits if
    // testing 10,000 random keys. We get worst-case false positive
    // behavior when the filter is as full as possible, which is
    // when we've inserted one minus an integer multiple of nElement*2.
    unsigned int nHits = 0;
    for (int i = 0; i < 10000; i++) {
        if (rb1.contains(RandomData()))
            ++nHits;
    }
    // Expect about 100 hits
    BOOST_CHECK_EQUAL(nHits, 71U);

    BOOST_CHECK(rb1.contains(data[DATASIZE-1]));
    rb1.reset();
    BOOST_CHECK(!rb1.contains(data[DATASIZE-1]));

    // Now roll through data, make sure last 100 entries
    // are always remembered:
    for (int i = 0; i < DATASIZE; i++) {
        if (i >= 100)
            BOOST_CHECK(rb1.contains(data[i-100]));
        rb1.insert(data[i]);
        BOOST_CHECK(rb1.contains(data[i]));
    }

    // Insert 999 more random entries:
    for (int i = 0; i < 999; i++) {
        std::vector<unsigned char> d = RandomData();
        rb1.insert(d);
        BOOST_CHECK(rb1.contains(d));
    }
    // Sanity check to make sure the filter isn't just filling up:
    nHits = 0;
    for (int i = 0; i < DATASIZE; i++) {
        if (rb1.contains(data[i]))
            ++nHits;
    }
    // Expect about 5 false positives
    BOOST_CHECK_EQUAL(nHits, 3U);

    // last-1000-entry, 0.01% false positive:
    CRollingBloomFilter rb2(1000, 0.001);
    for (int i = 0; i < DATASIZE; i++) {
        rb2.insert(data[i]);
    }
    // ... room for all of them:
    for (int i = 0; i < DATASIZE; i++) {
        BOOST_CHECK(rb2.contains(data[i]));
    }
}

BOOST_AUTO_TEST_SUITE_END()
