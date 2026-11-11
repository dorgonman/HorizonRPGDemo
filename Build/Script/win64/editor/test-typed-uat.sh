#!/usr/bin/env bash
# Preserve shared Gauntlet behavior and replace only the native UAT transport.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../../../../Build/Base/Script/common.sh"

case "${KANOBUILD_TYPED_UAT_MODE:-}" in
    collect|run) ;;
    *) echo 'KANOBUILD_TYPED_UAT_MODE must be collect or run.' >&2; exit 2 ;;
esac
[[ -n "${KANOBUILD_TYPED_UAT_PROOF:-}" ]] || {
    echo 'KANOBUILD_TYPED_UAT_PROOF is required.' >&2
    exit 2
}

build_run_uat() {
    local selected_engine helper_path typed_status=0
    selected_engine="$(build_native_path "$1")"
    shift
    helper_path="$(build_native_path "${SCRIPT_DIR}/run-uat-typed.py")"
    # Disable MSYS conversion only at this Python boundary; UAT argv is opaque.
    MSYS2_ARG_CONV_EXCL='*' MSYS_NO_PATHCONV=1 build_python \
        "${helper_path}" "${KANOBUILD_TYPED_UAT_MODE}" \
        --engine-root "${selected_engine}" --proof "${KANOBUILD_TYPED_UAT_PROOF}" \
        -- "$@" || typed_status=$?
    if [[ "${KANOBUILD_TYPED_UAT_MODE}" == collect ]]; then
        build_log 'Typed UAT collect-only exit; no Unreal execution or post-run reporting.'
        exit "${typed_status}"
    fi
    return "${typed_status}"
}

export HOST_PLATFORM=Win64 TARGET_PLATFORM=Win64 TARGET_CONFIGURATION=Development
export KANOBUILD_GAUNTLET_BUILD_KIND=Editor
export KANOBUILD_GAUNTLET_TEST_BUILD_PATH=-build=editor
export KANOBUILD_GAUNTLET_ENABLE_COVERAGE=false KANOBUILD_RENDER_REPORTS=1
build_run_gauntlet_test "$@"
