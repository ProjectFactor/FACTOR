#!/usr/bin/env python3
# Copyright (c) 2022-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test FACTOR v2 peers without the large-message marker and v1 fallback."""

from test_framework.p2p import P2PInterface
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


class P2PEncrypted(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.extra_args = [["-v2transport=1"]]

    def setup_network(self):
        self.add_nodes(self.num_nodes, self.extra_args)

    def run_test(self):
        node = self.nodes[0]
        self.start_nodes()

        # Python's standard BIP324 peer sends no FACTOR large-message marker.
        inbound = node.add_p2p_connection(P2PInterface(), supports_v2_p2p=True)
        assert inbound.supports_v2_p2p
        inbound.sync_with_ping()

        outbound = node.add_outbound_p2p_connection(
            P2PInterface(), p2p_idx=0, supports_v2_p2p=True,
            advertise_v2_p2p=True)
        assert outbound.supports_v2_p2p
        outbound.sync_with_ping()

        fallback = node.add_p2p_connection(P2PInterface(), supports_v2_p2p=False)
        assert not fallback.supports_v2_p2p
        fallback.sync_with_ping()

        peers = node.getpeerinfo()
        assert_equal(len(peers), 3)
        assert_equal(sorted(p["transport_protocol_type"] for p in peers), ["v1", "v2", "v2"])
        for peer in peers:
            assert_equal(bool(peer["session_id"]), peer["transport_protocol_type"] == "v2")
            assert peer["bytesrecv_per_msg"]["verack"] > 0


if __name__ == "__main__":
    P2PEncrypted(__file__).main()
