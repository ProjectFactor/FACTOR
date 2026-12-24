#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""An invalid block must not leave a claim-eligible Deadpool announcement."""

from sympy import randprime

from test_framework.blocktools import NORMAL_GBT_REQUEST_PARAMS, add_witness_commitment, create_block
from test_framework.messages import COIN, tx_from_hex
from test_framework.script import OP_RETURN
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error


class DeadpoolInvalidBlockTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1
        self.rpc_timeout = 60
        self.uses_wallet = True

    def fund_sign(self, raw_hex):
        node = self.nodes[0]
        funded = node.fundrawtransaction(raw_hex, {"fee_rate": 10})
        signed = node.signrawtransactionwithwallet(funded["hex"])
        assert_equal(signed["complete"], True)
        return signed["hex"]

    def run_test(self):
        node = self.nodes[0]
        for _ in range(4):
            self.generate(node, 32)

        p = randprime(1 << 83, 1 << 84)
        q = randprime(1 << 83, 1 << 84)
        n = p * q
        deadpoolid = node.getdeadpoolid(str(n))
        claim_address = node.getnewaddress()

        entry_hex = self.fund_sign(node.createdeadpoolentry(0.1, str(n)))
        node.sendrawtransaction(entry_hex, 0)
        self.generate(node, 1)

        # A bare announcement is invalid from the first ACTIVE block, even
        # when its funding signatures and burn amount are otherwise valid.
        funded = node.fundrawtransaction(node.announcedeadpoolclaim(0.01, claim_address, str(n), str(p)),
                                         {"fee_rate": 10})
        bare = tx_from_hex(funded["hex"])
        metadata = [i for i, output in enumerate(bare.vout)
                    if output.scriptPubKey and output.scriptPubKey[0] == OP_RETURN]
        assert_equal(len(metadata), 1)
        bare.vout.pop(metadata[0])
        signed = node.signrawtransactionwithwallet(bare.serialize().hex())
        assert_equal(signed["complete"], True)
        bare_hex = signed["hex"]
        template = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
        bare_block = create_block(tmpl=template, txlist=[tx_from_hex(bare_hex)])
        add_witness_commitment(bare_block)
        bare_block.solve()
        assert_equal(node.submitblock(bare_block.serialize().hex()), "bad-deadpool-announcement-format")
        assert_equal(node.getbestblockhash(), template["previousblockhash"])
        assert_equal(node.getdeadpoolentry(deadpoolid)["announcements"], [])

        # Keep this transaction out of the mempool and the active chain. It
        # appears only in the rejected block below.
        announce_hex = self.fund_sign(node.announcedeadpoolclaim(0.01, claim_address, str(n), str(p)))
        assert_equal(node.getrawmempool(), [])
        template = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
        block = create_block(tmpl=template, txlist=[tx_from_hex(announce_hex)])
        block.vtx[0].vout[0].nValue = template["coinbasevalue"] + COIN
        add_witness_commitment(block)
        block.solve()
        assert_equal(node.submitblock(block.serialize().hex()), "bad-cb-amount")
        assert_equal(node.getbestblockhash(), template["previousblockhash"])
        assert_equal(node.getdeadpoolentry(deadpoolid)["announcements"], [])

        self.generate(node, 5)  # Regtest announcement maturity.
        assert_raises_rpc_error(-1, "fee-committed announcement", node.claimdeadpoolid,
                                deadpoolid, claim_address, str(p))


if __name__ == "__main__":
    DeadpoolInvalidBlockTest(__file__).main()
