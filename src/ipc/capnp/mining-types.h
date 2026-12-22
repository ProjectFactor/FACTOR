// Copyright (c) 2024-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_IPC_CAPNP_MINING_TYPES_H
#define BITCOIN_IPC_CAPNP_MINING_TYPES_H

#include <interfaces/mining.h>
#include <ipc/capnp/common.capnp.proxy-types.h>
#include <ipc/capnp/common-types.h>
#include <ipc/capnp/mining.capnp.proxy.h>
#include <node/miner.h>
#include <node/types.h>
#include <validation.h>

#include <cstring>
#include <stdexcept>

namespace mp {
// Reject malformed FACTOR factors before they reach consensus code. The
// historical header representation is exactly 128 raw bytes.
template <typename Input, typename ReadDest>
decltype(auto) CustomReadField(TypeList<uint1024>, Priority<2>, InvokeContext&, Input&& input, ReadDest&& read_dest)
{
    const auto data{input.get()};
    if (data.size() != 128) throw std::runtime_error{"FACTOR factor must contain exactly 128 bytes"};
    return read_dest.update([&](uint1024& value) {
        std::memcpy(value.u8_begin_write(), data.begin(), data.size());
    });
}
} // namespace mp

#endif // BITCOIN_IPC_CAPNP_MINING_TYPES_H
