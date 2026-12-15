# Bitcoin Signet tools are unavailable in FACTOR

FACTOR has mainnet, testnet3, and regtest; it has no Signet network. The
inherited Bitcoin Signet faucet and miner were removed from this port because
they use Bitcoin's block format, proof of work, addresses, and faucet. Use
FACTOR regtest or testnet for development. The original tools remain available
in upstream Bitcoin Core history.
