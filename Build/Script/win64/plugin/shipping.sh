#!/usr/bin/env bash
# HorizonRPGDemo - Win64 plugin Shipping build (legacy local entrypoint).
#
# The canonical entrypoint used by Jenkins is
# Build/Script/platform/win64/plugin/build_shipping.sh, because the shared
# library resolves the project override at that path first. This legacy path
# stays for local usage and delegates to the canonical script so both share a
# single shippable-plugin allow-list.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
exec bash "${SCRIPT_DIR}/../../platform/win64/plugin/build_shipping.sh" "$@"
