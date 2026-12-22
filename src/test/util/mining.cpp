// Copyright (c) 2019-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <test/util/mining.h>

#include <addresstype.h>
#include <chain.h>
#include <chainparams.h>
#include <consensus/merkle.h>
#include <consensus/validation.h>
#include <interfaces/mining.h>
#include <key_io.h>
#include <node/context.h>
#include <pow.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/script.h>
#include <sync.h>
#include <test/util/script.h>
#include <uint256.h>
#include <util/check.h>
#include <validation.h>
#include <validationinterface.h>
#include <versionbits.h>

#include <gmp.h>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

using node::NodeContext;

namespace {

// Test-only Pollard rho solver, carried forward from FACTOR's v22 test helper.
// Consensus still verifies the full submitted proof in CheckProofOfWork.
bool FactorCandidate(mpz_t factor, const mpz_t n)
{
    if (mpz_probab_prime_p(n, 25) != 0) return false;

    mpz_t x, y, g, temp;
    mpz_inits(x, y, g, temp, nullptr);
    mpz_set_ui(x, 2);
    mpz_set_ui(y, 2);
    mpz_set_ui(g, 1);

    const auto step = [&n](mpz_t z) {
        mpz_mul(z, z, z);
        mpz_add_ui(z, z, 1);
        mpz_mod(z, z, n);
    };
    while (mpz_cmp_ui(g, 1) == 0) {
        step(x);
        step(y);
        step(y);
        mpz_sub(temp, x, y);
        mpz_gcd(g, temp, n);
    }

    bool valid = mpz_cmp(g, n) != 0;
    if (valid) {
        mpz_divexact(temp, n, g);
        valid = mpz_probab_prime_p(g, 30) != 0 && mpz_probab_prime_p(temp, 30) != 0;
        if (valid) {
            if (mpz_cmp(g, temp) > 0) mpz_swap(g, temp);
            mpz_set(factor, g);
        }
    }
    mpz_clears(x, y, g, temp, nullptr);
    return valid;
}

} // namespace

void SolveBlock(CBlock& block, const Consensus::Params& params)
{
    // The local test solver is deliberately limited to low-difficulty headers.
    assert(block.nBits > 0 && block.nBits <= 64);
    const int expected_factor_bits = (block.nBits + 1) / 2;
    const uint64_t small_primes = 3ULL * 5 * 7 * 11 * 13 * 17 * 19 * 23 * 29 * 31 * 37 * 41 * 43 * 47;

    mpz_t W, n, factor, gcd_value, small_primes_z;
    mpz_inits(W, n, factor, gcd_value, small_primes_z, nullptr);
    // mpz_gcd_ui takes unsigned long, which is only 32 bits on Windows.
    mpz_import(small_primes_z, 1, 1, sizeof(small_primes), 0, 0, &small_primes);
    for (uint64_t nonce = 0; ; ++nonce) {
        block.nNonce = nonce;
        block.nP1.SetNull();
        block.wOffset = 0;
        const uint1024 w = gHash(block, params);
        mpz_import(W, 16, -1, 8, 0, 0, w.u64_begin());
        if (mpz_sizeinbase(W, 2) != block.nBits) continue;

        const uint64_t odd_adjustment = mpz_even_p(W) ? 1 : 0;
        for (int64_t delta = 0; delta < 16LL * block.nBits; delta += 2) {
            for (int direction : {1, -1}) {
                const uint64_t distance = delta + odd_adjustment;
                if (direction > 0) {
                    mpz_add_ui(n, W, distance);
                } else {
                    if (mpz_cmp_ui(W, distance) <= 0) continue;
                    mpz_sub_ui(n, W, distance);
                }
                if (mpz_sizeinbase(n, 2) != block.nBits) continue;
                mpz_gcd(gcd_value, n, small_primes_z);
                if (mpz_cmp_ui(gcd_value, 1) != 0) continue;
                if (!FactorCandidate(factor, n)) continue;
                if (mpz_sizeinbase(factor, 2) != static_cast<size_t>(expected_factor_bits)) continue;

                block.nP1.SetNull();
                size_t words{0};
                mpz_export(block.nP1.u8_begin_write(), &words, -1, 8, 0, 0, factor);
                block.wOffset = direction * static_cast<int64_t>(distance);
                assert(CheckProofOfWork(block, params));
                mpz_clears(W, n, factor, gcd_value, small_primes_z, nullptr);
                return;
            }
        }
        assert(nonce < std::numeric_limits<uint64_t>::max());
    }
}

COutPoint generatetoaddress(const NodeContext& node, const std::string& address)
{
    const auto dest = DecodeDestination(address);
    assert(IsValidDestination(dest));
    return MineBlock(node, {
        .coinbase_output_script = GetScriptForDestination(dest),
    });
}

std::vector<std::shared_ptr<CBlock>> CreateBlockChain(size_t total_height, const CChainParams& params)
{
    std::vector<std::shared_ptr<CBlock>> ret{total_height};
    auto time{params.GenesisBlock().nTime};
    // NOTE: here `height` does not correspond to the block height but the block height - 1.
    for (size_t height{0}; height < total_height; ++height) {
        CBlock& block{*(ret.at(height) = std::make_shared<CBlock>())};

        CMutableTransaction coinbase_tx;
        coinbase_tx.nLockTime = static_cast<uint32_t>(height);
        coinbase_tx.vin.resize(1);
        coinbase_tx.vin[0].prevout.SetNull();
        coinbase_tx.vin[0].nSequence = CTxIn::MAX_SEQUENCE_NONFINAL; // Make sure timelock is enforced.
        coinbase_tx.vout.resize(1);
        coinbase_tx.vout[0].scriptPubKey = P2WSH_OP_TRUE;
        // Always include OP_0 as a dummy extraNonce.
        coinbase_tx.vin[0].scriptSig = CScript() << (height + 1) << OP_0;
        block.vtx = {MakeTransactionRef(std::move(coinbase_tx))};

        block.nVersion = VERSIONBITS_LAST_OLD_BLOCK_VERSION;
        block.hashPrevBlock = (height >= 1 ? *ret.at(height - 1) : params.GenesisBlock()).GetHash();
        block.hashMerkleRoot = BlockMerkleRoot(block);
        block.nTime = ++time;
        block.nBits = params.GenesisBlock().nBits;
        block.nNonce = 0;
        // Subsidy depends on the factor bit length. A placeholder of that
        // length pins the reward while the factor itself is searched below.
        block.nP1.SetNull();
        const unsigned int factor_bit{static_cast<unsigned int>((block.nBits + 1) / 2 - 1)};
        block.nP1.u8_begin_write()[factor_bit / 8] = uint8_t{1} << (factor_bit % 8);
        CMutableTransaction funded_coinbase{*block.vtx.front()};
        funded_coinbase.vout[0].nValue = GetBlockSubsidy(block);
        block.vtx.front() = MakeTransactionRef(std::move(funded_coinbase));
        block.hashMerkleRoot = BlockMerkleRoot(block);
        SolveBlock(block, params.GetConsensus());
    }
    return ret;
}

bool BuildChain(const NodeContext& node, const CBlockIndex* pindex,
    const CScript& coinbase_script_pub_key,
    size_t length,
    std::vector<std::shared_ptr<CBlock>>& chain)
{
    auto mining{interfaces::MakeMining(node)};
    const Consensus::Params& consensus{Assert(node.chainman)->GetConsensus()};

    chain.resize(length);
    for (auto& chain_block : chain) {
        auto block_template{mining->createNewBlock({
            .use_mempool = false,
            .coinbase_output_script = coinbase_script_pub_key,
        }, /*cooldown=*/false)};
        CBlock block{Assert(block_template)->getBlock()};

        // The template is built on the active tip, so repoint it at pindex and
        // redo the fields that depend on the predecessor.
        block.hashPrevBlock = pindex->GetBlockHash();
        block.nTime = pindex->nTime + 1;
        {
            CMutableTransaction tx_coinbase{*block.vtx.at(0)};
            tx_coinbase.nLockTime = static_cast<uint32_t>(pindex->nHeight);
            tx_coinbase.vin.at(0).scriptSig = CScript{} << pindex->nHeight + 1;
            block.vtx.at(0) = MakeTransactionRef(std::move(tx_coinbase));
            block.hashMerkleRoot = BlockMerkleRoot(block);
        }

        SolveBlock(block, consensus);

        chain_block = std::make_shared<CBlock>(std::move(block));

        BlockValidationState state;
        if (!Assert(node.chainman)->ProcessNewBlockHeaders({{*chain_block}}, true, state, &pindex)) {
            return false;
        }
    }

    return true;
}

COutPoint MineBlock(const NodeContext& node, const node::BlockCreateOptions& assembler_options)
{
    auto block = PrepareBlock(node, assembler_options);
    auto valid = MineBlock(node, block);
    assert(!valid.IsNull());
    return valid;
}

struct BlockValidationStateCatcher : public CValidationInterface {
    const uint256 m_hash;
    std::optional<BlockValidationState> m_state;

    BlockValidationStateCatcher(const uint256& hash)
        : m_hash{hash},
          m_state{} {}

protected:
    void BlockChecked(const std::shared_ptr<const CBlock>& block, const BlockValidationState& state) override
    {
        if (block->GetHash() != m_hash) return;
        m_state = state;
    }
};

COutPoint MineBlock(const NodeContext& node, std::shared_ptr<CBlock>& block)
{
    SolveBlock(*block, Params().GetConsensus());

    return ProcessBlock(node, block);
}

COutPoint ProcessBlock(const NodeContext& node, const std::shared_ptr<CBlock>& block)
{
    auto& chainman{*Assert(node.chainman)};
    const auto old_height = WITH_LOCK(chainman.GetMutex(), return chainman.ActiveHeight());
    bool new_block;
    BlockValidationStateCatcher bvsc{block->GetHash()};
    node.validation_signals->RegisterValidationInterface(&bvsc);
    const bool processed{chainman.ProcessNewBlock(block, true, true, &new_block)};
    const bool duplicate{!new_block && processed};
    assert(!duplicate);
    node.validation_signals->UnregisterValidationInterface(&bvsc);
    node.validation_signals->SyncWithValidationInterfaceQueue();
    const bool was_valid{bvsc.m_state && bvsc.m_state->IsValid()};
    assert(old_height + was_valid == WITH_LOCK(chainman.GetMutex(), return chainman.ActiveHeight()));

    if (was_valid) return {block->vtx[0]->GetHash(), 0};
    return {};
}

std::shared_ptr<CBlock> PrepareBlock(const NodeContext& node,
                                     const node::BlockCreateOptions& assembler_options)
{
    auto mining = interfaces::MakeMining(node);
    auto block_template = mining->createNewBlock(assembler_options, /*cooldown=*/false);
    auto block = std::make_shared<CBlock>(Assert(block_template)->getBlock());

    LOCK(cs_main);
    block->nTime = Assert(node.chainman)->ActiveChain().Tip()->GetBlockTime() + 1;
    block->hashMerkleRoot = BlockMerkleRoot(*block);

    return block;
}
