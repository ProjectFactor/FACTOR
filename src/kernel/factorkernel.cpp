// Copyright (c) 2022-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#define FACTORKERNEL_BUILD

#include <kernel/factorkernel.h>

#include <chain.h>
#include <coins.h>
#include <consensus/tx_check.h>
#include <consensus/validation.h>
#include <dbwrapper.h>
#include <kernel/caches.h>
#include <kernel/chainparams.h>
#include <kernel/checks.h>
#include <kernel/context.h>
#include <kernel/notifications_interface.h>
#include <kernel/warning.h>
#include <logging.h>
#include <node/blockstorage.h>
#include <node/chainstate.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/interpreter.h>
#include <script/script.h>
#include <script/verify_flags.h>
#include <serialize.h>
#include <streams.h>
#include <sync.h>
#include <uint256.h>
#include <undo.h>
#include <util/check.h>
#include <util/fs.h>
#include <util/result.h>
#include <util/signalinterrupt.h>
#include <util/task_runner.h>
#include <util/time.h>
#include <util/translation.h>
#include <validation.h>
#include <validationinterface.h>

#include <cstddef>
#include <cstring>
#include <exception>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace Consensus {
struct Params;
} // namespace Consensus

using kernel::ChainstateRole;
using util::ImmediateTaskRunner;

// Define G_TRANSLATION_FUN symbol in libfactorkernel library so users of the
// library aren't required to export this symbol
extern const TranslateFn G_TRANSLATION_FUN{nullptr};

static const kernel::Context factorkernel_context_static{};

namespace {

bool is_valid_flag_combination(script_verify_flags flags)
{
    if (flags & SCRIPT_VERIFY_CLEANSTACK && ~flags & (SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS)) return false;
    if (flags & SCRIPT_VERIFY_WITNESS && ~flags & SCRIPT_VERIFY_P2SH) return false;
    return true;
}

class WriterStream
{
private:
    factorkernel_WriteBytes m_writer;
    void* m_user_data;

public:
    WriterStream(factorkernel_WriteBytes writer, void* user_data)
        : m_writer{writer}, m_user_data{user_data} {}

    //
    // Stream subset
    //
    void write(std::span<const std::byte> src)
    {
        if (m_writer(src.data(), src.size(), m_user_data) != 0) {
            throw std::runtime_error("Failed to write serialization data");
        }
    }

    template <typename T>
    WriterStream& operator<<(const T& obj)
    {
        ::Serialize(*this, obj);
        return *this;
    }
};

template <typename C, typename CPP>
struct Handle {
    static C* ref(CPP* cpp_type)
    {
        return reinterpret_cast<C*>(cpp_type);
    }

    static const C* ref(const CPP* cpp_type)
    {
        return reinterpret_cast<const C*>(cpp_type);
    }

    template <typename... Args>
    static C* create(Args&&... args)
    {
        auto cpp_obj{std::make_unique<CPP>(std::forward<Args>(args)...)};
        return ref(cpp_obj.release());
    }

    static C* copy(const C* ptr)
    {
        auto cpp_obj{std::make_unique<CPP>(get(ptr))};
        return ref(cpp_obj.release());
    }

    static const CPP& get(const C* ptr)
    {
        return *reinterpret_cast<const CPP*>(ptr);
    }

    static CPP& get(C* ptr)
    {
        return *reinterpret_cast<CPP*>(ptr);
    }

    static void operator delete(void* ptr)
    {
        delete reinterpret_cast<CPP*>(ptr);
    }
};

} // namespace

struct factorkernel_BlockTreeEntry: Handle<factorkernel_BlockTreeEntry, CBlockIndex> {};
struct factorkernel_Block : Handle<factorkernel_Block, std::shared_ptr<const CBlock>> {};
struct factorkernel_BlockValidationState : Handle<factorkernel_BlockValidationState, BlockValidationState> {};
struct factorkernel_TxValidationState : Handle<factorkernel_TxValidationState, TxValidationState> {};

namespace {

BCLog::Level get_bclog_level(factorkernel_LogLevel level)
{
    switch (level) {
    case factorkernel_LogLevel_INFO: {
        return BCLog::Level::Info;
    }
    case factorkernel_LogLevel_DEBUG: {
        return BCLog::Level::Debug;
    }
    case factorkernel_LogLevel_TRACE: {
        return BCLog::Level::Trace;
    }
    }
    assert(false);
}

BCLog::LogFlags get_bclog_flag(factorkernel_LogCategory category)
{
    switch (category) {
    case factorkernel_LogCategory_BENCH: {
        return BCLog::LogFlags::BENCH;
    }
    case factorkernel_LogCategory_BLOCKSTORAGE: {
        return BCLog::LogFlags::BLOCKSTORAGE;
    }
    case factorkernel_LogCategory_COINDB: {
        return BCLog::LogFlags::COINDB;
    }
    case factorkernel_LogCategory_LEVELDB: {
        return BCLog::LogFlags::LEVELDB;
    }
    case factorkernel_LogCategory_MEMPOOL: {
        return BCLog::LogFlags::MEMPOOL;
    }
    case factorkernel_LogCategory_PRUNE: {
        return BCLog::LogFlags::PRUNE;
    }
    case factorkernel_LogCategory_RAND: {
        return BCLog::LogFlags::RAND;
    }
    case factorkernel_LogCategory_REINDEX: {
        return BCLog::LogFlags::REINDEX;
    }
    case factorkernel_LogCategory_VALIDATION: {
        return BCLog::LogFlags::VALIDATION;
    }
    case factorkernel_LogCategory_KERNEL: {
        return BCLog::LogFlags::KERNEL;
    }
    case factorkernel_LogCategory_ALL: {
        return BCLog::LogFlags::ALL;
    }
    }
    assert(false);
}

factorkernel_SynchronizationState cast_state(SynchronizationState state)
{
    switch (state) {
    case SynchronizationState::INIT_REINDEX:
        return factorkernel_SynchronizationState_INIT_REINDEX;
    case SynchronizationState::INIT_DOWNLOAD:
        return factorkernel_SynchronizationState_INIT_DOWNLOAD;
    case SynchronizationState::POST_INIT:
        return factorkernel_SynchronizationState_POST_INIT;
    } // no default case, so the compiler can warn about missing cases
    assert(false);
}

factorkernel_Warning cast_factorkernel_warning(kernel::Warning warning)
{
    switch (warning) {
    case kernel::Warning::UNKNOWN_NEW_RULES_ACTIVATED:
        return factorkernel_Warning_UNKNOWN_NEW_RULES_ACTIVATED;
    case kernel::Warning::LARGE_WORK_INVALID_CHAIN:
        return factorkernel_Warning_LARGE_WORK_INVALID_CHAIN;
    } // no default case, so the compiler can warn about missing cases
    assert(false);
}

struct LoggingConnection {
    std::unique_ptr<std::list<std::function<void(const std::string&)>>::iterator> m_connection;
    void* m_user_data;
    std::function<void(void* user_data)> m_deleter;

    LoggingConnection(factorkernel_LogCallback callback, void* user_data, factorkernel_DestroyCallback user_data_destroy_callback)
    {
        LOCK(cs_main);

        auto connection{LogInstance().PushBackCallback([callback, user_data](const std::string& str) { callback(user_data, str.c_str(), str.length()); })};

        // Only start logging if we just added the connection.
        if (LogInstance().NumConnections() == 1 && !LogInstance().StartLogging()) {
            LogError("Logger start failed.");
            LogInstance().DeleteCallback(connection);
            if (user_data && user_data_destroy_callback) {
                user_data_destroy_callback(user_data);
            }
            throw std::runtime_error("Failed to start logging");
        }

        m_connection = std::make_unique<std::list<std::function<void(const std::string&)>>::iterator>(connection);
        m_user_data = user_data;
        m_deleter = user_data_destroy_callback;

        LogDebug(BCLog::KERNEL, "Logger connected.");
    }

    ~LoggingConnection()
    {
        LOCK(cs_main);
        LogDebug(BCLog::KERNEL, "Logger disconnecting.");

        // Switch back to buffering by calling DisconnectTestLogger if the
        // connection that we are about to remove is the last one.
        if (LogInstance().NumConnections() == 1) {
            LogInstance().DisconnectTestLogger();
        } else {
            LogInstance().DeleteCallback(*m_connection);
        }

        m_connection.reset();
        if (m_user_data && m_deleter) {
            m_deleter(m_user_data);
        }
    }
};

class KernelNotifications final : public kernel::Notifications
{
private:
    factorkernel_NotificationInterfaceCallbacks m_cbs;

public:
    KernelNotifications(factorkernel_NotificationInterfaceCallbacks cbs)
        : m_cbs{cbs}
    {
    }

    ~KernelNotifications()
    {
        if (m_cbs.user_data && m_cbs.user_data_destroy) {
            m_cbs.user_data_destroy(m_cbs.user_data);
        }
        m_cbs.user_data_destroy = nullptr;
        m_cbs.user_data = nullptr;
    }

    kernel::InterruptResult blockTip(SynchronizationState state, const CBlockIndex& index, double verification_progress) override
    {
        if (m_cbs.block_tip) m_cbs.block_tip(m_cbs.user_data, cast_state(state), factorkernel_BlockTreeEntry::ref(&index), verification_progress);
        return {};
    }
    void headerTip(SynchronizationState state, int64_t height, int64_t timestamp, bool presync) override
    {
        if (m_cbs.header_tip) m_cbs.header_tip(m_cbs.user_data, cast_state(state), height, timestamp, presync ? 1 : 0);
    }
    void progress(const bilingual_str& title, int progress_percent, bool resume_possible) override
    {
        if (m_cbs.progress) m_cbs.progress(m_cbs.user_data, title.original.c_str(), title.original.length(), progress_percent, resume_possible ? 1 : 0);
    }
    void warningSet(kernel::Warning id, const bilingual_str& message) override
    {
        if (m_cbs.warning_set) m_cbs.warning_set(m_cbs.user_data, cast_factorkernel_warning(id), message.original.c_str(), message.original.length());
    }
    void warningUnset(kernel::Warning id) override
    {
        if (m_cbs.warning_unset) m_cbs.warning_unset(m_cbs.user_data, cast_factorkernel_warning(id));
    }
    void flushError(const bilingual_str& message) override
    {
        if (m_cbs.flush_error) m_cbs.flush_error(m_cbs.user_data, message.original.c_str(), message.original.length());
    }
    void fatalError(const bilingual_str& message) override
    {
        if (m_cbs.fatal_error) m_cbs.fatal_error(m_cbs.user_data, message.original.c_str(), message.original.length());
    }
};

class KernelValidationInterface final : public CValidationInterface
{
public:
    factorkernel_ValidationInterfaceCallbacks m_cbs;

    explicit KernelValidationInterface(const factorkernel_ValidationInterfaceCallbacks vi_cbs) : m_cbs{vi_cbs} {}

    ~KernelValidationInterface()
    {
        if (m_cbs.user_data && m_cbs.user_data_destroy) {
            m_cbs.user_data_destroy(m_cbs.user_data);
        }
        m_cbs.user_data = nullptr;
        m_cbs.user_data_destroy = nullptr;
    }

protected:
    void BlockChecked(const std::shared_ptr<const CBlock>& block, const BlockValidationState& stateIn) override
    {
        if (m_cbs.block_checked) {
            m_cbs.block_checked(m_cbs.user_data,
                                factorkernel_Block::copy(factorkernel_Block::ref(&block)),
                                factorkernel_BlockValidationState::ref(&stateIn));
        }
    }

    void NewPoWValidBlock(const CBlockIndex* pindex, const std::shared_ptr<const CBlock>& block) override
    {
        if (m_cbs.pow_valid_block) {
            m_cbs.pow_valid_block(m_cbs.user_data,
                                  factorkernel_Block::copy(factorkernel_Block::ref(&block)),
                                  factorkernel_BlockTreeEntry::ref(pindex));
        }
    }

    void BlockConnected(const ChainstateRole& role, const std::shared_ptr<const CBlock>& block, const CBlockIndex* pindex) override
    {
        if (m_cbs.block_connected) {
            m_cbs.block_connected(m_cbs.user_data,
                                  factorkernel_Block::copy(factorkernel_Block::ref(&block)),
                                  factorkernel_BlockTreeEntry::ref(pindex));
        }
    }

    void BlockDisconnected(const std::shared_ptr<const CBlock>& block, const CBlockIndex* pindex) override
    {
        if (m_cbs.block_disconnected) {
            m_cbs.block_disconnected(m_cbs.user_data,
                                     factorkernel_Block::copy(factorkernel_Block::ref(&block)),
                                     factorkernel_BlockTreeEntry::ref(pindex));
        }
    }
};

struct ContextOptions {
    mutable Mutex m_mutex;
    std::unique_ptr<const CChainParams> m_chainparams GUARDED_BY(m_mutex);
    std::shared_ptr<KernelNotifications> m_notifications GUARDED_BY(m_mutex);
    std::shared_ptr<KernelValidationInterface> m_validation_interface GUARDED_BY(m_mutex);
};

class Context
{
public:
    std::unique_ptr<kernel::Context> m_context;

    std::shared_ptr<KernelNotifications> m_notifications;

    std::unique_ptr<util::SignalInterrupt> m_interrupt;

    std::unique_ptr<ValidationSignals> m_signals;

    std::unique_ptr<const CChainParams> m_chainparams;

    std::shared_ptr<KernelValidationInterface> m_validation_interface;

    Context(const ContextOptions* options, bool& sane)
        : m_context{std::make_unique<kernel::Context>()},
          m_interrupt{std::make_unique<util::SignalInterrupt>()}
    {
        if (options) {
            LOCK(options->m_mutex);
            if (options->m_chainparams) {
                m_chainparams = std::make_unique<const CChainParams>(*options->m_chainparams);
            }
            if (options->m_notifications) {
                m_notifications = options->m_notifications;
            }
            if (options->m_validation_interface) {
                m_signals = std::make_unique<ValidationSignals>(std::make_unique<ImmediateTaskRunner>());
                m_validation_interface = options->m_validation_interface;
                m_signals->RegisterSharedValidationInterface(m_validation_interface);
            }
        }

        if (!m_chainparams) {
            m_chainparams = CChainParams::Main();
        }
        if (!m_notifications) {
            m_notifications = std::make_shared<KernelNotifications>(factorkernel_NotificationInterfaceCallbacks{
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr});
        }

        if (!kernel::SanityChecks(*m_context)) {
            sane = false;
        }
    }

    ~Context()
    {
        if (m_signals) {
            m_signals->UnregisterSharedValidationInterface(m_validation_interface);
        }
    }
};

//! Helper struct to wrap the ChainstateManager-related Options
struct ChainstateManagerOptions {
    mutable Mutex m_mutex;
    ChainstateManager::Options m_chainman_options GUARDED_BY(m_mutex);
    node::BlockManager::Options m_blockman_options GUARDED_BY(m_mutex);
    std::shared_ptr<const Context> m_context;
    node::ChainstateLoadOptions m_chainstate_load_options GUARDED_BY(m_mutex);
    uint64_t m_db_cache_bytes GUARDED_BY(m_mutex){DEFAULT_KERNEL_CACHE};

    ChainstateManagerOptions(const std::shared_ptr<const Context>& context, const fs::path& data_dir, const fs::path& blocks_dir)
        : m_chainman_options{ChainstateManager::Options{
              .chainparams = *context->m_chainparams,
              .datadir = data_dir,
              .notifications = *context->m_notifications,
              .signals = context->m_signals.get()}},
          m_blockman_options{node::BlockManager::Options{
              .chainparams = *context->m_chainparams,
              .blocks_dir = blocks_dir,
              .notifications = *context->m_notifications,
              .block_tree_db_params = DBParams{
                  .path = data_dir / "blocks" / "index",
                  .cache_bytes = kernel::CacheSizes{DEFAULT_KERNEL_CACHE}.block_tree_db,
              }}},
          m_context{context}, m_chainstate_load_options{node::ChainstateLoadOptions{}}
    {
    }
};

struct ChainMan {
    std::unique_ptr<ChainstateManager> m_chainman;
    std::shared_ptr<const Context> m_context;

    ChainMan(std::unique_ptr<ChainstateManager> chainman, std::shared_ptr<const Context> context)
        : m_chainman(std::move(chainman)), m_context(std::move(context)) {}
};

} // namespace

struct factorkernel_Transaction : Handle<factorkernel_Transaction, std::shared_ptr<const CTransaction>> {};
struct factorkernel_TransactionOutput : Handle<factorkernel_TransactionOutput, CTxOut> {};
struct factorkernel_ScriptPubkey : Handle<factorkernel_ScriptPubkey, CScript> {};
struct factorkernel_LoggingConnection : Handle<factorkernel_LoggingConnection, LoggingConnection> {};
struct factorkernel_ContextOptions : Handle<factorkernel_ContextOptions, ContextOptions> {};
struct factorkernel_Context : Handle<factorkernel_Context, std::shared_ptr<const Context>> {};
struct factorkernel_ChainParameters : Handle<factorkernel_ChainParameters, CChainParams> {};
struct factorkernel_ChainstateManagerOptions : Handle<factorkernel_ChainstateManagerOptions, ChainstateManagerOptions> {};
struct factorkernel_ChainstateManager : Handle<factorkernel_ChainstateManager, ChainMan> {};
struct factorkernel_Chain : Handle<factorkernel_Chain, CChain> {};
struct factorkernel_BlockSpentOutputs : Handle<factorkernel_BlockSpentOutputs, std::shared_ptr<CBlockUndo>> {};
struct factorkernel_TransactionSpentOutputs : Handle<factorkernel_TransactionSpentOutputs, CTxUndo> {};
struct factorkernel_Coin : Handle<factorkernel_Coin, Coin> {};
struct factorkernel_BlockHash : Handle<factorkernel_BlockHash, uint256> {};
struct factorkernel_TransactionInput : Handle<factorkernel_TransactionInput, CTxIn> {};
struct factorkernel_WitnessStack : Handle<factorkernel_WitnessStack, CScriptWitness> {};
struct factorkernel_TransactionOutPoint: Handle<factorkernel_TransactionOutPoint, COutPoint> {};
struct factorkernel_Txid: Handle<factorkernel_Txid, Txid> {};
struct factorkernel_PrecomputedTransactionData : Handle<factorkernel_PrecomputedTransactionData, PrecomputedTransactionData> {};
struct factorkernel_BlockHeader: Handle<factorkernel_BlockHeader, CBlockHeader> {};
struct factorkernel_ConsensusParams: Handle<factorkernel_ConsensusParams, Consensus::Params> {};

factorkernel_Transaction* factorkernel_transaction_create(const void* raw_transaction, size_t raw_transaction_len)
{
    assert(raw_transaction != nullptr || raw_transaction_len == 0);
    try {
        SpanReader stream{std::span{reinterpret_cast<const std::byte*>(raw_transaction), raw_transaction_len}};
        return factorkernel_Transaction::create(std::make_shared<const CTransaction>(deserialize, TX_WITH_WITNESS, stream));
    } catch (...) {
        return nullptr;
    }
}

size_t factorkernel_transaction_count_outputs(const factorkernel_Transaction* transaction)
{
    return factorkernel_Transaction::get(transaction)->vout.size();
}

const factorkernel_TransactionOutput* factorkernel_transaction_get_output_at(const factorkernel_Transaction* transaction, size_t output_index)
{
    const CTransaction& tx = *factorkernel_Transaction::get(transaction);
    assert(output_index < tx.vout.size());
    return factorkernel_TransactionOutput::ref(&tx.vout[output_index]);
}

size_t factorkernel_transaction_count_inputs(const factorkernel_Transaction* transaction)
{
    return factorkernel_Transaction::get(transaction)->vin.size();
}

const factorkernel_TransactionInput* factorkernel_transaction_get_input_at(const factorkernel_Transaction* transaction, size_t input_index)
{
    assert(input_index < factorkernel_Transaction::get(transaction)->vin.size());
    return factorkernel_TransactionInput::ref(&factorkernel_Transaction::get(transaction)->vin[input_index]);
}

uint32_t factorkernel_transaction_get_locktime(const factorkernel_Transaction* transaction)
{
    return factorkernel_Transaction::get(transaction)->nLockTime;
}

const factorkernel_Txid* factorkernel_transaction_get_txid(const factorkernel_Transaction* transaction)
{
    return factorkernel_Txid::ref(&factorkernel_Transaction::get(transaction)->GetHash());
}

factorkernel_Transaction* factorkernel_transaction_copy(const factorkernel_Transaction* transaction)
{
    return factorkernel_Transaction::copy(transaction);
}

int factorkernel_transaction_to_bytes(const factorkernel_Transaction* transaction, factorkernel_WriteBytes writer, void* user_data)
{
    try {
        WriterStream ws{writer, user_data};
        ws << TX_WITH_WITNESS(factorkernel_Transaction::get(transaction));
        return 0;
    } catch (...) {
        return -1;
    }
}

void factorkernel_transaction_destroy(factorkernel_Transaction* transaction)
{
    delete transaction;
}

factorkernel_ScriptPubkey* factorkernel_script_pubkey_create(const void* script_pubkey, size_t script_pubkey_len)
{
    assert(script_pubkey != nullptr || script_pubkey_len == 0);
    auto data = std::span{reinterpret_cast<const uint8_t*>(script_pubkey), script_pubkey_len};
    return factorkernel_ScriptPubkey::create(data.begin(), data.end());
}

int factorkernel_script_pubkey_to_bytes(const factorkernel_ScriptPubkey* script_pubkey_, factorkernel_WriteBytes writer, void* user_data)
{
    const auto& script_pubkey{factorkernel_ScriptPubkey::get(script_pubkey_)};
    return writer(script_pubkey.data(), script_pubkey.size(), user_data);
}

factorkernel_ScriptPubkey* factorkernel_script_pubkey_copy(const factorkernel_ScriptPubkey* script_pubkey)
{
    return factorkernel_ScriptPubkey::copy(script_pubkey);
}

void factorkernel_script_pubkey_destroy(factorkernel_ScriptPubkey* script_pubkey)
{
    delete script_pubkey;
}

factorkernel_TransactionOutput* factorkernel_transaction_output_create(const factorkernel_ScriptPubkey* script_pubkey, int64_t amount)
{
    return factorkernel_TransactionOutput::create(amount, factorkernel_ScriptPubkey::get(script_pubkey));
}

factorkernel_TransactionOutput* factorkernel_transaction_output_copy(const factorkernel_TransactionOutput* output)
{
    return factorkernel_TransactionOutput::copy(output);
}

const factorkernel_ScriptPubkey* factorkernel_transaction_output_get_script_pubkey(const factorkernel_TransactionOutput* output)
{
    return factorkernel_ScriptPubkey::ref(&factorkernel_TransactionOutput::get(output).scriptPubKey);
}

int64_t factorkernel_transaction_output_get_amount(const factorkernel_TransactionOutput* output)
{
    return factorkernel_TransactionOutput::get(output).nValue;
}

void factorkernel_transaction_output_destroy(factorkernel_TransactionOutput* output)
{
    delete output;
}

factorkernel_PrecomputedTransactionData* factorkernel_precomputed_transaction_data_create(
    const factorkernel_Transaction* tx_to,
    const factorkernel_TransactionOutput** spent_outputs_, size_t spent_outputs_len)
{
    try {
        const CTransaction& tx{*factorkernel_Transaction::get(tx_to)};
        auto txdata{factorkernel_PrecomputedTransactionData::create()};
        if (spent_outputs_ != nullptr && spent_outputs_len > 0) {
            assert(spent_outputs_len == tx.vin.size());
            std::vector<CTxOut> spent_outputs;
            spent_outputs.reserve(spent_outputs_len);
            for (size_t i = 0; i < spent_outputs_len; i++) {
                const CTxOut& tx_out{factorkernel_TransactionOutput::get(spent_outputs_[i])};
                spent_outputs.push_back(tx_out);
            }
            factorkernel_PrecomputedTransactionData::get(txdata).Init(tx, std::move(spent_outputs));
        } else {
            factorkernel_PrecomputedTransactionData::get(txdata).Init(tx, {});
        }

        return txdata;
    } catch (...) {
        return nullptr;
    }
}

factorkernel_PrecomputedTransactionData* factorkernel_precomputed_transaction_data_copy(const factorkernel_PrecomputedTransactionData* precomputed_txdata)
{
    return factorkernel_PrecomputedTransactionData::copy(precomputed_txdata);
}

void factorkernel_precomputed_transaction_data_destroy(factorkernel_PrecomputedTransactionData* precomputed_txdata)
{
    delete precomputed_txdata;
}

int factorkernel_script_pubkey_verify(const factorkernel_ScriptPubkey* script_pubkey,
                              const int64_t amount,
                              const factorkernel_Transaction* tx_to,
                              const factorkernel_PrecomputedTransactionData* precomputed_txdata,
                              const unsigned int input_index,
                              const factorkernel_ScriptVerificationFlags flags,
                              factorkernel_ScriptVerifyStatus* status)
{
    // Assert that all specified flags are part of the interface before continuing
    assert((flags & ~factorkernel_ScriptVerificationFlags_ALL) == 0);

    if (!is_valid_flag_combination(script_verify_flags::from_int(flags))) {
        if (status) *status = factorkernel_ScriptVerifyStatus_ERROR_INVALID_FLAGS_COMBINATION;
        return 0;
    }

    const CTransaction& tx{*factorkernel_Transaction::get(tx_to)};
    assert(input_index < tx.vin.size());

    const PrecomputedTransactionData& txdata{precomputed_txdata ? factorkernel_PrecomputedTransactionData::get(precomputed_txdata) : PrecomputedTransactionData(tx)};

    if (flags & factorkernel_ScriptVerificationFlags_TAPROOT && txdata.m_spent_outputs.empty()) {
        if (status) *status = factorkernel_ScriptVerifyStatus_ERROR_SPENT_OUTPUTS_REQUIRED;
        return 0;
    }

    if (status) *status = factorkernel_ScriptVerifyStatus_OK;

    bool result = VerifyScript(tx.vin[input_index].scriptSig,
                               factorkernel_ScriptPubkey::get(script_pubkey),
                               &tx.vin[input_index].scriptWitness,
                               script_verify_flags::from_int(flags),
                               TransactionSignatureChecker(&tx, input_index, amount, txdata, MissingDataBehavior::FAIL),
                               nullptr);
    return result ? 1 : 0;
}

factorkernel_TransactionInput* factorkernel_transaction_input_copy(const factorkernel_TransactionInput* input)
{
    return factorkernel_TransactionInput::copy(input);
}

const factorkernel_TransactionOutPoint* factorkernel_transaction_input_get_out_point(const factorkernel_TransactionInput* input)
{
    return factorkernel_TransactionOutPoint::ref(&factorkernel_TransactionInput::get(input).prevout);
}

uint32_t factorkernel_transaction_input_get_sequence(const factorkernel_TransactionInput* input)
{
    return factorkernel_TransactionInput::get(input).nSequence;
}

const factorkernel_WitnessStack* factorkernel_transaction_input_get_witness_stack(const factorkernel_TransactionInput* input)
{
    return factorkernel_WitnessStack::ref(&factorkernel_TransactionInput::get(input).scriptWitness);
}

int factorkernel_transaction_input_get_script_sig(const factorkernel_TransactionInput* input, factorkernel_WriteBytes writer, void* user_data)
{
    const auto& script_sig{factorkernel_TransactionInput::get(input).scriptSig};
    return writer(script_sig.data(), script_sig.size(), user_data);
}

void factorkernel_transaction_input_destroy(factorkernel_TransactionInput* input)
{
    delete input;
}

size_t factorkernel_witness_stack_count_items(const factorkernel_WitnessStack* witness_stack)
{
    return factorkernel_WitnessStack::get(witness_stack).stack.size();
}

int factorkernel_witness_stack_get_item_at(const factorkernel_WitnessStack* witness_stack, size_t index, factorkernel_WriteBytes writer, void* user_data)
{
    const auto& stack{factorkernel_WitnessStack::get(witness_stack).stack};
    assert(index < stack.size());
    return writer(stack[index].data(), stack[index].size(), user_data);
}

factorkernel_WitnessStack* factorkernel_witness_stack_copy(const factorkernel_WitnessStack* witness_stack)
{
    return factorkernel_WitnessStack::copy(witness_stack);
}

void factorkernel_witness_stack_destroy(factorkernel_WitnessStack* witness_stack)
{
    delete witness_stack;
}

factorkernel_TransactionOutPoint* factorkernel_transaction_out_point_copy(const factorkernel_TransactionOutPoint* out_point)
{
    return factorkernel_TransactionOutPoint::copy(out_point);
}

uint32_t factorkernel_transaction_out_point_get_index(const factorkernel_TransactionOutPoint* out_point)
{
    return factorkernel_TransactionOutPoint::get(out_point).n;
}

const factorkernel_Txid* factorkernel_transaction_out_point_get_txid(const factorkernel_TransactionOutPoint* out_point)
{
    return factorkernel_Txid::ref(&factorkernel_TransactionOutPoint::get(out_point).hash);
}

void factorkernel_transaction_out_point_destroy(factorkernel_TransactionOutPoint* out_point)
{
    delete out_point;
}

factorkernel_Txid* factorkernel_txid_copy(const factorkernel_Txid* txid)
{
    return factorkernel_Txid::copy(txid);
}

void factorkernel_txid_to_bytes(const factorkernel_Txid* txid, unsigned char output[32])
{
    std::memcpy(output, factorkernel_Txid::get(txid).begin(), 32);
}

int factorkernel_txid_equals(const factorkernel_Txid* txid1, const factorkernel_Txid* txid2)
{
    return factorkernel_Txid::get(txid1) == factorkernel_Txid::get(txid2);
}

void factorkernel_txid_destroy(factorkernel_Txid* txid)
{
    delete txid;
}

void factorkernel_logging_set_options(const factorkernel_LoggingOptions options)
{
    LOCK(cs_main);
    LogInstance().m_log_timestamps = options.log_timestamps;
    LogInstance().m_log_time_micros = options.log_time_micros;
    LogInstance().m_log_threadnames = options.log_threadnames;
    LogInstance().m_log_sourcelocations = options.log_sourcelocations;
    LogInstance().m_always_print_category_level = options.always_print_category_levels;
}

void factorkernel_logging_set_level_category(factorkernel_LogCategory category, factorkernel_LogLevel level)
{
    LOCK(cs_main);
    if (category == factorkernel_LogCategory_ALL) {
        LogInstance().SetLogLevel(get_bclog_level(level));
    }

    LogInstance().AddCategoryLogLevel(get_bclog_flag(category), get_bclog_level(level));
}

void factorkernel_logging_enable_category(factorkernel_LogCategory category)
{
    LogInstance().EnableCategory(get_bclog_flag(category));
}

void factorkernel_logging_disable_category(factorkernel_LogCategory category)
{
    LogInstance().DisableCategory(get_bclog_flag(category));
}

void factorkernel_logging_disable()
{
    LogInstance().DisableLogging();
}

factorkernel_LoggingConnection* factorkernel_logging_connection_create(factorkernel_LogCallback callback, void* user_data, factorkernel_DestroyCallback user_data_destroy_callback)
{
    try {
        return factorkernel_LoggingConnection::create(callback, user_data, user_data_destroy_callback);
    } catch (const std::exception&) {
        return nullptr;
    }
}

void factorkernel_logging_connection_destroy(factorkernel_LoggingConnection* connection)
{
    delete connection;
}

factorkernel_ChainParameters* factorkernel_chain_parameters_create(const factorkernel_ChainType chain_type)
{
    // Never let chain parameter constructors throw across the C ABI boundary.
    try {
        switch (chain_type) {
        case factorkernel_ChainType_MAINNET:
            return factorkernel_ChainParameters::ref(const_cast<CChainParams*>(CChainParams::Main().release()));
        case factorkernel_ChainType_TESTNET:
            return factorkernel_ChainParameters::ref(const_cast<CChainParams*>(CChainParams::TestNet().release()));
        case factorkernel_ChainType_REGTEST:
            return factorkernel_ChainParameters::ref(const_cast<CChainParams*>(CChainParams::RegTest().release()));
        }
    } catch (...) {
        return nullptr;
    }
    return nullptr;
}

factorkernel_ChainParameters* factorkernel_chain_parameters_copy(const factorkernel_ChainParameters* chain_parameters)
{
    return factorkernel_ChainParameters::copy(chain_parameters);
}

const factorkernel_ConsensusParams* factorkernel_chain_parameters_get_consensus_params(const factorkernel_ChainParameters* chain_parameters)
{
    return factorkernel_ConsensusParams::ref(&factorkernel_ChainParameters::get(chain_parameters).GetConsensus());
}

void factorkernel_chain_parameters_destroy(factorkernel_ChainParameters* chain_parameters)
{
    delete chain_parameters;
}

factorkernel_ContextOptions* factorkernel_context_options_create()
{
    return factorkernel_ContextOptions::create();
}

void factorkernel_context_options_set_chainparams(factorkernel_ContextOptions* options, const factorkernel_ChainParameters* chain_parameters)
{
    // Copy the chainparams, so the caller can free it again
    LOCK(factorkernel_ContextOptions::get(options).m_mutex);
    factorkernel_ContextOptions::get(options).m_chainparams = std::make_unique<const CChainParams>(factorkernel_ChainParameters::get(chain_parameters));
}

void factorkernel_context_options_set_notifications(factorkernel_ContextOptions* options, factorkernel_NotificationInterfaceCallbacks notifications)
{
    // The KernelNotifications are copy-initialized, so the caller can free them again.
    LOCK(factorkernel_ContextOptions::get(options).m_mutex);
    factorkernel_ContextOptions::get(options).m_notifications = std::make_shared<KernelNotifications>(notifications);
}

void factorkernel_context_options_set_validation_interface(factorkernel_ContextOptions* options, factorkernel_ValidationInterfaceCallbacks vi_cbs)
{
    LOCK(factorkernel_ContextOptions::get(options).m_mutex);
    factorkernel_ContextOptions::get(options).m_validation_interface = std::make_shared<KernelValidationInterface>(vi_cbs);
}

void factorkernel_context_options_destroy(factorkernel_ContextOptions* options)
{
    delete options;
}

factorkernel_Context* factorkernel_context_create(const factorkernel_ContextOptions* options)
{
    bool sane{true};
    const ContextOptions* opts = options ? &factorkernel_ContextOptions::get(options) : nullptr;
    auto context{std::make_shared<const Context>(opts, sane)};
    if (!sane) {
        LogError("Kernel context sanity check failed.");
        return nullptr;
    }
    return factorkernel_Context::create(context);
}

factorkernel_Context* factorkernel_context_copy(const factorkernel_Context* context)
{
    return factorkernel_Context::copy(context);
}

int factorkernel_context_interrupt(factorkernel_Context* context)
{
    return (*factorkernel_Context::get(context)->m_interrupt)() ? 0 : -1;
}

void factorkernel_context_destroy(factorkernel_Context* context)
{
    delete context;
}

const factorkernel_BlockTreeEntry* factorkernel_block_tree_entry_get_previous(const factorkernel_BlockTreeEntry* entry)
{
    if (!factorkernel_BlockTreeEntry::get(entry).pprev) {
        LogInfo("Genesis block has no previous.");
        return nullptr;
    }

    return factorkernel_BlockTreeEntry::ref(factorkernel_BlockTreeEntry::get(entry).pprev);
}

const factorkernel_BlockTreeEntry* factorkernel_block_tree_entry_get_ancestor(const factorkernel_BlockTreeEntry* block_tree_entry, int32_t height)
{
    const auto* ancestor{factorkernel_BlockTreeEntry::get(block_tree_entry).GetAncestor(height)};
    assert(ancestor);
    return factorkernel_BlockTreeEntry::ref(ancestor);
}

factorkernel_BlockValidationState* factorkernel_block_validation_state_create()
{
    return factorkernel_BlockValidationState::create();
}

factorkernel_BlockValidationState* factorkernel_block_validation_state_copy(const factorkernel_BlockValidationState* state)
{
    return factorkernel_BlockValidationState::copy(state);
}

void factorkernel_block_validation_state_destroy(factorkernel_BlockValidationState* state)
{
    delete state;
}

factorkernel_ValidationMode factorkernel_block_validation_state_get_validation_mode(const factorkernel_BlockValidationState* block_validation_state_)
{
    auto& block_validation_state = factorkernel_BlockValidationState::get(block_validation_state_);
    if (block_validation_state.IsValid()) return factorkernel_ValidationMode_VALID;
    if (block_validation_state.IsInvalid()) return factorkernel_ValidationMode_INVALID;
    return factorkernel_ValidationMode_INTERNAL_ERROR;
}

factorkernel_BlockValidationResult factorkernel_block_validation_state_get_block_validation_result(const factorkernel_BlockValidationState* block_validation_state_)
{
    auto& block_validation_state = factorkernel_BlockValidationState::get(block_validation_state_);
    switch (block_validation_state.GetResult()) {
    case BlockValidationResult::BLOCK_RESULT_UNSET:
        return factorkernel_BlockValidationResult_UNSET;
    case BlockValidationResult::BLOCK_CONSENSUS:
        return factorkernel_BlockValidationResult_CONSENSUS;
    case BlockValidationResult::BLOCK_CACHED_INVALID:
        return factorkernel_BlockValidationResult_CACHED_INVALID;
    case BlockValidationResult::BLOCK_INVALID_HEADER:
        return factorkernel_BlockValidationResult_INVALID_HEADER;
    case BlockValidationResult::BLOCK_MUTATED:
        return factorkernel_BlockValidationResult_MUTATED;
    case BlockValidationResult::BLOCK_MISSING_PREV:
        return factorkernel_BlockValidationResult_MISSING_PREV;
    case BlockValidationResult::BLOCK_INVALID_PREV:
        return factorkernel_BlockValidationResult_INVALID_PREV;
    case BlockValidationResult::BLOCK_TIME_FUTURE:
        return factorkernel_BlockValidationResult_TIME_FUTURE;
    case BlockValidationResult::BLOCK_HEADER_LOW_WORK:
        return factorkernel_BlockValidationResult_HEADER_LOW_WORK;
    case BlockValidationResult::BLOCK_CHECKPOINT:
        return factorkernel_BlockValidationResult_INVALID_HEADER;
    } // no default case, so the compiler can warn about missing cases
    assert(false);
}

factorkernel_ChainstateManagerOptions* factorkernel_chainstate_manager_options_create(const factorkernel_Context* context, const char* data_dir, size_t data_dir_len, const char* blocks_dir, size_t blocks_dir_len)
{
    assert(data_dir != nullptr || data_dir_len == 0);
    assert(blocks_dir != nullptr || blocks_dir_len == 0);
    if (data_dir_len == 0 || blocks_dir_len == 0) {
        LogError("Failed to create chainstate manager options: dir must be non-null and non-empty");
        return nullptr;
    }
    try {
        fs::path abs_data_dir{fs::absolute(fs::PathFromString({data_dir, data_dir_len}))};
        fs::create_directories(abs_data_dir);
        fs::path abs_blocks_dir{fs::absolute(fs::PathFromString({blocks_dir, blocks_dir_len}))};
        fs::create_directories(abs_blocks_dir);
        return factorkernel_ChainstateManagerOptions::create(factorkernel_Context::get(context), abs_data_dir, abs_blocks_dir);
    } catch (const std::exception& e) {
        LogError("Failed to create chainstate manager options: %s", e.what());
        return nullptr;
    }
}

void factorkernel_chainstate_manager_options_set_worker_threads_num(factorkernel_ChainstateManagerOptions* opts, int worker_threads)
{
    LOCK(factorkernel_ChainstateManagerOptions::get(opts).m_mutex);
    factorkernel_ChainstateManagerOptions::get(opts).m_chainman_options.worker_threads_num = worker_threads;
}

int factorkernel_chainstate_manager_options_set_database_cache_bytes(factorkernel_ChainstateManagerOptions* chainman_opts, uint64_t database_cache_bytes)
{
    if (database_cache_bytes < MIN_DBCACHE_BYTES || database_cache_bytes > MAX_DBCACHE_BYTES) {
        LogError("Failed to set database cache: size is outside the supported range.");
        return -1;
    }

    auto& opts{factorkernel_ChainstateManagerOptions::get(chainman_opts)};
    LOCK(opts.m_mutex);
    opts.m_db_cache_bytes = database_cache_bytes;
    opts.m_blockman_options.block_tree_db_params.cache_bytes = kernel::CacheSizes{database_cache_bytes}.block_tree_db;
    return 0;
}

void factorkernel_chainstate_manager_options_destroy(factorkernel_ChainstateManagerOptions* options)
{
    delete options;
}

int factorkernel_chainstate_manager_options_set_wipe_dbs(factorkernel_ChainstateManagerOptions* chainman_opts, int wipe_block_tree_db, int wipe_chainstate_db)
{
    if (wipe_block_tree_db == 1 && wipe_chainstate_db != 1) {
        LogError("Wiping the block tree db without also wiping the chainstate db is currently unsupported.");
        return -1;
    }
    auto& opts{factorkernel_ChainstateManagerOptions::get(chainman_opts)};
    LOCK(opts.m_mutex);
    opts.m_blockman_options.block_tree_db_params.wipe_data = wipe_block_tree_db == 1;
    opts.m_chainstate_load_options.wipe_chainstate_db = wipe_chainstate_db == 1;
    return 0;
}

void factorkernel_chainstate_manager_options_update_block_tree_db_in_memory(
    factorkernel_ChainstateManagerOptions* chainman_opts,
    int block_tree_db_in_memory)
{
    auto& opts{factorkernel_ChainstateManagerOptions::get(chainman_opts)};
    LOCK(opts.m_mutex);
    opts.m_blockman_options.block_tree_db_params.memory_only = block_tree_db_in_memory == 1;
}

void factorkernel_chainstate_manager_options_update_chainstate_db_in_memory(
    factorkernel_ChainstateManagerOptions* chainman_opts,
    int chainstate_db_in_memory)
{
    auto& opts{factorkernel_ChainstateManagerOptions::get(chainman_opts)};
    LOCK(opts.m_mutex);
    opts.m_chainstate_load_options.coins_db_in_memory = chainstate_db_in_memory == 1;
}

factorkernel_ChainstateManager* factorkernel_chainstate_manager_create(
    const factorkernel_ChainstateManagerOptions* chainman_opts)
{
    auto& opts{factorkernel_ChainstateManagerOptions::get(chainman_opts)};
    std::unique_ptr<ChainstateManager> chainman;
    try {
        LOCK(opts.m_mutex);
        chainman = std::make_unique<ChainstateManager>(*opts.m_context->m_interrupt, opts.m_chainman_options, opts.m_blockman_options);
    } catch (const std::exception& e) {
        LogError("Failed to create chainstate manager: %s", e.what());
        return nullptr;
    }

    try {
        const auto chainstate_load_opts{WITH_LOCK(opts.m_mutex, return opts.m_chainstate_load_options)};

        const kernel::CacheSizes cache_sizes{WITH_LOCK(opts.m_mutex, return opts.m_db_cache_bytes)};
        auto [status, chainstate_err]{node::LoadChainstate(*chainman, cache_sizes, chainstate_load_opts)};
        if (status != node::ChainstateLoadStatus::SUCCESS) {
            LogError("Failed to load chain state from your data directory: %s", chainstate_err.original);
            return nullptr;
        }
        std::tie(status, chainstate_err) = node::VerifyLoadedChainstate(*chainman, chainstate_load_opts);
        if (status != node::ChainstateLoadStatus::SUCCESS) {
            LogError("Failed to verify loaded chain state from your datadir: %s", chainstate_err.original);
            return nullptr;
        }
        if (auto result = chainman->ActivateBestChains(); !result) {
            LogError("%s", util::ErrorString(result).original);
            return nullptr;
        }
    } catch (const std::exception& e) {
        LogError("Failed to load chainstate: %s", e.what());
        return nullptr;
    }

    return factorkernel_ChainstateManager::create(std::move(chainman), opts.m_context);
}

const factorkernel_BlockTreeEntry* factorkernel_chainstate_manager_get_block_tree_entry_by_hash(const factorkernel_ChainstateManager* chainman, const factorkernel_BlockHash* block_hash)
{
    auto block_index = WITH_LOCK(factorkernel_ChainstateManager::get(chainman).m_chainman->GetMutex(),
                                 return factorkernel_ChainstateManager::get(chainman).m_chainman->m_blockman.LookupBlockIndex(factorkernel_BlockHash::get(block_hash)));
    if (!block_index) {
        LogDebug(BCLog::KERNEL, "A block with the given hash is not indexed.");
        return nullptr;
    }
    return factorkernel_BlockTreeEntry::ref(block_index);
}

const factorkernel_BlockTreeEntry* factorkernel_chainstate_manager_get_best_entry(const factorkernel_ChainstateManager* chainstate_manager)
{
    auto& chainman = *factorkernel_ChainstateManager::get(chainstate_manager).m_chainman;
    return factorkernel_BlockTreeEntry::ref(WITH_LOCK(chainman.GetMutex(), return chainman.m_best_header));
}

void factorkernel_chainstate_manager_destroy(factorkernel_ChainstateManager* chainman)
{
    {
        LOCK(factorkernel_ChainstateManager::get(chainman).m_chainman->GetMutex());
        for (const auto& chainstate : factorkernel_ChainstateManager::get(chainman).m_chainman->m_chainstates) {
            if (chainstate->CanFlushToDisk()) {
                chainstate->ForceFlushStateToDisk();
                chainstate->ResetCoinsViews();
            }
        }
    }

    delete chainman;
}

int factorkernel_chainstate_manager_import_blocks(factorkernel_ChainstateManager* chainman, const char** block_file_paths_data, size_t* block_file_paths_lens, size_t block_file_paths_data_len)
{
    try {
        std::vector<fs::path> import_files;
        import_files.reserve(block_file_paths_data_len);
        for (uint32_t i = 0; i < block_file_paths_data_len; i++) {
            if (block_file_paths_data[i] != nullptr) {
                import_files.emplace_back(std::string{block_file_paths_data[i], block_file_paths_lens[i]}.c_str());
            }
        }
        auto& chainman_ref{*factorkernel_ChainstateManager::get(chainman).m_chainman};
        node::ImportBlocks(chainman_ref, import_files);
        WITH_LOCK(::cs_main, chainman_ref.UpdateIBDStatus());
    } catch (const std::exception& e) {
        LogError("Failed to import blocks: %s", e.what());
        return -1;
    }
    return 0;
}

factorkernel_Block* factorkernel_block_create(const void* raw_block, size_t raw_block_length)
{
    assert(raw_block != nullptr || raw_block_length == 0);
    auto block{std::make_shared<CBlock>()};

    SpanReader stream{std::span{reinterpret_cast<const std::byte*>(raw_block), raw_block_length}};

    try {
        stream >> TX_WITH_WITNESS(*block);
    } catch (...) {
        LogDebug(BCLog::KERNEL, "Block decode failed.");
        return nullptr;
    }

    return factorkernel_Block::create(block);
}

factorkernel_Block* factorkernel_block_copy(const factorkernel_Block* block)
{
    return factorkernel_Block::copy(block);
}

int factorkernel_block_check(const factorkernel_Block* block, const factorkernel_ConsensusParams* consensus_params, factorkernel_BlockCheckFlags flags, factorkernel_BlockValidationState* validation_state)
{
    auto& state = factorkernel_BlockValidationState::get(validation_state);
    state = BlockValidationState{};

    const bool check_pow    = (flags & factorkernel_BlockCheckFlags_POW) != 0;
    const bool check_merkle = (flags & factorkernel_BlockCheckFlags_MERKLE) != 0;

    const bool result = CheckBlock(*factorkernel_Block::get(block), state, factorkernel_ConsensusParams::get(consensus_params), /*fCheckPOW=*/check_pow, /*fCheckMerkleRoot=*/check_merkle);

    return result ? 1 : 0;
}

size_t factorkernel_block_count_transactions(const factorkernel_Block* block)
{
    return factorkernel_Block::get(block)->vtx.size();
}

const factorkernel_Transaction* factorkernel_block_get_transaction_at(const factorkernel_Block* block, size_t index)
{
    assert(index < factorkernel_Block::get(block)->vtx.size());
    return factorkernel_Transaction::ref(&factorkernel_Block::get(block)->vtx[index]);
}

factorkernel_BlockHeader* factorkernel_block_get_header(const factorkernel_Block* block)
{
    const auto& block_ptr = factorkernel_Block::get(block);
    return factorkernel_BlockHeader::create(static_cast<const CBlockHeader&>(*block_ptr));
}

int factorkernel_block_to_bytes(const factorkernel_Block* block, factorkernel_WriteBytes writer, void* user_data)
{
    try {
        WriterStream ws{writer, user_data};
        ws << TX_WITH_WITNESS(*factorkernel_Block::get(block));
        return 0;
    } catch (...) {
        return -1;
    }
}

factorkernel_BlockHash* factorkernel_block_get_hash(const factorkernel_Block* block)
{
    return factorkernel_BlockHash::create(factorkernel_Block::get(block)->GetHash());
}

void factorkernel_block_destroy(factorkernel_Block* block)
{
    delete block;
}

factorkernel_Block* factorkernel_block_read(const factorkernel_ChainstateManager* chainman, const factorkernel_BlockTreeEntry* entry)
{
    auto block{std::make_shared<CBlock>()};
    if (!factorkernel_ChainstateManager::get(chainman).m_chainman->m_blockman.ReadBlock(*block, factorkernel_BlockTreeEntry::get(entry))) {
        LogError("Failed to read block.");
        return nullptr;
    }
    return factorkernel_Block::create(block);
}

factorkernel_BlockHeader* factorkernel_block_tree_entry_get_block_header(const factorkernel_BlockTreeEntry* entry)
{
    return factorkernel_BlockHeader::create(factorkernel_BlockTreeEntry::get(entry).GetBlockHeader());
}

int32_t factorkernel_block_tree_entry_get_height(const factorkernel_BlockTreeEntry* entry)
{
    return factorkernel_BlockTreeEntry::get(entry).nHeight;
}

const factorkernel_BlockHash* factorkernel_block_tree_entry_get_block_hash(const factorkernel_BlockTreeEntry* entry)
{
    return factorkernel_BlockHash::ref(factorkernel_BlockTreeEntry::get(entry).phashBlock);
}

int factorkernel_block_tree_entry_equals(const factorkernel_BlockTreeEntry* entry1, const factorkernel_BlockTreeEntry* entry2)
{
    return &factorkernel_BlockTreeEntry::get(entry1) == &factorkernel_BlockTreeEntry::get(entry2);
}

factorkernel_BlockHash* factorkernel_block_hash_create(const unsigned char block_hash[32])
{
    return factorkernel_BlockHash::create(std::span<const unsigned char>{block_hash, 32});
}

factorkernel_BlockHash* factorkernel_block_hash_copy(const factorkernel_BlockHash* block_hash)
{
    return factorkernel_BlockHash::copy(block_hash);
}

void factorkernel_block_hash_to_bytes(const factorkernel_BlockHash* block_hash, unsigned char output[32])
{
    std::memcpy(output, factorkernel_BlockHash::get(block_hash).begin(), 32);
}

int factorkernel_block_hash_equals(const factorkernel_BlockHash* hash1, const factorkernel_BlockHash* hash2)
{
    return factorkernel_BlockHash::get(hash1) == factorkernel_BlockHash::get(hash2);
}

void factorkernel_block_hash_destroy(factorkernel_BlockHash* hash)
{
    delete hash;
}

factorkernel_BlockSpentOutputs* factorkernel_block_spent_outputs_read(const factorkernel_ChainstateManager* chainman, const factorkernel_BlockTreeEntry* entry)
{
    auto block_undo{std::make_shared<CBlockUndo>()};
    if (factorkernel_BlockTreeEntry::get(entry).nHeight < 1) {
        LogDebug(BCLog::KERNEL, "The genesis block does not have any spent outputs.");
        return factorkernel_BlockSpentOutputs::create(block_undo);
    }
    if (!factorkernel_ChainstateManager::get(chainman).m_chainman->m_blockman.ReadBlockUndo(*block_undo, factorkernel_BlockTreeEntry::get(entry))) {
        LogError("Failed to read block spent outputs data.");
        return nullptr;
    }
    return factorkernel_BlockSpentOutputs::create(block_undo);
}

factorkernel_BlockSpentOutputs* factorkernel_block_spent_outputs_copy(const factorkernel_BlockSpentOutputs* block_spent_outputs)
{
    return factorkernel_BlockSpentOutputs::copy(block_spent_outputs);
}

size_t factorkernel_block_spent_outputs_count(const factorkernel_BlockSpentOutputs* block_spent_outputs)
{
    return factorkernel_BlockSpentOutputs::get(block_spent_outputs)->vtxundo.size();
}

const factorkernel_TransactionSpentOutputs* factorkernel_block_spent_outputs_get_transaction_spent_outputs_at(const factorkernel_BlockSpentOutputs* block_spent_outputs, size_t transaction_index)
{
    assert(transaction_index < factorkernel_BlockSpentOutputs::get(block_spent_outputs)->vtxundo.size());
    const auto* tx_undo{&factorkernel_BlockSpentOutputs::get(block_spent_outputs)->vtxundo.at(transaction_index)};
    return factorkernel_TransactionSpentOutputs::ref(tx_undo);
}

void factorkernel_block_spent_outputs_destroy(factorkernel_BlockSpentOutputs* block_spent_outputs)
{
    delete block_spent_outputs;
}

factorkernel_TransactionSpentOutputs* factorkernel_transaction_spent_outputs_copy(const factorkernel_TransactionSpentOutputs* transaction_spent_outputs)
{
    return factorkernel_TransactionSpentOutputs::copy(transaction_spent_outputs);
}

size_t factorkernel_transaction_spent_outputs_count(const factorkernel_TransactionSpentOutputs* transaction_spent_outputs)
{
    return factorkernel_TransactionSpentOutputs::get(transaction_spent_outputs).vprevout.size();
}

void factorkernel_transaction_spent_outputs_destroy(factorkernel_TransactionSpentOutputs* transaction_spent_outputs)
{
    delete transaction_spent_outputs;
}

const factorkernel_Coin* factorkernel_transaction_spent_outputs_get_coin_at(const factorkernel_TransactionSpentOutputs* transaction_spent_outputs, size_t coin_index)
{
    assert(coin_index < factorkernel_TransactionSpentOutputs::get(transaction_spent_outputs).vprevout.size());
    const Coin* coin{&factorkernel_TransactionSpentOutputs::get(transaction_spent_outputs).vprevout.at(coin_index)};
    return factorkernel_Coin::ref(coin);
}

factorkernel_Coin* factorkernel_coin_copy(const factorkernel_Coin* coin)
{
    return factorkernel_Coin::copy(coin);
}

uint32_t factorkernel_coin_confirmation_height(const factorkernel_Coin* coin)
{
    return factorkernel_Coin::get(coin).nHeight;
}

int factorkernel_coin_is_coinbase(const factorkernel_Coin* coin)
{
    return factorkernel_Coin::get(coin).IsCoinBase() ? 1 : 0;
}

const factorkernel_TransactionOutput* factorkernel_coin_get_output(const factorkernel_Coin* coin)
{
    return factorkernel_TransactionOutput::ref(&factorkernel_Coin::get(coin).out);
}

void factorkernel_coin_destroy(factorkernel_Coin* coin)
{
    delete coin;
}

int factorkernel_chainstate_manager_process_block(
    factorkernel_ChainstateManager* chainman,
    const factorkernel_Block* block,
    int* _new_block)
{
    bool new_block;
    auto result = factorkernel_ChainstateManager::get(chainman).m_chainman->ProcessNewBlock(factorkernel_Block::get(block), /*force_processing=*/true, /*min_pow_checked=*/true, /*new_block=*/&new_block);
    if (_new_block) {
        *_new_block = new_block ? 1 : 0;
    }
    return result ? 0 : -1;
}

factorkernel_BlockValidationState* factorkernel_chainstate_manager_process_block_header(
    factorkernel_ChainstateManager* chainstate_manager,
    const factorkernel_BlockHeader* header)
{
    try {
        auto& chainman = factorkernel_ChainstateManager::get(chainstate_manager).m_chainman;

        auto state = factorkernel_BlockValidationState::create();
        bool result{chainman->ProcessNewBlockHeaders({&factorkernel_BlockHeader::get(header), 1}, /*min_pow_checked=*/true, factorkernel_BlockValidationState::get(state))};
        assert(result == factorkernel_BlockValidationState::get(state).IsValid());
        return state;
    } catch (const std::exception& e) {
        LogError("Failed to process block header: %s", e.what());
        return nullptr;
    }
}

const factorkernel_Chain* factorkernel_chainstate_manager_get_active_chain(const factorkernel_ChainstateManager* chainman)
{
    return factorkernel_Chain::ref(&WITH_LOCK(factorkernel_ChainstateManager::get(chainman).m_chainman->GetMutex(), return factorkernel_ChainstateManager::get(chainman).m_chainman->ActiveChain()));
}

int32_t factorkernel_chain_get_height(const factorkernel_Chain* chain)
{
    LOCK(::cs_main);
    return factorkernel_Chain::get(chain).Height();
}

const factorkernel_BlockTreeEntry* factorkernel_chain_get_by_height(const factorkernel_Chain* chain, int32_t height)
{
    LOCK(::cs_main);
    return factorkernel_BlockTreeEntry::ref(factorkernel_Chain::get(chain)[height]);
}

int factorkernel_chain_contains(const factorkernel_Chain* chain, const factorkernel_BlockTreeEntry* entry)
{
    LOCK(::cs_main);
    return factorkernel_Chain::get(chain).Contains(factorkernel_BlockTreeEntry::get(entry)) ? 1 : 0;
}

factorkernel_BlockHeader* factorkernel_block_header_create(const void* raw_block_header, size_t raw_block_header_len)
{
    if (raw_block_header == nullptr || raw_block_header_len != FACTORKERNEL_BLOCK_HEADER_SIZE) return nullptr;
    auto header{std::make_unique<CBlockHeader>()};
    SpanReader stream{std::span{reinterpret_cast<const std::byte*>(raw_block_header), raw_block_header_len}};

    try {
        stream >> *header;
    } catch (...) {
        LogError("Block header decode failed.");
        return nullptr;
    }

    return factorkernel_BlockHeader::ref(header.release());
}

factorkernel_BlockHeader* factorkernel_block_header_copy(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::copy(header);
}

factorkernel_BlockHash* factorkernel_block_header_get_hash(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHash::create(factorkernel_BlockHeader::get(header).GetHash());
}

const factorkernel_BlockHash* factorkernel_block_header_get_prev_hash(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHash::ref(&factorkernel_BlockHeader::get(header).hashPrevBlock);
}

uint32_t factorkernel_block_header_get_timestamp(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::get(header).nTime;
}

uint16_t factorkernel_block_header_get_bits(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::get(header).nBits;
}

int32_t factorkernel_block_header_get_version(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::get(header).nVersion;
}

uint64_t factorkernel_block_header_get_nonce(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::get(header).nNonce;
}

int64_t factorkernel_block_header_get_offset(const factorkernel_BlockHeader* header)
{
    return factorkernel_BlockHeader::get(header).wOffset;
}

void factorkernel_block_header_get_factor(const factorkernel_BlockHeader* header, unsigned char output[FACTORKERNEL_BLOCK_FACTOR_SIZE])
{
    std::memcpy(output, factorkernel_BlockHeader::get(header).nP1.u8_begin(), FACTORKERNEL_BLOCK_FACTOR_SIZE);
}

int factorkernel_block_header_to_bytes(const factorkernel_BlockHeader* header, unsigned char output[FACTORKERNEL_BLOCK_HEADER_SIZE])
{
    try {
        SpanWriter{std::as_writable_bytes(std::span{output, FACTORKERNEL_BLOCK_HEADER_SIZE})} << factorkernel_BlockHeader::get(header);
        return 0;
    } catch (...) {
        return -1;
    }
}

void factorkernel_block_header_destroy(factorkernel_BlockHeader* header)
{
    delete header;
}

factorkernel_ValidationMode factorkernel_tx_validation_state_get_validation_mode(const factorkernel_TxValidationState* state_)
{
    const auto& state = factorkernel_TxValidationState::get(state_);
    if (state.IsValid()) return factorkernel_ValidationMode_VALID;
    if (state.IsInvalid()) return factorkernel_ValidationMode_INVALID;
    return factorkernel_ValidationMode_INTERNAL_ERROR;
}

factorkernel_TxValidationState* factorkernel_tx_validation_state_create()
{
    return factorkernel_TxValidationState::create();
}

factorkernel_TxValidationResult factorkernel_tx_validation_state_get_tx_validation_result(const factorkernel_TxValidationState* state_)
{
    switch (factorkernel_TxValidationState::get(state_).GetResult()) {
    case TxValidationResult::TX_RESULT_UNSET:        return factorkernel_TxValidationResult_UNSET;
    case TxValidationResult::TX_CONSENSUS:           return factorkernel_TxValidationResult_CONSENSUS;
    case TxValidationResult::TX_INPUTS_NOT_STANDARD: return factorkernel_TxValidationResult_INPUTS_NOT_STANDARD;
    case TxValidationResult::TX_NOT_STANDARD:        return factorkernel_TxValidationResult_NOT_STANDARD;
    case TxValidationResult::TX_MISSING_INPUTS:      return factorkernel_TxValidationResult_MISSING_INPUTS;
    case TxValidationResult::TX_PREMATURE_SPEND:     return factorkernel_TxValidationResult_PREMATURE_SPEND;
    case TxValidationResult::TX_WITNESS_MUTATED:     return factorkernel_TxValidationResult_WITNESS_MUTATED;
    case TxValidationResult::TX_WITNESS_STRIPPED:    return factorkernel_TxValidationResult_WITNESS_STRIPPED;
    case TxValidationResult::TX_CONFLICT:            return factorkernel_TxValidationResult_CONFLICT;
    case TxValidationResult::TX_MEMPOOL_POLICY:      return factorkernel_TxValidationResult_MEMPOOL_POLICY;
    case TxValidationResult::TX_NO_MEMPOOL:          return factorkernel_TxValidationResult_NO_MEMPOOL;
    case TxValidationResult::TX_RECONSIDERABLE:      return factorkernel_TxValidationResult_RECONSIDERABLE;
    case TxValidationResult::TX_UNKNOWN:             return factorkernel_TxValidationResult_UNKNOWN;
    case TxValidationResult::TX_DEADPOOL_NO_ANNOUNCE: return factorkernel_TxValidationResult_DEADPOOL_NO_ANNOUNCE;
    } // no default case, so the compiler can warn about missing cases
    assert(false);
}

void factorkernel_tx_validation_state_destroy(factorkernel_TxValidationState* state)
{
    delete state;
}

int factorkernel_transaction_check(const factorkernel_Transaction* tx, factorkernel_TxValidationState* validation_state)
{
    auto& state = factorkernel_TxValidationState::get(validation_state);
    state = TxValidationState{};
    const bool ok = CheckTransaction(*factorkernel_Transaction::get(tx), state);
    return ok ? 1 : 0;
}

int factorkernel_set_mock_time(int64_t timestamp)
{
    constexpr int64_t max_time{std::numeric_limits<uint32_t>::max()};
    if (timestamp < 0 || timestamp > max_time) {
        return -1;
    }
    SetMockTime(std::chrono::seconds{timestamp});
    return 0;
}
