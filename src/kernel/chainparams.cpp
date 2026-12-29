// Copyright (c) 2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <kernel/chainparams.h>

#include <chainparamsseeds.h>
#include <consensus/amount.h>
#include <consensus/merkle.h>
#include <consensus/params.h>
#include <crypto/hex_base.h>
#include <hash.h>
#include <kernel/messagestartchars.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <script/script.h>
#include <script/verify_flags.h>
#include <uint256.h>
#include <util/chaintype.h>
#include <util/log.h>
#include <util/strencodings.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <map>
#include <span>
#include <utility>

using namespace util::hex_literals;

// FACTOR genesis transaction and 218-byte factoring header, carried from v6.0.43.
static CBlock CreateGenesisBlock(uint32_t nTime, uint64_t nNonce, uint16_t nBits,
                                 int32_t nVersion, int64_t wOffset, const CAmount& genesisReward)
{
    const char* timestamp = "The Times 4/20/2022 Russia Strikes Hard as It Pushes to Seize Donbas Region";
    const CScript output = CScript() <<
        "04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f"_hex
        << OP_CHECKSIG;

    CMutableTransaction tx;
    tx.version = 1;
    tx.vin.resize(1);
    tx.vout.resize(1);
    tx.vin[0].scriptSig = CScript() << 486604799 << CScriptNum(4)
        << std::vector<unsigned char>(timestamp, timestamp + strlen(timestamp));
    tx.vout[0].nValue = genesisReward;
    tx.vout[0].scriptPubKey = output;

    CBlock genesis;
    genesis.nTime = nTime;
    genesis.nBits = nBits;
    genesis.nNonce = nNonce;
    genesis.nVersion = nVersion;
    genesis.wOffset = wOffset;
    if (nTime == 1650449340) {
        genesis.nP1 = uint1024S("0x5b541e0fc53ad9c40daa99c31c17b");
    } else if (nTime == 1650443545) {
        genesis.nP1 = uint1024S("0xb5ff");
    } else {
        throw std::runtime_error("Unknown FACTOR genesis timestamp");
    }
    genesis.vtx.push_back(MakeTransactionRef(std::move(tx)));
    genesis.hashPrevBlock.SetNull();
    genesis.hashMerkleRoot = BlockMerkleRoot(genesis);
    return genesis;
}

void CChainParams::ApplyDeploymentOptions(const DeploymentOptions& opts)
{
    for (const auto& [dep, height] : opts.activation_heights) {
        switch (dep) {
        case Consensus::BuriedDeployment::DEPLOYMENT_SEGWIT:
            consensus.SegwitHeight = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_HEIGHTINCB:
            consensus.BIP34Height = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_DERSIG:
            consensus.BIP66Height = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_CLTV:
            consensus.BIP65Height = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_CSV:
            consensus.CSVHeight = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_TAPROOT:
            consensus.TaprootHeight = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_DEADPOOL:
            consensus.DeadpoolHeight = int{height};
            break;
        case Consensus::BuriedDeployment::DEPLOYMENT_HARD_DIFF_REMOVAL:
            consensus.HardDiffRemovalHeight = int{height};
            break;
        }
    }

    for (const auto& [deployment_pos, version_bits_params] : opts.version_bits_parameters) {
        consensus.vDeployments[deployment_pos].nStartTime = version_bits_params.start_time;
        consensus.vDeployments[deployment_pos].nTimeout = version_bits_params.timeout;
        consensus.vDeployments[deployment_pos].min_activation_height = version_bits_params.min_activation_height;
    }
}

// v32's headers-first presync buffer is provisional for FACTOR. The 240/6000
// ratio keeps about 25 commitments and roughly Bitcoin's byte budget with
// FACTOR's 218-byte headers. Regtest overrides the future-time allowance.
static constexpr HeadersSyncParams FACTOR_HEADERS_SYNC_PARAMS{240, 6000};

static void SetFactorDeployments(Consensus::Params& params, uint32_t period,
                                 uint32_t threshold, int64_t interim_start,
                                 int64_t interim_timeout, int64_t asert_start,
                                 int64_t asert_timeout)
{
    params.nMinerConfirmationWindow = period;
    params.nRuleChangeActivationThreshold = threshold;
    auto& dummy = params.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY];
    dummy.bit = 28;
    dummy.nStartTime = Consensus::BIP9Deployment::NEVER_ACTIVE;
    dummy.nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
    dummy.period = period;
    dummy.threshold = threshold;

    auto& interim = params.vDeployments[Consensus::DEPLOYMENT_INTERIM_DAA];
    interim.bit = 25;
    interim.nStartTime = interim_start;
    interim.nTimeout = interim_timeout;
    interim.period = Consensus::INTERIM_DAA_PERIOD;
    interim.threshold = Consensus::INTERIM_DAA_THRESHOLD;
    interim.max_active_blocks = Consensus::INTERIM_DAA_MAX_ACTIVE;

    auto& asert = params.vDeployments[Consensus::DEPLOYMENT_ASERT];
    asert.bit = 24;
    asert.nStartTime = asert_start;
    asert.nTimeout = asert_timeout;
    asert.period = period;
    asert.threshold = threshold;

    auto& deadpool_fee = params.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
    deadpool_fee.bit = 23;
    deadpool_fee.period = period;
    deadpool_fee.threshold = static_cast<uint32_t>((uint64_t{period} * 95 + 99) / 100);
}

static void SetFactorConsensusDefaults(Consensus::Params& params)
{
    // Bitcoin's compact hash target and height-based halving do not apply.
    // Leave these required v32 fields at zero until all consumers are ported.
    params.powLimit.SetNull();
    params.nSubsidyHalvingInterval = 0;
    params.enforce_BIP94 = false;
    params.signet_blocks = false;
    params.signet_challenge.clear();
    params.script_flag_exceptions.clear();
    params.BIP34Height = 1;
    params.BIP34Hash.SetNull();
    params.BIP65Height = 1;
    params.BIP66Height = 1;
    params.CSVHeight = 1;
    params.SegwitHeight = 1;
    params.TaprootHeight = 1;
    params.MinBIP9WarningHeight = 1;
    params.MillerRabinRounds = 50;
    params.hashRounds = 1;
    params.nBitsMin = 32;
    params.nBitsMax = 1022;
    params.nDeadpoolAnnounceMinBurn = 1'000'000;
}

class CMainParams : public CChainParams {
public:
    explicit CMainParams(const MainNetOptions& opts)
    {
        m_chain_type = ChainType::MAIN;
        SetFactorConsensusDefaults(consensus);
        consensus.DeadpoolHeight = 157248;
        consensus.HardDiffRemovalHeight = 168672;
        consensus.factorPowLimit = 230;
        consensus.nPowTargetTimespan = 14 * 24 * 60 * 60;
        consensus.nPowTargetSpacing = 30 * 60;
        consensus.nASERTHalfLife = 2 * 24 * 60 * 60;
        consensus.fPowAllowMinDifficultyBlocks = false;
        consensus.fPowNoRetargeting = false;
        consensus.nDeadpoolAnnounceMaturity = 100;
        consensus.nDeadpoolAnnounceValidity = 672;
        SetFactorDeployments(consensus, 672, 639, 1767225600LL, 1784505600LL,
                             1772323200LL, 1803859200LL);
        auto& deadpool_fee = consensus.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
        deadpool_fee.nStartTime = 1798078712LL;
        deadpool_fee.nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        deadpool_fee.min_activation_height = 186450;
        ApplyDeploymentOptions(opts.dep_opts);
        consensus.nMinimumChainWork = uint256{"00000000000000000000000000000000000000000000000000000000000010a8"};

        pchMessageStart = {0xca, 0xfe, 0xca, 0xfe};
        nDefaultPort = 30030;
        nPruneAfterHeight = 1;
        // Near-tip mainnet data at height 185627 (2026-12-09) used less than
        // 1 GB each for the block store and chainstate; round up for planning.
        m_assumed_blockchain_size = 1;
        m_assumed_chain_state_size = 1;

        genesis = CreateGenesisBlock(1650449340, 4081969520ULL, 230, 0, 2375, 0);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"79cb40f8075b0e3dc2bc468c5ce2a7acbe0afd36c6c3d3a134ea692edac7de49"});
        assert(genesis.hashMerkleRoot == uint256{"fe56b75eb001df55cfe63e768ff54a7a376a3108119c9cedd1c6b5045649b108"});
        consensus.defaultAssumeValid = consensus.hashGenesisBlock;
        m_checkpoints = {
            {0, consensus.hashGenesisBlock},
            {14000, uint256{"7da5b7fb59a8b8aa645e89f7efb154a70237ee462b91933edbd877de5bf08e92"}},
        };

        vSeeds = {"sn0.projectfactor.io", "sn1.projectfactor.io", "sn2.projectfactor.io",
                  "sn3.projectfactor.io", "sn4.projectfactor.io", "sn5.projectfactor.io",
                  "sn6.projectfactor.io", "sn7.projectfactor.io", "sn8.projectfactor.io",
                  "sn9.projectfactor.io"};
        vFixedSeeds = std::vector<uint8_t>(std::begin(chainparams_seed_main), std::end(chainparams_seed_main));
        base58Prefixes[PUBKEY_ADDRESS] = {0};
        base58Prefixes[SCRIPT_ADDRESS] = {5};
        base58Prefixes[SECRET_KEY] = {128};
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x88, 0xB2, 0x1E};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x88, 0xAD, 0xE4};
        bech32_hrp = "fact";
        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;
        m_assumeutxo_data.clear();
        chainTxData = {1653056471, 14001, 0.00420f};
        m_headers_sync_params = FACTOR_HEADERS_SYNC_PARAMS;
    }
};

class CTestNetParams : public CChainParams {
public:
    explicit CTestNetParams(const TestNetOptions& opts)
    {
        m_chain_type = ChainType::TESTNET;
        SetFactorConsensusDefaults(consensus);
        consensus.DeadpoolHeight = 1;
        consensus.HardDiffRemovalHeight = 1;
        consensus.factorPowLimit = 32;
        consensus.nPowTargetTimespan = 24 * 60 * 60;
        consensus.nPowTargetSpacing = 5 * 60;
        consensus.nASERTHalfLife = 60 * 60;
        consensus.fPowAllowMinDifficultyBlocks = true;
        consensus.fPowNoRetargeting = false;
        consensus.nDeadpoolAnnounceMaturity = 5;
        consensus.nDeadpoolAnnounceValidity = 100;
        SetFactorDeployments(consensus, 288, 90, 1767225600LL,
                             Consensus::BIP9Deployment::NO_TIMEOUT,
                             Consensus::BIP9Deployment::ALWAYS_ACTIVE,
                             Consensus::BIP9Deployment::NO_TIMEOUT);
        auto& deadpool_fee = consensus.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
        deadpool_fee.nStartTime = 1798089431LL;
        deadpool_fee.nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        deadpool_fee.min_activation_height = 22;
        ApplyDeploymentOptions(opts.dep_opts);
        consensus.nMinimumChainWork = uint256{"00000000000000000000000000000000000000000000000000000000000010a8"};

        pchMessageStart = {0xfa, 0xc7, 0x02, 0x88};
        nDefaultPort = 42069;
        nPruneAfterHeight = 1;
        m_assumed_blockchain_size = 40;
        m_assumed_chain_state_size = 2;

        // v22 testnet deliberately shares the regression genesis block.
        genesis = CreateGenesisBlock(1650443545, 2706135317ULL, 32, 0, 254, 0);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"38039464f800f026086985e81e6af3ceb35c2b93f042d79ab637d692eb002136"});
        assert(genesis.hashMerkleRoot == uint256{"fe56b75eb001df55cfe63e768ff54a7a376a3108119c9cedd1c6b5045649b108"});
        consensus.defaultAssumeValid = consensus.hashGenesisBlock;

        vFixedSeeds = std::vector<uint8_t>(std::begin(chainparams_seed_test), std::end(chainparams_seed_test));
        base58Prefixes[PUBKEY_ADDRESS] = {111};
        base58Prefixes[SCRIPT_ADDRESS] = {196};
        base58Prefixes[SECRET_KEY] = {239};
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};
        bech32_hrp = "tfact";
        fDefaultConsistencyChecks = false;
        m_is_mockable_chain = false;
        m_assumeutxo_data.clear();
        chainTxData = {1653331887, 3991, 0.00135f};
        m_headers_sync_params = FACTOR_HEADERS_SYNC_PARAMS;
    }
};

class CRegTestParams : public CChainParams {
public:
    explicit CRegTestParams(const RegTestOptions& opts)
    {
        if (opts.enforce_bip94) throw std::runtime_error("FACTOR regtest does not support Bitcoin BIP94");
        m_chain_type = ChainType::REGTEST;
        SetFactorConsensusDefaults(consensus);
        consensus.MinBIP9WarningHeight = 0;
        consensus.DeadpoolHeight = 1;
        consensus.HardDiffRemovalHeight = 1;
        consensus.factorPowLimit = 32;
        consensus.nPowTargetTimespan = 14 * 24 * 60 * 60;
        consensus.nPowTargetSpacing = 30 * 60;
        consensus.nASERTHalfLife = 60 * 60;
        consensus.fPowAllowMinDifficultyBlocks = false;
        consensus.fPowNoRetargeting = true;
        consensus.nDeadpoolAnnounceMaturity = 5;
        consensus.nDeadpoolAnnounceValidity = 100;
        SetFactorDeployments(consensus, 32, 24, 0,
                             Consensus::BIP9Deployment::NO_TIMEOUT, 0,
                             Consensus::BIP9Deployment::NO_TIMEOUT);
        auto& deadpool_fee = consensus.vDeployments[Consensus::DEPLOYMENT_DEADPOOL_FEE];
        deadpool_fee.nStartTime = 0;
        deadpool_fee.nTimeout = Consensus::BIP9Deployment::NO_TIMEOUT;
        auto& dummy = consensus.vDeployments[Consensus::DEPLOYMENT_TESTDUMMY];
        dummy.nStartTime = 0;
        ApplyDeploymentOptions(opts.dep_opts);
        consensus.nMinimumChainWork = uint256{"00000000000000000000000000000000000000000000000000000000000010a8"};
        consensus.defaultAssumeValid.SetNull();

        pchMessageStart = {0xbe, 0xdb, 0xed, 0xbe};
        nDefaultPort = 18444;
        nPruneAfterHeight = opts.fastprune ? 100 : 1000;
        m_assumed_blockchain_size = 0;
        m_assumed_chain_state_size = 0;

        genesis = CreateGenesisBlock(1650443545, 2706135317ULL, 32, 0, 254, 0);
        consensus.hashGenesisBlock = genesis.GetHash();
        assert(consensus.hashGenesisBlock == uint256{"38039464f800f026086985e81e6af3ceb35c2b93f042d79ab637d692eb002136"});
        assert(genesis.hashMerkleRoot == uint256{"fe56b75eb001df55cfe63e768ff54a7a376a3108119c9cedd1c6b5045649b108"});

        base58Prefixes[PUBKEY_ADDRESS] = {111};
        base58Prefixes[SCRIPT_ADDRESS] = {196};
        base58Prefixes[SECRET_KEY] = {239};
        base58Prefixes[EXT_PUBLIC_KEY] = {0x04, 0x35, 0x87, 0xCF};
        base58Prefixes[EXT_SECRET_KEY] = {0x04, 0x35, 0x83, 0x94};
        bech32_hrp = "bcrt";
        m_checkpoints = {{0, consensus.hashGenesisBlock}};
        fDefaultConsistencyChecks = true;
        m_is_mockable_chain = true;
        m_assumeutxo_data.clear();
        chainTxData = {0, 0, 0};
        m_headers_sync_params = FACTOR_HEADERS_SYNC_PARAMS;
        m_headers_sync_params.max_future_block_time = 24 * 60 * 60;
    }
};

std::unique_ptr<const CChainParams> CChainParams::SigNet(const SigNetOptions&)
{
    throw std::runtime_error("FACTOR signet is not implemented; its v22 genesis has no valid factoring proof");
}

std::unique_ptr<const CChainParams> CChainParams::RegTest(const RegTestOptions& options)
{
    return std::make_unique<const CRegTestParams>(options);
}

std::unique_ptr<const CChainParams> CChainParams::Main(const MainNetOptions& options)
{
    return std::make_unique<const CMainParams>(options);
}

std::unique_ptr<const CChainParams> CChainParams::TestNet(const TestNetOptions& options)
{
    return std::make_unique<const CTestNetParams>(options);
}

std::unique_ptr<const CChainParams> CChainParams::TestNet4(const TestNetOptions&)
{
    throw std::runtime_error("Bitcoin testnet4 is not a FACTOR network");
}

std::vector<int> CChainParams::GetAvailableSnapshotHeights() const
{
    std::vector<int> heights;
    heights.reserve(m_assumeutxo_data.size());

    for (const auto& data : m_assumeutxo_data) {
        heights.emplace_back(data.height);
    }
    return heights;
}

std::optional<ChainType> GetNetworkForMagic(const MessageStartChars& message)
{
    const auto mainnet_msg = CChainParams::Main()->MessageStart();
    const auto testnet_msg = CChainParams::TestNet()->MessageStart();
    const auto regtest_msg = CChainParams::RegTest()->MessageStart();

    if (std::ranges::equal(message, mainnet_msg)) {
        return ChainType::MAIN;
    } else if (std::ranges::equal(message, testnet_msg)) {
        return ChainType::TESTNET;
    } else if (std::ranges::equal(message, regtest_msg)) {
        return ChainType::REGTEST;
    }
    return std::nullopt;
}
