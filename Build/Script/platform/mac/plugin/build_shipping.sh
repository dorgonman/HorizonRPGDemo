#!/usr/bin/env bash
# HorizonRPGDemo - canonical CI entrypoint for the macOS plugin Shipping build.
#
# Delegates to the existing macOS remote-build entrypoint so the shippable
# plugin allow-list stays defined in one place.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
exec bash "${SCRIPT_DIR}/../../../mac/plugin/shipping.sh" "$@"
