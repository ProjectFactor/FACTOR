#!/usr/bin/env python3
# Copyright (c) 2021-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test DNS seed option handling on FACTOR's seedless regtest network."""

from test_framework.netutil import UNREACHABLE_PROXY_ARG
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


class P2PDNSSeeds(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1
        self.extra_args = [["-dnsseed=1", UNREACHABLE_PROXY_ARG]]

    def run_test(self):
        node = self.nodes[0]
        fakeaddr = "fakenodeaddr.fakedomain.invalid."

        # Regtest has no configured DNS seeds. Check the argument interactions
        # without making queries to public FACTOR mainnet seeds.
        node.stop_node()
        with node.assert_debug_log(expected_msgs=["DNS seeding disabled"]):
            self.start_node(0, extra_args=[f"-connect={fakeaddr}", UNREACHABLE_PROXY_ARG])

        with node.assert_debug_log(
            expected_msgs=["0 addresses found from DNS seeds"],
            unexpected_msgs=["Loading addresses from DNS seed"]):
            self.restart_node(0, extra_args=[
                f"-connect={fakeaddr}", "-dnsseed=1", UNREACHABLE_PROXY_ARG])
        assert_equal(node.getnodeaddresses(0), [])

        node.stop_node()
        node.assert_start_raises_init_error(
            expected_msg="Error: Cannot set -forcednsseed to true when setting -dnsseed to false.",
            extra_args=["-forcednsseed=1", "-dnsseed=0"],
        )
        node.assert_start_raises_init_error(
            expected_msg="Error: Cannot set -forcednsseed to true when setting -dnsseed to false.",
            extra_args=["-forcednsseed=1", f"-connect={fakeaddr}"],
        )

        with node.assert_debug_log(
            expected_msgs=["0 addresses found from DNS seeds"],
            unexpected_msgs=["Loading addresses from DNS seed"]):
            self.start_node(0, extra_args=[
                "-forcednsseed=1", "-dnsseed=1", UNREACHABLE_PROXY_ARG])
        assert_equal(node.getnodeaddresses(0), [])


if __name__ == "__main__":
    P2PDNSSeeds(__file__).main()
