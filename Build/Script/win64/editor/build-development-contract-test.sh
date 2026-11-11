#!/usr/bin/env bash
# Exercise project routing and shared argument construction without Unreal tools.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_TEST_ROOT="$(cd "${SCRIPT_DIR}/../../../.." && pwd)"
export KANOBUILD_PIXI_ACTIVATION_DONE=1
source "${SCRIPT_DIR}/build_development.sh"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

build_prepare_context() {
    [[ "${KANOBUILD_CONTEXT_PREPARED:-}" != "1" ]] || return 0
    PROJECT_ROOT="${PROJECT_TEST_ROOT}"
    PROJECT_FILE="${PROJECT_ROOT}/HorizonRPGDemo.uproject"
    PROJECT_NAME=HorizonRPGDemo
    UNREAL_ENGINE_ROOT='H:/EpicGames/Installed/UE_5.9'
    GRAPH_PATH="${PROJECT_ROOT}/Build/Base/Graph/Matrix/win64-win64.xml"
    ARCHIVE_DIR="${PROJECT_ROOT}/Intermediate/BuildArtifacts/Editor"
    KANOBUILD_CONTEXT_PREPARED=1
}
build_write_archive_metadata() { :; }
build_to_engine_arg_path() { printf '%s\n' "$1"; }
build_editor_output_workspace_root() { printf '%s\n' "$1"; }
build_has_external_unreal_header_tool_target() { return 1; }
build_xge_control_worker_graph_arg() { :; }
build_is_source_build() { return 1; }
build_is_msys() { return 0; }
build_native_path() { printf '%s\n' "$1"; }
build_prepare_system_dotnet_sdk_env() { :; }
build_autosdk_preferred_toolchain_preflight() { :; }
build_run_buildgraph_with_toolchain_guard() { captured_args=("$@"); }
build_log() { :; }

unset KANOBUILD_DRY_RUN KANOBUILD_GRAPH_BRANCH KANOBUILD_GRAPH_UPROJECT_PATH
unset KANOBUILD_GRAPH_IS_FOREIGN_PROJECT KANOBUILD_GRAPH_NUSPEC_PATH
unset KANOBUILD_UBT_ARGS PROJECT_UBT_ARGS
export KANOBUILD_PROJECT_ROOT="${PROJECT_TEST_ROOT}"
expected_graph="$(resolve_build_editor_and_tools_buildgraph_path 'unused-engine-root')"
expected_graph_forward="${expected_graph//\\//}"
[[ "${expected_graph_forward}" == *'/Build/Base/Graph/BuildEditorAndTools.xml' ]] ||
    fail "expected the existing pinned editor graph, got ${expected_graph}"
grep -Fq 'Aggregate Name="CompileEditorOnly"' "${expected_graph_forward}" ||
    fail 'pinned editor graph lacks CompileEditorOnly'

for target in default CompileEditorOnly BuildEditor; do
    unset KANOBUILD_CONTEXT_PREPARED BUILD_GRAPH_TARGET
    if [[ "${target}" != default ]]; then
        BUILD_GRAPH_TARGET="${target}"
    fi
    captured_args=()
    horizon_build_editor_development -lane-probe
    expected_target="${target}"
    [[ "${target}" != default ]] || expected_target=CompileEditorOnly
    printf '%s\n' "${captured_args[@]}" | grep -Fxq -- "-Target=${expected_target}" ||
        fail "wrong target for ${target}"
    printf '%s\n' "${captured_args[@]}" | grep -Fxq -- "-Script=${expected_graph}" ||
        fail "shared build_run_editor lost the selected editor graph for ${target}"
    printf '%s\n' "${captured_args[@]}" | grep -Fxq -- '-Set:TargetPlatforms=Win64' ||
        fail "editor graph did not select plural TargetPlatforms for ${target}"
    if printf '%s\n' "${captured_args[@]}" | grep -Fxq -- '-Set:TargetPlatform=Win64'; then
        fail "editor graph received the matrix-only TargetPlatform option for ${target}"
    fi
    printf '%s\n' "${captured_args[@]}" | grep -Fxq -- '-lane-probe' ||
        fail "project entrypoint dropped caller arguments for ${target}"
done

echo 'PASS: build-development-contract-test'
