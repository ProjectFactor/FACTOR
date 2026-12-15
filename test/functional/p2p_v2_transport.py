#!/usr/bin/env python3
# Copyright (c) 2021-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test FACTOR's opt-in v2 transport and v1 fallback."""

from test_framework.messages import NODE_P2P_V2
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error, p2p_port


class V2TransportTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 3
        self.extra_args = [["-v2transport=1"], ["-v2transport=1"], ["-v2transport=0"]]

    def setup_network(self):
        self.add_nodes(self.num_nodes, self.extra_args)

    def run_test(self):
        self.start_nodes()

        for node in self.nodes[:2]:
            info = node.getnetworkinfo()
            assert_equal(int(info["localservices"], 16) & NODE_P2P_V2, NODE_P2P_V2)
            assert "P2P_V2" in info["localservicesnames"]

        info = self.nodes[2].getnetworkinfo()
        assert_equal(int(info["localservices"], 16) & NODE_P2P_V2, 0)
        assert "P2P_V2" not in info["localservicesnames"]

        assert_raises_rpc_error(
            -8, "Error: v2transport requested but not enabled (see -v2transport)",
            self.nodes[2].addnode,
            node=f"127.0.0.1:{p2p_port(1)}", command="add", v2transport=True)

        self.connect_nodes(1, 0)
        self.connect_nodes(2, 0, peer_advertises_v2=False)
        self.generate(self.nodes[0], 3, sync_fun=self.sync_all)
        v2_peers = self.nodes[1].getpeerinfo()
        assert_equal(len(v2_peers), 1)
        assert_equal(v2_peers[0]["transport_protocol_type"], "v2")
        assert v2_peers[0]["session_id"]
        v1_peers = self.nodes[2].getpeerinfo()
        assert_equal(len(v1_peers), 1)
        assert_equal(v1_peers[0]["transport_protocol_type"], "v1")
        assert_equal(v1_peers[0]["session_id"], "")
        for node in self.nodes[1:]:
            assert_equal(self.nodes[0].getbestblockhash(), node.getbestblockhash())


if __name__ == "__main__":
    V2TransportTest(__file__).main()
