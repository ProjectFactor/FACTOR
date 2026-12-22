#!/usr/bin/env python3
# Copyright (c) 2023-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Keep FACTOR wallet state intact when an unanchored UTXO snapshot is refused.

FACTOR has no AssumeUTXO activation anchors. Background-sync wallet behavior
needs a reviewed FACTOR anchor before it can be tested.
"""

from decimal import Decimal, ROUND_DOWN

from test_framework.blocktools import COINBASE_MATURITY
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error


class AssumeutxoWalletTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        node = self.nodes[0]
        node.createwallet("snapshot_wallet")
        wallet = node.get_wallet_rpc("snapshot_wallet")
        self.generatetoaddress(node, COINBASE_MATURITY + 2, wallet.getnewaddress())

        mature_balance = wallet.getbalance()
        assert mature_balance > 0
        payment = (mature_balance / 4).quantize(Decimal("0.00000001"), rounding=ROUND_DOWN)
        txid = wallet.sendtoaddress(wallet.getnewaddress(), payment)
        assert_equal(wallet.gettransaction(txid)["confirmations"], 0)
        wallet.backupwallet("wallet-before-snapshot.dat")

        tip = node.getbestblockhash()
        mempool = node.getrawmempool()
        balances = wallet.getbalances()
        txcount = wallet.getwalletinfo()["txcount"]
        utxos = wallet.listunspent(minconf=0)
        snapshot = node.dumptxoutset("wallet-utxo.dat", "latest")
        assert_equal(snapshot["base_hash"], tip)

        self.log.info("Refuse an unanchored FACTOR snapshot without changing wallet or mempool")
        assert_raises_rpc_error(
            -32603, "assumeutxo block hash in snapshot metadata not recognized",
            node.loadtxoutset, snapshot["path"])
        assert_equal(node.getbestblockhash(), tip)
        assert_equal(len(node.getchainstates()["chainstates"]), 1)
        assert not (node.chain_path / "chainstate_snapshot").exists()
        assert_equal(node.getrawmempool(), mempool)
        assert_equal(wallet.getbalances(), balances)
        assert_equal(wallet.getwalletinfo()["txcount"], txcount)
        assert_equal(wallet.listunspent(minconf=0), utxos)
        assert_equal(wallet.gettransaction(txid)["confirmations"], 0)

        self.log.info("Wallet transaction and backup remain usable after restart")
        self.restart_node(0)
        node.loadwallet("snapshot_wallet")
        wallet = node.get_wallet_rpc("snapshot_wallet")
        assert_equal(node.getbestblockhash(), tip)
        assert_equal(len(node.getchainstates()["chainstates"]), 1)
        assert_equal(wallet.gettransaction(txid)["confirmations"], 0)
        assert_equal(node.getrawmempool(), mempool)
        node.restorewallet("snapshot_wallet_restored", "wallet-before-snapshot.dat")
        restored = node.get_wallet_rpc("snapshot_wallet_restored")
        assert_equal(restored.gettransaction(txid)["confirmations"], 0)
        assert_equal(restored.getbalance(), wallet.getbalance())

        self.generate(node, 1)
        assert_equal(wallet.gettransaction(txid)["confirmations"], 1)
        assert_equal(restored.gettransaction(txid)["confirmations"], 1)


if __name__ == "__main__":
    AssumeutxoWalletTest(__file__).main()
