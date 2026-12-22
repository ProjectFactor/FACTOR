// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_COMPRESSOR_H
#define BITCOIN_COMPRESSOR_H

#include <consensus/amount.h>
#include <prevector.h>
#include <primitives/transaction.h>
#include <script/script.h>
#include <serialize.h>
#include <span.h>

#include <ios>
#include <type_traits>

/**
 * This saves us from making many heap allocations when serializing
 * and deserializing compressed scripts.
 *
 * This prevector size is determined by the largest .resize() in the
 * CompressScript function. The largest compressed script format is a
 * compressed public key, which is 33 bytes.
 */
using CompressedScript = prevector<33, unsigned char>;


bool CompressScript(const CScript& script, CompressedScript& out);
unsigned int GetSpecialScriptSize(unsigned int nSize);
bool DecompressScript(CScript& script, unsigned int nSize, const CompressedScript& in);

/**
 * Compress amount.
 *
 * nAmount is of type uint64_t and thus cannot be negative. If you're passing in
 * a CAmount (int64_t), make sure to properly handle the case where the amount
 * is negative before calling CompressAmount(...).
 *
 * The legacy uint64_t code does not fit for every valid FACTOR amount. Use
 * AmountCompression when serializing a CAmount to disk. This direct function
 * throws for an out-of-range amount or an unrepresentable legacy code.
 */
uint64_t CompressAmount(uint64_t nAmount);
uint64_t DecompressAmount(uint64_t nAmount);

/** Checked legacy compression/decompression. False means the value cannot be
 * represented as one canonical legacy amount code in FACTOR's MoneyRange. */
bool TryCompressAmount(uint64_t amount, uint64_t& compressed);
bool TryDecompressAmount(uint64_t compressed, uint64_t& amount);

/** First exponent-9 amount code above MAX_MONEY. Codes for exponents 0..8
 * end in 1..9, so no MoneyRange-valid legacy amount can emit this code. */
inline constexpr uint64_t AMOUNT_COMPRESSION_ESCAPE{46'116'860'190ULL};
static_assert(AMOUNT_COMPRESSION_ESCAPE == (static_cast<uint64_t>(MAX_MONEY) / 1'000'000'000ULL + 1) * 10ULL);

/** Compact serializer for scripts.
 *
 *  It detects common cases and encodes them much more efficiently.
 *  3 special cases are defined:
 *  * Pay to pubkey hash (encoded as 21 bytes)
 *  * Pay to script hash (encoded as 21 bytes)
 *  * Pay to pubkey starting with 0x02, 0x03 or 0x04 (encoded as 33 bytes)
 *
 *  Other scripts up to 121 bytes require 1 byte + script length. Above
 *  that, scripts up to 16505 bytes require 2 bytes + script length.
 */
struct ScriptCompression
{
    /**
     * make this static for now (there are only 6 special scripts defined)
     * this can potentially be extended together with a new version for
     * transactions, in which case this value becomes dependent on version
     * and nHeight of the enclosing transaction.
     */
    static constexpr unsigned int nSpecialScripts{6};

    template<typename Stream>
    void Ser(Stream &s, const CScript& script) {
        CompressedScript compr;
        if (CompressScript(script, compr)) {
            s << std::span{compr};
            return;
        }
        unsigned int nSize = script.size() + nSpecialScripts;
        s << VARINT(nSize);
        s << std::span{script};
    }

    template<typename Stream>
    void Unser(Stream &s, CScript& script) {
        unsigned int nSize = 0;
        s >> VARINT(nSize);
        if (nSize < nSpecialScripts) {
            CompressedScript vch(GetSpecialScriptSize(nSize), 0x00);
            s >> std::span{vch};
            DecompressScript(script, nSize, vch);
            return;
        }
        nSize -= nSpecialScripts;
        if (nSize > MAX_SCRIPT_SIZE) {
            // Overly long script, replace with a short invalid one
            script << OP_RETURN;
            s.ignore(nSize);
        } else {
            script.resize(nSize);
            s >> std::span{script};
        }
    }
};

struct AmountCompression
{
    template<typename Stream, typename I> void Ser(Stream& s, I val)
    {
        static_assert(std::is_same_v<I, CAmount>, "AmountCompression requires CAmount");
        const uint64_t amount = static_cast<uint64_t>(val);
        if (amount > static_cast<uint64_t>(MAX_MONEY)) {
            throw std::ios_base::failure("AmountCompression: amount out of range");
        }
        uint64_t compressed;
        if (TryCompressAmount(amount, compressed)) {
            s << VARINT(compressed);
        } else {
            s << VARINT(AMOUNT_COMPRESSION_ESCAPE);
            s << amount;
        }
    }
    template<typename Stream, typename I> void Unser(Stream& s, I& val)
    {
        static_assert(std::is_same_v<I, CAmount>, "AmountCompression requires CAmount");
        uint64_t compressed;
        s >> VARINT(compressed);
        uint64_t amount;
        if (compressed == AMOUNT_COMPRESSION_ESCAPE) {
            s >> amount;
            uint64_t legacy_code;
            if (amount > static_cast<uint64_t>(MAX_MONEY) || TryCompressAmount(amount, legacy_code)) {
                throw std::ios_base::failure("AmountCompression: invalid extended amount");
            }
        } else if (!TryDecompressAmount(compressed, amount)) {
            throw std::ios_base::failure("AmountCompression: invalid legacy amount");
        }
        val = static_cast<I>(amount);
    }
};

/** wrapper for CTxOut that provides a more compact serialization */
struct TxOutCompression
{
    FORMATTER_METHODS(CTxOut, obj) { READWRITE(Using<AmountCompression>(obj.nValue), Using<ScriptCompression>(obj.scriptPubKey)); }
};

#endif // BITCOIN_COMPRESSOR_H
