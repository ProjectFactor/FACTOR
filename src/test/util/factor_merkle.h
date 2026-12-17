// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#ifndef FACTOR_TEST_UTIL_FACTOR_MERKLE_H
#define FACTOR_TEST_UTIL_FACTOR_MERKLE_H

#include <consensus/merkle.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/script.h>
#include <uint256.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

inline std::vector<unsigned char> FactorMerkleGenerationKey()
{
    std::vector<unsigned char> key(33, 3);
    key.front() = 2;
    return key;
}

inline std::vector<unsigned char> FactorMerkleSharedKey()
{
    std::vector<unsigned char> key(33, 4);
    key.front() = 2;
    return key;
}

inline std::vector<unsigned char> FactorMerkleAddressHash()
{
    return std::vector<unsigned char>(20, 0x42);
}

// These tests need a FACTOR-format header and a deterministic transaction
// Merkle tree. They do not validate the block's factoring proof.
inline CBlock MakeFactorMerkleTestBlock(size_t count = 9)
{
    assert(count >= 1 && count <= 9);
    CBlock block;
    block.nVersion = 1;
    block.nTime = 1650443545;
    block.nBits = 32;
    block.nP1.u8_begin_write()[1] = 0x80;

    for (size_t i = 0; i < count; ++i) {
        CMutableTransaction tx;
        tx.version = 2;
        tx.vin.emplace_back(COutPoint{Txid::FromUint256(uint256::ONE), static_cast<uint32_t>(i)});
        if (i == 0) {
            tx.vin[0].prevout.SetNull();
            tx.vin[0].scriptSig = CScript{} << 1 << OP_0;
        } else if (i == 2) {
            tx.vin[0].prevout = COutPoint{block.vtx[1]->GetHash(), 0};
        }

        CScript output;
        output << OP_TRUE;
        if (i == 0) output = CScript{} << FactorMerkleGenerationKey() << OP_CHECKSIG;
        if (i == 1 || i == 3) output = CScript{} << FactorMerkleSharedKey() << OP_CHECKSIG;
        tx.vout.emplace_back(0, std::move(output));
        if (i == 3) {
            tx.vout.emplace_back(0, CScript{} << OP_DUP << OP_HASH160 << FactorMerkleAddressHash()
                                               << OP_EQUALVERIFY << OP_CHECKSIG);
        }
        block.vtx.push_back(MakeTransactionRef(std::move(tx)));
    }
    block.hashMerkleRoot = BlockMerkleRoot(block);
    return block;
}

#endif // FACTOR_TEST_UTIL_FACTOR_MERKLE_H
