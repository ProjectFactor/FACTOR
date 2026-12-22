#!/usr/bin/env python3
# Copyright (c) 2022-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Exercise an external miner's FACTOR template, proof, and submit path."""

from test_framework.blocktools import NORMAL_GBT_REQUEST_PARAMS, create_block
from test_framework.messages import CBlock, from_hex
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


class FactorExternalMinerTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True

    def run_test(self):
        node = self.nodes[0]
        for height in range(1, 4):
            self.log.info("Mine and submit FACTOR template at height %d", height)
            template = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
            assert_equal(template["height"], height)
            block = create_block(tmpl=template)
            assert_equal(block.nBits, int(template["bits"]))
            block.solve()
            assert block.is_valid()

            assert_equal(node.submitblock(block.serialize().hex()), None)
            assert_equal(node.getblockcount(), height)
            block_hash = node.getblockhash(height)
            accepted = from_hex(CBlock(), node.getblock(block_hash, 0))
            assert_equal(accepted.serialize(), block.serialize())
            assert accepted.is_valid()
            self.sync_blocks()
            assert_equal(self.nodes[1].getbestblockhash(), block_hash)


if __name__ == "__main__":
    FactorExternalMinerTest(__file__).main()
