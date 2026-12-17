// Copyright (c) 2019 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_BENCH_DATA_H
#define BITCOIN_BENCH_DATA_H

#include <cstdint>
#include <vector>

namespace benchmark {
namespace data {

/** FACTOR mainnet block 185196 (hash 75e7ecc94d4a4e19b03b58cb4c97f37dd69fabe86ab5e8f2d2bda7e7d61bf5a4).
 * The distributed raw asset retains its inherited filename for the current Automake build. */
extern const std::vector<uint8_t> factor_block185196;

} // namespace data
} // namespace benchmark

#endif // BITCOIN_BENCH_DATA_H
