#!/usr/bin/env python3
# Copyright (c) 2019-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test FACTOR's existing mainnet, testnet, and regtest identities."""

from test_framework.test_framework import BitcoinTestFramework
from test_framework.test_node import ErrorMatch
from test_framework.util import assert_equal, initialize_datadir, p2p_port


MAIN_GENESIS = "79cb40f8075b0e3dc2bc468c5ce2a7acbe0afd36c6c3d3a134ea692edac7de49"
TEST_GENESIS = "38039464f800f026086985e81e6af3ceb35c2b93f042d79ab637d692eb002136"


class FactorNetworksTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 3
        self.uses_wallet = False
        self.extra_init = [{"chain": ""}, {"chain": "testnet3"}, {"chain": "regtest"}]
        self.extra_args = [["-prune=550"], ["-prune=550"], []]

    def setup_chain(self):
        self.log.info("Initializing separate FACTOR network directories")
        for i, chain in enumerate(("", "testnet3", "regtest")):
            initialize_datadir(self.options.tmpdir, i, chain, self.disable_autoconnect)

    def setup_network(self):
        self.setup_nodes()

    def run_test(self):
        main, test, regtest = self.nodes
        for node, chain in ((main, "main"), (test, "test"), (regtest, "regtest")):
            assert_equal(node.getblockchaininfo()["chain"], chain)
            assert_equal(node.getmininginfo()["chain"], chain)
            assert_equal(node.getblockcount(), 0)

        assert_equal(main.getblockhash(0), MAIN_GENESIS)
        # FACTOR testnet and regtest deliberately share their v22 genesis.
        assert_equal(test.getblockhash(0), TEST_GENESIS)
        assert_equal(regtest.getblockhash(0), TEST_GENESIS)

        # A shared genesis must not make testnet and regtest P2P compatible.
        for source, target in ((regtest, test), (regtest, main)):
            with target.assert_debug_log(["Header error: Wrong MessageStart"], timeout=10):
                source.addnode(f"127.0.0.1:{p2p_port(target.index)}", "onetry", v2transport=False)
            self.wait_until(lambda: source.getconnectioncount() == 0)
            assert_equal(target.getconnectioncount(), 0)

        self.generate(regtest, 1, sync_fun=self.no_op)
        assert_equal(regtest.getblockcount(), 1)
        assert_equal(main.getblockcount(), 0)
        assert_equal(test.getblockcount(), 0)

        # A stored valid tip is rejected only when it exceeds that network's
        # FACTOR v22 future-time allowance. This checks the startup validation
        # path on mainnet without requiring another mainnet factoring proof.
        for node, future_limit in ((main, 30), (test, 30), (regtest, 24 * 60 * 60)):
            tip_time = node.getblockchaininfo()["time"]
            height = node.getblockcount()
            base_args = self.extra_args[node.index]
            self.stop_node(node.index)
            node.assert_start_raises_init_error(
                extra_args=[*base_args, f"-mocktime={tip_time - future_limit - 1}"],
                expected_msg="The block database contains a block which appears to be from the future.",
                match=ErrorMatch.PARTIAL_REGEX,
            )
            self.start_node(node.index, extra_args=[*base_args, f"-mocktime={tip_time - future_limit}"])
            assert_equal(node.getblockcount(), height)


if __name__ == "__main__":
    FactorNetworksTest(__file__).main()
