#!/usr/bin/env bash
# HorizonRPGDemo - product override for the Win64 standalone Gauntlet test with MSVC coverage.
#
# The Jenkins shared library resolves the standalone Gauntlet entrypoint with
# scriptRoot = config.scriptRoot ('Build' in .jenkins/config.groovy) and checks
# "<projectRoot>/Build/platform/win64/standalone/gauntlet/<entrypoint>.sh" BEFORE
# "<projectRoot>/Build/Base/Script/platform/win64/standalone/gauntlet/<entrypoint>.sh".
# The shared single-process default therefore wins over anything stored under
# Build/Script/platform/...; the reachable product hook is the thin shim in
# Build/platform/win64/standalone/gauntlet/, which delegates to this file.
#
# WHY the shared default is not enough
# -----------------------------------
# The shared default runs ONE standalone client process with the broad
# "StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests" filter.
# That process cannot host the UE 5.9 default Client corpus:
#   * Plugin.HorizonRPG.GameItem.DefinitionValidation.* replaces and then removes the
#     singleton provider hook and leaves the governed roots blocked, so every later
#     case in the same process sees DR_GameItem:DLC01_Weapon01 with
#     Availability=0/Row=0/Owner=0 (Jenkins Build/Development #136, Build/Test #65).
#   * The map-scoped tests load RPGDemo_Main 48 times and that map auto-activates
#     HorizonRPGDemoDLC01, so the 22 real-DLC fixtures entered in the Active state
#     instead of the Registered state they require.
# The product already validated the eight-shard, fresh-process model locally
# (docs/ue5.9-validation.md, reports r12-r19, 807/807).
#
# This override therefore runs each manifest shard in its own fresh client process with
# that shard's Automation filter and the neutral MainMenu map, and then publishes the
# single canonical node report the CI contract expects.
#
# The shared default masks Gauntlet test-failure exit code 152. This override does NOT:
# the exact 807-name union gate decides the lane status, so a failing case fails the job.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
# From Build/Script/platform/win64/standalone/gauntlet/, go up to Build/,
# then down to Build/Base/Script/common.sh.
source "${SCRIPT_DIR}/../../../../../Base/Script/common.sh"
# Product-owned fresh-process shard runner.
source "${SCRIPT_DIR}/../../../../lib/horizon_rpg_shard_runner.sh"

HOST_PLATFORM="${HOST_PLATFORM:-Win64}"
TARGET_PLATFORM="${TARGET_PLATFORM:-Win64}"
TARGET_CONFIGURATION="${TARGET_CONFIGURATION:-Development}"
KANOBUILD_GAUNTLET_BUILD_KIND="Standalone"
KANOBUILD_GAUNTLET_TEST_BUILD_PATH="${KANOBUILD_GAUNTLET_TEST_BUILD_PATH:--build=local}"
KANOBUILD_GAUNTLET_ENABLE_COVERAGE="${KANOBUILD_GAUNTLET_ENABLE_COVERAGE:-true}"

# Force Microsoft CodeCoverage (disable the OpenCppCoverage fallback), matching the
# shared default this override replaces.
export KANOBUILD_FORCE_OPENCPPCOVERAGE="0"
export HOST_PLATFORM TARGET_PLATFORM TARGET_CONFIGURATION
export KANOBUILD_GAUNTLET_BUILD_KIND KANOBUILD_GAUNTLET_TEST_BUILD_PATH KANOBUILD_GAUNTLET_ENABLE_COVERAGE
export KANOBUILD_RENDER_REPORTS=1

build_log "Entry script: ${BASH_SOURCE[0]}"
build_log "Entry env: HOST_PLATFORM=${HOST_PLATFORM} TARGET_PLATFORM=${TARGET_PLATFORM} TARGET_CONFIGURATION=${TARGET_CONFIGURATION}"
build_log "Entry env: KANOBUILD_GAUNTLET_BUILD_KIND=${KANOBUILD_GAUNTLET_BUILD_KIND} KANOBUILD_GAUNTLET_TEST_BUILD_PATH=${KANOBUILD_GAUNTLET_TEST_BUILD_PATH} KANOBUILD_GAUNTLET_ENABLE_COVERAGE=${KANOBUILD_GAUNTLET_ENABLE_COVERAGE}"

horizon_rpg_run_shard_suite "$@"
