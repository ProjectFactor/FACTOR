# FACTOR service examples

These inherited Bitcoin Core templates now use FACTOR names and paths:

| Platform | Template |
| --- | --- |
| systemd | [factornd.service](factornd.service) |
| OpenRC | [factornd.openrc](factornd.openrc), [factornd.openrcconf](factornd.openrcconf) |
| Upstart | [factornd.conf](factornd.conf) |
| CentOS SysV | [factornd.init](factornd.init) |
| macOS LaunchAgent | [io.projectfactor.factornd.plist](io.projectfactor.factornd.plist) |

Production startup is guarded in the current v32 integration. See the
[service guidance](../../doc/init.md) before installing or enabling a template.
