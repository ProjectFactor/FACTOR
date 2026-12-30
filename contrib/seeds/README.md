# FACTOR fixed seeds

`src/chainparamsseeds.h` contains FACTOR mainnet and testnet3 fixed seeds.
The original entries in `nodes_main.txt` and `nodes_test.txt` were decoded
from the v6.0.43 header. These lists now drive `generate-seeds.py`, retaining
those entries alongside additions. Seeds are bootstrap endpoints, not a claim
that every endpoint is live today.
FACTOR has no Signet or testnet4 network.

To inspect the generated header without changing production source, run from
the repository root:

```sh
python3 contrib/seeds/generate-seeds.py contrib/seeds > /tmp/factor-seeds.h
```

For a future seed update, collect peers from a **FACTOR** crawler on the
intended network. Review chain identity, peer reachability, service flags,
client versions, and address diversity before selecting endpoints. The
inherited Bitcoin seed feeds and node lists must not be used. `makeseeds.py`
requires an explicit network and FACTOR chain height, accepts FACTOR or legacy
Fermat user agents, and keeps only that network's default P2P port:

```sh
FACTOR_MAIN_REVIEWED_HEIGHT=185627 # Fixed December 9, 2026 reference.
python3 contrib/seeds/makeseeds.py -a asmap-filled.dat \
  -s factor-main-crawl.txt -n main -m "$FACTOR_MAIN_REVIEWED_HEIGHT" > /tmp/factor-main-candidates.txt
```

Use `-n test` and a separately reviewed testnet height for testnet3. Review the
selected lists and generated header before changing the checked-in
`src/chainparamsseeds.h`. Seed selection is a release maintenance task and does
not alter FACTOR consensus.
