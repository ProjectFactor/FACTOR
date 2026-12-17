// Copyright (c) 2024-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef FACTOR_KERNEL_FACTORKERNEL_WRAPPER_H
#define FACTOR_KERNEL_FACTORKERNEL_WRAPPER_H

#include <kernel/factorkernel.h>

#include <array>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace factorkernel {

enum class LogCategory : factorkernel_LogCategory {
    ALL = factorkernel_LogCategory_ALL,
    BENCH = factorkernel_LogCategory_BENCH,
    BLOCKSTORAGE = factorkernel_LogCategory_BLOCKSTORAGE,
    COINDB = factorkernel_LogCategory_COINDB,
    LEVELDB = factorkernel_LogCategory_LEVELDB,
    MEMPOOL = factorkernel_LogCategory_MEMPOOL,
    PRUNE = factorkernel_LogCategory_PRUNE,
    RAND = factorkernel_LogCategory_RAND,
    REINDEX = factorkernel_LogCategory_REINDEX,
    VALIDATION = factorkernel_LogCategory_VALIDATION,
    KERNEL = factorkernel_LogCategory_KERNEL
};

enum class LogLevel : factorkernel_LogLevel {
    TRACE_LEVEL = factorkernel_LogLevel_TRACE,
    DEBUG_LEVEL = factorkernel_LogLevel_DEBUG,
    INFO_LEVEL = factorkernel_LogLevel_INFO
};

enum class ChainType : factorkernel_ChainType {
    MAINNET = factorkernel_ChainType_MAINNET,
    TESTNET = factorkernel_ChainType_TESTNET,
    REGTEST = factorkernel_ChainType_REGTEST
};

enum class SynchronizationState : factorkernel_SynchronizationState {
    INIT_REINDEX = factorkernel_SynchronizationState_INIT_REINDEX,
    INIT_DOWNLOAD = factorkernel_SynchronizationState_INIT_DOWNLOAD,
    POST_INIT = factorkernel_SynchronizationState_POST_INIT
};

enum class Warning : factorkernel_Warning {
    UNKNOWN_NEW_RULES_ACTIVATED = factorkernel_Warning_UNKNOWN_NEW_RULES_ACTIVATED,
    LARGE_WORK_INVALID_CHAIN = factorkernel_Warning_LARGE_WORK_INVALID_CHAIN
};

enum class ValidationMode : factorkernel_ValidationMode {
    VALID = factorkernel_ValidationMode_VALID,
    INVALID = factorkernel_ValidationMode_INVALID,
    INTERNAL_ERROR = factorkernel_ValidationMode_INTERNAL_ERROR
};

enum class BlockValidationResult : factorkernel_BlockValidationResult {
    UNSET = factorkernel_BlockValidationResult_UNSET,
    CONSENSUS = factorkernel_BlockValidationResult_CONSENSUS,
    CACHED_INVALID = factorkernel_BlockValidationResult_CACHED_INVALID,
    INVALID_HEADER = factorkernel_BlockValidationResult_INVALID_HEADER,
    MUTATED = factorkernel_BlockValidationResult_MUTATED,
    MISSING_PREV = factorkernel_BlockValidationResult_MISSING_PREV,
    INVALID_PREV = factorkernel_BlockValidationResult_INVALID_PREV,
    TIME_FUTURE = factorkernel_BlockValidationResult_TIME_FUTURE,
    HEADER_LOW_WORK = factorkernel_BlockValidationResult_HEADER_LOW_WORK
};

enum class TxValidationResult : factorkernel_TxValidationResult {
    UNSET               = factorkernel_TxValidationResult_UNSET,
    CONSENSUS           = factorkernel_TxValidationResult_CONSENSUS,
    INPUTS_NOT_STANDARD = factorkernel_TxValidationResult_INPUTS_NOT_STANDARD,
    NOT_STANDARD        = factorkernel_TxValidationResult_NOT_STANDARD,
    MISSING_INPUTS      = factorkernel_TxValidationResult_MISSING_INPUTS,
    PREMATURE_SPEND     = factorkernel_TxValidationResult_PREMATURE_SPEND,
    WITNESS_MUTATED     = factorkernel_TxValidationResult_WITNESS_MUTATED,
    WITNESS_STRIPPED    = factorkernel_TxValidationResult_WITNESS_STRIPPED,
    CONFLICT            = factorkernel_TxValidationResult_CONFLICT,
    MEMPOOL_POLICY      = factorkernel_TxValidationResult_MEMPOOL_POLICY,
    NO_MEMPOOL          = factorkernel_TxValidationResult_NO_MEMPOOL,
    RECONSIDERABLE      = factorkernel_TxValidationResult_RECONSIDERABLE,
    UNKNOWN             = factorkernel_TxValidationResult_UNKNOWN,
    DEADPOOL_NO_ANNOUNCE = factorkernel_TxValidationResult_DEADPOOL_NO_ANNOUNCE
};

enum class ScriptVerifyStatus : factorkernel_ScriptVerifyStatus {
    OK = factorkernel_ScriptVerifyStatus_OK,
    ERROR_INVALID_FLAGS_COMBINATION = factorkernel_ScriptVerifyStatus_ERROR_INVALID_FLAGS_COMBINATION,
    ERROR_SPENT_OUTPUTS_REQUIRED = factorkernel_ScriptVerifyStatus_ERROR_SPENT_OUTPUTS_REQUIRED,
};

enum class ScriptVerificationFlags : factorkernel_ScriptVerificationFlags {
    NONE = factorkernel_ScriptVerificationFlags_NONE,
    P2SH = factorkernel_ScriptVerificationFlags_P2SH,
    DERSIG = factorkernel_ScriptVerificationFlags_DERSIG,
    NULLDUMMY = factorkernel_ScriptVerificationFlags_NULLDUMMY,
    CHECKLOCKTIMEVERIFY = factorkernel_ScriptVerificationFlags_CHECKLOCKTIMEVERIFY,
    CHECKSEQUENCEVERIFY = factorkernel_ScriptVerificationFlags_CHECKSEQUENCEVERIFY,
    WITNESS = factorkernel_ScriptVerificationFlags_WITNESS,
    TAPROOT = factorkernel_ScriptVerificationFlags_TAPROOT,
    ALL = factorkernel_ScriptVerificationFlags_ALL
};

enum class BlockCheckFlags : factorkernel_BlockCheckFlags {
    BASE = factorkernel_BlockCheckFlags_BASE,
    POW = factorkernel_BlockCheckFlags_POW,
    MERKLE = factorkernel_BlockCheckFlags_MERKLE,
    ALL = factorkernel_BlockCheckFlags_ALL
};

template <typename T>
struct is_bitmask_enum : std::false_type {
};

template <>
struct is_bitmask_enum<ScriptVerificationFlags> : std::true_type {
};

template <>
struct is_bitmask_enum<BlockCheckFlags> : std::true_type {
};

template <typename T>
concept BitmaskEnum = is_bitmask_enum<T>::value;

template <BitmaskEnum T>
constexpr T operator|(T lhs, T rhs)
{
    return static_cast<T>(
        static_cast<std::underlying_type_t<T>>(lhs) | static_cast<std::underlying_type_t<T>>(rhs));
}

template <BitmaskEnum T>
constexpr T operator&(T lhs, T rhs)
{
    return static_cast<T>(
        static_cast<std::underlying_type_t<T>>(lhs) & static_cast<std::underlying_type_t<T>>(rhs));
}

template <BitmaskEnum T>
constexpr T operator^(T lhs, T rhs)
{
    return static_cast<T>(
        static_cast<std::underlying_type_t<T>>(lhs) ^ static_cast<std::underlying_type_t<T>>(rhs));
}

template <BitmaskEnum T>
constexpr T operator~(T value)
{
    return static_cast<T>(~static_cast<std::underlying_type_t<T>>(value));
}

template <BitmaskEnum T>
constexpr T& operator|=(T& lhs, T rhs)
{
    return lhs = lhs | rhs;
}

template <BitmaskEnum T>
constexpr T& operator&=(T& lhs, T rhs)
{
    return lhs = lhs & rhs;
}

template <BitmaskEnum T>
constexpr T& operator^=(T& lhs, T rhs)
{
    return lhs = lhs ^ rhs;
}

template <typename T>
T check(T ptr)
{
    if (ptr == nullptr) {
        throw std::runtime_error("failed to instantiate FACTOR kernel object");
    }
    return ptr;
}

template <typename Collection, typename ValueType, auto GetFunc>
class Iterator
{
public:
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::random_access_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = ValueType;

private:
    const Collection* m_collection;
    size_t m_idx;

public:
    Iterator() = default;
    Iterator(const Collection* ptr) : m_collection{ptr}, m_idx{0} {}
    Iterator(const Collection* ptr, size_t idx) : m_collection{ptr}, m_idx{idx} {}

    // This is just a view, so return a copy.
    auto operator*() const { return std::invoke(GetFunc, *m_collection, m_idx); }

    auto& operator++() { m_idx++; return *this; }
    auto operator++(int) { Iterator tmp = *this; ++(*this); return tmp; }

    auto& operator--() { m_idx--; return *this; }
    auto operator--(int) { auto temp = *this; --m_idx; return temp; }

    auto& operator+=(difference_type n) { m_idx += n; return *this; }
    auto& operator-=(difference_type n) { m_idx -= n; return *this; }

    auto operator+(difference_type n) const { return Iterator(m_collection, m_idx + n); }
    auto operator-(difference_type n) const { return Iterator(m_collection, m_idx - n); }

    auto operator-(const Iterator& other) const { return static_cast<difference_type>(m_idx) - static_cast<difference_type>(other.m_idx); }

    ValueType operator[](difference_type n) const { return *(*this + n); }

    auto operator<=>(const Iterator& other) const { return m_idx <=> other.m_idx; }

    bool operator==(const Iterator& other) const { return m_collection == other.m_collection && m_idx == other.m_idx; }

private:
    friend Iterator operator+(difference_type n, const Iterator& it) { return it + n; }
};

template <typename Container, typename SizeFunc, typename GetFunc>
concept IndexedContainer = requires(const Container& c, SizeFunc size_func, GetFunc get_func, std::size_t i) {
    { std::invoke(size_func, c) } -> std::convertible_to<std::size_t>;
    { std::invoke(get_func, c, i) }; // Return type is deduced
};

template <typename Container, auto SizeFunc, auto GetFunc>
    requires IndexedContainer<Container, decltype(SizeFunc), decltype(GetFunc)>
class Range
{
public:
    using value_type = std::invoke_result_t<decltype(GetFunc), const Container&, size_t>;
    using difference_type = std::ptrdiff_t;
    using iterator = Iterator<Container, value_type, GetFunc>;
    using const_iterator = iterator;

private:
    const Container* m_container;

public:
    explicit Range(const Container& container) : m_container(&container)
    {
        static_assert(std::ranges::random_access_range<Range>);
    }

    iterator begin() const { return iterator(m_container, 0); }
    iterator end() const { return iterator(m_container, size()); }

    const_iterator cbegin() const { return begin(); }
    const_iterator cend() const { return end(); }

    size_t size() const { return std::invoke(SizeFunc, *m_container); }

    bool empty() const { return size() == 0; }

    value_type operator[](size_t index) const { return std::invoke(GetFunc, *m_container, index); }

    value_type at(size_t index) const
    {
        if (index >= size()) {
            throw std::out_of_range("Index out of range");
        }
        return (*this)[index];
    }

    value_type front() const { return (*this)[0]; }
    value_type back() const { return (*this)[size() - 1]; }
};

#define MAKE_RANGE_METHOD(method_name, ContainerType, SizeFunc, GetFunc, container_expr) \
    auto method_name() const & { \
        return Range<ContainerType, SizeFunc, GetFunc>{container_expr}; \
    } \
    auto method_name() const && = delete;

template <typename T>
std::vector<std::byte> write_bytes(const T* object, int (*to_bytes)(const T*, factorkernel_WriteBytes, void*))
{
    std::vector<std::byte> bytes;
    struct UserData {
        std::vector<std::byte>* bytes;
        std::exception_ptr exception;
    };
    UserData user_data = UserData{.bytes = &bytes, .exception = nullptr};

    constexpr auto const write = +[](const void* buffer, size_t len, void* user_data) -> int {
        auto& data = *reinterpret_cast<UserData*>(user_data);
        auto& bytes = *data.bytes;
        try {
            auto const* first = static_cast<const std::byte*>(buffer);
            auto const* last = first + len;
            bytes.insert(bytes.end(), first, last);
            return 0;
        } catch (...) {
            data.exception = std::current_exception();
            return -1;
        }
    };

    if (to_bytes(object, write, &user_data) != 0) {
        std::rethrow_exception(user_data.exception);
    }
    return bytes;
}

template <typename CType>
class View
{
protected:
    const CType* m_ptr;

public:
    explicit View(const CType* ptr) : m_ptr{check(ptr)} {}

    const CType* get() const { return m_ptr; }
};

template <typename CType, CType* (*CopyFunc)(const CType*), void (*DestroyFunc)(CType*)>
class Handle
{
protected:
    CType* m_ptr;

public:
    explicit Handle(CType* ptr) : m_ptr{check(ptr)} {}

    // Copy constructors
    Handle(const Handle& other)
        : m_ptr{check(CopyFunc(other.m_ptr))} {}
    Handle& operator=(const Handle& other)
    {
        if (this != &other) {
            Handle temp(other);
            std::swap(m_ptr, temp.m_ptr);
        }
        return *this;
    }

    // Move constructors
    Handle(Handle&& other) noexcept : m_ptr(other.m_ptr) { other.m_ptr = nullptr; }
    Handle& operator=(Handle&& other) noexcept
    {
        if (this != &other) {
            DestroyFunc(m_ptr);
            m_ptr = std::exchange(other.m_ptr, nullptr);
        }
        return *this;
    }

    template <typename ViewType>
        requires std::derived_from<ViewType, View<CType>>
    Handle(const ViewType& view)
        : Handle{CopyFunc(view.get())}
    {
    }

    ~Handle() { DestroyFunc(m_ptr); }

    CType* get() { return m_ptr; }
    const CType* get() const { return m_ptr; }
};

template <typename CType, void (*DestroyFunc)(CType*)>
class UniqueHandle
{
protected:
    struct Deleter {
        void operator()(CType* ptr) const noexcept
        {
            if (ptr) DestroyFunc(ptr);
        }
    };
    std::unique_ptr<CType, Deleter> m_ptr;

public:
    explicit UniqueHandle(CType* ptr) : m_ptr{check(ptr)} {}

    CType* get() { return m_ptr.get(); }
    const CType* get() const { return m_ptr.get(); }
};

class PrecomputedTransactionData;
class Transaction;
class TransactionOutput;
class BlockValidationState;

template <typename Derived>
class ScriptPubkeyApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    ScriptPubkeyApi() = default;

public:
    bool Verify(int64_t amount,
                const Transaction& tx_to,
                const PrecomputedTransactionData* precomputed_txdata,
                unsigned int input_index,
                ScriptVerificationFlags flags,
                ScriptVerifyStatus& status) const;

    std::vector<std::byte> ToBytes() const
    {
        return write_bytes(impl(), factorkernel_script_pubkey_to_bytes);
    }
};

class ScriptPubkeyView : public View<factorkernel_ScriptPubkey>, public ScriptPubkeyApi<ScriptPubkeyView>
{
public:
    explicit ScriptPubkeyView(const factorkernel_ScriptPubkey* ptr) : View{ptr} {}
};

class ScriptPubkey : public Handle<factorkernel_ScriptPubkey, factorkernel_script_pubkey_copy, factorkernel_script_pubkey_destroy>, public ScriptPubkeyApi<ScriptPubkey>
{
public:
    explicit ScriptPubkey(std::span<const std::byte> raw)
        : Handle{factorkernel_script_pubkey_create(raw.data(), raw.size())} {}

    ScriptPubkey(const ScriptPubkeyView& view)
        : Handle(view) {}
};

template <typename Derived>
class TransactionOutputApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    TransactionOutputApi() = default;

public:
    int64_t Amount() const
    {
        return factorkernel_transaction_output_get_amount(impl());
    }

    ScriptPubkeyView GetScriptPubkey() const
    {
        return ScriptPubkeyView{factorkernel_transaction_output_get_script_pubkey(impl())};
    }
};

class TransactionOutputView : public View<factorkernel_TransactionOutput>, public TransactionOutputApi<TransactionOutputView>
{
public:
    explicit TransactionOutputView(const factorkernel_TransactionOutput* ptr) : View{ptr} {}
};

class TransactionOutput : public Handle<factorkernel_TransactionOutput, factorkernel_transaction_output_copy, factorkernel_transaction_output_destroy>, public TransactionOutputApi<TransactionOutput>
{
public:
    explicit TransactionOutput(const ScriptPubkey& script_pubkey, int64_t amount)
        : Handle{factorkernel_transaction_output_create(script_pubkey.get(), amount)} {}

    TransactionOutput(const TransactionOutputView& view)
        : Handle(view) {}
};

template <typename Derived>
class TxidApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    TxidApi() = default;

public:
    bool operator==(const TxidApi& other) const
    {
        return factorkernel_txid_equals(impl(), other.impl()) != 0;
    }

    bool operator!=(const TxidApi& other) const
    {
        return factorkernel_txid_equals(impl(), other.impl()) == 0;
    }

    std::array<std::byte, 32> ToBytes() const
    {
        std::array<std::byte, 32> hash;
        factorkernel_txid_to_bytes(impl(), reinterpret_cast<unsigned char*>(hash.data()));
        return hash;
    }
};

class TxidView : public View<factorkernel_Txid>, public TxidApi<TxidView>
{
public:
    explicit TxidView(const factorkernel_Txid* ptr) : View{ptr} {}
};

class Txid : public Handle<factorkernel_Txid, factorkernel_txid_copy, factorkernel_txid_destroy>, public TxidApi<Txid>
{
public:
    Txid(const TxidView& view)
        : Handle(view) {}
};

template <typename Derived>
class OutPointApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    OutPointApi() = default;

public:
    uint32_t index() const
    {
        return factorkernel_transaction_out_point_get_index(impl());
    }

    TxidView Txid() const
    {
        return TxidView{factorkernel_transaction_out_point_get_txid(impl())};
    }
};

class OutPointView : public View<factorkernel_TransactionOutPoint>, public OutPointApi<OutPointView>
{
public:
    explicit OutPointView(const factorkernel_TransactionOutPoint* ptr) : View{ptr} {}
};

class OutPoint : public Handle<factorkernel_TransactionOutPoint, factorkernel_transaction_out_point_copy, factorkernel_transaction_out_point_destroy>, public OutPointApi<OutPoint>
{
public:
    OutPoint(const OutPointView& view)
        : Handle(view) {}
};

template <typename Derived>
class WitnessStackApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    WitnessStackApi() = default;

public:
    size_t CountItems() const
    {
        return factorkernel_witness_stack_count_items(impl());
    }

    std::vector<std::byte> GetItem(size_t index) const
    {
        struct Item { const factorkernel_WitnessStack* stack; size_t index; };
        Item item{impl(), index};
        return write_bytes(&item, +[](const Item* c, factorkernel_WriteBytes w, void* ud) {
            return factorkernel_witness_stack_get_item_at(c->stack, c->index, w, ud);
        });
    }

    MAKE_RANGE_METHOD(Items, Derived, &WitnessStackApi<Derived>::CountItems, &WitnessStackApi<Derived>::GetItem, *static_cast<const Derived*>(this))
};

class WitnessStackView : public View<factorkernel_WitnessStack>, public WitnessStackApi<WitnessStackView>
{
public:
    explicit WitnessStackView(const factorkernel_WitnessStack* ptr) : View{ptr} {}
};

class WitnessStack : public Handle<factorkernel_WitnessStack, factorkernel_witness_stack_copy, factorkernel_witness_stack_destroy>, public WitnessStackApi<WitnessStack>
{
public:
    WitnessStack(const WitnessStackView& view)
        : Handle(view) {}
};

template <typename Derived>
class TransactionInputApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    TransactionInputApi() = default;

public:
    OutPointView OutPoint() const
    {
        return OutPointView{factorkernel_transaction_input_get_out_point(impl())};
    }

    uint32_t GetSequence() const
    {
        return factorkernel_transaction_input_get_sequence(impl());
    }

    WitnessStackView GetWitnessStack() const
    {
        return WitnessStackView{factorkernel_transaction_input_get_witness_stack(impl())};
    }

    std::vector<std::byte> GetScriptSig() const
    {
        return write_bytes(impl(), factorkernel_transaction_input_get_script_sig);
    }
};

class TransactionInputView : public View<factorkernel_TransactionInput>, public TransactionInputApi<TransactionInputView>
{
public:
    explicit TransactionInputView(const factorkernel_TransactionInput* ptr) : View{ptr} {}
};

class TransactionInput : public Handle<factorkernel_TransactionInput, factorkernel_transaction_input_copy, factorkernel_transaction_input_destroy>, public TransactionInputApi<TransactionInput>
{
public:
    TransactionInput(const TransactionInputView& view)
        : Handle(view) {}
};

template <typename Derived>
class TransactionApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

public:
    size_t CountOutputs() const
    {
        return factorkernel_transaction_count_outputs(impl());
    }

    size_t CountInputs() const
    {
        return factorkernel_transaction_count_inputs(impl());
    }

    TransactionOutputView GetOutput(size_t index) const
    {
        return TransactionOutputView{factorkernel_transaction_get_output_at(impl(), index)};
    }

    TransactionInputView GetInput(size_t index) const
    {
        return TransactionInputView{factorkernel_transaction_get_input_at(impl(), index)};
    }

    uint32_t GetLocktime() const
    {
        return factorkernel_transaction_get_locktime(impl());
    }

    TxidView Txid() const
    {
        return TxidView{factorkernel_transaction_get_txid(impl())};
    }

    MAKE_RANGE_METHOD(Outputs, Derived, &TransactionApi<Derived>::CountOutputs, &TransactionApi<Derived>::GetOutput, *static_cast<const Derived*>(this))

    MAKE_RANGE_METHOD(Inputs, Derived, &TransactionApi<Derived>::CountInputs, &TransactionApi<Derived>::GetInput, *static_cast<const Derived*>(this))

    std::vector<std::byte> ToBytes() const
    {
        return write_bytes(impl(), factorkernel_transaction_to_bytes);
    }
};

class TransactionView : public View<factorkernel_Transaction>, public TransactionApi<TransactionView>
{
public:
    explicit TransactionView(const factorkernel_Transaction* ptr) : View{ptr} {}
};

class Transaction : public Handle<factorkernel_Transaction, factorkernel_transaction_copy, factorkernel_transaction_destroy>, public TransactionApi<Transaction>
{
public:
    explicit Transaction(std::span<const std::byte> raw_transaction)
        : Handle{factorkernel_transaction_create(raw_transaction.data(), raw_transaction.size())} {}

    Transaction(const TransactionView& view)
        : Handle{view} {}
};

class PrecomputedTransactionData : public Handle<factorkernel_PrecomputedTransactionData, factorkernel_precomputed_transaction_data_copy, factorkernel_precomputed_transaction_data_destroy>
{
public:
    explicit PrecomputedTransactionData(const Transaction& tx_to, std::span<const TransactionOutput> spent_outputs)
        : Handle{factorkernel_precomputed_transaction_data_create(
            tx_to.get(),
            reinterpret_cast<const factorkernel_TransactionOutput**>(
                const_cast<TransactionOutput*>(spent_outputs.data())),
            spent_outputs.size())} {}
};

template <typename Derived>
bool ScriptPubkeyApi<Derived>::Verify(int64_t amount,
                                      const Transaction& tx_to,
                                      const PrecomputedTransactionData* precomputed_txdata,
                                      unsigned int input_index,
                                      ScriptVerificationFlags flags,
                                      ScriptVerifyStatus& status) const
{
    auto result = factorkernel_script_pubkey_verify(
        impl(),
        amount,
        tx_to.get(),
        precomputed_txdata ? precomputed_txdata->get() : nullptr,
        input_index,
        static_cast<factorkernel_ScriptVerificationFlags>(flags),
        reinterpret_cast<factorkernel_ScriptVerifyStatus*>(&status));
    return result == 1;
}

template <typename Derived>
class BlockHashApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

public:
    bool operator==(const Derived& other) const
    {
        return factorkernel_block_hash_equals(impl(), other.get()) != 0;
    }

    bool operator!=(const Derived& other) const
    {
        return factorkernel_block_hash_equals(impl(), other.get()) == 0;
    }

    std::array<std::byte, 32> ToBytes() const
    {
        std::array<std::byte, 32> hash;
        factorkernel_block_hash_to_bytes(impl(), reinterpret_cast<unsigned char*>(hash.data()));
        return hash;
    }
};

class BlockHashView : public View<factorkernel_BlockHash>, public BlockHashApi<BlockHashView>
{
public:
    explicit BlockHashView(const factorkernel_BlockHash* ptr) : View{ptr} {}
};

class BlockHash : public Handle<factorkernel_BlockHash, factorkernel_block_hash_copy, factorkernel_block_hash_destroy>, public BlockHashApi<BlockHash>
{
public:
    explicit BlockHash(const std::array<std::byte, 32>& hash)
        : Handle{factorkernel_block_hash_create(reinterpret_cast<const unsigned char*>(hash.data()))} {}

    explicit BlockHash(factorkernel_BlockHash* hash)
        : Handle{hash} {}

    BlockHash(const BlockHashView& view)
        : Handle{view} {}
};

template <typename Derived>
class BlockHeaderApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    BlockHeaderApi() = default;

public:
    BlockHash Hash() const
    {
        return BlockHash{factorkernel_block_header_get_hash(impl())};
    }

    BlockHashView PrevHash() const
    {
        return BlockHashView{factorkernel_block_header_get_prev_hash(impl())};
    }

    uint32_t Timestamp() const
    {
        return factorkernel_block_header_get_timestamp(impl());
    }

    uint16_t Bits() const
    {
        return factorkernel_block_header_get_bits(impl());
    }

    int32_t Version() const
    {
        return factorkernel_block_header_get_version(impl());
    }

    uint64_t Nonce() const
    {
        return factorkernel_block_header_get_nonce(impl());
    }

    int64_t Offset() const
    {
        return factorkernel_block_header_get_offset(impl());
    }

    std::array<std::byte, FACTORKERNEL_BLOCK_FACTOR_SIZE> Factor() const
    {
        std::array<std::byte, FACTORKERNEL_BLOCK_FACTOR_SIZE> factor;
        factorkernel_block_header_get_factor(impl(), reinterpret_cast<unsigned char*>(factor.data()));
        return factor;
    }

    std::array<std::byte, FACTORKERNEL_BLOCK_HEADER_SIZE> ToBytes() const
    {
        std::array<std::byte, FACTORKERNEL_BLOCK_HEADER_SIZE> header;
        int res{factorkernel_block_header_to_bytes(impl(), reinterpret_cast<unsigned char*>(header.data()))};
        if (res != 0) {
            throw std::runtime_error("Failed to serialize block header");
        }
        return header;
    }
};

class BlockHeaderView : public View<factorkernel_BlockHeader>, public BlockHeaderApi<BlockHeaderView>
{
public:
    explicit BlockHeaderView(const factorkernel_BlockHeader* ptr) : View{ptr} {}
};

class BlockHeader : public Handle<factorkernel_BlockHeader, factorkernel_block_header_copy, factorkernel_block_header_destroy>, public BlockHeaderApi<BlockHeader>
{
public:
    explicit BlockHeader(std::span<const std::byte> raw_header)
        : Handle{factorkernel_block_header_create(reinterpret_cast<const unsigned char*>(raw_header.data()), raw_header.size())} {}

    BlockHeader(const BlockHeaderView& view)
        : Handle{view} {}

    BlockHeader(factorkernel_BlockHeader* header)
        : Handle{header} {}
};

class ConsensusParamsView : public View<factorkernel_ConsensusParams>
{
public:
    explicit ConsensusParamsView(const factorkernel_ConsensusParams* ptr) : View{ptr} {}
};

class Block : public Handle<factorkernel_Block, factorkernel_block_copy, factorkernel_block_destroy>
{
public:
    Block(const std::span<const std::byte> raw_block)
        : Handle{factorkernel_block_create(raw_block.data(), raw_block.size())}
    {
    }

    Block(factorkernel_Block* block) : Handle{block} {}

    size_t CountTransactions() const
    {
        return factorkernel_block_count_transactions(get());
    }

    TransactionView GetTransaction(size_t index) const
    {
        return TransactionView{factorkernel_block_get_transaction_at(get(), index)};
    }

    bool Check(const ConsensusParamsView& consensus_params,
        BlockCheckFlags flags,
        BlockValidationState& state) const;

    MAKE_RANGE_METHOD(Transactions, Block, &Block::CountTransactions, &Block::GetTransaction, *this)

    BlockHash GetHash() const
    {
        return BlockHash{factorkernel_block_get_hash(get())};
    }

    BlockHeader GetHeader() const
    {
        return BlockHeader{factorkernel_block_get_header(get())};
    }

    std::vector<std::byte> ToBytes() const
    {
        return write_bytes(get(), factorkernel_block_to_bytes);
    }
};

inline void logging_disable()
{
    factorkernel_logging_disable();
}

inline void logging_set_options(const factorkernel_LoggingOptions& logging_options)
{
    factorkernel_logging_set_options(logging_options);
}

inline void logging_set_level_category(LogCategory category, LogLevel level)
{
    factorkernel_logging_set_level_category(static_cast<factorkernel_LogCategory>(category), static_cast<factorkernel_LogLevel>(level));
}

inline void logging_enable_category(LogCategory category)
{
    factorkernel_logging_enable_category(static_cast<factorkernel_LogCategory>(category));
}

inline void logging_disable_category(LogCategory category)
{
    factorkernel_logging_disable_category(static_cast<factorkernel_LogCategory>(category));
}

template <typename T>
concept Log = requires(T a, std::string_view message) {
    { a.LogMessage(message) } -> std::same_as<void>;
};

template <Log T>
class Logger : UniqueHandle<factorkernel_LoggingConnection, factorkernel_logging_connection_destroy>
{
public:
    Logger(std::unique_ptr<T> log)
        : UniqueHandle{factorkernel_logging_connection_create(
              +[](void* user_data, const char* message, size_t message_len) { static_cast<T*>(user_data)->LogMessage({message, message_len}); },
              log.release(),
              +[](void* user_data) { delete static_cast<T*>(user_data); })}
    {
    }
};

class BlockTreeEntry : public View<factorkernel_BlockTreeEntry>
{
public:
    BlockTreeEntry(const factorkernel_BlockTreeEntry* entry)
        : View{entry}
    {
    }

    bool operator==(const BlockTreeEntry& other) const
    {
        return factorkernel_block_tree_entry_equals(get(), other.get()) != 0;
    }

    std::optional<BlockTreeEntry> GetPrevious() const
    {
        auto entry{factorkernel_block_tree_entry_get_previous(get())};
        if (!entry) return std::nullopt;
        return entry;
    }

    int32_t GetHeight() const
    {
        return factorkernel_block_tree_entry_get_height(get());
    }

    BlockHashView GetHash() const
    {
        return BlockHashView{factorkernel_block_tree_entry_get_block_hash(get())};
    }

    BlockHeader GetHeader() const
    {
        return BlockHeader{factorkernel_block_tree_entry_get_block_header(get())};
    }

    BlockTreeEntry GetAncestor(int32_t height) const
    {
        return BlockTreeEntry{factorkernel_block_tree_entry_get_ancestor(get(), height)};
    }

};

class KernelNotifications
{
public:
    virtual ~KernelNotifications() = default;

    virtual void BlockTipHandler(SynchronizationState state, BlockTreeEntry entry, double verification_progress) {}

    virtual void HeaderTipHandler(SynchronizationState state, int64_t height, int64_t timestamp, bool presync) {}

    virtual void ProgressHandler(std::string_view title, int progress_percent, bool resume_possible) {}

    virtual void WarningSetHandler(Warning warning, std::string_view message) {}

    virtual void WarningUnsetHandler(Warning warning) {}

    virtual void FlushErrorHandler(std::string_view error) {}

    virtual void FatalErrorHandler(std::string_view error) {}
};

template <typename Derived>
class BlockValidationStateApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    BlockValidationStateApi() = default;

public:
    ValidationMode GetValidationMode() const
    {
        return static_cast<ValidationMode>(factorkernel_block_validation_state_get_validation_mode(impl()));
    }

    BlockValidationResult GetBlockValidationResult() const
    {
        return static_cast<BlockValidationResult>(factorkernel_block_validation_state_get_block_validation_result(impl()));
    }
};

class BlockValidationStateView : public View<factorkernel_BlockValidationState>, public BlockValidationStateApi<BlockValidationStateView>
{
public:
    explicit BlockValidationStateView(const factorkernel_BlockValidationState* ptr) : View{ptr} {}
};

class BlockValidationState : public Handle<factorkernel_BlockValidationState, factorkernel_block_validation_state_copy, factorkernel_block_validation_state_destroy>, public BlockValidationStateApi<BlockValidationState>
{
public:
    explicit BlockValidationState() : Handle{factorkernel_block_validation_state_create()} {}

    explicit BlockValidationState(const BlockValidationStateView& view) : Handle{view} {}

    explicit BlockValidationState(factorkernel_BlockValidationState* state) : Handle{state} {}
};

inline bool Block::Check(const ConsensusParamsView& consensus_params,
    BlockCheckFlags flags,
    BlockValidationState& state) const
{
    return factorkernel_block_check(get(), consensus_params.get(), static_cast<factorkernel_BlockCheckFlags>(flags), state.get()) == 1;
}

class TxValidationState : public UniqueHandle<factorkernel_TxValidationState, factorkernel_tx_validation_state_destroy>
{
public:
    using UniqueHandle::UniqueHandle; // inherit ctor
    explicit TxValidationState() : UniqueHandle{factorkernel_tx_validation_state_create()} {}

    ValidationMode GetValidationMode() const
    {
        return static_cast<ValidationMode>(factorkernel_tx_validation_state_get_validation_mode(get()));
    }

    TxValidationResult GetTxValidationResult() const
    {
        return static_cast<TxValidationResult>(factorkernel_tx_validation_state_get_tx_validation_result(get()));
    }
};

inline bool CheckTransaction(const Transaction& tx, TxValidationState& state)
{
    return factorkernel_transaction_check(tx.get(), state.get()) == 1;
}

class ValidationInterface
{
public:
    virtual ~ValidationInterface() = default;

    virtual void BlockChecked(Block block, BlockValidationStateView state) {}

    virtual void PowValidBlock(BlockTreeEntry entry, Block block) {}

    virtual void BlockConnected(Block block, BlockTreeEntry entry) {}

    virtual void BlockDisconnected(Block block, BlockTreeEntry entry) {}
};

class ChainParams : public Handle<factorkernel_ChainParameters, factorkernel_chain_parameters_copy, factorkernel_chain_parameters_destroy>
{
public:
    explicit ChainParams(ChainType chain_type)
        : Handle{factorkernel_chain_parameters_create(static_cast<factorkernel_ChainType>(chain_type))} {}

    ConsensusParamsView GetConsensusParams() const
    {
        return ConsensusParamsView{factorkernel_chain_parameters_get_consensus_params(get())};
    }
};

class ContextOptions : public UniqueHandle<factorkernel_ContextOptions, factorkernel_context_options_destroy>
{
public:
    ContextOptions() : UniqueHandle{factorkernel_context_options_create()} {}

    void SetChainParams(ChainParams& chain_params)
    {
        factorkernel_context_options_set_chainparams(get(), chain_params.get());
    }

    template <typename T>
    void SetNotifications(std::shared_ptr<T> notifications)
    {
        static_assert(std::is_base_of_v<KernelNotifications, T>);
        auto heap_notifications = std::make_unique<std::shared_ptr<T>>(std::move(notifications));
        using user_type = std::shared_ptr<T>*;
        factorkernel_context_options_set_notifications(
            get(),
            factorkernel_NotificationInterfaceCallbacks{
                .user_data = heap_notifications.release(),
                .user_data_destroy = +[](void* user_data) { delete static_cast<user_type>(user_data); },
                .block_tip = +[](void* user_data, factorkernel_SynchronizationState state, const factorkernel_BlockTreeEntry* entry, double verification_progress) { (*static_cast<user_type>(user_data))->BlockTipHandler(static_cast<SynchronizationState>(state), BlockTreeEntry{entry}, verification_progress); },
                .header_tip = +[](void* user_data, factorkernel_SynchronizationState state, int64_t height, int64_t timestamp, int presync) { (*static_cast<user_type>(user_data))->HeaderTipHandler(static_cast<SynchronizationState>(state), height, timestamp, presync == 1); },
                .progress = +[](void* user_data, const char* title, size_t title_len, int progress_percent, int resume_possible) { (*static_cast<user_type>(user_data))->ProgressHandler({title, title_len}, progress_percent, resume_possible == 1); },
                .warning_set = +[](void* user_data, factorkernel_Warning warning, const char* message, size_t message_len) { (*static_cast<user_type>(user_data))->WarningSetHandler(static_cast<Warning>(warning), {message, message_len}); },
                .warning_unset = +[](void* user_data, factorkernel_Warning warning) { (*static_cast<user_type>(user_data))->WarningUnsetHandler(static_cast<Warning>(warning)); },
                .flush_error = +[](void* user_data, const char* error, size_t error_len) { (*static_cast<user_type>(user_data))->FlushErrorHandler({error, error_len}); },
                .fatal_error = +[](void* user_data, const char* error, size_t error_len) { (*static_cast<user_type>(user_data))->FatalErrorHandler({error, error_len}); },
            });
    }

    template <typename T>
    void SetValidationInterface(std::shared_ptr<T> validation_interface)
    {
        static_assert(std::is_base_of_v<ValidationInterface, T>);
        auto heap_vi = std::make_unique<std::shared_ptr<T>>(std::move(validation_interface));
        using user_type = std::shared_ptr<T>*;
        factorkernel_context_options_set_validation_interface(
            get(),
            factorkernel_ValidationInterfaceCallbacks{
                .user_data = heap_vi.release(),
                .user_data_destroy = +[](void* user_data) { delete static_cast<user_type>(user_data); },
                .block_checked = +[](void* user_data, factorkernel_Block* block, const factorkernel_BlockValidationState* state) { (*static_cast<user_type>(user_data))->BlockChecked(Block{block}, BlockValidationStateView{state}); },
                .pow_valid_block = +[](void* user_data, factorkernel_Block* block, const factorkernel_BlockTreeEntry* entry) { (*static_cast<user_type>(user_data))->PowValidBlock(BlockTreeEntry{entry}, Block{block}); },
                .block_connected = +[](void* user_data, factorkernel_Block* block, const factorkernel_BlockTreeEntry* entry) { (*static_cast<user_type>(user_data))->BlockConnected(Block{block}, BlockTreeEntry{entry}); },
                .block_disconnected = +[](void* user_data, factorkernel_Block* block, const factorkernel_BlockTreeEntry* entry) { (*static_cast<user_type>(user_data))->BlockDisconnected(Block{block}, BlockTreeEntry{entry}); },
            });
    }
};

class Context : public Handle<factorkernel_Context, factorkernel_context_copy, factorkernel_context_destroy>
{
public:
    Context(ContextOptions& opts)
        : Handle{factorkernel_context_create(opts.get())} {}

    Context()
        : Handle{factorkernel_context_create(ContextOptions{}.get())} {}

    bool interrupt()
    {
        return factorkernel_context_interrupt(get()) == 0;
    }
};

class ChainstateManagerOptions : public UniqueHandle<factorkernel_ChainstateManagerOptions, factorkernel_chainstate_manager_options_destroy>
{
public:
    ChainstateManagerOptions(const Context& context, std::string_view data_dir, std::string_view blocks_dir)
        : UniqueHandle{factorkernel_chainstate_manager_options_create(
              context.get(), data_dir.data(), data_dir.length(), blocks_dir.data(), blocks_dir.length())}
    {
    }

    void SetWorkerThreads(int worker_threads)
    {
        factorkernel_chainstate_manager_options_set_worker_threads_num(get(), worker_threads);
    }

    bool SetDatabaseCacheBytes(uint64_t database_cache_bytes)
    {
        return factorkernel_chainstate_manager_options_set_database_cache_bytes(get(), database_cache_bytes) == 0;
    }

    bool SetWipeDbs(bool wipe_block_tree, bool wipe_chainstate)
    {
        return factorkernel_chainstate_manager_options_set_wipe_dbs(get(), wipe_block_tree, wipe_chainstate) == 0;
    }

    void UpdateBlockTreeDbInMemory(bool block_tree_db_in_memory)
    {
        factorkernel_chainstate_manager_options_update_block_tree_db_in_memory(get(), block_tree_db_in_memory);
    }

    void UpdateChainstateDbInMemory(bool chainstate_db_in_memory)
    {
        factorkernel_chainstate_manager_options_update_chainstate_db_in_memory(get(), chainstate_db_in_memory);
    }
};

class ChainView : public View<factorkernel_Chain>
{
public:
    explicit ChainView(const factorkernel_Chain* ptr) : View{ptr} {}

    int32_t Height() const
    {
        return factorkernel_chain_get_height(get());
    }

    int32_t CountEntries() const
    {
        return factorkernel_chain_get_height(get()) + 1;
    }

    BlockTreeEntry GetByHeight(int32_t height) const
    {
        auto index{factorkernel_chain_get_by_height(get(), height)};
        if (!index) throw std::runtime_error("No entry in the chain at the provided height");
        return index;
    }

    bool Contains(BlockTreeEntry& entry) const
    {
        return factorkernel_chain_contains(get(), entry.get());
    }

    MAKE_RANGE_METHOD(Entries, ChainView, &ChainView::CountEntries, &ChainView::GetByHeight, *this)
};

template <typename Derived>
class CoinApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    CoinApi() = default;

public:
    uint32_t GetConfirmationHeight() const { return factorkernel_coin_confirmation_height(impl()); }

    bool IsCoinbase() const { return factorkernel_coin_is_coinbase(impl()) == 1; }

    TransactionOutputView GetOutput() const
    {
        return TransactionOutputView{factorkernel_coin_get_output(impl())};
    }
};

class CoinView : public View<factorkernel_Coin>, public CoinApi<CoinView>
{
public:
    explicit CoinView(const factorkernel_Coin* ptr) : View{ptr} {}
};

class Coin : public Handle<factorkernel_Coin, factorkernel_coin_copy, factorkernel_coin_destroy>, public CoinApi<Coin>
{
public:
    Coin(factorkernel_Coin* coin) : Handle{coin} {}

    Coin(const CoinView& view) : Handle{view} {}
};

template <typename Derived>
class TransactionSpentOutputsApi
{
private:
    auto impl() const
    {
        return static_cast<const Derived*>(this)->get();
    }

    friend Derived;
    TransactionSpentOutputsApi() = default;

public:
    size_t Count() const
    {
        return factorkernel_transaction_spent_outputs_count(impl());
    }

    CoinView GetCoin(size_t index) const
    {
        return CoinView{factorkernel_transaction_spent_outputs_get_coin_at(impl(), index)};
    }

    MAKE_RANGE_METHOD(Coins, Derived, &TransactionSpentOutputsApi<Derived>::Count, &TransactionSpentOutputsApi<Derived>::GetCoin, *static_cast<const Derived*>(this))
};

class TransactionSpentOutputsView : public View<factorkernel_TransactionSpentOutputs>, public TransactionSpentOutputsApi<TransactionSpentOutputsView>
{
public:
    explicit TransactionSpentOutputsView(const factorkernel_TransactionSpentOutputs* ptr) : View{ptr} {}
};

class TransactionSpentOutputs : public Handle<factorkernel_TransactionSpentOutputs, factorkernel_transaction_spent_outputs_copy, factorkernel_transaction_spent_outputs_destroy>,
                                public TransactionSpentOutputsApi<TransactionSpentOutputs>
{
public:
    TransactionSpentOutputs(factorkernel_TransactionSpentOutputs* transaction_spent_outputs) : Handle{transaction_spent_outputs} {}

    TransactionSpentOutputs(const TransactionSpentOutputsView& view) : Handle{view} {}
};

class BlockSpentOutputs : public Handle<factorkernel_BlockSpentOutputs, factorkernel_block_spent_outputs_copy, factorkernel_block_spent_outputs_destroy>
{
public:
    BlockSpentOutputs(factorkernel_BlockSpentOutputs* block_spent_outputs)
        : Handle{block_spent_outputs}
    {
    }

    size_t Count() const
    {
        return factorkernel_block_spent_outputs_count(get());
    }

    TransactionSpentOutputsView GetTxSpentOutputs(size_t tx_undo_index) const
    {
        return TransactionSpentOutputsView{factorkernel_block_spent_outputs_get_transaction_spent_outputs_at(get(), tx_undo_index)};
    }

    MAKE_RANGE_METHOD(TxsSpentOutputs, BlockSpentOutputs, &BlockSpentOutputs::Count, &BlockSpentOutputs::GetTxSpentOutputs, *this)
};

class ChainMan : UniqueHandle<factorkernel_ChainstateManager, factorkernel_chainstate_manager_destroy>
{
public:
    ChainMan(const Context& context, const ChainstateManagerOptions& chainman_opts)
        : UniqueHandle{factorkernel_chainstate_manager_create(chainman_opts.get())}
    {
    }

    bool ImportBlocks(const std::span<const std::string> paths)
    {
        std::vector<const char*> c_paths;
        std::vector<size_t> c_paths_lens;
        c_paths.reserve(paths.size());
        c_paths_lens.reserve(paths.size());
        for (const auto& path : paths) {
            c_paths.push_back(path.c_str());
            c_paths_lens.push_back(path.length());
        }

        return factorkernel_chainstate_manager_import_blocks(get(), c_paths.data(), c_paths_lens.data(), c_paths.size()) == 0;
    }

    bool ProcessBlock(const Block& block, bool* new_block)
    {
        int _new_block;
        int res = factorkernel_chainstate_manager_process_block(get(), block.get(), &_new_block);
        if (new_block) *new_block = _new_block == 1;
        return res == 0;
    }

    BlockValidationState ProcessBlockHeader(const BlockHeader& header)
    {
        auto state = factorkernel_chainstate_manager_process_block_header(get(), header.get());
        return BlockValidationState{state};
    }

    ChainView GetChain() const
    {
        return ChainView{factorkernel_chainstate_manager_get_active_chain(get())};
    }

    std::optional<BlockTreeEntry> GetBlockTreeEntry(const BlockHash& block_hash) const
    {
        auto entry{factorkernel_chainstate_manager_get_block_tree_entry_by_hash(get(), block_hash.get())};
        if (!entry) return std::nullopt;
        return entry;
    }

    BlockTreeEntry GetBestEntry() const
    {
        return factorkernel_chainstate_manager_get_best_entry(get());
    }

    std::optional<Block> ReadBlock(const BlockTreeEntry& entry) const
    {
        auto block{factorkernel_block_read(get(), entry.get())};
        if (!block) return std::nullopt;
        return block;
    }

    BlockSpentOutputs ReadBlockSpentOutputs(const BlockTreeEntry& entry) const
    {
        return factorkernel_block_spent_outputs_read(get(), entry.get());
    }
};

inline void set_mock_time(std::chrono::seconds timestamp)
{
    if (factorkernel_set_mock_time(timestamp.count()) != 0) {
        throw std::runtime_error("timestamp out of range");
    }
}

} // namespace factorkernel

#endif // FACTOR_KERNEL_FACTORKERNEL_WRAPPER_H
