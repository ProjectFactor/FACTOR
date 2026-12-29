#!/usr/bin/env python3
# Copyright (c) 2016-2020 The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
from decimal import Decimal, ROUND_CEILING
from sympy import randprime

from test_framework.messages import COIN, COutPoint, CTxIn, sha256, tx_from_hex

from test_framework.script import CScript, bn2vch

from test_framework.test_framework import BitcoinTestFramework

from test_framework.util import (
    assert_equal,
    assert_raises_rpc_error,
)

ANNOUNCE_MATURITY = 5 # regtest confirmations needed to mature an announcement
ANNOUNCE_EXPIRY = 100 # regtest confirmations needed to expire an announcement after maturity

def create_pqn(bits):
    p = randprime(1 << (bits-1), 1 << bits)
    q = randprime(1 << (bits-1), 1 << bits)
    n = p*q
    return p, q, n

def hash_number(n):
    return sha256(bn2vch(n))

class DeadpoolTest(BitcoinTestFramework):
    def setup_network(self):
        super().setup_network()

    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1
        self.rpc_timeout = 60
        self.uses_wallet = True
        self.default_bounty_bits = 84
        self.expiry_test_cache = None
        # Leave time to fund a bare announcement before the new deployment activates.
        self.extra_args = [["-vbparams=deadpool_fee:0:9999999999:160"]]

    def wait_for_async_indexer(self, deadpoolid, num_entries=1, num_anns=0):
        def wait_for_index():
            try:
                res = self.nodes[0].getdeadpoolentry(deadpoolid)
                return len(res['entries']) >= num_entries and len(res['announcements']) >= num_anns
            except Exception as e:
                if "No entries found." in str(e) or "Deadpool index is catching up" in str(e):
                    return False
                raise
        self.wait_until(wait_for_index, timeout=10)

    def run_test(self):
        self.log.info("Create wallets")

        self.log.info("Deadpool is active for the next regtest block at genesis")
        assert_equal(self.nodes[0].listdeadpoolentries(), [])

        self.log.info("Generate 128 blocks to mature wallet funds.")
        for _ in range(4):
            self.generate(self.nodes[0], 32)

        self.log.info("Run tests")
        self.legacy_announcement_transition_test()
        self.end_to_end_claim_test()
        self.manual_fee_test()
        self.legacy_announcement_expiry_test()

    def post_entry(self, n, amount):
        node = self.nodes[0]
        template = node.createdeadpoolentry(amount, str(n))
        funded = node.fundrawtransaction(template, {"fee_rate": 10})
        signed = node.signrawtransactionwithwallet(funded['hex'])
        return node.sendrawtransaction(signed['hex'], 0)

    def post_announcement(self, template):
        node = self.nodes[0]
        funded = node.fundrawtransaction(template, {"fee_rate": 10})
        signed = node.signrawtransactionwithwallet(funded['hex'])
        return node.sendrawtransaction(signed['hex'], 0, maxburnamount="0.01")

    def legacy_announcement_transition_test(self):
        node = self.nodes[0]
        p, _, n = create_pqn(self.default_bounty_bits)
        deadpoolid = hash_number(n)[::-1].hex()
        address = node.getnewaddress()

        for _ in range(2):
            self.post_entry(n, Decimal("0.1"))
        self.generate(node, 1)
        self.wait_for_async_indexer(deadpoolid, 2)

        bare_template = node.announcedeadpoolclaim(Decimal("0.01"), address, str(n), str(p))
        assert_equal(len(node.decoderawtransaction(bare_template)['vout']), 1)
        self.post_announcement(bare_template)
        self.generate(node, 1)
        ann_height = node.getblockcount()
        self.wait_for_async_indexer(deadpoolid, 2, 1)
        assert_equal(node.getdeadpoolentry(deadpoolid)['announcements'][0]['fee_committed'], False)
        first_entry = node.getdeadpoolentry(deadpoolid)['entries'][0]
        first_input = {"txid": first_entry['txid'], "vout": first_entry['vout']}
        assert_raises_rpc_error(-8, "claim_fee requires an active fee commitment deployment",
                                node.claimdeadpooltxs, [first_input],
                                address, str(p), False, Decimal("0.0001"))

        self.generate(node, 160 - node.getblockcount())
        assert_equal(node.getdeploymentinfo()['deployments']['deadpool_fee']['bip9']['status'], 'active')
        assert_raises_rpc_error(-1, "fee-committed announcement", node.claimdeadpoolid,
                                deadpoolid, address, str(p))

        new_entry_txid = self.post_entry(n, Decimal("0.1"))
        self.generate(node, 1)
        self.wait_for_async_indexer(deadpoolid, 3, 1)
        entries = node.getdeadpoolentry(deadpoolid)['entries']
        old_entries = [entry for entry in entries if entry['height'] < 160]
        assert_equal(len(old_entries), 2)
        new_entry = next(entry for entry in entries if entry['txid'] == new_entry_txid)
        first = [{"txid": old_entries[0]['txid'], "vout": old_entries[0]['vout']}]
        assert_raises_rpc_error(-8, "claim_fee cannot be used with a legacy claim",
                                node.claimdeadpooltxs, first, address, str(p), True, Decimal("0.0001"))
        legacy_result = node.claimdeadpooltxs(first, address, str(p), True)
        assert_equal(legacy_result['announcements'], [])
        legacy_claim = legacy_result['hex']

        mixed_claim = tx_from_hex(legacy_claim)
        mixed_claim.vin.append(CTxIn(COutPoint(int(new_entry_txid, 16), new_entry['vout']), mixed_claim.vin[0].scriptSig))
        mixed_claim.vout[0].nValue += int(Decimal(new_entry['amount']) * COIN)
        assert_raises_rpc_error(-26, "deadpool-claim-no-fee-announce", node.sendrawtransaction,
                                mixed_claim.serialize().hex(), 0)

        node.sendrawtransaction(legacy_claim, 0)
        self.generate(node, 1)
        old_remaining = {"txid": old_entries[1]['txid'], "vout": old_entries[1]['vout']}
        self.legacy_expiry = (deadpoolid, address, n, p, ann_height, old_remaining)


    def end_to_end_claim_test(self):
        self.log.info("END-TO-END CLAIM TEST STARTS")
        entry_amount = Decimal("0.1")
        burn_amount = Decimal("0.01")   # minimum for regtest

        balance = self.nodes[0].getbalance()
        assert balance > (entry_amount * 4 + burn_amount) * 2

        self.log.info("Create integer for the deadpool")
        p, _, n = create_pqn(self.default_bounty_bits)
        hash_of_n = hash_number(n)[::-1].hex()

        self.log.info("Create and post entry transactions")
        for _ in range(4):
            self.post_entry(n, entry_amount)
            self.generate(self.nodes[0], 1)

        self.log.info("Check the recording of our entries")
        self.wait_for_async_indexer(hash_of_n, 4)
        n_entries = self.nodes[0].getdeadpoolentry(hash_of_n)
        assert int(n_entries['n']) == n
        assert_equal(len(n_entries['entries']), 4)

        entry_list = self.nodes[0].listdeadpoolentries()
        found_entry = False
        for listed_entry in entry_list:
            if listed_entry['deadpoolid'] == hash_of_n:
                found_entry = True
                assert listed_entry['entries'] == 4
                assert listed_entry['announcements'] == 0
        assert found_entry == True

        self.log.info("Create an announcement transaction and post it")
        claim_address = self.nodes[0].getnewaddress()
        rate_per_kvb = max(Decimal(self.nodes[0].getmempoolinfo()['mempoolminfee']),
                           Decimal(self.nodes[0].getmininginfo()['blockmintxfee']))
        ann_template = self.nodes[0].announcedeadpoolclaim(burn_amount, claim_address, str(n), str(p))
        ann_outputs = self.nodes[0].decoderawtransaction(ann_template)['vout']
        assert_equal(len(ann_outputs), 2)
        assert_equal(ann_outputs[1]['value'], Decimal("0"))
        assert ann_outputs[1]['scriptPubKey']['hex'].startswith('6a28')
        ann_txid = self.post_announcement(ann_template)
        mempool_entry = self.nodes[0].getmempoolentry(ann_txid)
        assert_equal(mempool_entry['burns'], 1_000_000)
        assert_equal(mempool_entry['ancestorburns'], 1_000_000)
        assert_equal(mempool_entry['descendantburns'], 1_000_000)
        self.generate(self.nodes[0], 1)

        self.log.info("Check the recording of our announcement")
        self.wait_for_async_indexer(hash_of_n, 4, 1)
        n_entries = self.nodes[0].getdeadpoolentry(hash_of_n)
        assert int(n_entries['n']) == n
        assert_equal(len(n_entries['announcements']), 1)
        assert_equal(n_entries['announcements'][0]['fee_committed'], True)
        committed_fee = int(Decimal(n_entries['announcements'][0]['claim_fee']) * COIN)
        assert committed_fee > 0

        entry_list = self.nodes[0].listdeadpoolentries()
        found_entry = False
        for listed_entry in entry_list:
            if listed_entry['deadpoolid'] == hash_of_n:
                found_entry = True
                assert listed_entry['announcements'] == 1
        assert found_entry == True

        self.log.info("Mature the announcement")
        self.generate(self.nodes[0], ANNOUNCE_MATURITY)

        self.log.info("Check the four-input default fee quote")
        initial_result = self.nodes[0].claimdeadpoolid(hash_of_n, claim_address, str(p))
        assert_equal(initial_result['announcements'][0]['selected'], True)
        assert_equal(Decimal(initial_result['selected_fee']), Decimal(committed_fee) / COIN)
        initial_claim = initial_result['hex']
        initial_decoded = self.nodes[0].decoderawtransaction(initial_claim)
        assert_equal(initial_decoded['vout'][0]['value'], 4 * entry_amount - Decimal(committed_fee) / COIN)
        policy_fee = int((rate_per_kvb * COIN * initial_decoded['vsize'] / 1000)
                         .to_integral_value(rounding=ROUND_CEILING))
        assert_equal(committed_fee, 4 * max(1, policy_fee))

        self.log.info("Add a bounty after announcement; it increases the payout, not the fee")
        self.post_entry(n, entry_amount)
        self.generate(self.nodes[0], 1)
        self.wait_for_async_indexer(hash_of_n, 5, 1)
        claim_tx = self.nodes[0].claimdeadpoolid(hash_of_n, claim_address, str(p))['hex']
        decoded_claim = self.nodes[0].decoderawtransaction(claim_tx)
        assert_equal(len(decoded_claim['vin']), 5)
        assert_equal(decoded_claim['vout'][0]['value'], 5 * entry_amount - Decimal(committed_fee) / COIN)
        claim_txid = self.nodes[0].sendrawtransaction(claim_tx, 0)
        claim_blockhash = self.generate(self.nodes[0], 1)[0]
        assert_equal(self.nodes[0].gettransaction(claim_txid)['confirmations'], 1)

        self.log.info("Check that the entry is no longer listed by default")
        entry_list = self.nodes[0].listdeadpoolentries()
        found_entry = False
        for listed_entry in entry_list:
            if listed_entry['deadpoolid'] == hash_of_n:
                found_entry = True
        assert found_entry == False

        self.log.info("Check that the entry is still listed in historical view")
        entry_list = self.nodes[0].listdeadpoolentries(1000,1000,True)
        found_entry = False
        for listed_entry in entry_list:
            if listed_entry['deadpoolid'] == hash_of_n:
                found_entry = True
        assert found_entry == True

        self.log.info("Check that the entry now list the claim info")
        n_entries = self.nodes[0].getdeadpoolentry(hash_of_n)
        assert int(n_entries['n']) == n
        assert len(n_entries['announcements']) == 1
        assert len(n_entries['entries']) == 5
        for entry in n_entries['entries']:
            assert entry['claimed'] == True
            assert entry['claim_blockhash'] == claim_blockhash
            assert entry['claim_txid'] == claim_txid
            assert int(entry['solution']) == p

        self.log.info("END-TO-END CLAIM TEST ENDS")

    def manual_fee_test(self):
        node = self.nodes[0]
        p, _, n = create_pqn(self.default_bounty_bits)
        deadpoolid = hash_number(n)[::-1].hex()
        address = node.getnewaddress()
        amount = Decimal("0.1")
        manual_fee = Decimal("0.0001")
        higher_fee = Decimal("0.0002")

        self.post_entry(n, amount)
        self.generate(node, 1)
        self.wait_for_async_indexer(deadpoolid)

        assert_raises_rpc_error(-8, "Claim fee must meet current node policy",
                                node.announcedeadpoolclaim, Decimal("0.01"), address,
                                str(n), str(p), Decimal("0.00000001"))
        template = node.announcedeadpoolclaim(Decimal("0.01"), address, str(n), str(p), manual_fee)
        self.post_announcement(template)
        self.generate(node, 1)
        first_ann_height = node.getblockcount()
        self.wait_for_async_indexer(deadpoolid, 1, 1)
        announcement = node.getdeadpoolentry(deadpoolid)['announcements'][0]
        assert_equal(announcement['fee_committed'], True)
        assert_equal(Decimal(announcement['claim_fee']), manual_fee)
        assert_raises_rpc_error(-1, "Unable to find a mature fee-committed announcement",
                                node.claimdeadpoolid, deadpoolid, address, str(p))

        # The fee output is syntactically valid, but its Hfee does not match P and S.
        wrong_template = node.announcedeadpoolclaim(Decimal("0.01"), address, str(n), str(p), higher_fee)
        wrong_funded = node.fundrawtransaction(wrong_template, {"fee_rate": 10})
        wrong_tx = tx_from_hex(wrong_funded['hex'])
        fee_outputs = [out for out in wrong_tx.vout if bytes(out.scriptPubKey).startswith(bytes.fromhex('6a28'))]
        assert_equal(len(fee_outputs), 1)
        wrong_script = bytes(fee_outputs[0].scriptPubKey)
        fee_outputs[0].scriptPubKey = CScript(wrong_script[:-1] + bytes([wrong_script[-1] ^ 1]))
        wrong_signed = node.signrawtransactionwithwallet(wrong_tx.serialize().hex())
        node.sendrawtransaction(wrong_signed['hex'], 0, maxburnamount="0.01")
        self.generate(node, 1)

        for _ in range(2):
            template = node.announcedeadpoolclaim(Decimal("0.01"), address, str(n), str(p), higher_fee)
            self.post_announcement(template)
            self.generate(node, 1)
        self.wait_for_async_indexer(deadpoolid, 1, 4)

        self.generate(node, ANNOUNCE_MATURITY)

        result = node.claimdeadpoolid(deadpoolid, address, str(p))
        assert_equal(Decimal(result['selected_fee']), manual_fee)
        assert_equal(len(result['announcements']), 3)
        assert_equal([Decimal(choice['fee']) for choice in result['announcements']],
                     [manual_fee, higher_fee, higher_fee])
        assert_equal([choice['selected'] for choice in result['announcements']], [True, False, False])
        assert "3 mature matching announcements" in result['warning']
        for choice in result['announcements']:
            fee_text = format(Decimal(choice['fee']).normalize(), 'f')
            assert_equal(choice['command'],
                         f'factorn-cli claimdeadpoolid "{deadpoolid}" "{address}" "{p}" false {fee_text}')
        assert_equal(node.decoderawtransaction(result['hex'])['vout'][0]['value'], amount - manual_fee)

        entry = node.getdeadpoolentry(deadpoolid)['entries'][0]
        entry_input = {"txid": entry['txid'], "vout": entry['vout']}
        txs_result = node.claimdeadpooltxs([entry_input], address, str(p))
        assert_equal(Decimal(txs_result['selected_fee']), manual_fee)
        assert_equal(len(txs_result['announcements']), 3)
        for choice in txs_result['announcements']:
            fee_text = format(Decimal(choice['fee']).normalize(), 'f')
            assert choice['command'].startswith("factorn-cli claimdeadpooltxs '[{")
            assert choice['command'].endswith(f'"{address}" "{p}" false {fee_text}')

        selected = node.claimdeadpoolid(deadpoolid, address, str(p), False, higher_fee)
        assert_equal(Decimal(selected['selected_fee']), higher_fee)
        assert_equal([choice['selected'] for choice in selected['announcements']], [False, True, True])
        assert_equal(node.decoderawtransaction(selected['hex'])['vout'][0]['value'], amount - higher_fee)
        selected_txs = node.claimdeadpooltxs([entry_input], address, str(p), False, higher_fee)
        assert_equal(selected_txs['hex'], selected['hex'])
        assert_raises_rpc_error(-8, "No mature fee-committed announcement matches claim_fee",
                                node.claimdeadpoolid, deadpoolid, address, str(p), False, Decimal("0.0003"))

        expiry_tip = first_ann_height + ANNOUNCE_MATURITY + ANNOUNCE_EXPIRY
        if node.getblockcount() < expiry_tip:
            self.generate(node, expiry_tip - node.getblockcount())
        expired = node.claimdeadpoolid(deadpoolid, address, str(p))
        assert_equal(Decimal(expired['selected_fee']), higher_fee)
        assert_equal(len(expired['announcements']), 2)
        assert_raises_rpc_error(-8, "No mature fee-committed announcement matches claim_fee",
                                node.claimdeadpoolid, deadpoolid, address, str(p), False, manual_fee)
        node.sendrawtransaction(expired['hex'], 0)
        self.generate(node, 1)

    def legacy_announcement_expiry_test(self):
        node = self.nodes[0]
        deadpoolid, address, n, p, ann_height, old_remaining = self.legacy_expiry
        # The claim RPC checks eligibility for the next block.
        expiry_tip = ann_height + ANNOUNCE_MATURITY + ANNOUNCE_EXPIRY
        if node.getblockcount() < expiry_tip:
            self.generate(node, expiry_tip - node.getblockcount())
        assert_raises_rpc_error(-1, "No mature pre-activation announcement",
                                node.claimdeadpooltxs, [old_remaining], address, str(p), True)

        template = node.announcedeadpoolclaim(Decimal("0.01"), address, str(n), str(p))
        assert_equal(len(node.decoderawtransaction(template)['vout']), 2)
        self.post_announcement(template)
        self.generate(node, 1)
        self.wait_for_async_indexer(deadpoolid, 3, 2)
        self.generate(node, ANNOUNCE_MATURITY)
        claim = node.claimdeadpoolid(deadpoolid, address, str(p))['hex']
        node.sendrawtransaction(claim, 0)
        self.generate(node, 1)

if __name__ == '__main__':
    DeadpoolTest(__file__).main()
