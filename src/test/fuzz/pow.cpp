// Copyright (c) 2020-present The Bitcoin Core developers
// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chainparams.h>
#include <pow.h>
#include <primitives/block.h>
#include <test/fuzz/FuzzedDataProvider.h>
#include <test/fuzz/fuzz.h>
#include <test/fuzz/util.h>
#include <util/chaintype.h>
#include <util/check.h>

#include <cstdint>
#include <optional>

void initialize_pow()
{
    SelectParams(ChainType::MAIN);
}

FUZZ_TARGET(pow, .init = initialize_pow)
{
    FuzzedDataProvider provider(buffer.data(), buffer.size());
    const auto header = ConsumeDeserializable<CBlockHeader>(provider);
    if (!header) return;

    const auto& consensus = Params().GetConsensus();
    const bool valid = CheckProofOfWork(*header, consensus);
    (void)GetBlockProof(*header);
    if (header->nBits == 0 || header->nBits > 1023) Assert(!valid);
}

FUZZ_TARGET(pow_transition, .init = initialize_pow)
{
    FuzzedDataProvider provider(buffer.data(), buffer.size());
    const int32_t min_bits = 2 * provider.ConsumeIntegralInRange<int32_t>(1, 500);
    const int32_t max_bits = 2 * provider.ConsumeIntegralInRange<int32_t>(min_bits / 2, 511);
    const int32_t anchor = 2 * provider.ConsumeIntegralInRange<int32_t>(min_bits / 2, max_bits / 2);
    const FACTORASERTParams params{
        .targetSpacing = provider.ConsumeIntegralInRange<int64_t>(1, 3600),
        .halfLife = provider.ConsumeIntegralInRange<int64_t>(1, 1'000'000),
        .nBitsMin = min_bits,
        .nBitsMax = max_bits,
    };
    const int64_t height_diff = provider.ConsumeIntegralInRange<int64_t>(0, 10'000);
    const int64_t time_diff = provider.ConsumeIntegralInRange<int64_t>(-36'000'000, 36'000'000);

    const auto result = CalculateFACTORASERT(params, anchor, time_diff, height_diff);
    Assert(result.nBits >= min_bits && result.nBits <= max_bits);
    Assert(result.nBits % 2 == 0);
    if (result.clampedHigh) Assert(result.nBits == max_bits);

    // More elapsed time at the same height cannot require harder factoring.
    const auto later = CalculateFACTORASERT(params, anchor, time_diff + 1, height_diff);
    Assert(later.nBits <= result.nBits);
}
