#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Check Deadpool discovery-index state across claim and announcement reorgs."""

from sympy import randprime

from test_framework.script import bn2vch
from test_framework.messages import sha256
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error


class DeadpoolReorgTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1
        self.rpc_timeout = 60
        self.uses_wallet = True

    def assert_record(self, deadpoolid, *, announcements, claimed):
        record = self.nodes[0].getdeadpoolentry(deadpoolid)
        assert_equal(len(record["entries"]), 1)
        assert_equal(len(record["announcements"]), announcements)
        assert_equal(record["entries"][0]["claimed"], claimed)
        rows = [row for row in self.nodes[0].listdeadpoolentries(1000, 1000, True)
                if row["deadpoolid"] == deadpoolid]
        assert_equal(len(rows), 1)
        assert_equal(rows[0]["entries"], 1)
        assert_equal(rows[0]["announcements"], announcements)
        visible = [row for row in self.nodes[0].listdeadpoolentries()
                   if row["deadpoolid"] == deadpoolid]
        assert_equal(len(visible), 0 if claimed else 1)
        return record

    def assert_absent(self, deadpoolid):
        node = self.nodes[0]
        assert_raises_rpc_error(-1, "No entries found.", node.getdeadpoolentry, deadpoolid)
        rows = [row for row in node.listdeadpoolentries(1000, 1000, True)
                if row["deadpoolid"] == deadpoolid]
        assert_equal(rows, [])

    def wait_for_record(self, deadpoolid, *, announcements, claimed):
        def matches():
            try:
                record = self.nodes[0].getdeadpoolentry(deadpoolid)
                return (len(record["entries"]) == 1
                        and len(record["announcements"]) == announcements
                        and record["entries"][0]["claimed"] == claimed)
            except Exception:
                return False

        try:
            self.wait_until(matches, timeout=30)
        except AssertionError:
            record = self.nodes[0].getdeadpoolentry(deadpoolid)
            self.log.error(
                "Deadpool index mismatch at active tip %s height %s: claimed=%s claim_height=%s announcements=%s",
                self.nodes[0].getbestblockhash(),
                self.nodes[0].getblockcount(),
                record["entries"][0]["claimed"],
                record["entries"][0].get("claim_height"),
                len(record["announcements"]),
            )
            raise
        return self.assert_record(deadpoolid, announcements=announcements, claimed=claimed)

    def fund_sign_send(self, raw_hex):
        node = self.nodes[0]
        funded = node.fundrawtransaction(raw_hex, {"fee_rate": 10})
        signed = node.signrawtransactionwithwallet(funded["hex"])
        assert_equal(signed["complete"], True)
        return node.sendrawtransaction(signed["hex"], 0, maxburnamount="0.01")

    def crash_and_restart(self):
        node = self.nodes[0]
        # Persist the block index and UTXO tip first. An unflushed tip can be
        # lost after SIGKILL, leaving no active block to recover the index from.
        tip = node.getbestblockhash()
        assert_equal(node.gettxoutsetinfo("none")["bestblock"], tip)
        node.kill_process()
        self.start_node(0)
        assert_equal(node.getbestblockhash(), tip)

    def run_test(self):
        node = self.nodes[0]
        for _ in range(4):
            self.generate(node, 32)

        p = randprime(1 << 83, 1 << 84)
        q = randprime(1 << 83, 1 << 84)
        n = p * q
        deadpoolid = sha256(bn2vch(n))[::-1].hex()

        entry_txid = self.fund_sign_send(node.createdeadpoolentry(0.1, str(n)))
        entry_block = self.generate(node, 1)[0]
        record = self.wait_for_record(deadpoolid, announcements=0, claimed=False)
        assert_equal(record["entries"][0]["txid"], entry_txid)

        claim_address = node.getnewaddress()
        announce_txid = self.fund_sign_send(node.announcedeadpoolclaim(0.01, claim_address, str(n), str(p)))
        announce_block = self.generate(node, 1)[0]
        record = self.wait_for_record(deadpoolid, announcements=1, claimed=False)
        assert_equal(record["announcements"][0]["txid"], announce_txid)
        fee_fields = {key: record["announcements"][0][key]
                      for key in ("fee_committed", "claim_fee", "fee_commitment")}
        assert_equal(fee_fields["fee_committed"], True)

        self.log.info("Crash after the announcement block and recover its index")
        self.crash_and_restart()
        recovered = self.wait_for_record(deadpoolid, announcements=1, claimed=False)
        assert_equal({key: recovered["announcements"][0][key] for key in fee_fields}, fee_fields)

        self.generate(node, 5)  # Regtest announcement maturity.
        # Empty blocks advance the locator beyond the last index completion
        # marker. Startup must rewind to that marker and replay this gap.
        self.restart_node(0)
        self.wait_for_record(deadpoolid, announcements=1, claimed=False)
        claim_hex = node.claimdeadpoolid(deadpoolid, claim_address, str(p))["hex"]
        claim_txid = node.sendrawtransaction(claim_hex, 0)
        claim_block = self.generate(node, 1)[0]
        record = self.wait_for_record(deadpoolid, announcements=1, claimed=True)
        assert_equal(record["entries"][0]["claim_txid"], claim_txid)

        self.log.info("Crash after the claim block and recover its index")
        self.crash_and_restart()
        self.wait_for_record(deadpoolid, announcements=1, claimed=True)

        self.log.info("Disconnect and restore the claim block")
        node.invalidateblock(claim_block)
        self.assert_record(deadpoolid, announcements=1, claimed=False)
        assert_equal(node.getbestblockhash(), node.getblockheader(claim_block)["previousblockhash"])
        assert claim_txid in node.getrawmempool()
        self.restart_node(0)
        self.wait_for_record(deadpoolid, announcements=1, claimed=False)
        node.reconsiderblock(claim_block)
        record = self.assert_record(deadpoolid, announcements=1, claimed=True)
        assert_equal(record["entries"][0]["claim_txid"], claim_txid)

        self.log.info("Disconnect the announcement and its descendants")
        node.invalidateblock(announce_block)
        self.assert_record(deadpoolid, announcements=0, claimed=False)
        assert_equal(node.getbestblockhash(), entry_block)
        assert claim_txid not in node.getrawmempool()
        self.restart_node(0)
        self.wait_for_record(deadpoolid, announcements=0, claimed=False)
        assert_raises_rpc_error(-26, "deadpool-claim-no-fee-announce", node.sendrawtransaction, claim_hex, 0)

        self.log.info("Restore the announcement and claim chain")
        node.reconsiderblock(announce_block)
        record = self.assert_record(deadpoolid, announcements=1, claimed=True)
        assert_equal(node.getbestblockhash(), claim_block)
        assert_equal(record["entries"][0]["claim_txid"], claim_txid)
        assert_equal({key: record["announcements"][0][key] for key in fee_fields}, fee_fields)

        self.log.info("Disconnect and restore the entry and its descendants")
        node.invalidateblock(entry_block)
        self.assert_absent(deadpoolid)
        self.restart_node(0)
        self.assert_absent(deadpoolid)
        node.reconsiderblock(entry_block)
        record = self.assert_record(deadpoolid, announcements=1, claimed=True)
        assert_equal(node.getbestblockhash(), claim_block)
        assert_equal(record["entries"][0]["txid"], entry_txid)
        assert_equal(record["entries"][0]["claim_txid"], claim_txid)


if __name__ == "__main__":
    DeadpoolReorgTest(__file__).main()
