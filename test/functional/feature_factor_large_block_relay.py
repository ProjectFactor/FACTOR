#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
"""Relay near-limit FACTOR blocks over v1 and bound incomplete large receives."""

from test_framework.blocktools import NORMAL_GBT_REQUEST_PARAMS, create_block
from test_framework.messages import (
    CBlockHeader,
    CTxOut,
    MAX_BLOCK_WEIGHT,
    msg_block,
    msg_headers,
)
from test_framework.p2p import P2PInterface
from test_framework.script import CScript, OP_RETURN
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


BLOCK_DATA_BYTES = 19_990_000
MAX_BLOCK_MESSAGE_BYTES = 80_000_000


class LargeBlockRelayTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 2
        self.rpc_timeout = 180
        self.extra_args = [["-v2transport=0"], ["-v2transport=0"]]

    def large_block(self):
        block = create_block(tmpl=self.nodes[0].getblocktemplate(NORMAL_GBT_REQUEST_PARAMS))
        # OP_RETURN makes this output unspendable. Its base bytes bring the
        # block near FACTOR's 80M-weight consensus limit without a mempool tx.
        block.vtx[0].vout.append(CTxOut(0, CScript([OP_RETURN, bytes(BLOCK_DATA_BYTES)])))
        block.hashMerkleRoot = block.calc_merkle_root()
        block.solve()
        weight = block.get_weight()
        assert MAX_BLOCK_WEIGHT - 100_000 < weight <= MAX_BLOCK_WEIGHT, weight
        assert 4_000_000 < len(block.serialize()) < MAX_BLOCK_MESSAGE_BYTES
        self.log.info("Constructed block %s: weight=%d serialized=%d", block.hash_hex, weight, len(block.serialize()))
        return block

    def wait_for_relay(self, block):
        self.wait_until(lambda: self.nodes[0].getbestblockhash() == block.hash_hex, timeout=120)
        self.sync_blocks(timeout=120)
        assert_equal(self.nodes[1].getbestblockhash(), block.hash_hex)

    @staticmethod
    def partial_block_header(peer, length):
        # A v1 header claims a large block but transmits only one body byte.
        # The checksum cannot be verified until the rest of the body arrives.
        return (peer.magic_bytes + b"block" + bytes(7)
                + length.to_bytes(4, "little") + bytes(4) + bytes(1))

    def hold_partial_receive(self, peer):
        node = self.nodes[0]
        peer_id = node.getpeerinfo()[-1]["id"]
        before = next(p["bytesrecv"] for p in node.getpeerinfo() if p["id"] == peer_id)
        peer.send_raw_message(self.partial_block_header(peer, MAX_BLOCK_MESSAGE_BYTES))
        self.wait_until(
            lambda: any(p["id"] == peer_id and p["bytesrecv"] >= before + 25
                        for p in node.getpeerinfo()),
            timeout=10,
        )

    def run_test(self):
        node0, node1 = self.nodes
        self.generate(node0, 1)
        assert_equal(node0.getpeerinfo()[0]["transport_protocol_type"], "v1")
        assert_equal(node1.getpeerinfo()[0]["transport_protocol_type"], "v1")

        self.log.info("Unsolicited near-80M-weight block reaches both validation nodes")
        unsolicited = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        block1 = self.large_block()
        unsolicited.send_raw_message(unsolicited.build_message(msg_block(block1)))
        self.wait_for_relay(block1)

        self.log.info("Requested near-80M-weight block reaches both validation nodes")
        requested = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        block2 = self.large_block()
        requested.send_without_ping(msg_headers([CBlockHeader(block2)]))
        requested.wait_for_getdata([block2.hash_int], timeout=60)
        requested.send_raw_message(requested.build_message(msg_block(block2)))
        self.wait_for_relay(block2)

        self.log.info("Only one requested and one unsolicited incomplete large receive are admitted")
        pending = self.nodes[0].add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        candidate = create_block(tmpl=node0.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS))
        candidate.solve()
        pending.send_without_ping(msg_headers([CBlockHeader(candidate)]))
        pending.wait_for_getdata([candidate.hash_int], timeout=60)
        self.hold_partial_receive(pending)

        unsolicited_partial = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        self.hold_partial_receive(unsolicited_partial)
        excess = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        with node0.assert_debug_log(expected_msgs=["large-block receive budget exhausted"]):
            excess.send_raw_message(self.partial_block_header(excess, MAX_BLOCK_MESSAGE_BYTES))
            excess.wait_for_disconnect(timeout=10)
        assert pending.is_connected and unsolicited_partial.is_connected

        oversize = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        with node0.assert_debug_log(expected_msgs=["Size too large (block, 80000001 bytes)"]):
            oversize.send_raw_message(self.partial_block_header(oversize, MAX_BLOCK_MESSAGE_BYTES + 1))
            oversize.wait_for_disconnect(timeout=10)


if __name__ == "__main__":
    LargeBlockRelayTest(__file__).main()
