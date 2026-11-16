#!/usr/bin/env bash
# HorizonRPGDemo - resolution shim for the shared Jenkins Gauntlet entrypoint.
#
# WHY this file exists
# --------------------
# The shared library resolves the Win64 standalone Gauntlet entrypoint with
# scriptRoot = config.scriptRoot ('Build' in .jenkins/config.groovy) and this order:
#
#   1. <projectRoot>/<scriptRoot>/platform/win64/standalone/gauntlet/<entrypoint>.sh
#      -> Build/platform/win64/standalone/gauntlet/<entrypoint>.sh   (this shim)
#   2. <projectRoot>/<scriptRoot>/Base/Script/platform/win64/standalone/gauntlet/<entrypoint>.sh
#      -> Build/Base/Script/... (shared default, would win without this shim)
#   3. <scriptRoot>/platform/... and <scriptRoot>/Base/Script/platform/...
#
# Candidate 2 is the shared single-process default and candidate 1 is checked first,
# so a product entrypoint under Build/Script/platform/... is never selected while
# scriptRoot stays 'Build'. This shim is therefore the only product-side hook that
# the shared lookup actually reaches; it delegates to the canonical product entrypoint:
#
#   Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_opencppcoverage.sh
#
# which runs the eight authored fresh-process isolation shards (see
# Build/Script/lib/horizon_rpg_shard_runner.sh and Build/Script/Validation/ue59-default-shards.json).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
exec bash "${SCRIPT_DIR}/../../../../Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_opencppcoverage.sh" "$@"
