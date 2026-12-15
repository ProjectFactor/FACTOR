#!/usr/bin/env python3
# Copyright (c) 2022-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test malformed v1 peer isolation from healthy FACTOR v2 and v1 peers."""

from test_framework.messages import msg_ping
from test_framework.p2p import P2PInterface
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


class EncryptedP2PMisbehaving(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.extra_args = [["-v2transport=1"]]

    def setup_network(self):
        self.add_nodes(self.num_nodes, self.extra_args)

    def run_test(self):
        node = self.nodes[0]
        self.start_nodes()

        bad_peer = node.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        message = bad_peer.build_message(msg_ping(nonce=12345))
        with node.assert_debug_log(["Header error: Wrong MessageStart ffffffff received"]):
            bad_peer.send_raw_message(b"\xff" * 4 + message[4:])
            bad_peer.wait_for_disconnect(timeout=5)
        node.disconnect_p2ps()

        good_v2 = node.add_p2p_connection(P2PInterface(), supports_v2_p2p=True)
        good_v2.sync_with_ping()
        good_v1 = node.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        good_v1.sync_with_ping()
        peers = node.getpeerinfo()
        assert_equal(len(peers), 2)
        assert_equal(sorted(p["transport_protocol_type"] for p in peers), ["v1", "v2"])
        assert good_v1.is_connected and good_v2.is_connected


if __name__ == "__main__":
    EncryptedP2PMisbehaving(__file__).main()
