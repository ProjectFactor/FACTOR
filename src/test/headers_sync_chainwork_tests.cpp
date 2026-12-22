// Copyright (c) 2022-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <chain.h>
#include <chainparams.h>
#include <headerssync.h>
#include <pow.h>
#include <test/util/mining.h>
#include <test/util/setup_common.h>
#include <test/util/time.h>
#include <validation.h>

#include <span>
#include <vector>

#include <boost/test/unit_test.hpp>

namespace {

struct FactorHeadersSetup : RegTestingSetup {
    const CBlock& genesis{Params().GenesisBlock()};
    CBlockIndex& chain_start{WITH_LOCK(::cs_main, return *Assert(m_node.chainman->m_blockman.LookupBlockIndex(genesis.GetHash())))};

    std::vector<CBlockHeader> MakeHeaders()
    {
        std::vector<CBlockHeader> headers;
        uint256 prev_hash{genesis.GetHash()};
        for (int i = 0; i < 2; ++i) {
            CBlock block;
            block.nVersion = genesis.nVersion;
            block.hashPrevBlock = prev_hash;
            block.hashMerkleRoot = uint256::ONE;
            block.nTime = genesis.nTime + i + 1;
            block.nBits = genesis.nBits;
            SolveBlock(block, Params().GetConsensus());
            BOOST_REQUIRE(CheckProofOfWork(block, Params().GetConsensus()));
            headers.push_back(block);
            prev_hash = block.GetHash();
        }
        return headers;
    }

    HeadersSyncState MakeState(const arith_uint256& min_work)
    {
        return {/*id=*/0,
                Params().GetConsensus(),
                HeadersSyncParams{.commitment_period = 1, .redownload_buffer_size = 1,
                                  .max_future_block_time = Params().HeadersSync().max_future_block_time},
                chain_start,
                min_work};
    }
};

} // namespace

BOOST_FIXTURE_TEST_SUITE(headers_sync_chainwork_tests, FactorHeadersSetup)

BOOST_AUTO_TEST_CASE(factor_proof_presync_and_redownload)
{
    const auto headers{MakeHeaders()};
    const arith_uint256 min_work{chain_start.nChainWork + GetBlockProof(headers[0]) + GetBlockProof(headers[1])};
    auto sync{MakeState(min_work)};

    auto first{sync.ProcessNextHeaders(std::span{headers}.first(1), /*full_headers_message=*/true)};
    BOOST_REQUIRE(first.success);
    BOOST_CHECK(first.request_more);
    BOOST_CHECK(first.pow_validated_headers.empty());
    BOOST_CHECK(sync.GetState() == HeadersSyncState::State::PRESYNC);
    BOOST_CHECK(sync.GetPresyncWork() == chain_start.nChainWork + GetBlockProof(headers[0]));

    auto second{sync.ProcessNextHeaders(std::span{headers}.subspan(1), /*full_headers_message=*/false)};
    BOOST_REQUIRE(second.success);
    BOOST_CHECK(second.request_more);
    BOOST_CHECK(sync.GetState() == HeadersSyncState::State::REDOWNLOAD);
    BOOST_CHECK(sync.NextHeadersRequestLocator().vHave.front() == genesis.GetHash());

    auto redownload_first{sync.ProcessNextHeaders(std::span{headers}.first(1), /*full_headers_message=*/true)};
    BOOST_REQUIRE(redownload_first.success);
    BOOST_CHECK(redownload_first.request_more);
    BOOST_CHECK(redownload_first.pow_validated_headers.empty());

    auto redownload_second{sync.ProcessNextHeaders(std::span{headers}.subspan(1), /*full_headers_message=*/false)};
    BOOST_REQUIRE(redownload_second.success);
    BOOST_CHECK(!redownload_second.request_more);
    BOOST_CHECK(sync.GetState() == HeadersSyncState::State::FINAL);
    BOOST_REQUIRE_EQUAL(redownload_second.pow_validated_headers.size(), 2U);
    BOOST_CHECK(redownload_second.pow_validated_headers[0].GetHash() == headers[0].GetHash());
    BOOST_CHECK(redownload_second.pow_validated_headers[1].GetHash() == headers[1].GetHash());
}

BOOST_AUTO_TEST_CASE(invalid_factor_rejected_in_presync_and_redownload)
{
    const auto headers{MakeHeaders()};
    const arith_uint256 min_work{chain_start.nChainWork + GetBlockProof(headers[0]) + GetBlockProof(headers[1])};

    {
        auto sync{MakeState(min_work)};
        CBlockHeader bad{headers[0]};
        bad.nP1.SetNull();
        BOOST_CHECK(!CheckProofOfWork(bad, Params().GetConsensus()));
        const auto result{sync.ProcessNextHeaders({{bad}}, /*full_headers_message=*/true)};
        BOOST_CHECK(!result.success);
        BOOST_CHECK(sync.GetState() == HeadersSyncState::State::FINAL);
    }

    {
        auto sync{MakeState(min_work)};
        BOOST_REQUIRE(sync.ProcessNextHeaders(headers, /*full_headers_message=*/true).success);
        BOOST_REQUIRE(sync.GetState() == HeadersSyncState::State::REDOWNLOAD);
        CBlockHeader bad{headers[0]};
        bad.wOffset = 16 * bad.nBits + 1;
        BOOST_CHECK(!CheckProofOfWork(bad, Params().GetConsensus()));
        const auto result{sync.ProcessNextHeaders({{bad}}, /*full_headers_message=*/true)};
        BOOST_CHECK(!result.success);
        BOOST_CHECK(sync.GetState() == HeadersSyncState::State::FINAL);
    }
}

BOOST_AUTO_TEST_CASE(insufficient_factor_work_does_not_accept_headers)
{
    const auto headers{MakeHeaders()};
    const arith_uint256 min_work{chain_start.nChainWork + GetBlockProof(headers[0]) +
                                 GetBlockProof(headers[1]) + GetBlockProof(headers[1])};
    auto sync{MakeState(min_work)};
    const auto result{sync.ProcessNextHeaders(headers, /*full_headers_message=*/false)};
    BOOST_CHECK(result.success);
    BOOST_CHECK(!result.request_more);
    BOOST_CHECK(result.pow_validated_headers.empty());
    BOOST_CHECK(sync.GetState() == HeadersSyncState::State::FINAL);
}

BOOST_AUTO_TEST_CASE(system_clock_lagging_behind_chain_start)
{
    BOOST_REQUIRE_EQUAL(Params().HeadersSync().max_future_block_time, 24 * 60 * 60);
    FakeNodeClock clock{(chain_start.GetBlockTime() - Params().HeadersSync().max_future_block_time) * 1s};
    BOOST_CHECK_NO_THROW(MakeState(chain_start.nChainWork));
    clock -= 1s;
    BOOST_CHECK_THROW(MakeState(chain_start.nChainWork), HeadersSyncState::SystemClockError);
}

BOOST_AUTO_TEST_SUITE_END()
