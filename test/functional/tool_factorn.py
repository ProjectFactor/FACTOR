#!/usr/bin/env python3
# Copyright (c) The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test the FACTOR command wrapper's executable and argument routing."""

import json
import platform
import shutil
import subprocess
from pathlib import Path

from test_framework.test_framework import BitcoinTestFramework, SkipTest
from test_framework.util import assert_equal


class ToolFactorTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 0

    def skip_test_if_missing_module(self):
        if not self.config.getboolean("components", "BUILD_BITCOIN_BIN"):
            raise SkipTest("FACTOR command wrapper has not been built")
        # The temporary executable shims below use Unix shebangs. Keep the
        # Windows wrapper test disabled until native Windows shims are added.
        if platform.system() == "Windows":
            raise SkipTest("FACTOR wrapper dispatch test needs Windows shims")

    def setup_network(self):
        pass

    def run_wrapper(self, *arguments):
        result = subprocess.run(
            [str(self.wrapper), *arguments],
            capture_output=True,
            text=True,
            check=True,
        )
        assert_equal(result.stderr, "")
        return json.loads(result.stdout)

    def run_test(self):
        root = Path(self.options.tmpdir)
        bin_dir = root / "bin"
        libexec_dir = root / "libexec"
        bin_dir.mkdir()
        libexec_dir.mkdir()

        # The real wrapper looks for its child binaries in sibling libexec/.
        # Use FACTOR-named shims to test dispatch without starting a production
        # node or touching chain data while its startup gate is active.
        self.wrapper = bin_dir / "factorn"
        shutil.copy2(self.get_binaries().paths.bitcoin_bin, self.wrapper)
        shim = (
            "#!/usr/bin/env python3\n"
            "import json, os, sys\n"
            "print(json.dumps({'binary': os.path.basename(sys.argv[0]), 'args': sys.argv[1:]}))\n"
        )
        names = [
            "factornd", "factorn-node", "factorn-qt", "factorn-gui",
            "factorn-cli", "factorn-wallet", "factorn-tx", "factorn-util",
            "bench_factorn", "factorn-chainstate", "test_factorn", "test_factorn-qt",
        ]
        for name in names:
            path = libexec_dir / name
            path.write_text(shim, encoding="utf8")
            path.chmod(0o755)

        datadir = root / "node"
        datadir.mkdir()
        datadir_arg = f"-datadir={datadir}"

        self.log.info("Check FACTOR node and GUI wrapper selection")
        for arguments, expected in [
            (("node", datadir_arg), "factornd"),
            (("-M", "node", datadir_arg, "-ipcbind=unix"), "factornd"),
            (("-m", "node", datadir_arg), "factorn-node"),
            (("node", datadir_arg, "-ipcbind=unix"), "factorn-node"),
            (("gui", datadir_arg), "factorn-qt"),
            (("-m", "gui", datadir_arg), "factorn-gui"),
        ]:
            routed = self.run_wrapper(*arguments)
            assert_equal(routed["binary"], expected)
            assert_equal(routed["args"], [arg for arg in arguments if arg not in ("node", "gui", "-m", "-M")])

        (datadir / "factorn.conf").write_text("ipcbind=unix\n", encoding="utf8")
        assert_equal(self.run_wrapper("node", datadir_arg)["binary"], "factorn-node")

        self.log.info("Check FACTOR optional tool and test executable names")
        for command, expected in [
            ("bench", "bench_factorn"),
            ("chainstate", "factorn-chainstate"),
            ("rpc", "factorn-cli"),
            ("wallet", "factorn-wallet"),
            ("tx", "factorn-tx"),
            ("util", "factorn-util"),
            ("test", "test_factorn"),
            ("test-gui", "test_factorn-qt"),
        ]:
            routed = self.run_wrapper(command)
            assert_equal(routed["binary"], expected)
            assert_equal(routed["args"], ["-named"] if command == "rpc" else [])


if __name__ == '__main__':
    ToolFactorTest(__file__).main()
