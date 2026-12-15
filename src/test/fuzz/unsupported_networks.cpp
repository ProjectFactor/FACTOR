// Copyright (c) 2020-present The Bitcoin Core developers
// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chainparams.h>
#include <chainparamsbase.h>
#include <common/args.h>
#include <test/fuzz/FuzzedDataProvider.h>
#include <test/fuzz/fuzz.h>
#include <util/chaintype.h>

#include <cassert>
#include <stdexcept>
#include <string_view>

FUZZ_TARGET(unsupported_networks)
{
    FuzzedDataProvider provider{buffer.data(), buffer.size()};
    const bool signet{provider.ConsumeBool()};
    const ChainType chain{signet ? ChainType::SIGNET : ChainType::TESTNET4};
    const std::string_view expected{signet ? "signet" : "testnet4"};

    // These Bitcoin network names remain parseable, but FACTOR must reject
    // both before creating either base or consensus chain parameters.
    try {
        (void)CreateBaseChainParams(chain);
        assert(false);
    } catch (const std::runtime_error& error) {
        assert(std::string_view{error.what()}.find(expected) != std::string_view::npos);
    }
    try {
        (void)CreateChainParams(ArgsManager{}, chain);
        assert(false);
    } catch (const std::runtime_error& error) {
        assert(std::string_view{error.what()}.find(expected) != std::string_view::npos);
    }
}
