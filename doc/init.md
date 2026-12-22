# FACTOR service templates

The [sample service files](../contrib/init/README.md) descend from Bitcoin Core
init examples and use FACTOR binaries and paths. They are packaging examples,
not a validated release. Production startup remains guarded in this v32 port;
do not enable these services against chain data until the release gates in
[release-process.md](release-process.md) are complete.

## Linux defaults

| Item | Sample value |
| --- | --- |
| Daemon | `/usr/bin/factornd` |
| Service account | `factorn:factorn` |
| Configuration | `/etc/factorn/factorn.conf` |
| Data | `/var/lib/factorn` |
| PID | `/var/run/factorn/factornd.pid` (systemd uses `/run/factorn/factornd.pid`) |
| CentOS lock | `/var/lock/subsys/factornd` |

Create a dedicated account and configuration before installing a service. The
configuration can start from [the FACTOR example](../share/examples/factorn.conf).
Keep it readable by the service account and protect write access. Cookie
authentication is available by default; a plaintext `rpcpassword` is not
required. For other RPC users, generate a `rpcauth` entry with
[rpcauth.py](../share/rpcauth/README.md).

The systemd unit creates its runtime, state, and configuration directories;
it does not create `factorn.conf`. The OpenRC and Upstart samples require that
file to exist. The SysV sample expects the same account and paths. The explicit
`-conf` and `-datadir` options in these templates take precedence over values
inside `factorn.conf`.

| Init system | Sample source | Install location |
| --- | --- | --- |
| systemd | [`factornd.service`](../contrib/init/factornd.service) | `/etc/systemd/system/factornd.service` |
| OpenRC | [`factornd.openrc`](../contrib/init/factornd.openrc) and [`factornd.openrcconf`](../contrib/init/factornd.openrcconf) | `/etc/init.d/factornd` and `/etc/conf.d/factornd` |
| Upstart | [`factornd.conf`](../contrib/init/factornd.conf) | `/etc/init/factornd.conf` |
| CentOS SysV | [`factornd.init`](../contrib/init/factornd.init) | `/etc/init.d/factornd` |

Review permissions and service manager behavior on the target distribution.
The inherited Upstart and SysV variants have not been run on this port.

## macOS LaunchAgent

[`io.projectfactor.factornd.plist`](../contrib/init/io.projectfactor.factornd.plist)
launches `/usr/local/bin/factornd` as the current user. Its default data and
configuration paths come from FACTOR: `~/Library/Application Support/Factorn`
and `factorn.conf` within that directory. Review the executable path before
installing the LaunchAgent. It is also subject to the production startup guard.
