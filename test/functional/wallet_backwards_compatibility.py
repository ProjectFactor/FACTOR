#!/usr/bin/env python3
# Copyright (c) 2018-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Check wallet compatibility between FACTOR v22 and the current node.

Set FACTOR_V22_BIN to a wallet-enabled FACTOR v22 daemon. Bitcoin release
binaries cannot open FACTOR chain data or stand in for FACTOR wallet history.
"""

import os
from pathlib import Path
import shutil
import struct

from test_framework.authproxy import JSONRPCException
from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal, assert_raises_rpc_error


BTREE_MAGIC = 0x053162


class BackwardsCompatibilityTest(BitcoinTestFramework):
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

    def copy_wallet(self, source, target, name, target_name=None):
        source.unloadwallet(name)
        shutil.copytree(source.wallets_path / name, target.wallets_path / (target_name or name))

    def test_legacy_upgrade_and_backup(self):
        self.log.info("Test v22 BDB load rejection, migration, and backup recovery")
        self.old.createwallet(wallet_name="legacy_v22", descriptors=False)
        old_wallet = self.old.get_wallet_rpc("legacy_v22")
        address = old_wallet.getnewaddress("legacy label")
        txid = self.new_wallet.sendtoaddress(address, 1)
        self.generate(self.new, 1)
        assert_equal(old_wallet.getbalance(), 1)
        assert_equal(old_wallet.getwalletinfo()["format"], "bdb")

        self.copy_wallet(self.old, self.new, "legacy_v22")
        assert_raises_rpc_error(-18, "Legacy wallet", self.new.loadwallet, "legacy_v22")

        result = self.new.migratewallet("legacy_v22")
        assert_equal(result["wallet_name"], "legacy_v22")
        backup = Path(result["backup_path"])
        assert backup.is_file()
        assert_equal(struct.unpack("<I", backup.read_bytes()[12:16])[0], BTREE_MAGIC)

        migrated = self.new.get_wallet_rpc("legacy_v22")
        info = migrated.getwalletinfo()
        assert_equal((info["format"], info["descriptors"]), ("sqlite", True))
        assert_equal(migrated.getbalance(), 1)
        assert_equal(migrated.getaddressinfo(address)["ismine"], True)
        assert_equal(migrated.gettransaction(txid)["confirmations"], 1)

        # v22 predates restorewallet. Load a copy of the migration backup.
        restored_dir = self.old.wallets_path / "legacy_backup_v22"
        restored_dir.mkdir()
        shutil.copyfile(backup, restored_dir / "wallet.dat")
        self.old.loadwallet("legacy_backup_v22")
        restored = self.old.get_wallet_rpc("legacy_backup_v22")
        assert_equal(restored.getbalance(), 1)
        assert_equal(restored.getaddressinfo(address)["ismine"], True)
        restored.unloadwallet()

    def test_v22_descriptor_upgrade(self):
        self.log.info("Test direct loading of a v22 descriptor SQLite wallet")
        self.old.createwallet(wallet_name="descriptor_v22", descriptors=True)
        old_wallet = self.old.get_wallet_rpc("descriptor_v22")
        address = old_wallet.getnewaddress()
        assert_equal(old_wallet.getaddressinfo(address)["hdkeypath"], "m/84'/1'/0'/0/0")
        txid = self.new_wallet.sendtoaddress(address, 0.5)
        self.generate(self.new, 1)
        assert_equal(old_wallet.getbalance(), 0.5)
        assert_equal(old_wallet.getwalletinfo()["format"], "sqlite")

        self.copy_wallet(self.old, self.new, "descriptor_v22")
        self.new.loadwallet("descriptor_v22")
        upgraded = self.new.get_wallet_rpc("descriptor_v22")
        info = upgraded.getwalletinfo()
        assert_equal((info["format"], info["descriptors"]), ("sqlite", True))
        assert_equal(upgraded.getbalance(), 0.5)
        address_info = upgraded.getaddressinfo(address)
        assert_equal(address_info["ismine"], True)
        assert_equal(address_info["hdkeypath"], "m/84h/1h/0h/0/0")
        next_address = upgraded.getnewaddress()
        next_address_info = upgraded.getaddressinfo(next_address)
        assert_equal(next_address_info["ismine"], True)
        assert_equal(next_address_info["hdkeypath"], "m/84h/1h/0h/0/1")
        assert_equal(upgraded.gettransaction(txid)["confirmations"], 1)
        upgraded.unloadwallet()

        # A current node may add records the old release cannot parse. In
        # either case, keep the original v22 wallet available for rollback.
        shutil.copytree(self.new.wallets_path / "descriptor_v22",
                        self.old.wallets_path / "descriptor_roundtrip")
        try:
            self.old.loadwallet("descriptor_roundtrip")
        except JSONRPCException as e:
            assert_equal(e.error["code"], -4)
        else:
            roundtrip = self.old.get_wallet_rpc("descriptor_roundtrip")
            assert_equal(roundtrip.getbalance(), 0.5)
            assert_equal(roundtrip.getaddressinfo(address)["ismine"], True)
            roundtrip.unloadwallet()
        self.old.loadwallet("descriptor_v22")
        assert_equal(self.old.get_wallet_rpc("descriptor_v22").getbalance(), 0.5)

    def test_v32_wallet_on_v22(self):
        self.log.info("Test old-node handling of a v32 descriptor wallet")
        self.new.createwallet(wallet_name="modern_v32")
        wallet = self.new.get_wallet_rpc("modern_v32")
        address = wallet.getnewaddress(address_type="bech32m")
        assert_equal(wallet.getaddressinfo(address)["ismine"], True)
        self.copy_wallet(self.new, self.old, "modern_v32")

        try:
            self.old.loadwallet("modern_v32")
        except JSONRPCException as e:
            assert_equal(e.error["code"], -4)
            assert "modern_v32" not in self.old.listwallets()
        else:
            old_wallet = self.old.get_wallet_rpc("modern_v32")
            assert_equal(old_wallet.getaddressinfo(address)["ismine"], True)
            old_wallet.unloadwallet()

    def run_test(self):
        self.new, self.old = self.nodes
        self.new_wallet = self.new.get_wallet_rpc(self.default_wallet_name)
        # FACTOR coinbase rewards are far smaller than Bitcoin's.
        self.generate(self.new, 200)
        self.test_legacy_upgrade_and_backup()
        self.test_v22_descriptor_upgrade()
        self.test_v32_wallet_on_v22()


if __name__ == '__main__':
    BackwardsCompatibilityTest(__file__).main()
