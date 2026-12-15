#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Migrate a FACTOR v22 legacy SQLite wallet to a v32 descriptor wallet.

Set FACTOR_V22_LEGACY_SQLITE_WALLET to a synthetic wallet.dat, or set
FACTOR_V22_WALLET to a v22 factorn-wallet binary that can create one.
No wallet file is stored in this repository. BDB migration needs a separate
FACTOR BDB fixture and old binary.
"""

import hashlib
import os
from pathlib import Path
import shutil
import sqlite3
import subprocess

from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal, assert_raises_rpc_error

WALLET_NAME = 'legacy_sqlite'
SQLITE_MAGIC = b'SQLite format 3\x00'


def wallet_rows_digest(path):
    """Hash logical SQLite wallet records, excluding mutable page metadata."""
    digest = hashlib.sha256()
    with sqlite3.connect(f'file:{path}?mode=ro', uri=True) as db:
        for key, value in db.execute('SELECT key, value FROM main ORDER BY key'):
            for field in (key, value):
                digest.update(len(field).to_bytes(8, 'little'))
                digest.update(field)
    return digest.digest()


class FactorLegacySQLiteMigrationTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True
        # The synthetic v22 wallet is FACTOR mainnet, with application ID
        # cafecafe. Keep it on the matching chain and disable peers.
        self.chain = ''
        self.extra_args = [['-connect=0']]
        self.wallet_names = []

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()
        if not (os.getenv('FACTOR_V22_LEGACY_SQLITE_WALLET') or os.getenv('FACTOR_V22_WALLET')):
            raise SkipTest('Set FACTOR_V22_LEGACY_SQLITE_WALLET or FACTOR_V22_WALLET for the FACTOR legacy SQLite fixture')

    def prepare_fixture(self):
        wallet_path = os.getenv('FACTOR_V22_LEGACY_SQLITE_WALLET')
        if wallet_path:
            source = Path(wallet_path)
        else:
            old_tool = Path(os.environ['FACTOR_V22_WALLET'])
            old_datadir = Path(self.options.tmpdir) / 'v22-wallet-tool'
            old_datadir.mkdir()
            subprocess.run(
                [str(old_tool), f'-datadir={old_datadir}', f'-wallet={WALLET_NAME}', 'create'],
                check=True, capture_output=True,
            )
            source = old_datadir / WALLET_NAME / 'wallet.dat'

        with source.open('rb') as wallet_file:
            assert_equal(wallet_file.read(16), SQLITE_MAGIC)
        return source

    def run_test(self):
        source = self.prepare_fixture()
        node = self.nodes[0]
        destination = node.wallets_path / WALLET_NAME / 'wallet.dat'
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
        original_rows = wallet_rows_digest(destination)

        assert WALLET_NAME in [row['name'] for row in node.listwalletdir()['wallets']]
        assert_raises_rpc_error(-4, 'legacy wallet', node.loadwallet, WALLET_NAME)

        result = node.migratewallet(wallet_name=WALLET_NAME)
        assert_equal(result['wallet_name'], WALLET_NAME)
        backup = Path(result['backup_path'])
        assert backup.is_file()
        assert_equal(wallet_rows_digest(backup), original_rows)
        assert_equal(destination.read_bytes()[:16], SQLITE_MAGIC)

        wallet = node.get_wallet_rpc(WALLET_NAME)
        info = wallet.getwalletinfo()
        assert_equal(info['descriptors'], True)
        assert_equal(info['format'], 'sqlite')
        assert_equal(info['private_keys_enabled'], True)

        address = wallet.getnewaddress('', 'legacy')
        assert_equal(wallet.getaddressinfo(address)['ismine'], True)
        message = 'FACTOR legacy SQLite migration'
        signature = wallet.signmessage(address, message)
        assert_equal(node.verifymessage(address, signature, message), True)
        assert_raises_rpc_error(-4, 'already a descriptor wallet', wallet.migratewallet)

        # The small isolated mainnet datadir emits a future block-size
        # estimate on stderr during startup.
        node.stderr.seek(0)
        node.stderr.truncate()
        self.restart_node(0)
        node.stderr.seek(0)
        node.stderr.truncate()
        if WALLET_NAME not in node.listwallets():
            node.loadwallet(WALLET_NAME)
        wallet = node.get_wallet_rpc(WALLET_NAME)
        assert_equal(wallet.getwalletinfo()['descriptors'], True)
        assert_equal(wallet.getaddressinfo(address)['ismine'], True)


if __name__ == '__main__':
    FactorLegacySQLiteMigrationTest(__file__).main()
