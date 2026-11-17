#!/usr/bin/env bash
# HorizonRPGDemo - product contract test for the fresh-process shard CI lane.
#
# This test needs no Unreal Engine. It proves, without a client process:
#   1. the shard manifest still declares the eight validated isolation shards, the
#      neutral MainMenu map and the exact 807-name union;
#   2. the product override entrypoints exist, are syntactically valid and delegate to
#      the product shard runner instead of the shared single-process default;
#   3. the shard runner starts exactly one fresh Gauntlet process per shard with that
#      shard's Automation filter and the neutral map (including the four-caret Windows
#      batch transport for anchored leaves);
#   4. the per-shard reports merge into one canonical index.json / junit-report.xml /
#      ctest-report.xml holding the exact 807 unique names;
#   5. the union gate is fail-closed: a missing case, a failed case, a duplicated case
#      and a shard that never ran are all rejected.
#
# WHY this exists: the single-process acceptance assumption is invalid for this corpus
# (docs/ue5.9-validation.md); the CI lane must keep the eight-process partition.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../../.." && pwd)"
BASE_ROOT="${KANOBUILD_BASE_ROOT:-${PROJECT_ROOT}/Build/Base}"
MANIFEST="${PROJECT_ROOT}/Build/Script/Validation/ue59-default-shards.json"
AGGREGATOR="${PROJECT_ROOT}/Build/Script/Validation/aggregate_shard_reports.py"
MERGER="${PROJECT_ROOT}/Build/Script/Validation/merge_cobertura.py"
RUNNER="${PROJECT_ROOT}/Build/Script/lib/horizon_rpg_shard_runner.sh"
GAUNTLET_DIR="${PROJECT_ROOT}/Build/Script/platform/win64/standalone/gauntlet"

TEST_ROOT="$(mktemp -d 2>/dev/null || mktemp -d -t horizonrpgdemo-shard-contract)"
trap 'rm -rf "${TEST_ROOT}"' EXIT

fail() {
    printf 'FAIL: %s\n' "${1}" >&2
    exit 1
}

printf '==> shard CI contract test\n'

# ---------------------------------------------------------------- manifest
[[ -f "${MANIFEST}" ]] || fail "shard manifest is missing: ${MANIFEST}"
[[ -f "${AGGREGATOR}" ]] || fail "shard aggregator is missing: ${AGGREGATOR}"
[[ -f "${MERGER}" ]] || fail "cobertura merger is missing: ${MERGER}"
[[ -f "${RUNNER}" ]] || fail "shard runner is missing: ${RUNNER}"

python "${SCRIPT_DIR}/../Validation/verify_shard_manifest_contract.py" --manifest "${MANIFEST}" \
    || fail "shard manifest contract violated"

# ---------------------------------------------------------------- scripts
for entrypoint in \
    "${GAUNTLET_DIR}/run_gauntlet_test_with_msvc_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_no_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_with_opencppcoverage.sh"
do
    [[ -f "${entrypoint}" ]] || fail "product override entrypoint is missing: ${entrypoint}"
done

bash -n "${RUNNER}" "${GAUNTLET_DIR}/run_gauntlet_test_with_msvc_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_no_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_with_opencppcoverage.sh" \
    || fail "shell syntax check failed"

for entrypoint in \
    "${GAUNTLET_DIR}/run_gauntlet_test_with_msvc_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_no_coverage.sh" \
    "${GAUNTLET_DIR}/run_gauntlet_test_with_opencppcoverage.sh"
do
    grep -Fq 'horizon_rpg_run_shard_suite' "${entrypoint}" \
        || fail "product override does not delegate to the shard runner: ${entrypoint}"
done

# ---------------------------------------------------------------- resolution shim
# The shared library resolves the Gauntlet entrypoint with scriptRoot = config.scriptRoot
# ('Build' in .jenkins/config.groovy) and checks <projectRoot>/Build/platform/... BEFORE
# the shared Build/Base default, so the product override under Build/Script/platform/...
# is only reachable through the shim in Build/platform/....
SHIM_DIR="${PROJECT_ROOT}/Build/platform/win64/standalone/gauntlet"
for entrypoint in \
    run_gauntlet_test_with_msvc_coverage.sh \
    run_gauntlet_test_no_coverage.sh \
    run_gauntlet_test_with_opencppcoverage.sh
do
    shim="${SHIM_DIR}/${entrypoint}"
    [[ -f "${shim}" ]] || fail "resolution shim is missing: ${shim}"
    grep -Fq "${entrypoint}" "${shim}" \
        || fail "resolution shim does not delegate to the product entrypoint: ${shim}"
    grep -Fq 'Build/Script/platform/win64/standalone/gauntlet' "${shim}" \
        || fail "resolution shim does not point at the canonical product entrypoint: ${shim}"
    bash -n "${shim}" || fail "shell syntax check failed: ${shim}"
done

# The broad single-process filter must not be reintroduced into the CI lane.
# Comment lines are excluded: the runner documents the rejected filter as the WHY.
if sed 's/^[[:space:]]*#.*$//' "${RUNNER}" | grep -Fq 'StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests'; then
    fail "shard runner still carries the invalid single-process filter"
fi

# The Gauntlet node must own the per-shard Automation filter route, because the
# Automation command cannot travel through AdditionalCommandLine.
GAUNTLET_NODE="${PROJECT_ROOT}/Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs"
[[ -f "${GAUNTLET_NODE}" ]] || fail "Gauntlet node is missing: ${GAUNTLET_NODE}"
grep -Fq 'AutomationFilter' "${GAUNTLET_NODE}" \
    || fail "Gauntlet node does not route the per-shard Automation filter"
grep -Fq 'HorizonCapacityV2FixtureDir' "${GAUNTLET_NODE}" \
    || fail "Gauntlet node does not route the frozen published V2 fixture directory"

# ---------------------------------------------------------------- frozen fixture
# Plugin.HorizonRPG.UseCase.LogicalSnapshot.Capacity.FrozenPublishedV2 reads the
# frozen published V2 fixture from the client command line. The CI agent has no
# access to the original producer directory, so the exact published bytes are
# vendored in the repository and the receipt hash is checked against the manifest.
FROZEN_FIXTURE_DIR="${PROJECT_ROOT}/Build/Script/Validation/fixtures/frozen-published-v2"
for fixture_file in fixture-receipt.json PublishedV2Snapshot.bin PublishedV2Inventory.bin PublishedV2SaveGame.bin; do
    [[ -f "${FROZEN_FIXTURE_DIR}/${fixture_file}" ]] \
        || fail "frozen published V2 fixture is missing: ${FROZEN_FIXTURE_DIR}/${fixture_file}"
done
python - "${MANIFEST}" "${FROZEN_FIXTURE_DIR}/fixture-receipt.json" <<'PY_FROZEN_FIXTURE'
import hashlib
import json
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
expected = str(manifest.get("frozenFixtureReceiptSha256") or "").lower()
receipt_bytes = open(sys.argv[2], "rb").read()
actual = hashlib.sha256(receipt_bytes).hexdigest()
if not expected:
    raise SystemExit("FAIL: the manifest does not declare frozenFixtureReceiptSha256")
if actual != expected:
    raise SystemExit(f"FAIL: frozen fixture receipt hash {actual} != manifest {expected}")
receipt = json.loads(receipt_bytes.decode("utf-8-sig"))
if receipt.get("PublishedSourceRevision") != "4c578bd7a340e8561b9d748e91a76e376b2d2ec6":
    raise SystemExit("FAIL: the frozen fixture receipt binds an unexpected producer revision")
print("PASS: the vendored frozen published V2 fixture matches the manifest receipt hash")
PY_FROZEN_FIXTURE

# The shared default masks Gauntlet test-failure exit code 152; the shard lane must
# not inherit that mask, because the union gate is the lane's authority.
if grep -Fq 'KANOBUILD_ACCEPT_TEST_FAILURE_EXIT_CODES' "${GAUNTLET_DIR}/run_gauntlet_test_with_msvc_coverage.sh"; then
    fail "product override masks the Gauntlet test-failure exit code"
fi

# ---------------------------------------------------------------- shared library
# shellcheck disable=SC1091
source "${BASE_ROOT}/Script/common.sh"
# shellcheck disable=SC1091
source "${RUNNER}"

export KANOBUILD_PROJECT_ROOT="${PROJECT_ROOT}"
export KANOBUILD_REAL_PROJECT_ROOT="${PROJECT_ROOT}"
export KANOBUILD_PROJECT_FILE="${PROJECT_ROOT}/HorizonRPGDemo.uproject"
export PROJECT_NAME="HorizonRPGDemo"
export PROJECT_BRANCH_NAME="main"
export PROJECT_REVISION_NAME="0"
export HOST_PLATFORM="Win64"
export TARGET_PLATFORM="Win64"
export TARGET_CONFIGURATION="Development"
export KANOBUILD_GAUNTLET_BUILD_KIND="Standalone"
export KANOBUILD_GAUNTLET_TEST_NODE_NAME="HorizonRPGDemoTest"

SHARD_INVOCATION_LOG="${TEST_ROOT}/invocations.tsv"

# The stub replaces the shared runner so the whole shard loop can be exercised without
# an engine. It records the per-shard environment and synthesizes the authoritative
# per-shard index.json the real Gauntlet run would produce.
build_prepare_context() {
    PROJECT_ROOT="${PROJECT_ROOT}"
    REAL_PROJECT_ROOT="${PROJECT_ROOT}"
    export PROJECT_ROOT REAL_PROJECT_ROOT
}

build_test_report_root_directory() {
    printf '%s\n' "${TEST_ROOT}/report"
}

build_render_static_reports() {
    return 0
}

build_publish_test_report_archive() {
    return 0
}

build_generate_coverage_summary() {
    return 0
}

build_generate_coverage_html_report() {
    return 0
}

build_run_gauntlet_test() {
    local shard_root shard_key
    shard_root="${KANOBUILD_TEST_REPORT_ROOT_DIRECTORY}"
    shard_key="$(basename "${shard_root}")"
    printf '%s\t%s\t%s\n' "${shard_key}" "${KANOBUILD_GAUNTLET_EXTRA_ARGS}" "${KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE}" \
        >> "${SHARD_INVOCATION_LOG}"
    # A shard that exits hard must not abort the remaining shards: the lane still
    # has to run every shard so the union gate can report the missing cases.
    if [[ -n "${HORIZON_RPG_TEST_EXIT_SHARD:-}" && "${shard_key}" == "${HORIZON_RPG_TEST_EXIT_SHARD}" ]]; then
        exit "${HORIZON_RPG_TEST_EXIT_CODE:-7}"
    fi
    mkdir -p "${shard_root}/Result"
    python - "${MANIFEST}" "${shard_key}" "${shard_root}/Result/index.json" <<'PY_STUB_REPORT'
import json
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
key = sys.argv[2]
output = sys.argv[3]
shard = next(item for item in manifest["shards"] if item["key"] == key)
tests = [
    {
        "testDisplayName": name.split(".", 1)[-1],
        "fullTestPath": name,
        "tags": [],
        "state": "Success",
        "deviceInstance": ["STUB-DEVICE"],
        "duration": 0.01,
        "dateTime": "2026.01.01-00.00.00",
        "entries": [],
        "warnings": 0,
        "errors": 0,
        "artifacts": [],
    }
    for name in shard["expectedNames"]
]
payload = {
    "devices": [{"deviceName": "StubDevice0", "instance": "STUB-DEVICE", "platform": "Windows"}],
    "reportCreatedOn": "2026.01.01-00.00.00",
    "succeeded": len(tests),
    "succeededWithWarnings": 0,
    "failed": 0,
    "notRun": 0,
    "inProcess": 0,
    "totalDuration": 0.01 * len(tests),
    "comparisonExported": False,
    "comparisonExportDirectory": "",
    "tests": tests,
}
with open(output, "w", encoding="utf-8") as handle:
    json.dump(payload, handle, indent=1)
PY_STUB_REPORT
}

export HORIZON_RPG_SHARD_WORKSPACE_ROOT="${TEST_ROOT}/shards"
export KANOBUILD_TEST_REPORT_ROOT_DIRECTORY="${TEST_ROOT}/report"

printf '==> shard runner end-to-end (stubbed Gauntlet)\n'
horizon_rpg_run_shard_suite || fail "shard runner failed on a valid corpus"

# ---------------------------------------------------------------- invocations
[[ -f "${SHARD_INVOCATION_LOG}" ]] || fail "no shard invocation was recorded"
invocation_count="$(wc -l < "${SHARD_INVOCATION_LOG}" | tr -d ' ')"
[[ "${invocation_count}" == "8" ]] || fail "expected 8 fresh-process shard runs, recorded ${invocation_count}"

python - "${MANIFEST}" "${SHARD_INVOCATION_LOG}" <<'PY_INVOCATIONS'
import json
import os
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
shards = {item["key"]: item for item in manifest["shards"]}
neutral_map = manifest["contract"]["neutralMap"]

rows = []
for line in open(sys.argv[2], encoding="utf-8"):
    line = line.rstrip("\n")
    if not line:
        continue
    fields = line.split("\t")
    if len(fields) != 3:
        raise SystemExit(f"FAIL: malformed shard invocation record ({len(fields)} fields): {line!r}")
    key, extra, additional = fields
    rows.append((key, extra, additional))

seen = []
for key, extra, additional in rows:
    if key not in shards:
        raise SystemExit(f"FAIL: unknown shard key {key}")
    shard = shards[key]
    expected_map = shard["map"]
    if expected_map != neutral_map:
        raise SystemExit(f"FAIL: shard {key} does not use the neutral map")
    if f"-testparam:Map={expected_map}" not in extra:
        raise SystemExit(f"FAIL: shard {key} did not receive -testparam:Map={expected_map}: {extra}")
    # The filter must reach the client verbatim: the Windows batch boundary eats one
    # caret per level and splits the argument at the first space, so the filter text
    # travels in a file and only its path crosses the boundary.
    if "-testparam:AutomationFilterFile=" not in extra:
        raise SystemExit(f"FAIL: shard {key} did not receive the automation filter file: {extra}")
    # The filter must reach the client verbatim: the Windows batch boundary eats one
    # caret per level and splits the argument at the first space, so the filter text
    # travels in a file and only its path crosses the boundary.
    filter_file = next(
        (token.split("=", 1)[1] for token in extra.split() if token.startswith("-testparam:AutomationFilterFile=")),
        "",
    )
    if not filter_file or not os.path.isfile(filter_file):
        raise SystemExit(f"FAIL: shard {key} did not receive a readable automation filter file: {filter_file}")
    with open(filter_file, encoding="utf-8") as handle:
        delivered_filter = handle.read()
    if delivered_filter != shard["automationFilter"]:
        raise SystemExit(
            f"FAIL: shard {key} delivered a different automation filter: {delivered_filter!r}"
        )
    # The frozen published V2 fixture must reach the client command line.
    if "-testparam:FixtureDirectory=" not in extra:
        raise SystemExit(f"FAIL: shard {key} did not receive the frozen fixture directory: {extra}")
    # The Automation command must never travel through AdditionalCommandLine:
    # RunUAT.bat's %* forwarding splits a quoted command at its first space, which
    # left the CI client with "-ExecCmds=automation" and no executed test.
    if "-ExecCmds=" in additional:
        raise SystemExit(f"FAIL: shard {key} still routes the Automation command through AdditionalCommandLine: {additional}")
    seen.append(key)

expected_keys = [
    item["key"] for item in manifest["shards"]
    if str(item.get("topology") or "Client") == "Client"
]
if seen != expected_keys:
    raise SystemExit(f"FAIL: shard order changed: {seen} != {expected_keys}")
print(f"PASS: {len(seen)} fresh-process shard runs with the manifest filter and neutral map")
PY_INVOCATIONS

# ---------------------------------------------------------------- canonical report
canonical_result="${TEST_ROOT}/report/Result"
[[ -f "${canonical_result}/index.json" ]] || fail "canonical Result/index.json was not produced"
[[ -f "${canonical_result}/junit-report.xml" ]] || fail "canonical Result/junit-report.xml was not produced"
[[ -f "${canonical_result}/ctest-report.xml" ]] || fail "canonical Result/ctest-report.xml was not produced"
[[ -f "${TEST_ROOT}/report/shard-union-acceptance.json" ]] || fail "union acceptance receipt was not produced"

python - "${MANIFEST}" "${canonical_result}/index.json" "${canonical_result}/junit-report.xml" <<'PY_CANONICAL'
import json
import sys
import xml.etree.ElementTree as ET

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
payload = json.loads(open(sys.argv[2], encoding="utf-8-sig").read())
baseline = set()
for shard in manifest["shards"]:
    if str(shard.get("topology") or "Client") != "Client":
        continue
    baseline |= set(shard["expectedNames"])

names = [item["fullTestPath"] for item in payload["tests"]]
if len(names) != len(set(names)):
    raise SystemExit("FAIL: canonical index.json repeats a case identity")
if set(names) != baseline:
    raise SystemExit(
        f"FAIL: canonical union is not exact: missing {len(baseline - set(names))}, "
        f"unexpected {len(set(names) - baseline)}"
    )
client_union = (manifest.get("contract") or {}).get("clientUniqueUnion")
if client_union is not None and len(set(names)) != int(client_union):
    raise SystemExit("FAIL: canonical union does not hold the required client case count")
if any(item.get("state") != "Success" for item in payload["tests"]):
    raise SystemExit("FAIL: canonical union contains a non-success case")
for counter in ("failed", "notRun", "inProcess", "skipped"):
    if int(payload.get(counter, 0) or 0) != 0:
        raise SystemExit(f"FAIL: canonical union has a nonzero {counter} counter")

root = ET.parse(sys.argv[3]).getroot()
cases = [element for element in root.iter() if element.tag.rsplit("}", 1)[-1] == "testcase"]
if len(cases) != len(baseline):
    raise SystemExit(f"FAIL: junit-report.xml holds {len(cases)} cases, expected {len(baseline)}")
print(f"PASS: canonical node report holds the exact {len(baseline)}-case client union")
PY_CANONICAL

# ---------------------------------------------------------------- fail-closed gate
printf '==> union gate fail-closed checks\n'
build_case_fixture() {
    local key="$1"
    local mode="$2"
    local target="$3"
    mkdir -p "$(dirname "${target}")"
    python - "${MANIFEST}" "${key}" "${mode}" "${target}" <<'PY_FIXTURE'
import json
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
key = sys.argv[2]
mode = sys.argv[3]
output = sys.argv[4]
shard = next(item for item in manifest["shards"] if item["key"] == key)
names = list(shard["expectedNames"])
if mode == "missing":
    names = names[:-1]
elif mode == "failed":
    names = names[:-1] + [names[-1]]
elif mode == "duplicate":
    names = names + [names[-1]]
tests = []
for index, name in enumerate(names):
    state = "Fail" if mode == "failed" and index == len(names) - 1 else "Success"
    tests.append({"fullTestPath": name, "state": state, "duration": 0.01, "entries": [], "warnings": 0, "errors": 0})
payload = {
    "succeeded": sum(1 for item in tests if item["state"] == "Success"),
    "failed": sum(1 for item in tests if item["state"] != "Success"),
    "notRun": 0,
    "inProcess": 0,
    "tests": tests,
}
with open(output, "w", encoding="utf-8") as handle:
    json.dump(payload, handle)
PY_FIXTURE
}

run_gate_expect_failure() {
    local label="$1"
    shift
    local status=0
    python "${AGGREGATOR}" --manifest "${MANIFEST}" "$@" --output-index "${TEST_ROOT}/gate/${label}.json" >"${TEST_ROOT}/gate-${label}.log" 2>&1 || status=$?
    [[ "${status}" -eq 65 ]] || {
        cat "${TEST_ROOT}/gate-${label}.log" >&2
        fail "union gate accepted ${label} (exit ${status}, expected 65)"
    }
    printf 'PASS: union gate rejects %s\n' "${label}"
}

mkdir -p "${TEST_ROOT}/gate"
build_case_fixture "main" "missing" "${TEST_ROOT}/gate/main-missing.json"
build_case_fixture "main" "failed" "${TEST_ROOT}/gate/main-failed.json"
build_case_fixture "main" "duplicate" "${TEST_ROOT}/gate/main-duplicate.json"

# One "key=index.json" argument per shard, in manifest order.
python - "${MANIFEST}" "${TEST_ROOT}/shards" > "${TEST_ROOT}/shard-args.txt" <<'PY_SHARD_ARGS'
import json
import sys

manifest = json.loads(open(sys.argv[1], encoding="utf-8-sig").read())
for shard in manifest["shards"]:
    print(f'{shard["key"]}={sys.argv[2]}/{shard["key"]}/Result/index.json')
PY_SHARD_ARGS

shard_args=()
while IFS= read -r line; do
    [[ -z "${line}" ]] && continue
    shard_args+=("--shard" "${line}")
done < "${TEST_ROOT}/shard-args.txt"

# A shard that never ran must be rejected even though the other shards are complete.
run_gate_expect_failure "missing-shard" "${shard_args[@]:0:14}"

# A shard with a missing required case must be rejected.
run_gate_expect_failure "missing-case" \
    "--shard" "main=${TEST_ROOT}/gate/main-missing.json" \
    "${shard_args[@]:2}"

# A shard with a failed case must be rejected.
run_gate_expect_failure "failed-case" \
    "--shard" "main=${TEST_ROOT}/gate/main-failed.json" \
    "${shard_args[@]:2}"

# A shard that reports the same case twice must be rejected.
run_gate_expect_failure "duplicate-case" \
    "--shard" "main=${TEST_ROOT}/gate/main-duplicate.json" \
    "${shard_args[@]:2}"

# ---------------------------------------------------------------- shard isolation
# A shard that terminates the runner shell must not skip the remaining shards:
# the lane still has to execute every shard so the union gate can report the
# missing cases (Jenkins Build/Development #140 stopped after shard [1]).
printf '==> shard runner isolation check\n'
ISOLATION_LOG="${TEST_ROOT}/isolation-invocations.tsv"
SHARD_INVOCATION_LOG="${ISOLATION_LOG}"
export HORIZON_RPG_TEST_EXIT_SHARD="definition-validation"
export HORIZON_RPG_TEST_EXIT_CODE=7
export KANOBUILD_TEST_REPORT_ROOT_DIRECTORY="${TEST_ROOT}/isolation-report"
set +e
( horizon_rpg_run_shard_suite ) >/dev/null 2>&1
isolation_status=$?
set -e
unset HORIZON_RPG_TEST_EXIT_SHARD
unset HORIZON_RPG_TEST_EXIT_CODE
isolation_count="$(wc -l < "${ISOLATION_LOG}" | tr -d ' ')"
if [[ "${isolation_count}" != "8" ]]; then
    fail "a hard-exiting shard aborted the lane: only ${isolation_count} of 8 shards ran"
fi
if [[ "${isolation_status}" -eq 0 ]]; then
    fail "the lane reported success although one shard terminated early"
fi
printf 'PASS: a hard-exiting shard does not abort the remaining shards\n'

# ---------------------------------------------------------------- cobertura merge
printf '==> cobertura merge check\n'
mkdir -p "${TEST_ROOT}/coverage"
cat > "${TEST_ROOT}/coverage/a.xml" <<'EOF_A'
<?xml version="1.0" encoding="utf-8"?>
<coverage line-rate="0.5" branch-rate="0" lines-covered="1" lines-valid="2" branches-covered="0" branches-valid="0" complexity="0">
  <sources><source>/src</source></sources>
  <packages>
    <package name="pkg" line-rate="0.5" branch-rate="0" complexity="0">
      <classes>
        <class name="A" filename="A.cpp" line-rate="0.5" branch-rate="0" complexity="0">
          <methods />
          <lines>
            <line number="1" hits="1" branch="false" />
            <line number="2" hits="0" branch="false" />
          </lines>
        </class>
      </classes>
    </package>
  </packages>
</coverage>
EOF_A
cat > "${TEST_ROOT}/coverage/b.xml" <<'EOF_B'
<?xml version="1.0" encoding="utf-8"?>
<coverage line-rate="0.5" branch-rate="0" lines-covered="1" lines-valid="2" branches-covered="0" branches-valid="0" complexity="0">
  <sources><source>/src</source></sources>
  <packages>
    <package name="pkg" line-rate="0.5" branch-rate="0" complexity="0">
      <classes>
        <class name="A" filename="A.cpp" line-rate="0.5" branch-rate="0" complexity="0">
          <methods />
          <lines>
            <line number="2" hits="3" branch="false" />
            <line number="3" hits="0" branch="false" />
          </lines>
        </class>
      </classes>
    </package>
  </packages>
</coverage>
EOF_B
python "${MERGER}" --output "${TEST_ROOT}/coverage/merged.xml" \
    "${TEST_ROOT}/coverage/a.xml" "${TEST_ROOT}/coverage/b.xml" >/dev/null \
    || fail "cobertura merger failed"

python - "${TEST_ROOT}/coverage/merged.xml" <<'PY_COVERAGE'
import sys
import xml.etree.ElementTree as ET

root = ET.parse(sys.argv[1]).getroot()
lines = {}
for element in root.iter():
    if element.tag.rsplit("}", 1)[-1] != "line":
        continue
    lines[int(element.get("number"))] = int(element.get("hits"))
if lines.get(1) != 1 or lines.get(2) != 3:
    raise SystemExit(f"FAIL: merged coverage hits are wrong: {lines}")
if root.get("lines-valid") != "3" or root.get("lines-covered") != "2":
    raise SystemExit("FAIL: merged coverage counters are wrong")
print("PASS: cobertura merge sums hits and recomputes the counters")
PY_COVERAGE

printf 'ok: HorizonRPGDemo shard CI contract\n'
