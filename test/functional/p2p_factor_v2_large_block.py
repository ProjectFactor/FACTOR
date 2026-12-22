#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
"""Relay a valid >16 MB FACTOR block over negotiated v2, with v1 fallback."""

from test_framework.blocktools import NORMAL_GBT_REQUEST_PARAMS, create_block
from test_framework.messages import CInv, CTxOut, MAX_BLOCK_WEIGHT, MSG_BLOCK, msg_block, msg_getdata
from test_framework.p2p import P2PInterface
from test_framework.script import CScript, OP_RETURN
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


BLOCK_DATA_BYTES = 19_990_000
V2_CONTENT_LIMIT = 16_777_215


class FactorV2LargeBlockTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 3
        self.rpc_timeout = 180
        self.extra_args = [["-v2transport=1"], ["-v2transport=1"], ["-v2transport=0"]]

    def setup_network(self):
        self.add_nodes(self.num_nodes, self.extra_args)

    def make_large_block(self):
        block = create_block(tmpl=self.nodes[0].getblocktemplate(NORMAL_GBT_REQUEST_PARAMS))
        block.vtx[0].vout.append(CTxOut(0, CScript([OP_RETURN, bytes(BLOCK_DATA_BYTES)])))
        block.hashMerkleRoot = block.calc_merkle_root()
        block.solve()
        assert V2_CONTENT_LIMIT < len(block.serialize()) < 80_000_000
        assert MAX_BLOCK_WEIGHT - 100_000 < block.get_weight() <= MAX_BLOCK_WEIGHT
        return block

    def run_test(self):
        self.start_nodes()
        node0, node1, node2 = self.nodes
        self.connect_nodes(1, 0)
        self.connect_nodes(2, 0, peer_advertises_v2=False)
        self.generate(node0, 1, sync_fun=self.sync_blocks)

        self.log.info("Check negotiated v2 and v1 fallback before large block relay")
        assert_equal(node1.getpeerinfo()[0]["transport_protocol_type"], "v2")
        assert_equal(node2.getpeerinfo()[0]["transport_protocol_type"], "v1")

        self.log.info("Inject a valid FACTOR block larger than BIP324's packet limit")
        sender = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        block = self.make_large_block()
        sender.send_raw_message(sender.build_message(msg_block(block)))
        self.wait_until(lambda: node0.getbestblockhash() == block.hash_hex, timeout=120)
        self.sync_blocks(timeout=120)
        assert_equal(node1.getbestblockhash(), block.hash_hex)
        assert_equal(node2.getbestblockhash(), block.hash_hex)
        assert_equal(node1.getpeerinfo()[0]["transport_protocol_type"], "v2")
        assert_equal(node2.getpeerinfo()[0]["transport_protocol_type"], "v1")

        self.log.info("Markerless BIP324 peer handles ordinary traffic but cannot receive the large block")
        markerless = node0.add_p2p_connection(P2PInterface(), supports_v2_p2p=True)
        markerless.sync_with_ping()
        with node0.assert_debug_log(expected_msgs=["outgoing block requires unnegotiated v2 large-message extension"]):
            markerless.send_without_ping(msg_getdata([CInv(MSG_BLOCK, block.hash_int)]))
            markerless.wait_for_disconnect(timeout=60)
        assert_equal(node1.getpeerinfo()[0]["transport_protocol_type"], "v2")


if __name__ == "__main__":
    FactorV2LargeBlockTest(__file__).main()
