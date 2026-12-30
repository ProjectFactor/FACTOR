#!/usr/bin/env python3
# Copyright (c) 2020-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error

class WalletCrossChain(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 3
        self.setup_clean_chain = True

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def setup_network(self):
        self.add_nodes(self.num_nodes)

        # FACTOR mainnet has a different genesis from regtest.
        self.nodes[1].chain = ''
        # Disable network sync and prevent disk space warning on low resource CI
        self.nodes[1].extra_args = ['-maxconnections=0', '-prune=550']
        self.nodes[1].replace_in_config([('regtest=1\n', ''), ('[regtest]\n', '')])

        # FACTOR testnet uses the existing testnet3 chain identity.
        self.nodes[2].chain = 'testnet3'
        self.nodes[2].extra_args = ['-maxconnections=0', '-prune=550']
        self.nodes[2].replace_in_config([('regtest=', 'testnet='), ('[regtest]', '[test]')])
        self.start_nodes()

    def check_factor_descriptors(self, node, wallet_name, coin_type, hrp, legacy_prefix, p2sh_prefix):
        wallet = node.get_wallet_rpc(str(wallet_name))
        assert_equal(wallet.getwalletinfo()['descriptors'], True)
        addresses = []
        for address_type, purpose in [('legacy', 44), ('p2sh-segwit', 49), ('bech32', 84), ('bech32m', 86)]:
            for internal in (False, True):
                address = wallet.getrawchangeaddress(address_type) if internal else wallet.getnewaddress('', address_type)
                path = f'm/{purpose}h/{coin_type}h/0h/{int(internal)}/0'
                info = wallet.getaddressinfo(address)
                assert_equal(info['hdkeypath'], path)
                assert_equal(info['ismine'], True)
                assert_equal(node.validateaddress(address)['isvalid'], True)
                if address_type in ('bech32', 'bech32m'):
                    assert address.startswith(hrp + '1')
                elif address_type == 'legacy':
                    assert address.startswith(legacy_prefix)
                else:
                    assert address.startswith(p2sh_prefix)
                addresses.append((address, path))
        return addresses

    def run_test(self):
        self.log.info("Creating FACTOR descriptor wallets on regtest, mainnet, and testnet")

        node0_wallet = self.nodes[0].datadir_path / 'node0_wallet'
        node0_wallet_backup = self.nodes[0].datadir_path / 'node0_wallet.bak'
        self.nodes[0].createwallet(node0_wallet)
        regtest_addresses = self.check_factor_descriptors(self.nodes[0], node0_wallet, 1, 'bcrt', ('m', 'n'), '2')
        self.nodes[0].backupwallet(node0_wallet_backup)
        self.nodes[0].unloadwallet(node0_wallet)
        node1_wallet = self.nodes[1].datadir_path / 'node1_wallet'
        node1_wallet_backup = self.nodes[0].datadir_path / 'node1_wallet.bak'
        self.nodes[1].createwallet(node1_wallet)
        mainnet_addresses = self.check_factor_descriptors(self.nodes[1], node1_wallet, 42069, 'fact', '1', '3')
        self.nodes[1].backupwallet(node1_wallet_backup)
        self.nodes[1].unloadwallet(node1_wallet)
        node2_wallet = self.nodes[2].datadir_path / 'node2_wallet'
        self.nodes[2].createwallet(node2_wallet)
        testnet_addresses = self.check_factor_descriptors(self.nodes[2], node2_wallet, 1, 'tfact', ('m', 'n'), '2')
        self.nodes[2].unloadwallet(node2_wallet)

        self.log.info("Loading/restoring wallets into nodes with a different genesis block")

        assert_raises_rpc_error(-18, 'Wallet file verification failed.', self.nodes[0].loadwallet, node1_wallet)
        assert_raises_rpc_error(-18, 'Wallet file verification failed.', self.nodes[1].loadwallet, node0_wallet)
        assert_raises_rpc_error(-18, 'Wallet file verification failed.', self.nodes[0].restorewallet, 'w', node1_wallet_backup)
        assert_raises_rpc_error(-18, 'Wallet file verification failed.', self.nodes[1].restorewallet, 'w', node0_wallet_backup)

        self.log.info("Reopening each wallet with its FACTOR descriptor paths intact")
        for node, wallet_name, addresses, coin_type in (
            (self.nodes[0], node0_wallet, regtest_addresses, 1),
            (self.nodes[1], node1_wallet, mainnet_addresses, 42069),
            (self.nodes[2], node2_wallet, testnet_addresses, 1),
        ):
            node.loadwallet(wallet_name)
            wallet = node.get_wallet_rpc(str(wallet_name))
            for address, path in addresses:
                info = wallet.getaddressinfo(address)
                assert_equal(info['hdkeypath'], path)
                assert_equal(info['ismine'], True)
            next_address = wallet.getnewaddress()
            assert_equal(wallet.getaddressinfo(next_address)['hdkeypath'], f'm/84h/{coin_type}h/0h/0/1')


if __name__ == '__main__':
    WalletCrossChain(__file__).main()
