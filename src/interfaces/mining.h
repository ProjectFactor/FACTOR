// Copyright (c) 2024-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_INTERFACES_MINING_H
#define BITCOIN_INTERFACES_MINING_H

#include <consensus/amount.h>
#include <interfaces/types.h>
#include <node/mining_types.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <uint256.h>
#include <util/time.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace node {
struct NodeContext;
} // namespace node

namespace interfaces {

//! Block template interface
class BlockTemplate
{
public:
    virtual ~BlockTemplate() = default;

    virtual CBlockHeader getBlockHeader() = 0;
    // Block contains a dummy coinbase transaction that should not be used and
    // it may not match a transaction constructed from getCoinbaseTx().
    virtual CBlock getBlock() = 0;

    // Fees per transaction, not including coinbase transaction.
    virtual std::vector<CAmount> getTxFees() = 0;
    // Sigop cost per transaction, not including coinbase transaction.
    virtual std::vector<int64_t> getTxSigops() = 0;

    /** Return fields needed to construct a coinbase transaction */
    virtual node::CoinbaseTx getCoinbaseTx() = 0;

    /**
     * Compute merkle path to the coinbase transaction
     *
     * @return merkle path ordered from the deepest
     */
    virtual std::vector<uint256> getCoinbaseMerklePath() = 0;

    /** Deprecated Bitcoin nonce-only submission. FACTOR nodes throw because
     * this interface cannot carry the factor or offset. It remains only so
     * older IPC clients receive an explicit error. */
    virtual bool submitSolution(uint32_t version, uint32_t timestamp, uint32_t nonce, CTransactionRef coinbase, std::string& reason, std::string& debug) = 0;

    /** Construct and broadcast the FACTOR block, updating the template's
     * version, timestamp, complete factoring proof, coinbase, and merkle root.
     * The factor, offset, and 64-bit nonce must satisfy the header's PoW.
     *
     * @param[in] coinbase Complete coinbase transaction, including witness.
     * @param[out] reason BIP22 failure reason.
     * @param[out] debug More detailed rejection reason.
     *
     * Unlike submitblock RPC, this does not add a missing coinbase witness
     * reserved value. At heights <= 16, the one-byte BIP34 height push in
     * getCoinbaseTx().script_sig_prefix needs another byte in scriptSig to
     * satisfy the minimum coinbase script length.
     *
     * @return true if the block was accepted as a new block.
     */
    virtual bool submitFactorSolution(int32_t, uint32_t, uint64_t,
                                      const uint1024&, int64_t, CTransactionRef,
                                      std::string&, std::string&)
    {
        throw std::runtime_error("FACTOR proof submission is unavailable through this mining client");
    }

    //! Deprecated older method preserved to return an explicit error for IPC
    //! clients using mining.capnp @7.
    virtual bool submitSolutionOld7(uint32_t, uint32_t, uint32_t, CTransactionRef)
    {
        throw std::runtime_error("Old submitSolution (@7) not supported. Please update your client!");
    }

    /**
     * Waits for fees in the next block to rise, a new tip or the timeout.
     *
     * @param[in] options   Control the timeout (default forever) and by how much total fees
     *                      for the next block should rise (default infinite).
     *
     * @returns a new BlockTemplate or nothing if the timeout occurs.
     *
     * On testnet this will additionally return a template with difficulty 1 if
     * the tip is more than 20 minutes old.
     */
    virtual std::unique_ptr<BlockTemplate> waitNext(node::BlockWaitOptions options = {}) = 0;

    /**
     * Interrupts the current wait for the next block template.
    */
    virtual void interruptWait() = 0;
};

//! Interface giving clients (RPC, Stratum v2 Template Provider in the future)
//! ability to create block templates.
class Mining
{
public:
    virtual ~Mining() = default;

    //! If this chain is exclusively used for testing
    virtual bool isTestChain() = 0;

    //! Returns whether IBD is still in progress.
    virtual bool isInitialBlockDownload() = 0;

    //! Returns the hash and height for the tip of this chain
    virtual std::optional<BlockRef> getTip() = 0;

    /**
     * Waits for the connected tip to change. During node initialization, this will
     * wait until the tip is connected (regardless of `timeout`).
     *
     * @param[in] current_tip block hash of the current chain tip. Function waits
     *                        for the chain tip to differ from this.
     * @param[in] timeout     how long to wait for a new tip (default is forever)
     *
     * @retval BlockRef hash and height of the current chain tip after this call.
     * @retval std::nullopt if the node is shut down or interrupt() is called.
     */
    virtual std::optional<BlockRef> waitTipChanged(uint256 current_tip, MillisecondsDouble timeout = MillisecondsDouble::max()) = 0;

   /**
     * Construct a new block template.
     *
     * @param[in] options options for creating the block
     * @param[in] cooldown wait for tip to be connected and IBD to complete.
     *                     If the best header is ahead of the tip, wait for the
     *                     tip to catch up. It's recommended to disable this on
     *                     regtest and signets with only one miner, as these
     *                     could stall.
     * @retval BlockTemplate a block template.
     * @retval std::nullptr if the node is shut down or interrupt() is called.
     */
    virtual std::unique_ptr<BlockTemplate> createNewBlock(const node::BlockCreateOptions& options = {}, bool cooldown = true) = 0;

    /**
     * Interrupts createNewBlock and waitTipChanged.
     */
    virtual void interrupt() = 0;

    /**
     * Checks if a given block is valid.
     *
     * @param[in] block       the block to check
     * @param[in] options     verification options: the proof-of-work check can be
     *                        skipped in order to verify a template generated by
     *                        external software.
     * @param[out] reason     failure reason (BIP22)
     * @param[out] debug      more detailed rejection reason
     * @returns               whether the block is valid
     *
     * For signets the challenge verification is skipped when check_pow is false.
     */
    virtual bool checkBlock(const CBlock& block, const node::BlockCheckOptions& options, std::string& reason, std::string& debug) = 0;

    /**
     * Process a fully assembled block.
     *
     * Similar to the submitblock RPC. Accepts a complete block, validates
     * it, and if accepted as new, processes it into chainstate. Accepted
     * blocks may then be announced to peers through normal validation signals.
     *
     * @param[in]  block  the complete block to submit
     * @param[out] reason failure reason (BIP22)
     * @param[out] debug  more detailed rejection reason
     * @returns           true if the block was accepted as a new block. Returns
     *                    false and sets reason if the block is a duplicate or
     *                    the validation result is inconclusive.
     *
     * @note Unlike the submitblock RPC, this method does not call
     *       UpdateUncommittedBlockStructures to add a missing coinbase witness
     *       reserved value. Callers must submit a fully formed block, including
     *       the coinbase witness when a witness commitment is present.
     */
    virtual bool submitBlock(const CBlock& block, std::string& reason, std::string& debug) = 0;

    /**
     * Fetch raw transactions from the mempool by txid.
     *
     * @param[in] txids   transaction ids to look up
     * @returns           one entry per requested txid containing the
     *                    transaction if found, otherwise nullptr
     */
    virtual std::vector<CTransactionRef> getTransactionsByTxID(const std::vector<Txid>& txids) = 0;

    /**
     * Fetch raw transactions from the mempool by wtxid.
     *
     * @param[in] wtxids   witness transaction ids to look up
     * @returns            one entry per requested wtxid containing the
     *                     transaction if found, otherwise nullptr
     */
    virtual std::vector<CTransactionRef> getTransactionsByWitnessID(const std::vector<Wtxid>& wtxids) = 0;

    //! Get internal node context. Useful for RPC and testing,
    //! but not accessible across processes.
    virtual const node::NodeContext* context() { return nullptr; }
};

//! Return implementation of Mining interface.
//!
//! @param[in] wait_loaded waits for chainstate data to be loaded before
//!                        returning. Used to prevent external clients from
//!                        being able to crash the node during startup.
std::unique_ptr<Mining> MakeMining(const node::NodeContext& node, bool wait_loaded=true);

} // namespace interfaces

#endif // BITCOIN_INTERFACES_MINING_H
