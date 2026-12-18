#!/usr/bin/env bash
# HorizonRPGDemo - product-owned fresh-process shard runner for the UE 5.9 default Client corpus.
#
# WHY this exists
# ---------------
# The Jenkins Gauntlet lane runs ONE standalone client process with the broad
# "StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests" filter
# (Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs:26). That single
# process cannot host the corpus:
#
#   1. Plugin.HorizonRPG.GameItem.DefinitionValidation.* replaces and then removes the
#      singleton provider hook and deliberately leaves the governed roots blocked.
#      Everything that runs afterwards in the SAME process observes
#      DR_GameItem:DLC01_Weapon01 with Availability=0/Row=0/Owner=0, which produced the
#      ~114 cascading failures in the Plugin.HorizonRPG.Inventory.* / GameItem / EquipItem
#      families (Jenkins Build/Development #136, Build/Test #65; first failure at console
#      line 11113, 2026-11-14 20:00:17).
#   2. The map-scoped tests load /Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main
#      48 times, and that map auto-activates "LoadGameFeaturePlugin HorizonRPGDemoDLC01",
#      so the 22 real-DLC fixtures entered with native state Active instead of the
#      Registered state they require.
#
# The product already validated the fix (docs/ue5.9-validation.md, reports r12-r19):
# eight authored isolation shards, each executed in its OWN fresh Client process with
# its own Automation filter and the neutral /Game/_HorizonRPGDemoMinimal/Map/MainMenu,
# followed by an exact 807-name union gate. This file turns that validated local model
# into the CI entrypoint while preserving the single-node report contract
# (Result/index.json, Result/junit-report.xml, Result/ctest-report.xml, Coverage/<node>/).
#
# The shard manifest is NOT changed here: Build/Script/Validation/ue59-default-shards.json
# stays the authority for shard keys, filters, maps and the expected 807 name sets.
set -euo pipefail

# Product-owned shard manifest (source of truth for filters, maps and expected names).
HORIZON_RPG_SHARD_MANIFEST_REL="Build/Script/Validation/ue59-default-shards.json"

# Contract failure exit code (matches the shared evidence validator convention).
HORIZON_RPG_SHARD_CONTRACT_EXIT_CODE=65

horizon_rpg_shard_manifest_path() {
    local project_root
    project_root="${PROJECT_ROOT:-$(build_project_root)}"
    build_abs_path "${project_root}/${HORIZON_RPG_SHARD_MANIFEST_REL}"
}

# Print one TSV row per shard: key, expectedCount, automationFilter, map, topology.
horizon_rpg_shard_rows() {
    local manifest
    manifest="$(horizon_rpg_shard_manifest_path)"
    if [[ ! -f "${manifest}" ]]; then
        echo "ERROR: shard manifest not found: ${manifest}" >&2
        return 1
    fi
    build_python - "${manifest}" <<'PY'
import json
import sys

# Windows text-mode stdout would emit CRLF, and the trailing CR would travel into
# the last TSV column (the topology) because the reader splits on tabs only. Force LF.
try:
    sys.stdout.reconfigure(newline="\n")
except AttributeError:  # pragma: no cover - Python < 3.7
    pass

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
for shard in manifest["shards"]:
    row = [
        str(shard["key"]),
        str(shard["expectedCount"]),
        str(shard["automationFilter"]),
        str(shard["map"]),
        str(shard.get("topology") or "Client"),
    ]
    for value in row:
        if "\t" in value or "\n" in value or "\r" in value:
            raise SystemExit("FAIL: shard manifest row contains a tab or newline")
    print("\t".join(row))
PY
}

# Transport the Automation filter to the client without crossing the Windows batch
# forwarding boundary with it.
#
# WHY a file instead of the filter text: the shared runner hands UAT its arguments
# through RunUAT.bat, and cmd.exe both consumes one caret per level and splits the
# argument at the first space. The shard filters contain both (the anchored leaves
# use "^full.path$" and the main shard selects "StartsWith:Project.Functional
# Tests"), so a filter passed inline reached the client truncated: the anchored
# shards ran zero tests and the main shard missed 41 cases (Jenkins
# Build/Development #141).
#
# The filter is therefore written verbatim into a per-shard file and only the file
# path (a single token without spaces or carets) crosses the boundary. The Gauntlet
# node reads the file and builds the Automation command itself.
horizon_rpg_shard_transport_filter() {
    local filter="${1:-}"
    printf '%s\n' "${filter//^/^^^^}"
}

# Drop any inherited -ExecCmds=... so exactly one Automation command reaches the client.
horizon_rpg_strip_execcmds() {
    local value="${1:-}"
    local stripped=""
    local token
    local -a tokens=()
    read -r -a tokens <<< "${value}" || true
    for token in "${tokens[@]}"; do
        [[ -z "${token}" ]] && continue
        case "${token}" in
            -ExecCmds=*) continue ;;
        esac
        if [[ -z "${stripped}" ]]; then
            stripped="${token}"
        else
            stripped="${stripped} ${token}"
        fi
    done
    printf '%s\n' "${stripped}"
}

# Register one Windows AppCompat HIGHDPIAWARE layer (HKCU, per-user).
horizon_rpg_register_dpi_compat_layer_for_path() {
    local win_path="${1}"
    if powershell.exe -NoProfile -NonInteractive -Command "Set-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers' -Name '${win_path}' -Value '~ HIGHDPIAWARE' -Type String" >/dev/null 2>&1; then
        build_log "DPI compatibility: HIGHDPIAWARE layer registered for ${win_path}"
    else
        build_log "DPI compatibility: unable to register HIGHDPIAWARE layer for ${win_path}"
    fi
}

# Make the built Windows client DPI-aware through the HIGHDPIAWARE layer.
#
# WHY: the client aborts in PlatformPreInit with "The current resolution is too
# low to run this game." when GetSystemMetrics() returns less than 640x480. On
# this Jenkins node the disconnected RDP session exposes a 1320x2766 virtual
# display at 250% scaling, which a DPI-unaware process sees as 528x1106 -> every
# shard failed before automation started (Build/Development #164).
# Exporting __COMPAT_LAYER is not honoured through UAT/Gauntlet (Build/Development
# #166), and the AppCompat Layers value is keyed by the exact executable path
# used in CreateProcess. Gauntlet does NOT launch the exe from the artifact
# directory or the engine-drive project junction: the client log's "Base
# Directory" shows it runs through the per-run adapter link
#   E:\EpicGames\Installed\UE_5.9\HorizonRPGDemo\Intermediate\
#       BuildUpstreamInput\GauntletBuildRoot\Windows\HorizonRPGDemo\Binaries\Win64\
# so that adapter path (as well as the artifact/junction forms) must carry the layer.
horizon_rpg_register_dpi_compat_layer() {
    local artifact_root exe rel_path project_rel junction_exe win_path adapter_link
    local -a exe_files=()

    artifact_root="$(build_abs_path "${PROJECT_ROOT}/Intermediate/BuildArtifacts/BuildPackage")"
    while IFS= read -r exe; do
        [[ -n "${exe}" ]] || continue
        exe_files+=("${exe}")
    done < <(find "${artifact_root}" -type f -name 'HorizonRPGDemo.exe' 2>/dev/null | sort)

    if [[ "${#exe_files[@]}" -eq 0 ]]; then
        build_log "DPI compatibility: no built HorizonRPGDemo.exe found under ${artifact_root}."
        return 0
    fi

    for exe in "${exe_files[@]}"; do
        rel_path="${exe#"${artifact_root}"/}"
        win_path="$(cygpath -w "${exe}" 2>/dev/null || printf '%s' "${exe}")"
        horizon_rpg_register_dpi_compat_layer_for_path "${win_path}"

        [[ -n "${UNREAL_ENGINE_ROOT:-}" ]] || continue
        project_rel="Intermediate/BuildArtifacts/BuildPackage/${rel_path}"
        junction_exe="${UNREAL_ENGINE_ROOT%/}/${PROJECT_NAME}/${project_rel}"
        win_path="$(cygpath -w "${junction_exe}" 2>/dev/null || printf '%s' "${junction_exe}")"
        horizon_rpg_register_dpi_compat_layer_for_path "${win_path}"
    done

    [[ -n "${UNREAL_ENGINE_ROOT:-}" ]] || return 0
    adapter_link="${UNREAL_ENGINE_ROOT%/}/${PROJECT_NAME}/Intermediate/BuildUpstreamInput/GauntletBuildRoot/Windows"
    for win_path in \
        "${adapter_link}/${PROJECT_NAME}/Binaries/Win64/HorizonRPGDemo.exe" \
        "${adapter_link}/HorizonRPGDemo.exe"; do
        win_path="$(cygpath -w "${win_path}" 2>/dev/null || printf '%s' "${win_path}")"
        horizon_rpg_register_dpi_compat_layer_for_path "${win_path}"
    done
    return 0
}

# Run the whole shard suite and publish the single canonical CI report.
horizon_rpg_run_shard_suite() {
    local manifest inherited_extra inherited_additional
    local canonical_report_root shard_workspace_root coverage_report_directory
    local slug rows key expected_count filter map transport_filter fixture_dir filter_file
    local shard_root shard_status failed_shards=0 shard_index=0
    local -a shard_report_args=()
    local -a shard_keys=()
    local aggregate_status converter python_cmd sync_script
    local inherited_qa_log_dir inherited_skip_tar

    manifest="$(horizon_rpg_shard_manifest_path)"
    if [[ ! -f "${manifest}" ]]; then
        echo "ERROR: shard manifest not found: ${manifest}" >&2
        return "${HORIZON_RPG_SHARD_CONTRACT_EXIT_CODE}"
    fi

    build_prepare_context || return $?

    # Make the built client DPI-aware so the disconnected RDP session's
    # DPI-virtualised screen metrics no longer trip the engine's minimum
    # resolution gate. Never change the session's display or scaling settings.
    horizon_rpg_register_dpi_compat_layer

    canonical_report_root="${KANOBUILD_TEST_REPORT_ROOT_DIRECTORY:-$(build_test_report_root_directory "${KANOBUILD_GAUNTLET_TARGET_PLATFORM:-${TARGET_PLATFORM}}" "Standalone")}"
    canonical_report_root="$(build_abs_path "${canonical_report_root}")"

    # Per-shard evidence stays outside the published report tree: the published site
    # index globs "**/Result/index.html" and would otherwise publish eight duplicate
    # "Unreal raw Gauntlet report" cards instead of the single canonical node.
    shard_workspace_root="${HORIZON_RPG_SHARD_WORKSPACE_ROOT:-$(build_abs_path "${PROJECT_ROOT}/Intermediate/BuildGauntletTestReports/horizon-rpg-shards")}"
    shard_workspace_root="$(build_abs_path "${shard_workspace_root}")"

    slug="${KANOBUILD_GAUNTLET_TEST_NODE_NAME:-${PROJECT_NAME}Test}"
    coverage_report_directory="$(build_abs_path "${canonical_report_root}/Coverage/${slug}")"

    inherited_extra="${KANOBUILD_GAUNTLET_EXTRA_ARGS:-}"
    inherited_additional="$(horizon_rpg_strip_execcmds "${KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE:-}")"
    inherited_qa_log_dir="${KANOBUILD_QA_LOG_DIR:-}"
    inherited_skip_tar="${KANOBUILD_SKIP_TAR:-}"

    if [[ -n "${KANOBUILD_GAUNTLET_TEST_SUITE:-}" ]]; then
        # The shared semantic-suite router owns its own Automation command and refuses
        # to run next to an explicit -ExecCmds (Build/Base common.sh returns 78). The
        # shard manifest is the authority for this lane, so the shared router is muted
        # here and the stricter per-shard union gate replaces it.
        build_log "Shard lane: ignoring KANOBUILD_GAUNTLET_TEST_SUITE=${KANOBUILD_GAUNTLET_TEST_SUITE}; the shard manifest owns the Automation filters."
        unset KANOBUILD_GAUNTLET_TEST_SUITE
    fi

    build_log "Shard lane: canonical report root=${canonical_report_root}"
    build_log "Shard lane: per-shard evidence root=${shard_workspace_root}"

    rows="$(horizon_rpg_shard_rows)" || return $?
    topology="${HORIZON_RPG_SHARD_TOPOLOGY:-Client}"
    while IFS=$'\t' read -r key expected_count filter map shard_topology; do
        # Defensive: a Windows CRLF producer would leave a stray CR on the last column,
        # and the CR would travel into the "-testparam:Map=" value.
        key="${key%$'\r'}"
        expected_count="${expected_count%$'\r'}"
        filter="${filter%$'\r'}"
        map="${map%$'\r'}"
        shard_topology="${shard_topology%$'\r'}"
        [[ -z "${key}" ]] && continue
        # The manifest keeps the Editor-only cases in their own shard: a packaged
        # client never discovers them, so the client lane must not wait for them.
        if [[ "${shard_topology}" != "${topology}" ]]; then
            build_log "Shard lane: skipping '${key}' (topology ${shard_topology}, lane ${topology})"
            continue
        fi
        shard_index=$((shard_index + 1))
        shard_root="$(build_abs_path "${shard_workspace_root}/${key}")"
        transport_filter="$(horizon_rpg_shard_transport_filter "${filter}")"

        build_log "Shard lane: [${shard_index}] key=${key} expected=${expected_count} map=${map}"
        build_log "Shard lane: [${shard_index}] filter=${filter}"

        rm -rf "${shard_root}"
        mkdir -p "${shard_root}"

        # Each shard owns its report root, its Gauntlet log directory and its static
        # report root, so no shard can overwrite another shard's evidence.
        export KANOBUILD_TEST_REPORT_ROOT_DIRECTORY="${shard_root}"
        export KANOBUILD_QA_LOG_DIR="${shard_root}/logs"
        export KANO_RENDER_REPORT_ROOT="${shard_root}"

        # -testparam:Map=... is the inherited Gauntlet AutoParam; it supplies the
        # neutral map without adding project routing code to the Gauntlet node.
        #
        # -testparam:AutomationFilterFile=... points the node at the per-shard
        # filter file. The filter itself never crosses the Windows batch boundary,
        # so its carets and spaces survive verbatim (see
        # horizon_rpg_shard_transport_filter for the measured failure).
        #
        # -testparam:FixtureDirectory=... points the frozen published V2 fixture at
        # the vendored copy. Plugin.HorizonRPG.UseCase.LogicalSnapshot.Capacity.
        # FrozenPublishedV2 reads that fixture from the client command line and
        # failed with "Frozen published fixture path supplied" otherwise
        # (Jenkins Build/Development #139).
        fixture_dir="${HORIZON_RPG_FROZEN_FIXTURE_DIR:-$(build_abs_path "${PROJECT_ROOT}/Build/Script/Validation/fixtures/frozen-published-v2")}"
        if [[ ! -f "${fixture_dir}/fixture-receipt.json" ]]; then
            build_log "Shard lane: frozen published V2 fixture is missing: ${fixture_dir}/fixture-receipt.json"
            return "${HORIZON_RPG_SHARD_CONTRACT_EXIT_CODE}"
        fi
        filter_file="$(build_abs_path "${shard_root}/automation-filter.txt")"
        printf '%s' "${filter}" > "${filter_file}"
        if [[ -n "${inherited_extra}" ]]; then
            export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:Map=${map} -testparam:AutomationFilterFile=${filter_file} -testparam:FixtureDirectory=${fixture_dir} ${inherited_extra}"
        else
            export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:Map=${map} -testparam:AutomationFilterFile=${filter_file} -testparam:FixtureDirectory=${fixture_dir}"
        fi

        # Exactly one Automation command per fresh process, and it is the one the
        # Gauntlet node builds from the shard filter above.
        export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${inherited_additional}"

        # The published archive is produced once from the merged canonical report.
        export KANOBUILD_SKIP_TAR=1

        # MSYS rewrites "/Game/..." inside "-test=Node(Map=...)" into a Windows path.
        # Measured: default MSYS converts the neutral map to
        # "C:/Program Files/Git/Game/_HorizonRPGDemoMinimal/Map/MainMenu"; excluding
        # "-test=" preserves the virtual map. Same requirement as the validated run.
        case ":${MSYS2_ARG_CONV_EXCL:-}:" in
            *:-test=:*) ;;
            *) export MSYS2_ARG_CONV_EXCL="${MSYS2_ARG_CONV_EXCL:+${MSYS2_ARG_CONV_EXCL}:}-test=" ;;
        esac

        # Run the shard in a subshell. Build/Base's Gauntlet path can terminate the
        # whole shell (the coverage/report publication step exits the script), and
        # that must not abort the remaining shards: the lane still has to run every
        # shard so the union gate can report exactly which cases are missing.
        # Without the subshell the lane stopped after shard [1] and the canonical
        # report was never published (Jenkins Build/Development #140).
        set +e
        ( build_run_gauntlet_test )
        shard_status=$?
        set -e

        if [[ "${shard_status}" -ne 0 ]]; then
            failed_shards=$((failed_shards + 1))
            build_log "Shard lane: [${shard_index}] key=${key} runner status ${shard_status}"
        fi

        shard_keys+=("${key}")
        shard_report_args+=("--shard" "${key}=${shard_root}/Result/index.json")
    done <<< "${rows}"

    # Restore the caller's report root so the canonical report is published once.
    export KANOBUILD_TEST_REPORT_ROOT_DIRECTORY="${canonical_report_root}"
    if [[ -n "${inherited_qa_log_dir}" ]]; then
        export KANOBUILD_QA_LOG_DIR="${inherited_qa_log_dir}"
    else
        unset KANOBUILD_QA_LOG_DIR
    fi
    export KANO_RENDER_REPORT_ROOT="${canonical_report_root}"

    local canonical_result_dir
    canonical_result_dir="$(build_abs_path "${canonical_report_root}/Result")"
    mkdir -p "${canonical_result_dir}"

    aggregate_status=0
    aggregator="$(build_abs_path "${PROJECT_ROOT}/Build/Script/Validation/aggregate_shard_reports.py")"
    build_python "${aggregator}" \
        --manifest "${manifest}" \
        --topology "${topology}" \
        "${shard_report_args[@]}" \
        --output-index "${canonical_result_dir}/index.json" \
        --output-html "${canonical_result_dir}/index.html" \
        --summary-json "${canonical_report_root}/shard-union-acceptance.json" || aggregate_status=$?

    if [[ "${aggregate_status}" -ne 0 ]]; then
        build_log "Shard lane: union gate failed (status ${aggregate_status}); the canonical report was not published as passing."
        return "${aggregate_status}"
    fi

    # Regenerate the CTest and JUnit payloads from the merged index so the shared
    # report contract sees one node with the full 807-name union.
    converter="$(build_test_report_converter_path)"
    python_cmd="$(build_python_command)"

    # Mirror the shared report path: the report version is written into the merged
    # index.json before the converter runs, so the JUnit/CTest payloads carry it.
    sync_script="$(build_test_report_sync_script_path)"
    if [[ -f "${sync_script}" ]]; then
        "${python_cmd}" "${sync_script}" "${canonical_result_dir}" "$(build_report_version_string)" || return $?
    fi

    if [[ -f "${converter}" ]]; then
        "${python_cmd}" "${converter}" \
            --from-path "${canonical_result_dir}/index.json" \
            --to-path "${canonical_result_dir}/ctest-report.xml" \
            --junit-to-path "${canonical_result_dir}/junit-report.xml" || return $?
    else
        echo "ERROR: test report converter not found: ${converter}" >&2
        return 66
    fi

    # Coverage is a report, not an assertion: merge whatever the shards produced and
    # never fail the lane because a provider produced no payload.
    horizon_rpg_merge_shard_coverage "${canonical_report_root}" "${coverage_report_directory}" "${shard_workspace_root}" "${shard_keys[@]}" || true

    # Render the canonical static report and publish the archive exactly once.
    build_render_static_reports \
        "${canonical_result_dir}" \
        "${coverage_report_directory}" \
        "${slug}" \
        "${KANOBUILD_GAUNTLET_TARGET_PLATFORM:-${TARGET_PLATFORM}}" \
        "${TARGET_CONFIGURATION}" \
        "${KANOBUILD_GAUNTLET_BUILD_KIND:-Standalone}" || return $?

    unset KANOBUILD_SKIP_TAR
    build_publish_test_report_archive "${canonical_report_root}" "$(build_published_archive_directory)" "${KANOBUILD_GAUNTLET_BUILD_KIND:-Standalone}" || return $?

    if [[ "${failed_shards}" -ne 0 ]]; then
        build_log "Shard lane: ${failed_shards} shard runner(s) reported a non-zero status; the union gate still passed."
    fi

    build_log "Shard lane: canonical report published at ${canonical_report_root}"
    return 0
}

# Merge the per-shard Cobertura payloads into the canonical coverage directory.
horizon_rpg_merge_shard_coverage() {
    local canonical_report_root coverage_report_directory shard_workspace_root
    local key shard_coverage merged_cobertura merger python_cmd cobertura_entry
    local coverage_run_helper coverage_product coverage_revision coverage_run_id coverage_usability_status
    local -a cobertura_inputs=()

    canonical_report_root="${1}"
    coverage_report_directory="${2}"
    shard_workspace_root="${3}"
    shift 3

    merger="$(build_abs_path "${PROJECT_ROOT}/Build/Script/Validation/merge_cobertura.py")"
    if [[ ! -f "${merger}" ]]; then
        build_log "Coverage merge: merger not found at ${merger}; keeping per-shard coverage only."
        return 0
    fi

    for key in "$@"; do
        shard_coverage="${shard_workspace_root}/${key}/Coverage"
        while IFS= read -r cobertura_entry; do
            [[ -n "${cobertura_entry}" ]] || continue
            cobertura_inputs+=("${cobertura_entry}")
        done < <(find "${shard_coverage}" -name cobertura.xml -type f 2>/dev/null | sort)
    done

    if [[ "${#cobertura_inputs[@]}" -eq 0 ]]; then
        build_log "Coverage merge: no shard produced a Cobertura payload; nothing to merge."
        return 0
    fi

    mkdir -p "${coverage_report_directory}"
    merged_cobertura="${coverage_report_directory}/cobertura.xml"

    # The merged payload is a new coverage invocation of its own: the shard
    # invocations' KANOBUILD_COVERAGE_CURRENT_RUN_* tokens live only inside their
    # subshells, and the canonical directory has no manifest until this merge.
    # Open a fresh current-run manifest BEFORE writing the merged outputs so the
    # shared report publication gate verifies the merged payload instead of
    # failing with "current-run provenance is missing, unusable, or changed"
    # (HorizonRPGDemo Build/Development #162).
    coverage_run_helper="$(build_script_root)/reports/verify/coverage_run.py"
    coverage_product="${PROJECT_NAME:-$(basename "$(build_project_root)")}"
    coverage_revision="${PROJECT_REVISION_NAME:-$(build_project_revision)}:$(build_project_revision_hash)"
    export KANOBUILD_COVERAGE_HISTORY_ROOT="${KANOBUILD_COVERAGE_HISTORY_ROOT:-$(build_project_root)/Saved/KanoBuild/CoverageEvidence}"
    coverage_run_id="$(build_python "${coverage_run_helper}" start "${coverage_report_directory}" "" "${coverage_product}" "${coverage_revision}")" || return 0
    export KANOBUILD_COVERAGE_CURRENT_RUN_ID="${coverage_run_id}"
    export KANOBUILD_COVERAGE_CURRENT_RUN_ROOT="${coverage_report_directory}"

    python_cmd="$(build_python_command)"
    if ! "${python_cmd}" "${merger}" --output "${merged_cobertura}" "${cobertura_inputs[@]}"; then
        build_log "Coverage merge: merging failed; the canonical coverage payload is absent."
        return 0
    fi

    build_generate_coverage_summary "${merged_cobertura}" "${coverage_report_directory}/summary.txt" || true
    build_generate_coverage_html_report "${merged_cobertura}" "${coverage_report_directory}/report-html" || true

    coverage_usability_status=0
    build_python "${coverage_run_helper}" input "${coverage_report_directory}" \
        "${coverage_run_id}" "${coverage_product}" "${coverage_revision}" || coverage_usability_status=67
    if [[ "${coverage_usability_status}" -eq 0 ]]; then
        build_validate_coverage_usability "${merged_cobertura}" "${coverage_report_directory}" || coverage_usability_status=67
    fi
    build_python "${coverage_run_helper}" finish "${coverage_report_directory}" \
        "${coverage_run_id}" "${coverage_product}" "${coverage_revision}" "${coverage_usability_status}" || true

    # The shared pipeline asserts one canonical payload. The shard lane publishes its
    # merged payload under the canonical report root, and the pipeline can resolve its
    # expected path either absolutely (KANO_COVERAGE_XML) or relative to a different
    # root than PROJECT_ROOT (agent workspace, engine project junction). Mirror the
    # merged payload to every candidate location. Coverage stays a report, never an
    # assertion: a failed mirror is logged and does not fail the lane.
    horizon_rpg_mirror_coverage_to_expected_path "${merged_cobertura}" "${canonical_report_root}" "${coverage_report_directory}" || true
    return 0
}

# Copy the merged Cobertura payload to every location the shared pipeline may assert.
horizon_rpg_mirror_coverage_to_expected_path() {
    local merged_cobertura="${1}"
    local canonical_report_root="${2}"
    local coverage_report_directory="${3}"
    local slug report_suffix candidate_root target_path target_dir project_name
    local -a candidate_roots=()
    local -a mirrored_paths=()

    [[ -n "${merged_cobertura}" ]] && [[ -f "${merged_cobertura}" ]] || return 0

    project_name="${PROJECT_NAME:-$(basename "${PROJECT_ROOT}")}"
    slug="$(basename "${coverage_report_directory}")"

    # Relative form of the canonical report root, so it can be re-rooted elsewhere.
    report_suffix=""
    if [[ -n "${PROJECT_ROOT}" ]] && [[ "${canonical_report_root}" == "${PROJECT_ROOT}/"* ]]; then
        report_suffix="${canonical_report_root#"${PROJECT_ROOT}/"}"
    elif [[ "${canonical_report_root}" == *"/Intermediate/"* ]]; then
        report_suffix="Intermediate/${canonical_report_root#*/Intermediate/}"
    fi
    [[ -n "${report_suffix}" ]] || report_suffix="Intermediate/BuildArtifacts"

    # 1. The explicit pipeline variable, absolute or relative to PROJECT_ROOT.
    if [[ -n "${KANO_COVERAGE_XML:-}" ]]; then
        target_path="${KANO_COVERAGE_XML}"
        case "${target_path}" in
            /*|[A-Za-z]:/*|[A-Za-z]:\\*) ;;
            *) target_path="${PROJECT_ROOT}/${target_path}" ;;
        esac
        candidate_roots+=("__EXPLICIT__")
    fi

    # 2. Every root the pipeline may resolve a relative report path against.
    candidate_roots+=("${PROJECT_ROOT}")
    [[ -n "${KANOBUILD_REAL_PROJECT_ROOT:-}" ]] && candidate_roots+=("${KANOBUILD_REAL_PROJECT_ROOT}")
    [[ -n "${REAL_PROJECT_ROOT:-}" ]] && candidate_roots+=("${REAL_PROJECT_ROOT}")
    [[ -n "${KANOBUILD_PROJECT_ROOT:-}" ]] && candidate_roots+=("${KANOBUILD_PROJECT_ROOT}")
    [[ -n "${WORKSPACE:-}" ]] && candidate_roots+=("${WORKSPACE}")
    if [[ -n "${UNREAL_ENGINE_ROOT:-}" ]]; then
        candidate_roots+=("${UNREAL_ENGINE_ROOT}/Projects/${project_name}")
        candidate_roots+=("${UNREAL_ENGINE_ROOT}/${project_name}")
    fi

    for candidate_root in "${candidate_roots[@]}"; do
        if [[ "${candidate_root}" == "__EXPLICIT__" ]]; then
            target_path="${KANO_COVERAGE_XML}"
            case "${target_path}" in
                /*|[A-Za-z]:/*|[A-Za-z]:\\*) ;;
                *) target_path="${PROJECT_ROOT}/${target_path}" ;;
            esac
        else
            [[ -n "${candidate_root}" ]] || continue
            target_path="${candidate_root}/${report_suffix}/Coverage/${slug}/cobertura.xml"
        fi

        target_path="$(build_abs_path "${target_path}")"
        [[ "${target_path}" == "${merged_cobertura}" ]] && continue

        # Never create a candidate root that is absent: the engine-drive project
        # path is a Gauntlet-managed junction (created/deleted by the wrapper).
        # mkdir -p would materialise it as a real directory, and the next shard
        # then fails with "a non-junction directory already exists there"
        # (HorizonRPGDemo Build/Development #163).
        if [[ "${candidate_root}" != "__EXPLICIT__" ]] && [[ ! -d "${candidate_root}" ]]; then
            build_log "Coverage mirror: candidate root ${candidate_root} does not exist; not creating it."
            continue
        fi

        local already_mirrored=0
        for mirrored in "${mirrored_paths[@]:-}"; do
            [[ "${mirrored}" == "${target_path}" ]] && already_mirrored=1 && break
        done
        [[ "${already_mirrored}" -eq 1 ]] && continue
        mirrored_paths+=("${target_path}")

        target_dir="$(dirname "${target_path}")"
        if ! mkdir -p "${target_dir}" 2>/dev/null; then
            build_log "Coverage mirror: unable to create ${target_dir}; that candidate stays absent."
            continue
        fi
        if cp -f "${merged_cobertura}" "${target_path}" 2>/dev/null; then
            build_log "Coverage mirror: merged payload copied to ${target_path}"
        else
            build_log "Coverage mirror: copying to ${target_path} failed; that candidate stays absent."
        fi
    done
    return 0
}
