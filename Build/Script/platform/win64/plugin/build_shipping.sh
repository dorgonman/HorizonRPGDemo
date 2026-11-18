#!/usr/bin/env bash
# HorizonRPGDemo - canonical CI entrypoint for the Win64 plugin Shipping build.
#
# The Jenkins shared library resolves the plugin build entrypoint in this order:
#   1. Build/Script/platform/<platform>/<flow>/<variant>.sh   (project override)
#   2. Build/Base/Script/platform/<platform>/<flow>/<variant>.sh (shared default)
# so this file is the project override that Jenkins Build/Shipping actually runs.
#
# The shared default packages every *.uplugin found under Plugins/. That is
# wrong for this product: Plugins/GameFeatures/* are game features and
# Plugins/HorizonDlcSnapshotFixture is a test-only fixture that declares a
# dependency on the HorizonRPG submodule plugin. UAT BuildPlugin builds each
# descriptor in a temporary HostProject that cannot resolve that dependency,
# so the Shipping build failed with:
#   Unable to find plugin 'HorizonRPG' (referenced via UnrealEditor command
#   line -> HorizonDlcSnapshotFixture.uplugin)
# (Jenkins Build/Shipping #102 on UE 5.9).
#
# The shippable plugin set for this product is exactly HorizonRPG, matching
# .jenkins/config.groovy pluginValidationPaths.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
source "${SCRIPT_DIR}/../../../../Base/Script/common.sh"

HOST_PLATFORM="${HOST_PLATFORM:-Win64}"
TARGET_PLATFORM="${TARGET_PLATFORM:-Win64}"
TARGET_CONFIGURATION="${TARGET_CONFIGURATION:-Shipping}"

# Shippable plugin allow-list (project-relative descriptor paths).
HORIZONRPG_PLUGIN_REL="Plugins/HorizonRPG/HorizonRPG.uplugin"

build_find_plugins() {
    local project_root="${1:-$(build_project_root)}"
    local requested_path requested_rel

    requested_path="${KANOBUILD_PLUGIN_PATH:-${PLUGIN_PATH:-}}"
    if [[ -n "${requested_path}" ]]; then
        # Normalize the requested descriptor to a project-relative path.
        requested_rel="${requested_path}"
        case "${requested_rel}" in
            "${project_root}"/*) requested_rel="${requested_rel#"${project_root}"/}" ;;
        esac
        requested_rel="${requested_rel//\\//}"
        if [[ "${requested_rel}" != "${HORIZONRPG_PLUGIN_REL}" ]]; then
            echo "ERROR: plugin '${requested_rel}' is not part of the HorizonRPGDemo shippable plugin allow-list (${HORIZONRPG_PLUGIN_REL})." >&2
            echo "       Test-only descriptors such as Plugins/HorizonDlcSnapshotFixture must never be packaged for Shipping." >&2
            return 1
        fi
    fi

    if [[ -f "${project_root}/${HORIZONRPG_PLUGIN_REL}" ]]; then
        printf '%s\n' "${project_root}/${HORIZONRPG_PLUGIN_REL}"
    else
        echo "ERROR: HorizonRPG not found at ${project_root}/${HORIZONRPG_PLUGIN_REL}" >&2
        return 1
    fi
}

# The plugin build works in a temporary HostProject below
# Intermediate/BuildPlugin/<plugin>. The shared workspace keeps that tree from an
# earlier run, and UAT then fails while it copies the plugin intermediates into
# it with "SafeCopyFile Exception ... access denied" (Jenkins Build/Shipping
# #106 on UE 5.9). Start every plugin build from a clean staging tree.
plugin_archive_root="$(build_project_root)/Intermediate/BuildPlugin"
if [[ -d "${plugin_archive_root}" ]]; then
    echo "Plugin build: removing the stale plugin staging tree ${plugin_archive_root}"
    rm -rf -- "${plugin_archive_root}"
fi

build_run_plugin "$@"
