#!/usr/bin/env python3
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.
"""Wire compatibility for a claim recorded on the FACTOR main chain."""

import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest

from .messages import CTransaction, ser_uint256
from .script import CScript, OP_ANNOUNCE, OP_ANNOUNCEVERIFY, OP_CHECKDIVVERIFY, OP_DROP, OP_TRUE, bn2vch


VECTORS = Path(__file__).resolve().parents[3] / "src" / "test" / "data" / "factor_historical_vectors.json"


class FactorHistoricalClaimTest(unittest.TestCase):
    def test_historical_entry_announcement_and_claim(self):
        record = json.loads(VECTORS.read_text())["deadpool_claim"]
        n, divisor = int(record["n"]), int(record["divisor"])
        self.assertGreater(divisor, 1)
        self.assertLess(divisor, n)
        self.assertEqual(n % divisor, 0)
        self.assertEqual(hashlib.sha256(bn2vch(n)).digest()[::-1].hex(), record["deadpoolid"])

        transactions = {}
        for kind in ("entry", "announcement", "claim"):
            item = record[kind]
            raw = bytes.fromhex(item["raw_tx"])
            stream = BytesIO(raw)
            tx = CTransaction()
            tx.deserialize(stream)
            self.assertEqual(stream.tell(), len(raw))
            self.assertEqual(tx.serialize(), raw)
            self.assertEqual(tx.txid_hex, item["txid"])
            transactions[kind] = tx

        entry, announcement, claim = (record[kind] for kind in ("entry", "announcement", "claim"))
        entry_out = transactions["entry"].vout[entry["vout"]]
        announcement_out = transactions["announcement"].vout[announcement["vout"]]
        claim_tx = transactions["claim"]

        self.assertEqual(entry_out.nValue, entry["amount_base_units"])
        self.assertEqual(entry_out.scriptPubKey, CScript([
            bn2vch(n), OP_CHECKDIVVERIFY, OP_DROP, OP_ANNOUNCEVERIFY, OP_DROP, OP_DROP, OP_TRUE,
        ]))
        self.assertEqual(announcement_out.nValue, announcement["burn_base_units"])
        self.assertEqual(len(claim_tx.vin), 1)
        self.assertEqual(len(claim_tx.vout), 1)
        self.assertEqual(ser_uint256(claim_tx.vin[0].prevout.hash)[::-1].hex(), entry["txid"])
        self.assertEqual(claim_tx.vin[0].prevout.n, entry["vout"])
        self.assertEqual(claim_tx.vout[0].nValue, claim["payout_base_units"])

        claim_hash, disclosed_divisor = list(CScript(claim_tx.vin[0].scriptSig))
        self.assertEqual(disclosed_divisor, bn2vch(divisor))
        self.assertEqual(announcement_out.scriptPubKey, CScript([OP_ANNOUNCE, claim_hash, bn2vch(n)]))
        payout_script = claim_tx.vout[0].scriptPubKey
        commitment = hashlib.sha256(
            hashlib.sha256(bn2vch(divisor)).digest() + hashlib.sha256(payout_script).digest()
        ).digest()
        self.assertEqual(claim_hash, commitment)
        self.assertEqual(claim["height"] - announcement["height"], 100)
