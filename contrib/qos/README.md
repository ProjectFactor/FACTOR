# FACTOR QoS example

[`tc.sh`](tc.sh) is an inherited Linux traffic shaping example. It marks
outbound P2P TCP traffic outside the configured LAN and limits the marked
traffic with `tc`. The default `P2P_PORT` is FACTOR mainnet's 30030; set it
to 42069 for FACTOR testnet3 or 18444 for regtest.

Review `IF`, `LINKCEIL`, `LIMIT`, and the LAN ranges before running it.
The script changes live `tc`, `iptables`, and `ip6tables` rules. The current
v32 daemon is guarded against production startup, so this script is only a
pre-release packaging example.
