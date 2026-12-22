# FACTOR USDT tracing examples

These scripts descend from Bitcoin Core's Linux tracing examples. Their
probe names and payload layouts are unchanged; the bpftrace binary path and
Python usage text now refer to `factornd`. Confirm that your FACTOR build
includes the required USDT probes before using a script.

The current v32 daemon remains guarded against production startup. The
examples can be exercised only with a validated test build. They have not
been run against a FACTOR node in this port.

## Setup

Install bpftrace for `*.bt` scripts or BCC with Python bindings for the
`*.py` scripts. Loading eBPF programs may require elevated privileges;
review a script before granting them. The bpftrace scripts look for
`./build/bin/factornd`; change that path if your build is elsewhere.
See the [tracing reference](../../doc/tracing.md) for tracepoint details.

## Examples

| Script | Purpose |
| --- | --- |
| [log_p2p_traffic.bt](log_p2p_traffic.bt) | Inbound and outbound P2P message metadata |
| [log_p2p_connections.bt](log_p2p_connections.bt) | Connection lifecycle and misbehavior |
| [log_utxos.bt](log_utxos.bt) | UTXO cache additions, spends, and removals |
| [connectblock_benchmark.bt](connectblock_benchmark.bt) | Block connection timings by height |
| [p2p_monitor.py](p2p_monitor.py) | Interactive peer traffic monitor |
| [log_raw_p2p_msgs.py](log_raw_p2p_msgs.py) | Raw P2P message capture |
| [log_utxocache_flush.py](log_utxocache_flush.py) | UTXO cache flush events |
| [mempool_monitor.py](mempool_monitor.py) | Mempool event counts and log |

For a running, validated FACTOR node, a Python tracer takes the daemon PID:

```sh
python3 contrib/tracing/p2p_monitor.py "$(pidof factornd)"
```

A bpftrace script uses the compiled binary's USDT probes:

```sh
bpftrace contrib/tracing/log_p2p_traffic.bt
```

`log_raw_p2p_msgs.py` truncates message data above its
`MAX_MSG_DATA_LENGTH` limit and may lose events when the ring buffer fills.
This matters for FACTOR's large blocks; use the script for diagnosis, not
complete block capture.
