#!/usr/bin/env bash
# HorizonRPGDemo - product override for the Win64 standalone Gauntlet test with OpenCppCoverage.
#
# Same fresh-process shard contract as the MSVC coverage override
# (Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_msvc_coverage.sh);
# only the coverage provider differs. See that file and
# Build/Script/lib/horizon_rpg_shard_runner.sh for the WHY behind the eight-shard model.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
source "${SCRIPT_DIR}/../../../../../Base/Script/common.sh"
source "${SCRIPT_DIR}/../../../../lib/horizon_rpg_shard_runner.sh"

HOST_PLATFORM="${HOST_PLATFORM:-Win64}"
TARGET_PLATFORM="${TARGET_PLATFORM:-Win64}"
TARGET_CONFIGURATION="${TARGET_CONFIGURATION:-Development}"
KANOBUILD_GAUNTLET_BUILD_KIND="Standalone"
KANOBUILD_GAUNTLET_TEST_BUILD_PATH="${KANOBUILD_GAUNTLET_TEST_BUILD_PATH:--build=local}"
KANOBUILD_GAUNTLET_ENABLE_COVERAGE="${KANOBUILD_GAUNTLET_ENABLE_COVERAGE:-true}"

export KANOBUILD_FORCE_OPENCPPCOVERAGE="1"
export HOST_PLATFORM TARGET_PLATFORM TARGET_CONFIGURATION
export KANOBUILD_GAUNTLET_BUILD_KIND KANOBUILD_GAUNTLET_TEST_BUILD_PATH KANOBUILD_GAUNTLET_ENABLE_COVERAGE
export KANOBUILD_RENDER_REPORTS=1

build_log "Entry script: ${BASH_SOURCE[0]}"
build_log "Entry env: HOST_PLATFORM=${HOST_PLATFORM} TARGET_PLATFORM=${TARGET_PLATFORM} TARGET_CONFIGURATION=${TARGET_CONFIGURATION}"
build_log "Entry env: KANOBUILD_GAUNTLET_BUILD_KIND=${KANOBUILD_GAUNTLET_BUILD_KIND} KANOBUILD_GAUNTLET_TEST_BUILD_PATH=${KANOBUILD_GAUNTLET_TEST_BUILD_PATH} KANOBUILD_GAUNTLET_ENABLE_COVERAGE=${KANOBUILD_GAUNTLET_ENABLE_COVERAGE}"

horizon_rpg_run_shard_suite "$@"
