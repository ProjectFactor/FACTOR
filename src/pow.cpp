// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <pow.h>

#include <asert_table.h>
#include <deploymentstatus.h>
#include <logging.h>
#include <versionbits.h>

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <uint256.h>
#include <util/check.h>

#include <cryptopp/blake2.h>
#include <cryptopp/scrypt.h>
#include <cryptopp/secblock.h>
#include <cryptopp/sha3.h>
#include <cryptopp/whrlpool.h>
#include <gmp.h>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {

// libpopcnt.h in FACTOR v22 counts set bits across the supplied byte range.
// Keep the 8-byte branch count in gHash below, including its original bug.
int popcnt(const void* data, size_t bytes)
{
    const auto* p = static_cast<const uint8_t*>(data);
    int count = 0;
    for (size_t i = 0; i < bytes; ++i) count += std::popcount(p[i]);
    return count;
}

} // namespace

// FACTOR uses integer bit-length difficulty and BIP9 activation of ASERT.
bool IsASERTEnabled(const Consensus::Params& params, const CBlockIndex* pindexPrev,
                    VersionBitsCache& versionbitscache)
{
    return pindexPrev && DeploymentActiveAfter(pindexPrev, params, Consensus::DEPLOYMENT_ASERT, versionbitscache);
}

// The last old-DAA block is the ASERT anchor. For ALWAYS_ACTIVE testnet the
// anchor is block 1. Resolve it through the supplied chain's versionbits cache;
// do not retain a pointer to a block index after its chainstate is destroyed.
static const CBlockIndex* GetASERTAnchorBlock(const CBlockIndex* pindex,
                                               const Consensus::Params& params,
                                               VersionBitsCache& versionbitscache)
{
    assert(pindex);
    const int active_since = versionbitscache.StateSinceHeight(pindex, params, Consensus::DEPLOYMENT_ASERT);
    const int anchor_height = active_since <= 1 ? 1 : active_since - 1;
    const CBlockIndex* anchor = pindex->GetAncestor(anchor_height);
    assert(anchor);
    return anchor;
}

// ============================================================================
// FACTOR ASERT — operates in log2(compute) space via precomputed table.
//
// Sign convention (OPPOSITE of BCH's target-based formulation):
//   Blocks too FAST → time_error > 0 → positive exponent → nBits UP (harder)
//   Blocks too SLOW → time_error < 0 → negative exponent → nBits DOWN (easier)
// ============================================================================

ASERTResult CalculateFACTORASERT(const FACTORASERTParams& params,
                                 int32_t anchorNBits,
                                 int64_t timeDiff,
                                 int64_t heightDiff) {
    // --- Input validation ---
    assert(anchorNBits % 2 == 0);
    assert(anchorNBits >= params.nBitsMin && anchorNBits <= params.nBitsMax);
    assert(heightDiff >= 0);
    assert(params.halfLife > 0);
    assert(params.targetSpacing > 0);
    assert(params.nBitsMin >= 2 && params.nBitsMin % 2 == 0);
    assert(params.nBitsMax <= 1022 && params.nBitsMax % 2 == 0);
    assert(params.nBitsMin <= params.nBitsMax);

    // --- Step 1: Look up anchor's log2(compute) ---
    const int anchorIdx = anchorNBits / 2 - 1;
    const int64_t anchor_log2_compute = LOG2_COMPUTE_TABLE[anchorIdx];

    // --- Step 2: Compute exponent in Q32.32 ---
    // time_error > 0 when blocks arrive faster than expected (need harder)
    const int64_t expected_elapsed = heightDiff * params.targetSpacing;
    const int64_t time_error = expected_elapsed - timeDiff;

    // Overflow-safe Q32.32 conversion via split division.
    // Direct (time_error << 32) overflows int64_t at |time_error| > ~2.15e9.
    // This variant overflows only at |time_error| > 2^31 * halfLife (~11.7M years
    // on mainnet), effectively eliminating the concern.
    //
    // Shifts go through uint64_t: in C++17, left-shifting a negative signed
    // value is undefined behavior ([expr.shift]/2), which would fire for every
    // slow-block header. The unsigned round-trip produces the same bit pattern
    // on two's-complement platforms and is well-defined.
    const int64_t integer_part = time_error / params.halfLife;
    const int64_t remainder    = time_error % params.halfLife;
    const int64_t integer_shifted =
        static_cast<int64_t>(static_cast<uint64_t>(integer_part) << 32);
    const int64_t remainder_shifted =
        static_cast<int64_t>(static_cast<uint64_t>(remainder) << 32);
    const int64_t exponent_q32 = integer_shifted
                               + (remainder_shifted / params.halfLife);

    // --- Step 3: Compute target log2_compute ---
    const int64_t target_log2_compute = anchor_log2_compute + exponent_q32;

    // --- Step 4: Binary search for closest table entry ---
    const int idxMin = params.nBitsMin / 2 - 1;
    const int idxMax = params.nBitsMax / 2 - 1;

    // Check clampedHigh BEFORE clamping the search result.
    // This detects when the ASERT exponent pushes past what nBitsMax represents.
    const bool clampedHigh = (target_log2_compute > LOG2_COMPUTE_TABLE[idxMax]);

    int resultIdx;
    if (target_log2_compute <= LOG2_COMPUTE_TABLE[idxMin]) {
        resultIdx = idxMin;
    } else if (target_log2_compute >= LOG2_COMPUTE_TABLE[idxMax]) {
        resultIdx = idxMax;
    } else {
        // Binary search: find lo such that TABLE[lo] <= target < TABLE[lo+1]
        int lo = idxMin, hi = idxMax;
        while (lo + 1 < hi) {
            int mid = lo + (hi - lo) / 2;
            if (LOG2_COMPUTE_TABLE[mid] <= target_log2_compute) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        // Pick the closer of the two adjacent entries.
        // Tiebreak: lower nBits (lower index = easier difficulty).
        const int64_t dist_lo = target_log2_compute - LOG2_COMPUTE_TABLE[lo];
        const int64_t dist_hi = LOG2_COMPUTE_TABLE[hi] - target_log2_compute;
        resultIdx = (dist_lo <= dist_hi) ? lo : hi;
    }

    const int32_t newNBits = (resultIdx + 1) * 2;
    return ASERTResult{newNBits, clampedHigh};
}

// ============================================================================
// FACTOR ASERT caller wrapper — bridges chain state to CalculateFACTORASERT().
//
// fPowAllowMinDifficultyBlocks is intentionally NOT checked here.
// ASERT computes difficulty absolutely from the anchor, not relative to the
// previous block. A min-difficulty block under ASERT doesn't reset the
// schedule: it adds +1 to height_diff without meaningfully advancing
// time_diff, making the exponent *more* positive (harder). The escape
// hatch is counterproductive under ASERT and must not be invoked.
// ============================================================================
static uint16_t GetNextFACTORASERTWorkRequired(
    const CBlockIndex *pindexPrev,
    const Consensus::Params &params, VersionBitsCache& versionbitscache)
{
    assert(pindexPrev != nullptr);

    // Height guard: block 1 is the anchor itself (not ASERT-computed).
    // Return genesis nBits so block 1 inherits the genesis difficulty.
    if (pindexPrev->nHeight == 0) {
        return pindexPrev->nBits;
    }

    // Anchor selection
    const CBlockIndex *pindexAnchor = GetASERTAnchorBlock(pindexPrev, params, versionbitscache);
    assert(pindexAnchor != nullptr);

    // Normalize anchor nBits to even (floor) and clamp into [nBitsMin, nBitsMax].
    // Handles odd-nBits anchors (e.g. signet genesis nBits=33) and guards
    // against an anchor whose old-DAA difficulty fell outside the ASERT range.
    int32_t anchorNBits = pindexAnchor->nBits & ~1;
    if (anchorNBits < params.nBitsMin) {
        LogInfo("ASERT: anchor nBits %d below minimum %d, clamping",
                  anchorNBits, params.nBitsMin);
        anchorNBits = params.nBitsMin;
    } else if (anchorNBits > params.nBitsMax) {
        LogInfo("ASERT: anchor nBits %d above maximum %d, clamping",
                  anchorNBits, params.nBitsMax);
        anchorNBits = params.nBitsMax;
    }

    // Time and height measured from anchor itself (no +1, no parent).
    const int64_t timeDiff = pindexPrev->GetBlockTime() - pindexAnchor->GetBlockTime();
    const int64_t heightDiff = pindexPrev->nHeight - pindexAnchor->nHeight;

    const FACTORASERTParams asertParams{
        params.nPowTargetSpacing,
        params.nASERTHalfLife,
        params.nBitsMin,
        params.nBitsMax
    };

    const ASERTResult result = CalculateFACTORASERT(asertParams, anchorNBits, timeDiff, heightDiff);

    // Circuit breaker: if ASERT wants difficulty above nBitsMax, the
    // factoring problem has become trivial at max difficulty — an
    // existential threat. Return nBits=1024 which CheckProofOfWork
    // rejects (>1023), halting the chain until a hardfork intervenes.
    if (result.clampedHigh) {
        LogInfo("ASERT: clampedHigh, returning nBits=1024 (chain halt)");
        return 1024;
    }

    return static_cast<uint16_t>(result.nBits);
}

uint16_t GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader* pblock,
                             const Consensus::Params& params, VersionBitsCache& versionbitscache)
{
    assert(pindexLast != nullptr);

    if (params.fPowNoRetargeting) {
        return pindexLast->nBits;
    }

    if (IsASERTEnabled(params, pindexLast, versionbitscache)) {
        return GetNextFACTORASERTWorkRequired(pindexLast, params, versionbitscache);
    }

    // Check if interim DAA is active
    const bool isInterimDAAActive = TimeLimitedDeploymentActive(pindexLast, params, Consensus::DEPLOYMENT_INTERIM_DAA, versionbitscache);

    // Use 42-block interval when interim DAA active, otherwise standard
    const int64_t adjustmentInterval = isInterimDAAActive
        ? Consensus::INTERIM_DAA_PERIOD
        : params.DifficultyAdjustmentInterval();

    // Only change once per difficulty adjustment interval
    if ((pindexLast->nHeight + 1) % adjustmentInterval != 0) {
        if (params.fPowAllowMinDifficultyBlocks) {
            // Special difficulty rule for testnet:
            // If the new block's timestamp is more than 2* 10 minutes
            // then allow mining of a min-difficulty block.
            if (pblock->GetBlockTime() > pindexLast->GetBlockTime() + params.nPowTargetSpacing * 2) {
                return params.factorPowLimit;
            } else {
                // Return the last non-special-min-difficulty-rules-block
                const CBlockIndex* pindex = pindexLast;
                while (pindex->pprev && pindex->nHeight % adjustmentInterval != 0 &&
                       pindex->nBits == params.factorPowLimit) {
                    pindex = pindex->pprev;
                }
                return pindex->nBits;
            }
        }
        return pindexLast->nBits;
    }

    // Get first block of period
    int nHeightFirst = pindexLast->nHeight - (adjustmentInterval - 1);
    assert(nHeightFirst >= 0);
    const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
    assert(pindexFirst);

    // Calculate target timespan based on active DAA
    // Use (INTERIM_DAA_PERIOD - 1) because right now we don't know the time it took to mine the last block.
    const int64_t nTargetTimespan = isInterimDAAActive
        ? ((Consensus::INTERIM_DAA_PERIOD - 1) * params.nPowTargetSpacing)
        : params.nPowTargetTimespan;

    return CalculateNextFACTORWorkRequired(pindexLast, pindexFirst->GetBlockTime(), params, versionbitscache, nTargetTimespan, isInterimDAAActive);
}

int32_t CalculateDifficultyDelta(const int32_t nBits, const double nPeriodTimeProportionConsumed, const bool isHardDiffRemoved) {
    if (!isHardDiffRemoved) {
        // Original difficulty adjustment algorithm

        //Note for mainnet:
        //If it takes more than 1 minute over the target blocktime, reduce difficulty.
        if (nPeriodTimeProportionConsumed > 1.0333f)
            return -1;

        //Note for mainnet:
        //To increase difficulty the network must be able to move the blocktime
        //3 minutes under target blocktime. This is to avoid the difficulty becoming
        //too much work for the network to handle. Based on heuristics.
        if (nPeriodTimeProportionConsumed < 0.90f)
            return 1;

        return 0;
    } else {
        // Difficulty adjustment algorithm that skips over odd aka. hard diffs (2025)

        // If block time is too long, decrease to the previous even diff
        if (nPeriodTimeProportionConsumed > 1.0333f) {
            int32_t nRetarget = 0;
            if (nBits % 2 == 0) {
                // Even diff to even diff
                nRetarget = -2;
            } else {
                // Odd diff to even diff
                nRetarget = -1;
            }

            // If block time is way too long (>60 min on mainnet), decrease by 4 or 3 instead of by 2 or 1
            if (nPeriodTimeProportionConsumed > 2.0f) {
                nRetarget -= 2;
            }

            return nRetarget;
        }

        // If block time is too short, increase to the next even diff
        if (nPeriodTimeProportionConsumed < 0.90f) {
            int32_t nRetarget = 0;
            if (nBits % 2 == 0) {
                // Even diff to even diff
                nRetarget = 2;
            } else {
                // Odd diff to even diff
                nRetarget = 1;
            }

            // If block time is way too short (<15 min on mainnet), increase by 4 or 3 instead of by 2 or 1
            if (nPeriodTimeProportionConsumed < 0.5f) {
                nRetarget += 2;
            }

            return nRetarget;
        }

        // The block time is just right. See if we should move away from an odd diff
        if (nBits % 2 == 0) {
            // Already even diff. Don't change difficulty
            return 0;
        } else {
            // Currently odd diff. Decrease diff by 1 to reach an even difficulty
            return -1;
        }
    }
}

/**
 * Interim DAA: proportion-based difficulty adjustment with aggressive thresholds.
 * Uses nPeriodTimeProportionConsumed like existing DAA but with different thresholds.
 * Also ensures result skips odd difficulties (like HARD_DIFF_REMOVAL mode).
 *
 * @param nBits Current difficulty bits
 * @param nPeriodTimeProportionConsumed Ratio of actual time to target time
 */
int32_t CalculateInterimDifficultyDelta(const int32_t nBits, const double nPeriodTimeProportionConsumed)
{
    int32_t nRetarget = 0;

    // Make sure we're going to an even aka. easy difficulty
    if (nBits % 2 != 0) {
        nRetarget -= 1;
    }

    // Too fast, increase difficulty
    // 0.5 = 15min avg, 0.6667 ~= 20min avg, 0.9 = 27min avg for 30min target
    if (nPeriodTimeProportionConsumed < 0.5f) {
        nRetarget += 6;
    } else if (nPeriodTimeProportionConsumed < 0.6667f) {
        nRetarget += 4;
    } else if (nPeriodTimeProportionConsumed < 0.9f) {
        nRetarget += 2;
    }

    // Too slow, decrease difficulty
    // 2.0 = 60min avg, 1.5 = 45min avg, 1.0333 ~= 31min avg for 30min target
    else if (nPeriodTimeProportionConsumed > 2.0f) {
        nRetarget -= 6;
    } else if (nPeriodTimeProportionConsumed > 1.5f) {
        nRetarget -= 4;
    } else if (nPeriodTimeProportionConsumed > 1.0333f) {
        nRetarget -= 2;
    }

    return nRetarget;
}

uint16_t CalculateNextFACTORWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime,
                                         const Consensus::Params& params, VersionBitsCache& versionbitscache,
                                         int64_t nTargetTimespan, bool isInterimDAA)
{
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    // Use provided target timespan or default
    if (nTargetTimespan == 0) {
        nTargetTimespan = params.nPowTargetTimespan;
    }

    // Compute constants
    const int64_t nActualTimespan = pindexLast->GetBlockTime() - nFirstBlockTime;
    const double nPeriodTimeProportionConsumed = (double)nActualTimespan / (double)nTargetTimespan;

    int32_t nRetarget;
    if (isInterimDAA) {
        // Use interim DAA algorithm
        nRetarget = CalculateInterimDifficultyDelta(pindexLast->nBits, nPeriodTimeProportionConsumed);
    } else {
        // Use standard algorithm (with HARD_DIFF_REMOVAL check)
        const bool isHardDiffRemoved = DeploymentActiveAfter(pindexLast, params, Consensus::DEPLOYMENT_HARD_DIFF_REMOVAL, versionbitscache);
        nRetarget = CalculateDifficultyDelta(pindexLast->nBits, nPeriodTimeProportionConsumed, isHardDiffRemoved);
    }

    return (int32_t)pindexLast->nBits + nRetarget;
}

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    if (params.factorPowLimit != 0) return 1024;
    unsigned int nProofOfWorkLimit = UintToArith256(params.powLimit).GetCompact();

    // Only change once per difficulty adjustment interval
    if ((pindexLast->nHeight+1) % params.DifficultyAdjustmentInterval() != 0)
    {
        if (params.fPowAllowMinDifficultyBlocks)
        {
            // Special difficulty rule for testnet:
            // If the new block's timestamp is more than 2* 10 minutes
            // then it MUST be a min-difficulty block.
            if (pblock->GetBlockTime() > pindexLast->GetBlockTime() + params.nPowTargetSpacing*2)
                return nProofOfWorkLimit;
            else
            {
                // Return the last non-special-min-difficulty-rules-block
                const CBlockIndex* pindex = pindexLast;
                while (pindex->pprev && pindex->nHeight % params.DifficultyAdjustmentInterval() != 0 && pindex->nBits == nProofOfWorkLimit)
                    pindex = pindex->pprev;
                return pindex->nBits;
            }
        }
        return pindexLast->nBits;
    }

    // Go back by what we want to be 14 days worth of blocks
    int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
    assert(nHeightFirst >= 0);
    const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
    assert(pindexFirst);

    return CalculateNextWorkRequired(pindexLast, pindexFirst->GetBlockTime(), params);
}

unsigned int CalculateNextWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime, const Consensus::Params& params)
{
    // FACTOR never uses Bitcoin's compact hash-target retarget calculation.
    if (params.factorPowLimit != 0) return 1024;
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    // Limit adjustment step
    int64_t nActualTimespan = pindexLast->GetBlockTime() - nFirstBlockTime;
    if (nActualTimespan < params.nPowTargetTimespan/4)
        nActualTimespan = params.nPowTargetTimespan/4;
    if (nActualTimespan > params.nPowTargetTimespan*4)
        nActualTimespan = params.nPowTargetTimespan*4;

    // Retarget
    const arith_uint256 bnPowLimit = UintToArith256(params.powLimit);
    arith_uint256 bnNew;

    // Special difficulty rule for Testnet4
    if (params.enforce_BIP94) {
        // Here we use the first block of the difficulty period. This way
        // the real difficulty is always preserved in the first block as
        // it is not allowed to use the min-difficulty exception.
        int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
        const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
        bnNew.SetCompact(pindexFirst->nBits);
    } else {
        bnNew.SetCompact(pindexLast->nBits);
    }

    bnNew *= nActualTimespan;
    bnNew /= params.nPowTargetTimespan;

    if (bnNew > bnPowLimit)
        bnNew = bnPowLimit;

    return bnNew.GetCompact();
}

// Check that on difficulty adjustments, the new difficulty does not increase
// or decrease beyond the permitted limits.
bool PermittedDifficultyTransition(const Consensus::Params& params, int64_t height, uint32_t old_nbits, uint32_t new_nbits)
{
    if (params.factorPowLimit != 0) return false;
    if (params.fPowAllowMinDifficultyBlocks) return true;

    if (height % params.DifficultyAdjustmentInterval() == 0) {
        int64_t smallest_timespan = params.nPowTargetTimespan/4;
        int64_t largest_timespan = params.nPowTargetTimespan*4;

        const arith_uint256 pow_limit = UintToArith256(params.powLimit);
        arith_uint256 observed_new_target;
        observed_new_target.SetCompact(new_nbits);

        // Calculate the largest difficulty value possible:
        arith_uint256 largest_difficulty_target;
        largest_difficulty_target.SetCompact(old_nbits);
        largest_difficulty_target *= largest_timespan;
        largest_difficulty_target /= params.nPowTargetTimespan;

        if (largest_difficulty_target > pow_limit) {
            largest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 maximum_new_target;
        maximum_new_target.SetCompact(largest_difficulty_target.GetCompact());
        if (maximum_new_target < observed_new_target) return false;

        // Calculate the smallest difficulty value possible:
        arith_uint256 smallest_difficulty_target;
        smallest_difficulty_target.SetCompact(old_nbits);
        smallest_difficulty_target *= smallest_timespan;
        smallest_difficulty_target /= params.nPowTargetTimespan;

        if (smallest_difficulty_target > pow_limit) {
            smallest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 minimum_new_target;
        minimum_new_target.SetCompact(smallest_difficulty_target.GetCompact());
        if (minimum_new_target > observed_new_target) return false;
    } else if (old_nbits != new_nbits) {
        return false;
    }
    return true;
}

// Bypasses the actual proof of work check during fuzz testing with a simplified validation checking whether
// the most significant bit of the last byte of the hash is set.
bool CheckProofOfWork(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    if (params.factorPowLimit != 0) return false;
    if (EnableFuzzDeterminism()) return (hash.data()[31] & 0x80) == 0;
    return CheckProofOfWorkImpl(hash, nBits, params);
}

std::optional<arith_uint256> DeriveTarget(unsigned int nBits, const uint256 pow_limit)
{
    bool fNegative;
    bool fOverflow;
    arith_uint256 bnTarget;

    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    // Check range
    if (fNegative || bnTarget == 0 || fOverflow || bnTarget > UintToArith256(pow_limit))
        return {};

    return bnTarget;
}

bool CheckProofOfWorkImpl(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    if (params.factorPowLimit != 0) return false;
    auto bnTarget{DeriveTarget(nBits, params.powLimit)};
    if (!bnTarget) return false;

    // Check proof of work matches claimed amount
    if (UintToArith256(hash) > bnTarget)
        return false;

    return true;
}

// FACTOR factoring proof, ported from FACTOR Core v6.0.43.
bool CheckProofOfWork(const CBlockHeader& block, const Consensus::Params& params)
{
    if (block.nBits == 0 || block.nBits > 1023) return false;

    // The challenge is derived from the entire header except nP1 and wOffset.
    const uint1024 w = gHash(block, params);

    // The v22 expression negated wOffset. Handle INT64_MIN explicitly so it
    // cannot overflow; every accepted offset is far inside this bound.
    if (block.wOffset == std::numeric_limits<int64_t>::min()) return false;
    const uint64_t abs_offset = block.wOffset > 0 ? block.wOffset : -block.wOffset;
    if (abs_offset > 16 * block.nBits) return false;

    mpz_t n, W, nP1, nP2, n_check;
    mpz_init(n);
    mpz_init(W);
    mpz_init(nP1);
    mpz_init(nP2);
    mpz_init(n_check);

    // Match v22's GMP limb order, native 64-bit words, and truncating quotient.
    mpz_import(W, 16, -1, 8, 0, 0, w.u64_begin());
    if (block.wOffset >= 0) {
        mpz_add_ui(n, W, abs_offset);
    } else {
        mpz_sub_ui(n, W, abs_offset);
    }

    bool valid = mpz_sizeinbase(n, 2) == block.nBits;
    if (valid) {
        mpz_import(nP1, 16, -1, 8, 0, 0, block.nP1.u64_begin());
        valid = mpz_sgn(nP1) != 0;
    }
    if (valid) {
        mpz_tdiv_q(nP2, n, nP1);
        const uint16_t expected_bitsize = (block.nBits >> 1) + (block.nBits & 1);
        valid = mpz_sizeinbase(nP1, 2) == expected_bitsize;
    }
    if (valid) {
        mpz_mul(n_check, nP1, nP2);
        valid = mpz_cmp(n_check, n) == 0 && mpz_cmp(nP1, nP2) <= 0;
    }
    if (valid) {
        const int first_is_prime = mpz_probab_prime_p(nP1, params.MillerRabinRounds);
        const int second_is_prime = mpz_probab_prime_p(nP2, params.MillerRabinRounds);
        valid = first_is_prime != 0 && second_is_prime != 0;
    }

    mpz_clear(n);
    mpz_clear(W);
    mpz_clear(nP1);
    mpz_clear(nP2);
    mpz_clear(n_check);
    return valid;
}

uint1024 gHash(const CBlockHeader& block, const Consensus::Params& params)
{
    // Direct callers must not reach the byte trim with an out-of-range index.
    // CheckProofOfWork rejects these values before calling gHash as well.
    if (block.nBits == 0 || block.nBits > 1023) return uint1024{};

    //Get the required data for this block
    uint256 hashPrevBlock = block.hashPrevBlock;
    uint256 hashMerkleRoot = block.hashMerkleRoot;
    uint64_t nNonce = block.nNonce;
    uint32_t nTime = block.nTime;
    int32_t nVersion = block.nVersion;
    uint16_t nBits = block.nBits;

    using namespace CryptoPP;

    //Place data as raw bytes into the password and salt for Scrypt:
    /////////////////////////////////////////////////
    // pass = hashPrevBlock + hashMerkle + nNonce  //
    // salt = version       + nBits      + nTime   //
    /////////////////////////////////////////////////
    byte pass[256 / 8 + 256 / 8 + 64 / 8] = {(byte)0};
    byte salt[32 / 8 + 16 / 8 + 32 / 8] = {(byte)0};

    //SALT: Copy version into the first 4 bytes of the salt.
    memcpy(salt, &nVersion, sizeof(nVersion));

    //SALT: Copy nBits into the next 2 bytes
    int runningLen = sizeof(nVersion);
    memcpy(&salt[runningLen], &nBits, sizeof(nBits));

    //SALT: Copy nTime into the next 4 bytes
    runningLen += sizeof(nBits);
    memcpy(&salt[runningLen], &nTime, sizeof(nTime));

    //PASS: Copy Previous Block Hash into the first 32 bytes
    memcpy(pass, hashPrevBlock.begin(), hashPrevBlock.size());

    //PASS: Copy Merkle Root hash into next 32 bytes
    runningLen = hashPrevBlock.size();
    memcpy(&pass[runningLen], hashMerkleRoot.begin(), hashMerkleRoot.size());

    //PASS: Copy nNonce
    runningLen += hashMerkleRoot.size();
    memcpy(&pass[runningLen], &nNonce, sizeof(nNonce));

    ////////////////////////////////////////////////////////////////////////////////
    //                                Scrypt parameters                           //
    ////////////////////////////////////////////////////////////////////////////////
    //                                                                            //
    //  N                  = Iterations count (Affects memory and CPU Usage).     //
    //  r                  = block size ( affects memory and CPU usage).          //
    //  p                  = Parallelism factor. (Number of threads).             //
    //  pass               = Input password.                                      //
    //  salt               = securely-generated random bytes.                     //
    //  derived-key-length = how many bytes to generate as output. Defaults to 32.//
    //                                                                            //
    // For reference, Litecoin has N=1024, r=1, p=1.                              //
    ////////////////////////////////////////////////////////////////////////////////
    Scrypt scrypt;
    word64 N = 1ULL << 12;
    word64 r = 1ULL << 1;
    word64 p = 1ULL;
    SecByteBlock derived(256);

    //Scrypt Hash to 2048-bits hash.
    scrypt.DeriveKey(derived, derived.size(), pass, sizeof(pass), salt, sizeof(salt), N, r, p);

    //Consensus parameters
    int roundsTotal = params.hashRounds;

    //Prepare GMP objects
    mpz_t prime_mpz, starting_number_mpz, a_mpz, a_inverse_mpz;
    mpz_init(prime_mpz);
    mpz_init(starting_number_mpz);
    mpz_init(a_mpz);
    mpz_init(a_inverse_mpz);

    for (int round = 0; round < roundsTotal; round++) {
        ///////////////////////////////////////////////////////////////
        //      Memory Expensive Scrypt: 1MB required.              //
        ///////////////////////////////////////////////////////////////
        scrypt.DeriveKey(derived,                     //Final hash
                         derived.size(),              //Final hash number of bytes
                         (const byte*)derived.data(), //Input hash
                         derived.size(),              //Input hash number of bytes
                         salt,                        //Salt
                         sizeof(salt),                //Salt bytes
                         N,                           //Number of rounds
                         r,                           //Sequential Read Sisze
                         p                            //Parallelizable iterations
        );

        ///////////////////////////////////////////////////////////////
        //   Add different types of hashes to the core.              //
        ///////////////////////////////////////////////////////////////
        //Count the bits in previous hash.
        uint64_t pcnt_half1 = popcnt(derived.data(), 128);
        uint64_t pcnt_half2 = popcnt(&derived.data()[128], 128);

        //Hash the first 1024-bits of the 2048-bits hash.
        if (pcnt_half1 % 2 == 0) {
            BLAKE2b bHash;
            bHash.Update((const byte*)derived.data(), 128);
            bHash.Final((byte*)derived.data());
        } else {
            SHA3_512 bHash;
            bHash.Update((const byte*)derived.data(), 128);
            bHash.Final((byte*)derived.data());
        }

        //Hash the second 1024-bits of the 2048-bits hash.
        if (pcnt_half2 % 2 == 0) {
            BLAKE2b bHash;
            bHash.Update((const byte*)(&derived.data()[128]), 128);
            bHash.Final((byte*)(&derived.data()[128]));
        } else {
            SHA3_512 bHash;
            bHash.Update((const byte*)(&derived.data()[128]), 128);
            bHash.Final((byte*)(&derived.data()[128]));
        }

        //////////////////////////////////////////////////////////////
        // Perform expensive math opertions plus simple hashing     //
        //////////////////////////////////////////////////////////////
        //Use the current hash to compute grunt work.
        mpz_import(starting_number_mpz, 32, -1, 8, 0, 0, derived.data()); // -> M = 2048-hash
        mpz_sqrt(starting_number_mpz, starting_number_mpz);               // - \ a = floor( M^(1/2) )
        mpz_set(a_mpz, starting_number_mpz);                              // - /
        mpz_sqrt(starting_number_mpz, starting_number_mpz);               // - \ p = floor( a^(1/2) )
        mpz_nextprime(prime_mpz, starting_number_mpz);                    // - /

        //Compute a^(-1) Mod p
        mpz_invert(a_inverse_mpz, a_mpz, prime_mpz);

        //Xor into current hash digest.
        size_t words = 0;
        uint64_t data[32] = {0};
        uint64_t* hDigest = (uint64_t*)derived.data();
        mpz_export(data, &words, -1, 8, 0, 0, a_inverse_mpz);
        for (int jj = 0; jj < 32; jj++)
            hDigest[jj] ^= data[jj];

        //Check that at most 2048-bits were written
        //Assume 64-bit limbs.
        assert(words <= 32);

        //Compute the population count of a_inverse
        const int32_t irounds = popcnt(data, sizeof(data)) & 0x7f;

        //Branch away
        for (int jj = 0; jj < irounds; jj++) {
            // sizeof(derived.data()) was sizeof(pointer), not the buffer size.
            // On 64-bit this evaluated to 8, which is now the consensus value.
            // Hardcode 8 so a 32-bit build doesn't fork from the network.
            const int32_t br = popcnt(derived.data(), 8);

            //Power mod
            mpz_powm_ui(a_inverse_mpz, a_inverse_mpz, irounds, prime_mpz);

            //Get the data out of gmp
            mpz_export(data, &words, -1, 8, 0, 0, a_inverse_mpz);
            assert(words <= 32);

            for (int jj = 0; jj < 32; jj++)
                hDigest[jj] ^= data[jj];

            if (br % 3 == 0) {
                SHA3_512 bHash;
                bHash.Update((const byte*)derived.data(), 128);
                bHash.Final((byte*)derived.data());
            } else if (br % 3 == 2) {
                BLAKE2b sHash;
                sHash.Update((const byte*)(&derived.data()[128]), 128);
                sHash.Final((byte*)(&derived.data()[192]));
            } else {
                Whirlpool wHash;
                wHash.Update((const byte*)(derived.data()), 256);
                wHash.Final((byte*)(&derived.data()[112]));
            }
        }
    }

    //Compute how many bytes to copy
    int32_t allBytes = nBits / 8;
    int32_t remBytes = nBits % 8;

    //Make sure to stay within 2048-bits.
    // NOTE: In the distant future this will have to be updated
    //       when nBITS starts to get close to 1024-bits, the limit of type uint1024.
    assert(allBytes + 1 <= 128);

    //TODO: Note that we use here a type to that holds 1024-bits instead of the
    //      2048 bits of the hash above. For now this is fine, eventually, we will
    //      need to implement a 2048-bit when the system is factoring 900+ digit numbers.
    //      As this is unlikely to happen any time soon I think we are fine.
    //Copy exactly the number of bytes that contains exactly the low nBits bits.
    uint1024 w;

    //Make sure the values in w are set to 0.
    memset(w.u8_begin_write(), 0, 128);

    memcpy(w.u8_begin_write(), derived.begin(), std::min(128, allBytes + 1));

    //Trim off any bits from the Most Significant byte.
    w.u8_begin_write()[allBytes] = w.u8_begin()[allBytes] & ((1 << remBytes) - 1);

    //Set the nBits-bit to one.
    if (remBytes == 0) {
        w.u8_begin_write()[allBytes - 1] = w.u8_begin()[allBytes - 1] | 128;
    } else {
        w.u8_begin_write()[allBytes] = w.u8_begin()[allBytes] | (1 << (remBytes - 1));
    }

    mpz_clear(prime_mpz);
    mpz_clear(starting_number_mpz);
    mpz_clear(a_mpz);
    mpz_clear(a_inverse_mpz);

    return w;
}
