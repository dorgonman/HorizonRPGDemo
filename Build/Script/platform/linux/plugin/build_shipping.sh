#!/usr/bin/env bash
# HorizonRPGDemo - canonical CI entrypoint for the Linux plugin Shipping build.
#
# Delegates to the existing Linux entrypoint so the shippable plugin
# allow-list stays defined in one place.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
exec bash "${SCRIPT_DIR}/../../../linux/plugin/shipping.sh" "$@"
