#!/usr/bin/env python3
# Copyright (c) 2026 The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test FACTOR v22 txindex data with the current index implementation."""

import os
import shutil
from pathlib import Path

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal
from test_framework.wallet import MiniWallet

class TxIndexTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 2
        self.extra_args = [["-txindex"], ["-txindex"]]

    def skip_test_if_missing_module(self):
        legacy = os.getenv("FACTOR_V22_BIN")
        if not legacy or not Path(legacy).is_file():
            raise SkipTest("Set FACTOR_V22_BIN to a built FACTOR v22 daemon")
        self.legacy_binary = Path(legacy).resolve()

    def setup_nodes(self):
        release_root = Path(self.options.tmpdir) / "previous_releases"
        legacy_dir = release_root / "v22.0" / "bin"
        legacy_dir.mkdir(parents=True)
        (legacy_dir / Path(self.binary_paths.bitcoind).name).symlink_to(self.legacy_binary)
        self.options.previous_releases_path = str(release_root)
        self.add_nodes(
            self.num_nodes,
            extra_args=self.extra_args,
            versions=[
                None,
                220000,
            ],
        )
        self.start_nodes()

    def setup_network(self):
        self.setup_nodes()

    def run_test(self):
        # Start the peer connection after v22 has enough work to answer
        # getheaders; both nodes initially consider genesis below minchainwork.
        self.generate(self.nodes[1], 3, sync_fun=self.no_op)
        self.connect_nodes(0, 1)
        self.sync_all()
        self.wallet = MiniWallet(self.nodes[0])
        self.generate(self.wallet, COINBASE_MATURITY + 2)
        self._test_txindex_compatibility()

    def _test_txindex_compatibility(self):
        node = self.nodes[0]
        legacy_node = self.nodes[1]
        tx1 = self.wallet.send_self_transfer(from_node=self.nodes[0])
        self.generate(self.nodes[0], 1)
        txId1 = tx1['txid']

        for n in self.nodes:
            self.wait_until(lambda: n.getindexinfo()['txindex']['synced'])

        self.log.info("Ensure that queries to the txindex are consistent between the different index versions")
        assert_equal(node.getrawtransaction(txId1), tx1['hex'])
        assert_equal(legacy_node.getrawtransaction(txId1), tx1['hex'])

        self.log.info("Exercise the new index running on a datadir with the old version")
        self.stop_nodes()
        self.cleanup_folder(node.chain_path)
        shutil.copytree(legacy_node.chain_path, node.chain_path)
        msg = "txindex contains entries in the legacy format"
        with node.assert_debug_log(expected_msgs=[msg]):
            self.start_node(0)
        self.wait_until(lambda: node.getindexinfo()['txindex']['synced'])
        assert_equal(node.getrawtransaction(txId1), tx1['hex'])

        self.log.info("Test that looking up a newly added transaction in a mixed-format db is possible")
        tx2 = self.wallet.send_self_transfer(from_node=self.nodes[0])
        self.generate(self.nodes[0], 1, sync_fun=self.no_op)
        txId2 = tx2['txid']
        self.wait_until(lambda: node.getindexinfo()['txindex']['synced'])
        assert_equal(node.getrawtransaction(txId1), tx1['hex'])
        assert_equal(node.getrawtransaction(txId2), tx2['hex'])


if __name__ == '__main__':
    TxIndexTest(__file__).main()
