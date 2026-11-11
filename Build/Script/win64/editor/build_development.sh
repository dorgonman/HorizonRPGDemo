#!/usr/bin/env bash
# HorizonRPGDemo - Win64 Editor build with the pinned shared build scripts.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../../../../Build/Base/Script/common.sh"

horizon_build_editor_development() {
    HOST_PLATFORM="${HOST_PLATFORM:-Win64}"
    TARGET_PLATFORM="${TARGET_PLATFORM:-Win64}"
    EDITOR_CONFIGURATION="${EDITOR_CONFIGURATION:-Development}"
    BUILD_GRAPH_TARGET="${BUILD_GRAPH_TARGET:-CompileEditorOnly}"
    export HOST_PLATFORM TARGET_PLATFORM EDITOR_CONFIGURATION BUILD_GRAPH_TARGET

    build_prepare_context
    # The pinned Base routes CompileEditorOnly through its platform matrix.
    # Select its existing editor graph explicitly without changing the Base pin.
    if [[ "${BUILD_GRAPH_TARGET}" == "CompileEditorOnly" ]]; then
        GRAPH_PATH="$(resolve_build_editor_and_tools_buildgraph_path "${UNREAL_ENGINE_ROOT}")"
    fi
    build_run_editor "$@"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    horizon_build_editor_development "$@"
fi
