# FACTOR shell completions

The Bash and fish files complete `factorn`, `factornd`, `factorn-cli`,
`factorn-tx`, `factorn-qt`, and other available FACTOR tools. They descend
from Bitcoin Core completions and retain upstream copyright notices.

Some completions query a binary's help text or call `factorn-cli help`. The
RPC command completion requires a running FACTOR node with accessible RPC.
Install only the completion files for binaries included in the build. The
fish syntax has not been runtime checked in this environment.
