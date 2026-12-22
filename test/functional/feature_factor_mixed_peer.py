#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
"""Check v1 block and transaction interoperability between FACTOR v22 and v32."""

import os
from pathlib import Path

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal
from test_framework.wallet import MiniWallet


class FactorMixedPeerTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 2
        self.extra_args = [["-v2transport=0"], []]

    def skip_test_if_missing_module(self):
        legacy = os.getenv("FACTOR_V22_BIN")
        if not legacy or not Path(legacy).is_file():
            raise SkipTest("Set FACTOR_V22_BIN to a built FACTOR v22 daemon")
        self.legacy_binary = Path(legacy).resolve()

    def setup_network(self):
        # The framework uses version=220000 to omit flags unknown to the old
        # daemon. Stage a local symlink under its previous-release directory.
        release_root = Path(self.options.tmpdir) / "previous_releases"
        legacy_dir = release_root / "v22.0" / "bin"
        legacy_dir.mkdir(parents=True)
        (legacy_dir / Path(self.binary_paths.bitcoind).name).symlink_to(self.legacy_binary)
        self.options.previous_releases_path = str(release_root)
        self.add_nodes(self.num_nodes, self.extra_args, versions=[None, 220000])
        self.start_nodes()

    def run_test(self):
        modern, legacy = self.nodes
        self.log.info("Legacy-to-modern block relay")
        # Both daemons start below minimumchainwork. Let the v22 node leave
        # IBD before the initial getheaders exchange so it can answer it.
        self.generate(legacy, 3, sync_fun=self.no_op)
        self.connect_nodes(0, 1)
        self.sync_all()
        assert_equal(modern.getpeerinfo()[0]["transport_protocol_type"], "v1")

        self.log.info("Modern-to-legacy block and transaction relay")
        wallet = MiniWallet(modern)
        self.generate(wallet, COINBASE_MATURITY + 2, sync_fun=self.sync_all)
        tx = wallet.send_self_transfer(from_node=modern)
        self.wait_until(lambda: tx["txid"] in legacy.getrawmempool())
        blockhash = self.generate(legacy, 1, sync_fun=self.sync_all)[0]
        assert tx["txid"] in legacy.getblock(blockhash)["tx"]

        self.log.info("Modern node follows the longer legacy branch after reorg")
        self.disconnect_nodes(0, 1)
        self.generate(modern, 2, sync_fun=self.no_op)
        self.generate(legacy, 3, sync_fun=self.no_op)
        legacy_tip = legacy.getbestblockhash()
        self.connect_nodes(0, 1)
        self.sync_all()
        assert_equal(modern.getbestblockhash(), legacy_tip)
        assert_equal(modern.getpeerinfo()[0]["transport_protocol_type"], "v1")


if __name__ == "__main__":
    FactorMixedPeerTest(__file__).main()
