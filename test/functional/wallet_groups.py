#!/usr/bin/env python3
# Copyright (c) 2018-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test wallet group functionality."""

from decimal import Decimal

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework
from test_framework.messages import (
    tx_from_hex,
)
from test_framework.util import (
    assert_approx,
    assert_equal,
)


class WalletGroupTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 5
        # whitelist peers to speed up tx relay / mempool sync
        self.noban_tx_relay = True
        self.extra_args = [
            [],
            [],
            ["-avoidpartialspends"],
            ["-maxapsfee=0.00002719"],
            ["-maxapsfee=0.00002720"],
        ]

        self.fee_rate = 20  # apply feerate of 20 FACT base units/vB across all nodes

        self.rpc_timeout = 480

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        self.log.info("Setting up")
        # Mine some coins
        # Mature enough FACTOR rewards for the 10,000-output wallet fixture.
        self.generate(self.nodes[0], 2 * COINBASE_MATURITY + 2)

        # Get some addresses from the two nodes
        addr1 = [self.nodes[1].getnewaddress() for _ in range(3)]
        addr2 = [self.nodes[2].getnewaddress() for _ in range(3)]
        addrs = addr1 + addr2

        # Send 0.01 + 0.005 FACT to each address.
        [self.nodes[0].sendtoaddress(addr, 0.01, fee_rate=self.fee_rate) for addr in addrs]
        [self.nodes[0].sendtoaddress(addr, 0.005, fee_rate=self.fee_rate) for addr in addrs]

        self.generate(self.nodes[0], 1)

        # For each node, send 0.002 FACT back to 0;
        # - node[1] should pick one UTXO and leave the rest
        # - node[2] should pick one (0.01 + 0.005) UTXO group corresponding to a
        #   given address, and leave the rest
        self.log.info("Test sending transactions picks one UTXO group and leaves the rest")
        node1_utxos = {(u["txid"], u["vout"]): u["amount"] for u in self.nodes[1].listunspent()}
        txid1 = self.nodes[1].sendtoaddress(self.nodes[0].getnewaddress(), 0.002, fee_rate=self.fee_rate)
        tx1 = self.nodes[1].getrawtransaction(txid1, True)
        # txid1 should have 1 input and 2 outputs
        assert_equal(1, len(tx1["vin"]))
        assert_equal(2, len(tx1["vout"]))
        # One output is 0.002. Coin selection may choose a 0.005 or 0.01
        # input, so check the change against the input actually selected.
        v = [vout["value"] for vout in tx1["vout"]]
        v.sort()
        assert_approx(v[0], vexp=0.002, vspan=0.0001)
        selected_input = tx1["vin"][0]
        selected_value = node1_utxos[(selected_input["txid"], selected_input["vout"])]
        assert selected_value in (Decimal("0.005"), Decimal("0.01"))
        assert_approx(v[1], vexp=selected_value - Decimal("0.002"), vspan=0.0001)

        txid2 = self.nodes[2].sendtoaddress(self.nodes[0].getnewaddress(), 0.002, fee_rate=self.fee_rate)
        tx2 = self.nodes[2].getrawtransaction(txid2, True)
        # txid2 should have 2 inputs and 2 outputs
        assert_equal(2, len(tx2["vin"]))
        assert_equal(2, len(tx2["vout"]))
        # one output should be 0.002, the other should be ~0.013
        v = [vout["value"] for vout in tx2["vout"]]
        v.sort()
        assert_approx(v[0], vexp=0.002, vspan=0.0001)
        assert_approx(v[1], vexp=0.013, vspan=0.0001)

        self.log.info("Test avoiding partial spends if warranted, even if avoidpartialspends is disabled")
        self.sync_all()
        self.generate(self.nodes[0], 1)
        # Remove tx1's small change and the remaining singleton at the address
        # whose output tx1 spent. This leaves two complete 0.015 address
        # groups, so the grouped and ungrouped candidates can have equal fees.
        available = self.nodes[1].listunspent()
        change_utxo = next(u for u in available if u["txid"] == txid1)
        spent_address = self.nodes[1].gettransaction(tx1["vin"][0]["txid"])["details"][0]["address"]
        singleton_utxo = next(u for u in available if u["address"] == spent_address)
        self.nodes[1].sendall(recipients=[self.nodes[0].getnewaddress()], inputs=[change_utxo, singleton_utxo])
        self.generate(self.nodes[0], 1)
        # Nodes 1-2 now have confirmed UTXOs (letters denote destinations):
        # Node #1:      Node #2:
        # - B0 0.01      - D0 0.01
        # - B1 0.005     - D1 0.005
        # - C0 0.01      - E0 0.01
        # - C1 0.005     - E1 0.005
        #                - F  ~0.013
        assert_approx(self.nodes[1].getbalance(), vexp=0.03, vspan=0.0001)
        assert_approx(self.nodes[2].getbalance(), vexp=0.043, vspan=0.0001)
        # Sending 0.014 FACT should pick one 0.01 + one more. For node #1,
        # this could be B0 + C1 or C0 + B1. Ensure it is B0 + B1 or C0 + C1,
        # because this avoids partial spends at the same transaction fee.
        txid3 = self.nodes[1].sendtoaddress(self.nodes[0].getnewaddress(), 0.014, fee_rate=self.fee_rate)
        tx3 = self.nodes[1].getrawtransaction(txid3, True)
        # tx3 should have 2 inputs and 2 outputs
        assert_equal(2, len(tx3["vin"]))
        assert_equal(2, len(tx3["vout"]))
        # the accumulated value should be 1.5, so the outputs should be
        # ~0.001 and 0.014 and should come from the same destination
        values = [vout["value"] for vout in tx3["vout"]]
        values.sort()
        assert_approx(values[0], vexp=0.001, vspan=0.0001)
        assert_approx(values[1], vexp=0.014, vspan=0.0001)

        input_txids = [vin["txid"] for vin in tx3["vin"]]
        input_addrs = [self.nodes[1].gettransaction(txid)['details'][0]['address'] for txid in input_txids]
        assert_equal(input_addrs[0], input_addrs[1])
        # Node 2 enforces avoidpartialspends so needs no checking here

        tx4_ungrouped_fee = 2820
        tx4_grouped_fee = 4160
        tx5_6_ungrouped_fee = 5520
        tx5_6_grouped_fee = 8240

        self.log.info("Test wallet option maxapsfee")
        addr_aps = self.nodes[3].getnewaddress()
        self.nodes[0].sendtoaddress(addr_aps, 0.01, fee_rate=self.fee_rate)
        self.nodes[0].sendtoaddress(addr_aps, 0.01, fee_rate=self.fee_rate)
        self.generate(self.nodes[0], 1)
        with self.nodes[3].assert_debug_log([f'Fee non-grouped = {tx4_ungrouped_fee}, grouped = {tx4_grouped_fee}, using grouped']):
            txid4 = self.nodes[3].sendtoaddress(self.nodes[0].getnewaddress(), 0.001, fee_rate=self.fee_rate)
        tx4 = self.nodes[3].getrawtransaction(txid4, True)
        # tx4 should have 2 inputs and 2 outputs although one output would
        # have been enough and the transaction caused higher fees
        assert_equal(2, len(tx4["vin"]))
        assert_equal(2, len(tx4["vout"]))

        # Clear this wallet's change so the following two wallets compare the
        # same five-output group at the one-base-unit maxapsfee boundary.
        self.sync_mempools()
        self.generate(self.nodes[0], 1)
        self.nodes[3].sendall(recipients=[self.nodes[0].getnewaddress()])
        self.sync_mempools()
        self.generate(self.nodes[0], 1)
        assert_equal(self.nodes[3].getbalance(), 0)

        addr_aps2 = self.nodes[3].getnewaddress()
        [self.nodes[0].sendtoaddress(addr_aps2, 0.01, fee_rate=self.fee_rate) for _ in range(5)]
        self.generate(self.nodes[0], 1)
        with self.nodes[3].assert_debug_log([f'Fee non-grouped = {tx5_6_ungrouped_fee}, grouped = {tx5_6_grouped_fee}, using non-grouped']):
            txid5 = self.nodes[3].sendtoaddress(self.nodes[0].getnewaddress(), 0.025, fee_rate=self.fee_rate)
        tx5 = self.nodes[3].getrawtransaction(txid5, True)
        # tx5 should have 3 inputs (0.01 each) and 2 outputs
        assert_equal(3, len(tx5["vin"]))
        assert_equal(2, len(tx5["vout"]))

        # Test wallet option maxapsfee with node 4, which sets maxapsfee
        # one base unit higher, crossing the threshold from non-grouped to grouped.
        self.log.info("Test wallet option maxapsfee threshold from non-grouped to grouped")
        addr_aps3 = self.nodes[4].getnewaddress()
        [self.nodes[0].sendtoaddress(addr_aps3, 0.01, fee_rate=self.fee_rate) for _ in range(5)]
        self.generate(self.nodes[0], 1)
        with self.nodes[4].assert_debug_log([f'Fee non-grouped = {tx5_6_ungrouped_fee}, grouped = {tx5_6_grouped_fee}, using grouped']):
            txid6 = self.nodes[4].sendtoaddress(self.nodes[0].getnewaddress(), 0.025, fee_rate=self.fee_rate)
        tx6 = self.nodes[4].getrawtransaction(txid6, True)
        # tx6 should have 5 inputs and 2 outputs
        assert_equal(5, len(tx6["vin"]))
        assert_equal(2, len(tx6["vout"]))

        # Empty out node2's wallet
        self.nodes[2].sendall(recipients=[self.nodes[0].getnewaddress()])
        self.sync_all()
        self.generate(self.nodes[0], 1)

        self.log.info("Fill a wallet with 10,000 outputs corresponding to the same scriptPubKey")
        for _ in range(5):
            raw_tx = self.nodes[0].createrawtransaction([{"txid":"0"*64, "vout":0}], [{addr2[0]: 0.0005}])
            tx = tx_from_hex(raw_tx)
            tx.vin = []
            tx.vout = [tx.vout[0]] * 2000
            funded_tx = self.nodes[0].fundrawtransaction(tx.serialize().hex(), options={'fee_rate': self.fee_rate})
            signed_tx = self.nodes[0].signrawtransactionwithwallet(funded_tx['hex'])
            self.nodes[0].sendrawtransaction(signed_tx['hex'])
            self.generate(self.nodes[0], 1)

        # Check that we can create a transaction that only requires ~100 of our
        # utxos, without pulling in all outputs and creating a transaction that
        # is way too big.
        self.log.info("Test creating txn that only requires ~100 of our UTXOs without pulling in all outputs")
        assert self.nodes[2].sendtoaddress(address=addr2[0], amount=0.05, fee_rate=self.fee_rate)


if __name__ == '__main__':
    WalletGroupTest(__file__).main()
