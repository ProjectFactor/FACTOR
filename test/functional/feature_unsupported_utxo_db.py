#!/usr/bin/env python3
# Copyright (c) 2022-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Reject an unusable FACTOR chainstate and recover it from FACTOR block data.

The inherited test used Bitcoin v0.14.3 to create a legacy coins database.
That release predates FACTOR. The legacy-key detector is covered separately
by coins_db_rejects_legacy_key in the unit suite.
"""

import shutil

from test_framework.test_framework import BitcoinTestFramework
from test_framework.test_node import ErrorMatch
from test_framework.util import assert_equal


class UnsupportedUtxoDbTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 2

    def setup_network(self):
        self.add_nodes(self.num_nodes)

    def run_test(self):
        self.log.info("Build a FACTOR chainstate and block file")
        self.start_node(0)
        block = self.generate(self.nodes[0], 1, sync_fun=self.no_op)[-1]
        expected = self.nodes[0].gettxoutsetinfo()
        assert_equal(self.nodes[0].getbestblockhash(), block)
        self.stop_node(0)

        source = self.nodes[0]
        target = self.nodes[1]
        shutil.copytree(source.chain_path / "chainstate", target.chain_path / "chainstate")
        shutil.copytree(source.blocks_path, target.blocks_path)

        self.log.info("Reject the unusable FACTOR chainstate")
        (target.chain_path / "chainstate" / "CURRENT").write_text("MANIFEST-999999\n", encoding="ascii")
        target.assert_start_raises_init_error(expected_msg="Error opening coins database", match=ErrorMatch.PARTIAL_REGEX)

        self.log.info("Rebuild the FACTOR chainstate from its block file")
        self.start_node(1, extra_args=["-reindex-chainstate"])
        assert_equal(target.getbestblockhash(), block)
        rebuilt = target.gettxoutsetinfo()
        for field in ("height", "txouts", "transactions", "total_amount"):
            assert_equal(rebuilt[field], expected[field])


if __name__ == "__main__":
    UnsupportedUtxoDbTest(__file__).main()
