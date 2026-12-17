#!/usr/bin/env python3
# Copyright (c) 2024 The FACT0RN developers
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Exercise the FACTOR interim DAA 40-of-42 voting threshold on regtest."""

from test_framework.blocktools import NORMAL_GBT_REQUEST_PARAMS, create_block
from test_framework.messages import msg_block
from test_framework.p2p import P2PInterface
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


PERIOD = 42
THRESHOLD = 40
VERSION_TOP_BITS = 0x20000000
INTERIM_DAA_VERSION = VERSION_TOP_BITS | (1 << 25)


class FactorInterimDAATest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True

    def run_test(self):
        node = self.nodes[0]
        peer = node.add_p2p_connection(P2PInterface())
        block_time = node.getblockheader(node.getbestblockhash())["time"]

        def deployment_state(expected, since):
            deployment = node.getdeploymentinfo()["deployments"]["interim_daa"]
            assert_equal(deployment["type"], "bip9")
            assert_equal(deployment["bip9"]["status"], expected)
            assert_equal(deployment["bip9"]["since"], since)
            assert_equal(deployment["active"], expected == "active")
            if expected in ("started", "locked_in"):
                assert_equal(deployment["bip9"]["bit"], 25)
            if expected == "started":
                statistics = deployment["bip9"]["statistics"]
                assert_equal(statistics["period"], PERIOD)
                assert_equal(statistics["threshold"], THRESHOLD)

            # The mining template independently exposes pending versus active
            # rules for the next block.
            template = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
            available = template["vbavailable"]
            rules = template["rules"]
            self.log.info(
                f"height={node.getblockcount()} interim_daa={expected} "
                f"available={available.get('interim_daa')} active={'interim_daa' in rules}"
            )
            assert "asert" not in rules
            if expected == "defined":
                assert "interim_daa" not in available
                assert "interim_daa" not in rules
            elif expected in ("started", "locked_in"):
                assert_equal(available.get("interim_daa"), 25)
                assert "interim_daa" not in rules
                assert template["version"] & (1 << 25)
            else:
                assert_equal(expected, "active")
                assert "interim_daa" not in available
                assert "interim_daa" in rules

        def mine(count, signal, spacing=30 * 60):
            nonlocal block_time
            version = INTERIM_DAA_VERSION if signal else VERSION_TOP_BITS
            for _ in range(count):
                block_time += spacing
                node.setmocktime(block_time)
                template = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
                block = create_block(tmpl=template, ntime=block_time, version=version)
                block.solve()
                expected_height = template["height"]
                peer.send_without_ping(msg_block(block))
                self.wait_until(lambda: node.getblockcount() == expected_height, timeout=30)
                assert_equal(node.getbestblockhash(), block.hash_hex)

        try:
            deployment_state("defined", 0)
            mine(PERIOD, False)
            deployment_state("started", PERIOD)

            self.log.info("39 of 42 signals must leave interim DAA in STARTED")
            mine(THRESHOLD - 1, True)
            mine(PERIOD - THRESHOLD + 1, False)
            deployment_state("started", PERIOD)
            assert_equal(node.getblockcount(), 2 * PERIOD)

            self.log.info("40 of 42 signals must lock in interim DAA")
            mine(THRESHOLD, True)
            mine(PERIOD - THRESHOLD, False)
            deployment_state("locked_in", 3 * PERIOD)
            assert_equal(node.getblockcount(), 3 * PERIOD)

            bits_before = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)["bits"]
            mine(PERIOD, False, spacing=1)
            deployment_state("active", 4 * PERIOD)
            assert_equal(node.getblockcount(), 4 * PERIOD)
            # FACTOR regtest keeps fixed difficulty after activation.
            assert_equal(node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)["bits"], bits_before)
        finally:
            node.setmocktime(0)


if __name__ == "__main__":
    FactorInterimDAATest(__file__).main()
