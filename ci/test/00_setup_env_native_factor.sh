#!/usr/bin/env bash
#
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.

export LC_ALL=C.UTF-8

export CONTAINER_NAME=ci_native_factor
export CI_IMAGE_NAME_TAG="mirror.gcr.io/ubuntu:24.04"
export PACKAGES="autoconf python3-pip python3-zmq"
export PIP_PACKAGES="--break-system-packages pycapnp sympy"
export GOAL="install"
export BITCOIN_CONFIG="\
  -DBUILD_GUI=ON \
  -DBUILD_GUI_TESTS=ON \
  -DENABLE_IPC=ON \
  -DBUILD_KERNEL_LIB=OFF \
  -DBUILD_UTIL_CHAINSTATE=OFF \
  -DBUILD_FUZZ_BINARY=OFF \
  -DBUILD_BENCH=OFF \
  -DREDUCE_EXPORTS=ON \
"
