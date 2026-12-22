#!/usr/bin/env python3
#
# Copyright (c) 2018-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""
Check include guards.
"""

import sys
from subprocess import check_output

from lint_ignore_dirs import SHARED_EXCLUDED_SUBTREES


HEADER_ID_PREFIXES = ('BITCOIN_', 'FACTOR_')
HEADER_ID_SUFFIX = '_H'

EXCLUDE_FILES_WITH_PREFIX = ['contrib/devtools/bitcoin-tidy',
                             'src/tinyformat.h',
                             'src/bench/nanobench.h',
                             'src/test/fuzz/FuzzedDataProvider.h'] + SHARED_EXCLUDED_SUBTREES


def _get_header_file_lst() -> list[str]:
    """ Helper function to get a list of header filepaths to be
        checked for include guards.
    """
    git_cmd_lst = ['git', 'ls-files', '--', '*.h']
    header_file_lst = check_output(
        git_cmd_lst, text=True).splitlines()

    header_file_lst = [hf for hf in header_file_lst
                       if not any(ef in hf for ef
                                  in EXCLUDE_FILES_WITH_PREFIX)]

    return header_file_lst


def _get_header_ids(header_file: str) -> list[str]:
    """Helper function to get accepted header ids from a header file
        string.

        eg: 'src/wallet/walletdb.h' ->
            ['BITCOIN_WALLET_WALLETDB_H', 'FACTOR_WALLET_WALLETDB_H']

    Args:
        header_file: Filepath to header file.

    Returns:
        The upstream and FACTOR header ids.
    """
    header_id_base = header_file.split('/')[1:]
    header_id_base = '_'.join(header_id_base)
    header_id_base = header_id_base.replace('.h', '').replace('-', '_')
    header_id_base = header_id_base.upper()

    return [f'{prefix}{header_id_base}{HEADER_ID_SUFFIX}' for prefix in HEADER_ID_PREFIXES]


def main():
    exit_code = 0

    header_file_lst = _get_header_file_lst()
    for header_file in header_file_lst:
        header_ids = _get_header_ids(header_file)

        with open(header_file, 'r') as f:
            header_file_contents = {line.rstrip() for line in f}

        for header_id in header_ids:
            guard_lines = {f'#ifndef {header_id}', f'#define {header_id}', f'#endif // {header_id}'}
            if guard_lines.issubset(header_file_contents):
                break
        else:
            print(f'{header_file} is missing a complete path-derived BITCOIN_ or FACTOR_ include guard:')
            for header_id in header_ids:
                print(f'  #ifndef {header_id} / #define {header_id} / #endif // {header_id}')
            exit_code = 1

    sys.exit(exit_code)


if __name__ == '__main__':
    main()
