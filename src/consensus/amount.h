// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_AMOUNT_H
#define BITCOIN_CONSENSUS_AMOUNT_H

#include <cstdint>

/** Amount in FACT base units (can be negative). */
typedef int64_t CAmount;

/** The amount of base units in one FACT. */
inline constexpr CAmount COIN{100'000'000};

/** Consensus-critical sanity bound inherited from FACTOR's current chain.
 * It is not a total supply cap. Keep the exact integer value when porting. */
inline constexpr CAmount MAX_MONEY{46'116'860'184LL * COIN};
inline bool MoneyRange(const CAmount& nValue) { return (nValue >= 0 && nValue <= MAX_MONEY); }

#endif // BITCOIN_CONSENSUS_AMOUNT_H
