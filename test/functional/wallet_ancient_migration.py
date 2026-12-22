#!/usr/bin/env python3
# Copyright (c) 2026-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Migrate the earliest available FACTOR BDB wallet lineage to descriptors.

FACTOR descends from Bitcoin Core v22, so Bitcoin v0.14 wallet fixtures do not
represent FACTOR history. Set FACTOR_V22_BIN to a wallet-enabled FACTOR v22 node.
"""

from decimal import Decimal
import os
from pathlib import Path
import shutil
import struct

from test_framework.address import key_to_p2pkh
from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal, assert_is_hash_string, assert_raises_rpc_error
from test_framework.wallet_util import generate_keypair


BTREE_MAGIC = 0x053162
PASSPHRASE = "test_passphrase"


def stable_transactions(txs):
    """Compare the identity, amount and confirmation fields common to both RPCs."""
    return sorted((tx["txid"], tx["amount"], tx["category"], tx["confirmations"])
                  for tx in txs)


class WalletAncientMigrationTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 2
        self.supports_cli = False

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()
        self.v22_bin = os.getenv("FACTOR_V22_BIN")
        if not self.v22_bin or not os.access(self.v22_bin, os.X_OK):
            raise SkipTest("FACTOR_V22_BIN must name a wallet-enabled FACTOR v22 daemon")

    def setup_nodes(self):
        self.add_nodes(2, versions=[None, 220000])
        old = self.nodes[1]
        old.args[0] = self.v22_bin
        old.replace_in_config([
            ("rpcdoccheck=1\n", ""),
            ("prevoutfetchthreads=1\n", ""),
        ])
        self.start_nodes()
        self.init_wallet(node=0)

    def test_wallet(self, name, *, hd, encrypted):
        self.log.info("Test FACTOR v22 %s%s BDB wallet migration",
                      "HD" if hd else "imported-key", " encrypted" if encrypted else "")
        self.old.createwallet(wallet_name=name, descriptors=False, blank=not hd)
        old_wallet = self.old.get_wallet_rpc(name)
        if hd:
            address = old_wallet.getnewaddress()
            assert "hdseedid" in old_wallet.getwalletinfo()
        else:
            private_key, public_key = generate_keypair(wif=True)
            old_wallet.importprivkey(privkey=private_key, label="standalone", rescan=False)
            address = key_to_p2pkh(public_key)
            assert "hdseedid" not in old_wallet.getwalletinfo()

        old_info = old_wallet.getwalletinfo()
        assert_equal((old_info["format"], old_info["descriptors"]), ("bdb", False))
        assert_equal(old_wallet.getaddressinfo(address)["ismine"], True)

        self.new_wallet.sendtoaddress(address, Decimal("1"))
        self.generate(self.new, 1)
        assert_equal(old_wallet.getbalance(), Decimal("1"))
        destination = self.new_wallet.getnewaddress()
        if hd:
            sent_txid = old_wallet.sendtoaddress(destination, Decimal("0.1"))
        else:
            # An imported-key wallet has no keypool for automatic change.
            sent_txid = old_wallet.send(outputs=[{destination: Decimal("0.1")}],
                                       options={"change_address": address})["txid"]
        self.new.sendrawtransaction(old_wallet.gettransaction(sent_txid)["hex"])
        self.generate(self.new, 1)
        assert_equal(old_wallet.gettransaction(sent_txid)["confirmations"], 1)
        old_balance = old_wallet.getbalance()
        old_txs = stable_transactions(old_wallet.listtransactions("*", 100))
        old_txcount = old_wallet.getwalletinfo()["txcount"]

        if encrypted:
            old_wallet.encryptwallet(PASSPHRASE)
            assert_equal(old_wallet.getwalletinfo()["unlocked_until"], 0)
        old_wallet.unloadwallet()

        shutil.copytree(self.old.wallets_path / name, self.new.wallets_path / name)
        if encrypted:
            assert_raises_rpc_error(-4, "Wallet decryption failed", self.new.migratewallet, name)
            result = self.new.migratewallet(name, passphrase=PASSPHRASE)
        else:
            result = self.new.migratewallet(name)

        backup = Path(result["backup_path"])
        assert backup.is_file()
        assert_equal(struct.unpack("<I", backup.read_bytes()[12:16])[0], BTREE_MAGIC)
        assert_equal(result["wallet_name"], name)
        assert "watchonly_name" not in result
        assert "solvables_name" not in result

        migrated = self.new.get_wallet_rpc(name)
        info = migrated.getwalletinfo()
        assert_equal((info["format"], info["descriptors"]), ("sqlite", True))
        assert_equal(info["txcount"], old_txcount)
        assert_equal(migrated.getbalance(), old_balance)
        assert_equal(stable_transactions(migrated.listtransactions("*", 100)), old_txs)
        assert_equal(migrated.getaddressinfo(address)["ismine"], True)
        assert_equal(migrated.gettransaction(sent_txid)["confirmations"], 1)

        if encrypted:
            assert_equal(info["unlocked_until"], 0)
            assert_raises_rpc_error(-13, "Please enter the wallet passphrase",
                                    migrated.sendtoaddress, self.new_wallet.getnewaddress(), Decimal("0.1"))
            migrated.walletpassphrase(PASSPHRASE, 60)
        txid = migrated.sendtoaddress(self.new_wallet.getnewaddress(), Decimal("0.1"))
        assert_is_hash_string(txid)

    def run_test(self):
        self.new, self.old = self.nodes
        self.new_wallet = self.new.get_wallet_rpc(self.default_wallet_name)
        # FACTOR's v22 subsidy is far smaller than Bitcoin's historical one.
        self.generate(self.new, 200)
        self.test_wallet("imported_key", hd=False, encrypted=False)
        self.test_wallet("imported_key_encrypted", hd=False, encrypted=True)
        self.test_wallet("hd", hd=True, encrypted=False)
        self.test_wallet("hd_encrypted", hd=True, encrypted=True)


if __name__ == '__main__':
    WalletAncientMigrationTest(__file__).main()
