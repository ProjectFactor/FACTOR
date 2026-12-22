// Copyright (c) 2020-present The Bitcoin Core developers
// Copyright (c) 2026 The FACTOR developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chainparams.h>
#include <node/utxo_snapshot.h>
#include <streams.h>
#include <test/fuzz/FuzzedDataProvider.h>
#include <test/fuzz/fuzz.h>
#include <test/fuzz/util.h>
#include <test/util/setup_common.h>
#include <test/util/time.h>
#include <util/check.h>
#include <util/fs.h>
#include <validation.h>

#include <cstdint>
#include <ios>
#include <span>
#include <vector>

namespace {

TestingSetup* g_setup;

void initialize_snapshot()
{
    static const auto setup{MakeNoLogFileContext<TestingSetup>(ChainType::REGTEST, TestOpts{.setup_net = false})};
    g_setup = setup.get();
    // FACTOR has no published AssumeUtxo commitment. Activation must reject
    // every snapshot before its untrusted coins are loaded into chainstate.
    Assert(g_setup->m_node.chainman->GetParams().GetAvailableSnapshotHeights().empty());
}

void test_unsupported_snapshot(FuzzBufferType buffer, bool make_metadata)
{
    FuzzedDataProvider provider{buffer.data(), buffer.size()};
    auto& chainman{*g_setup->m_node.chainman};
    FakeNodeClock clock{ConsumeTime(provider, /*min=*/chainman.GetParams().GenesisBlock().nTime)};
    const auto path{gArgs.GetDataDirNet() / "fuzzed_snapshot.dat"};

    {
        AutoFile outfile{fsbridge::fopen(path, "wb")};
        if (make_metadata) {
            const node::SnapshotMetadata metadata{
                chainman.GetParams().MessageStart(),
                ConsumeUInt256(provider),
                provider.ConsumeIntegral<uint64_t>()};
            outfile << metadata;
        }
        const auto contents{provider.ConsumeRemainingBytes<uint8_t>()};
        outfile << std::span{contents};
        Assert(outfile.fclose() == 0);
    }

    AutoFile infile{fsbridge::fopen(path, "rb")};
    node::SnapshotMetadata metadata{chainman.GetParams().MessageStart()};
    try {
        infile >> metadata;
    } catch (const std::ios_base::failure&) {
        return;
    }

    Assert(!chainman.ActivateSnapshot(infile, metadata, /*in_memory=*/true));
    Assert(!chainman.ActiveChainstate().m_from_snapshot_blockhash);
}

} // namespace

FUZZ_TARGET(utxo_snapshot, .init = initialize_snapshot)
{
    test_unsupported_snapshot(buffer, /*make_metadata=*/true);
}

FUZZ_TARGET(utxo_snapshot_invalid, .init = initialize_snapshot)
{
    test_unsupported_snapshot(buffer, /*make_metadata=*/false);
}
