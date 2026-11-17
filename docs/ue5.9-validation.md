# UE 5.9 validation

Run Unreal jobs serially from this repository root in Git Bash. Build the Editor first
with the project-local entrypoint documented in `AGENTS.md`. The commands below use
the existing `HorizonRPGDemoTest` node and pinned `Build/Base` Pixi environment.
The default role stays Client/EditorGame with a native 3000-second timeout.
`EditorContext` selects an actual Editor role; no test timeout is silently extended.

## Qualification status

Evidence below is stored in the ignored `Intermediate/q59` directory. A passing
compile or focused control does not qualify a pending runtime or package route.

| Route | Status | Authoritative evidence |
|---|---|---|
| Default Client corpus | PASS: 807 unique cases across eight fresh processes; 710 clean and 97 warning successes | `default-shards-union-acceptance.json`, reports `r12`–`r19` |
| Additional unattended demo cases | PASS: 13 clean successes | `tests-extra-acceptance.json`, report `r5` |
| Headless Grid UI demo cases | PASS: six clean successes | `tests-grid-final-acceptance.json`, report `r11` |
| Win64 Development Game compile | PASS: 50 actions in 144.57 seconds; compile only | `game-compile-result.json`, `game-compile.log`, clean `game-compile-guard.json` |
| Final Editor Development compile | PASS: 74.79 seconds after the Backpack fixture correction | `editor-final10-result.json`, `editor-final10.log` |
| Standalone asset-defaults audit | PASS: one clean success in 59.25 seconds; 126 assets, two grids, zero compiles/errors and normal shutdown | `asset-audit-v2-acceptance.json`, report `r41`, fresh `n41/asset-cdo-audit.tsv` |
| Legacy cold reconstruction then Backpack regression | PASS: exact two-case sequence; one clean and one warning success in 291.51 seconds | `backpack-predecessor-fixed-summary.json`, report `r45`, frozen source SHA256 `8ca1fc60396c71a1ae0a33b1d11ff279a504624f7d8d5d20f3a7ad9872c65133` |
| Rendered Editor producer | PASS: 119 exact names; 86 clean and 33 warning successes in 393.43 seconds | `tests-editor-producer-split-r3-acceptance.json`, report `r46`, closed `n46/producer.utrace` and three named `v46` images |
| Trace consumer | PASS: one warning success in 78.48 seconds; all content assertions passed | `tests-trace-export-split-r3-acceptance.json`, report `r42`, fresh `n42/export.csv`; producer capture unchanged |
| Exact Editor union | PASS: 121 unique names; 87 clean and 34 warning successes; zero failure, incomplete case or overlap | `editor121-union-acceptance.json` pins reports `r46`/`r41`/`r42`, trace/CSV, asset audit and viewport images |
| Win64 Development standalone package | PASS: Game build, full cook, stage and directory archive in 480.75 seconds; zero cook errors and ten recorded warnings | `package-final-acceptance.json`, `artifact-hashes.json`, preferred-toolchain guards and identical source/stage/archive executables |

The accepted raw groups contain 947 unique full test paths: 807 default Client,
121 Editor, 13 additional demo and six Grid UI cases. `all-test-sets-intersections.json`
pins every raw report hash and proves all six pairwise intersections empty, with each
group internally unique, successful and complete. Focused diagnostic reruns add no
names to this count.

Shipping, other target platforms and a separately launched packaged gameplay session
remain unverified. Rendered screenshots are automated evidence; manual input acceptance
is not claimed. The package gate produced a directory archive and skipped tar creation.

## Windows display preflight

Before launching any Editor, read the same native desktop metrics used by installed
UE 5.9 `Engine/Source/Runtime/Core/Private/Windows/WindowsPlatformMisc.cpp:1054–1058`.
`PlatformPreInit` requires `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)` to be at least
640 by 480. Run this read-only probe in a fresh DPI-unaware process; it does not change
DPI awareness, display settings or engine configuration:

```sh
pixi run --manifest-path Build/Base/pixi.toml python - <<'DISPLAY'
import ctypes, json
user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.GetThreadDpiAwarenessContext.restype = ctypes.c_void_p
user32.GetAwarenessFromDpiAwarenessContext.argtypes = [ctypes.c_void_p]
awareness = user32.GetAwarenessFromDpiAwarenessContext(user32.GetThreadDpiAwarenessContext())
width, height = user32.GetSystemMetrics(0), user32.GetSystemMetrics(1)
print(json.dumps({"native_width": width, "native_height": height, "dpi_awareness": awareness}))
if awareness != 0:
    raise SystemExit("FAIL: run this probe in a fresh DPI-unaware process")
if width < 640 or height < 480:
    raise SystemExit("HOLD: native desktop metrics are below the UE 5.9 minimum")
print("PASS: native desktop metrics satisfy the UE 5.9 startup gate")
DISPLAY
```

The blocked session measured 528 by 1106. A DPI-aware probe reported 1320 by 2766;
that measurement does not satisfy this source-matching preflight. Keep Editor jobs
on hold until the actual session passes. After the desktop adjustment, a fresh native
preflight measured 1920 by 1080 and passed; the final runtime lanes resumed with their
existing frozen inputs. This environment recovery does not qualify any pending test.
The later DDC-unavailable fatal in `r40`
occurred after the earlier `ResolutionTooLow` exit request; preserve that ordering
when diagnosing the startup failure.

## Fresh run setup

Run this setup once in the shell. Call `prepare_qa_run` separately for each lane.
It creates only fresh evidence directories in the existing checkout. The shared
runner creates the project junction at `H:/EpicGames/Installed/UE_5.9/HorizonRPGDemo`.
Keep project, report, temp, userdir and screenshot paths on this same `H:` identity.

```sh
export UNREAL_ENGINE_ROOT='H:/EpicGames/Installed/UE_5.9'
export KANOBUILD_PROJECT_ROOT="$(pwd)"
export KANOBUILD_GAUNTLET_TEST_NODE_NAME=HorizonRPGDemoTest
export KANOBUILD_SKIP_SUBST=1
export MSYS2_ARG_CONV_EXCL='-test='
unset KANOBUILD_GAUNTLET_TEST_SUITE KANOBUILD_ACCEPT_TEST_FAILURE_EXIT_CODES
unset KANOBUILD_GAUNTLET_TEMP_DIR
default_receipts=()
editor_receipts=()

prepare_qa_run() {
    mkdir -p Intermediate/q59
    qa_dir="$(mktemp -d "Intermediate/q59/${1}.XXXXXX")"
    qa_root="H:/EpicGames/Installed/UE_5.9/HorizonRPGDemo/${qa_dir}"
    mkdir -p "${qa_dir}/viewport"
    touch "${qa_dir}/run.started"
    export KANOBUILD_TEST_REPORT_ROOT_DIRECTORY="${qa_root}/report"
    export KANOBUILD_GAUNTLET_EXTRA_ARGS="-TempDir=${qa_root}/temp"
    default_shard_key=''
    editor_shard_key=''
    evidence_filter=''
    qa_args="-userdir=${qa_root}/user"
    qa_args+=' -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
}
```

`Build/Base` at `9574e327` does not consume `KANOBUILD_GAUNTLET_TEMP_DIR`.
Use the supported `-TempDir` argument above. Verify both the UAT argument and the
actual child's `LogInit: Command Line:` userdir; setting an environment variable or
requesting a userdir does not prove the final process used it. The acceptance gate
below checks the captured command lines against the fresh run root.

`MSYS2_ARG_CONV_EXCL=-test=` is process-local and preserves the virtual `/Game` map
inside Gauntlet's `-test=Node(Map=...)` argument. Without it, MSYS converted the map
to `C:/Program Files/Git/Game/...`; the failed Grid UI attempt produced no authoritative
index even though its wrapper returned zero.

## Default Client corpus: exact 807-name union

The original single-process assumption is withdrawn. Controlled provider fixtures
deliberately replace and revoke a process-wide hook; its governed roots remain blocked.
The real DLC fixtures require a fresh `Registered` provider without a level auto-activator.
Do not restore an old hook/token, clear governed roots, relax these guards or skip cases.
Run all eight authored isolation shards in separate fresh Client processes:

| Manifest key | Cases | Isolation boundary |
|---|---:|---|
| `main` | 759 | Positive group cover; no hook-mutating families |
| `definition-validation` | 25 | Transient managed provider replacements |
| `dlc-deactivation` | 18 | Fresh MainMenu/Registered entry; owned cleanup between cases |
| `dlc-availability-equipmentpublication` | 1 | Controlled query override; process exits afterward |
| `dlc-availability-factoryconstruction` | 1 | Controlled query override; process exits afterward |
| `dlc-availability-usebeforeconsumption` | 1 | Controlled `/Game` override; process exits afterward |
| `dlc-availability-originaldlc01nativelifecycle` | 1 | Original native lifecycle from Registered |
| `dlc-snapshot` | 1 | Controlled `/Game` and DLC override; process exits afterward |

The tracked manifest is `Build/Script/Validation/ue59-default-shards.json`, frozen from
the 807 unique names in the complete `r10` discovery report (SHA256
`518291730c463f854523a3bff91ed9165058df9f9bd8cf16275c4a272bc0a205`).
Its 23 main selectors are 1,112 characters and select exactly 759 baseline names,
with no overlap with the other 48. Each shard's complete expected name set is recorded.
It records the source-isolation contract, frozen fixture hashes and baseline provenance;
it is not a passing report. Its explicit MainMenu map matches the configured normal startup.

Use native `StartsWith:` for groups and `^full.path$` for an exact leaf. UE 5.9 appends
a period to `StartsWith:`; partial or exact leaf prefixes can match zero tests.
The pinned evidence verifier does not understand anchors, so the manifest provides a
separate enclosing-family evidence filter. Exact report identities remain mandatory.

### Original frozen V2 fixture

The main shard includes the published-V2 consumer. Reuse the original immutable
fixture; do not copy or regenerate it with current code:

```sh
frozen_v2='D:/_work/_Horizon/_artifacts/hrr0023-runtime-capacity-20261006/old-v2-producer/fixtures-guarded-01'
pixi run --manifest-path Build/Base/pixi.toml python - "${frozen_v2}" <<'FIXTURE'
import hashlib, json, sys
from pathlib import Path, PureWindowsPath
root = Path(sys.argv[1])
receipt_path = root / "fixture-receipt.json"
def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)
require(hashlib.sha256(receipt_path.read_bytes()).hexdigest() ==
    "8a6d24bad7ff1a9464f76c5041a22e5d63d83607f773df24a8e115b838128ae7", "fixture receipt hash")
receipt = json.loads(receipt_path.read_text(encoding="utf-8-sig"))
require(receipt["PublishedSourceRevision"] == "4c578bd7a340e8561b9d748e91a76e376b2d2ec6", "producer revision")
for output in receipt["Outputs"]:
    path = root / PureWindowsPath(output["Path"]).name
    require(path.stat().st_size == output["Length"], "fixture length: " + path.name)
    require(hashlib.sha256(path.read_bytes()).hexdigest().lower() == output["SHA256"].lower(),
        "fixture hash: " + path.name)
for evidence in receipt["PredecessorEvidence"]:
    require(hashlib.sha256(Path(evidence["Path"]).read_bytes()).hexdigest().lower() == evidence["SHA256"].lower(),
        "predecessor evidence: " + evidence["Role"])
print("PASS: original frozen V2 fixture and predecessor hashes")
FIXTURE
```

### Execute one shard

Set `shard_key` to each table entry, run this block, then run the acceptance block
before continuing. `Map` is the existing inherited Gauntlet AutoParam; it supplies
the original MainMenu without adding project routing code.

```sh
qa_manifest='Build/Script/Validation/ue59-default-shards.json'
shard_key=main
shard_values="$(pixi run --manifest-path Build/Base/pixi.toml python -c \
    'import json,sys; m=json.load(open(sys.argv[1])); s=next(s for s in m["shards"] if s["key"]==sys.argv[2]); print(s["expectedCount"],s["automationFilter"],s["evidenceFilter"],s["map"],sep="\n")' \
    "${qa_manifest}" "${shard_key}")" || exit $?
mapfile -t shard_fields <<< "${shard_values}"
prepare_qa_run "default-${shard_key}"
default_shard_key="${shard_key}"
expected="${shard_fields[0]}"
qa_filter="${shard_fields[1]}"
evidence_filter="${shard_fields[2]}"
export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:Map=${shard_fields[3]} -TempDir=${qa_root}/temp"
qa_args+=" -HorizonCapacityV2FixtureDir=${frozen_v2}"
qa_transport_filter="${qa_filter//^/^^^^}"
export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${qa_args} -ExecCmds=\"automation RunTests ${qa_transport_filter};Quit\""
pixi run --manifest-path Build/Base/pixi.toml run-win64-editor-gauntlet-test-no-coverage \
    2>&1 | tee "${qa_dir}/wrapper.log"
gauntlet_status=${PIPESTATUS[0]}
```

Each process must exit before the next starts. Accept only a fresh complete report
with its exact expected identities and zero failed, skipped, in-process or not-run cases.
After all eight pass, apply the union gate below: all 807 names exactly once, no omissions.
This Client corpus does not exercise Editor-only cases.

## CI lane: the eight-process partition on Jenkins

### Client and Editor topologies

The shard manifest keeps two topologies. The `Client` topology holds the 769 cases a
packaged client can discover (eight fresh processes, `contract.clientUniqueUnion`),
and the `Editor` topology holds the 38 cases that are compiled for the Editor target
only (`Plugin.HorizonRPG.GameItem.RegistryDiagnostic.*`,
`Plugin.HorizonRPG.GameItem.StaticExtensions.*`,
`Plugin.HorizonRPG.GameItem.Taxonomy.*`,
`Plugin.HorizonRPG.GameItem.CapacityShape.ShippedEffectEvidence` and
`Plugin.HorizonRPG.GameItem.DefinitionValidation.Acquires an actually unloaded soft
table through native async loading`). The union of both topologies is still exactly
the 807 published names (`contract.requiredUniqueUnion`).

Measured on the packaged client (Jenkins Build/Development #143): 769 cases were
discovered and executed, and the 38 Editor-only cases were never listed by the
automation controller. They never ran in the earlier packaged-client runs either
(#134 and #136 executed the same 769 names), so the client lane can never satisfy a
union that expects them. The client lane therefore gates the Client topology, and
the Editor-only cases keep their exact names, filter and union gate in the Editor
topology shard.

The eight-process partition is not only a local validation convention; it is the
execution model the Jenkins lane must use. The CI Gauntlet lane used to run one
standalone client process with the broad
`StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests` filter
(`Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs:26`). That single
process produced the UNSTABLE result in Jenkins `HorizonPlugin/HorizonRPGDemo/Build/Development`
#136 and `.../Build/Test` #65 (137 failing test completions, 124 unique failing tests):

* `Plugin.HorizonRPG.GameItem.DefinitionValidation.*` replaces and then removes the
  singleton provider hook and deliberately leaves the governed roots blocked, so every
  later case in the same process observed `DR_GameItem:DLC01_Weapon01` with
  Availability=0/Row=0/Owner=0. That is the ~114 cascading failures in
  `Plugin.HorizonRPG.Inventory.SlotBased` / `Inventory.Transaction.Adapter` /
  `GameItem` / `EquipItem` families (first failure at console line 11113,
  2026-11-14 20:00:17).
* The map-scoped tests load `/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main`
  48 times (console lines ~6947+, 19:59:32-20:01). That map auto-activates
  `LoadGameFeaturePlugin HorizonRPGDemoDLC01` (`Ending state: Active`), so the 22
  real-DLC fixtures (`Plugin.HorizonRPGDemo.DLCDeactivation.*`,
  `.../DLCAvailability.*`, `.../DLCSnapshot.*`) entered in the `Active` state
  instead of the `Registered` state they require (console lines ~16207-16251).

The product therefore owns a CI entrypoint that keeps the single-node report
contract while running the eight validated shards:

| Path | Role |
|---|---|
| `Build/platform/win64/standalone/gauntlet/run_gauntlet_test_*.sh` | Resolution shim: the shared library checks `<projectRoot>/Build/platform/win64/standalone/gauntlet/<entrypoint>.sh` before the shared `Build/Base/Script/...` default, so this is the path Jenkins actually selects (`selectedCoverageScript=...` in the #136 console) |
| `Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_msvc_coverage.sh` | Canonical product entrypoint for the MSVC coverage variant |
| `Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_no_coverage.sh` | Same contract without a coverage provider |
| `Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_opencppcoverage.sh` | Same contract with the OpenCppCoverage provider |
| `Build/Script/lib/horizon_rpg_shard_runner.sh` | The shard loop, the per-shard isolation and the canonical report publication |
| `Build/Script/Validation/aggregate_shard_reports.py` | Merges the eight per-shard `index.json` payloads and enforces the exact 807-name union gate |
| `Build/Script/Validation/merge_cobertura.py` | Merges the eight per-shard Cobertura payloads into the canonical coverage report |
| `Build/Script/Validation/verify_shard_manifest_contract.py` | Proves the frozen shard manifest still satisfies the eight-shard / neutral-map / 807-name contract |
| `Build/Script/contracts/horizonrpgdemo_shard_ci_contract_test.sh` | Engine-free contract test for the whole lane |

The lane keeps the validated semantics:

* one Gauntlet client process per shard, in manifest order, each with its own
  Automation filter and its own neutral map `/Game/_HorizonRPGDemoMinimal/Map/MainMenu`;
* the map travels through the inherited Gauntlet `Map` AutoParam
  (`-testparam:Map=...`), which is exactly the mechanism the validated local runs used;
* anchored leaves keep their single caret through the Windows batch forwarding
  boundary: the runner transports four carets per selector because cmd.exe consumes one
  caret per level (measured: 1 caret -> 0, 2 -> 0, 4 -> 1);
* `MSYS2_ARG_CONV_EXCL` keeps `-test=` out of the MSYS path conversion, otherwise the
  neutral map is rewritten to `C:/Program Files/Git/Game/...`;
* the lane does **not** inherit the shared default's `KANOBUILD_ACCEPT_TEST_FAILURE_EXIT_CODES=152`
  mask: the exact 807-name union gate decides the lane status, so a failing case fails
  the job instead of only marking it UNSTABLE;
* one canonical node is published: `Result/index.json` (merged),
  `Result/junit-report.xml`, `Result/ctest-report.xml`, `Result/index.html`,
  `Coverage/<node>/` and the single `StandaloneTestReport` archive.

The gate is fail-closed. A shard that never ran, a shard missing a required case, a
shard reporting a failed case and a shard repeating a case identity are all rejected
with exit code 65, and no canonical report is published as passing.

Per-shard evidence (the raw Gauntlet artifacts, the per-shard `Result/index.json` and
the per-shard coverage) stays under
`Intermediate/BuildGauntletTestReports/horizon-rpg-shards/<shard>/`, outside the
published report tree, because the published site index globs `**/Result/index.html`
and would otherwise publish eight duplicate raw-report cards instead of the single
canonical node.

## Editor corpus: exact 119+1+1-name union

The tracked manifest `Build/Script/Validation/ue59-editor-shards.json` records the
116 actual names in the failed `r4` report plus five source-declared simple leaves
that its `StartsWith:` selectors missed. The corrected corpus has 121 unique names
and no overlap with the default 807 names. Its 119-case rendered producer uses 27
group selectors and four anchored leaves. The exact asset-defaults leaf runs in an
isolated NullRHI Editor process; the exact `TraceExport` leaf runs in a third process.
Runtime reports must match these identities, not merely the static count.

Use fresh `H:` paths and no existing PIE session. The rendered producer
includes both Legacy and Iris `ContainerWorkload60Seconds` cases, which emit the
required `HRR0019` workload bookmarks. It also writes three viewport screenshots.
The trace consumer requires a completed task-owned capture, not an old trace fixture.
The asset audit loads inactive worlds, including the partitioned ThirdPersonMap.
It must finish normal engine PreExit and exit before another shard starts. Combining
that audit with later cold forced-GC cases crashed `r38`; no test or assertion is removed.

### Read-only asset-defaults input

The asset-defaults leaf requires the original authored package list below. Without
it the case returns its no-audit result, which does not qualify as exercised coverage.
The list is selector data; canonical-state expectations remain in the test source.
Its original audit covered 126 packages and the GameState/PlayerState grid archetypes.
Five current asset files differ from the old preimage, including PlayerState; audit
current semantics without claiming frozen asset-byte identity. Do not compile or save
assets, produce a V1 fixture, or reuse an old audit result.

```sh
g1_input='D:/_work/_Horizon/_artifacts/hrr-ftr0006-layout-contract-20261014/asset-packages02.txt'
pixi run --manifest-path Build/Base/pixi.toml python - "${g1_input}" <<'G1'
import hashlib, subprocess, sys
from pathlib import Path
path = Path(sys.argv[1])
if hashlib.sha256(path.read_bytes()).hexdigest() != "be951333c5ef821ab6ad377a5ee88d4b655d175c1e26e189c67dc93ce2118b83":
    raise SystemExit("FAIL: original asset-selector list changed")
packages = path.read_text(encoding="utf-8-sig").splitlines()
if len(packages) != 126 or len(set(packages)) != 126 or not all(p.startswith("/Game/") for p in packages):
    raise SystemExit("FAIL: invalid original asset-selector corpus")
tracked = set(subprocess.check_output(["git", "ls-files", "-z", "--", "Content"]).decode().split("\0"))
for package in packages:
    stem = "Content/" + package.removeprefix("/Game/")
    files = [stem + suffix for suffix in (".uasset", ".umap")
        if stem + suffix in tracked and Path(stem + suffix).is_file()]
    if len(files) != 1:
        raise SystemExit("FAIL: missing or ambiguous tracked audit package: " + package)
print("PASS: original selector list; 126 existing tracked current assets")
G1
```

### Native argument preflight

Use the project-local typed transport for the Editor routes. It keeps the shared
Gauntlet lifecycle and replaces only the Windows batch forwarding boundary with the
selected installation's bundled .NET 10 host. Native selectors retain single carets.
The first invocation collects final shared-built arguments through a native Python
argv sink without running UAT. The second requires the same arguments and bound
helper/tool hashes, then forwards the exact child exit status. Each proof is single use.
The helper's contract can be checked without UE:

```sh
pixi run --manifest-path Build/Base/pixi.toml python \
    Build/Script/win64/editor/test-typed-uat-contract.py

run_typed_editor() {
    export KANOBUILD_TYPED_UAT_MODE=collect
    export KANOBUILD_TYPED_UAT_PROOF="${qa_root}/typed-uat-proof.json"
    pixi run --manifest-path Build/Base/pixi.toml bash \
        Build/Script/win64/editor/test-typed-uat.sh 2>&1 | tee "${qa_dir}/collect.log"
    local collector_status=${PIPESTATUS[0]}
    test "${collector_status}" -eq 0 || return "${collector_status}"
    pixi run --manifest-path Build/Base/pixi.toml python - \
        "${qa_manifest}" "${editor_shard_key}" "${KANOBUILD_TYPED_UAT_PROOF}" "${qa_root}" <<'ARGS'
import json, sys
from pathlib import Path
manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
shard = next(item for item in manifest["shards"] if item["key"] == sys.argv[2])
proof = json.loads(Path(sys.argv[3]).read_text(encoding="utf-8"))
def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)
require(proof["status"] == "COLLECT_ONLY_VALID_ARGS" and proof["no_unreal_executed"]
    and proof["argv_round_trip_equal"], "native collect-only proof failed")
argv = proof["argv"]
commands = [arg.split("=", 1)[1] for arg in argv if arg.startswith("-AdditionalCommandLine=")]
require(len(commands) == 1, "ambiguous AdditionalCommandLine")
command = commands[0]
expected_exec = '-ExecCmds="automation RunTests ' + shard["automationFilter"] + ';SoftQuit"'
require(expected_exec in command and command.count("-ExecCmds=") == 1, "canonical filter changed")
require(command.count("^") == shard["automationFilter"].count("^") and "^^" not in command,
    "native caret transport changed")
require("-test=HorizonRPGDemoTest(EditorContext)" in argv and "-build=editor" in argv,
    "wrong role or build route")
require("-TempDir=" + sys.argv[4] + "/temp" in argv, "wrong supported TempDir")
require("/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False" in command,
    "MCP suppression missing")
require("-nullrhi" not in command.lower() and "-noslate" not in command.lower(), "rendering disabled")
require("gc.forceenablegcprocessor" not in command.lower(), "diagnostic GC collector in acceptance route")
if shard["key"] == "editor-producer":
    require(all(flag in command for flag in ("-trace=net,bookmark,frame", "-NetTrace=3",
        "-traceautostart=1", "-notraceserver")), "producer prerequisite flags missing")
    require("HrrG1AssetDefaults" not in command, "asset audit must use its isolated process")
else:
    require(shard["key"] == "trace-export", "typed route is only for rendered shards")
    require("-HRRNetTraceInput=" in command and "-HRRNetTraceOutput=" in command,
        "consumer arguments missing")
print("PASS: final native argv preserves the canonical Editor shard and prerequisites")
ARGS
    local argument_status=$?
    test "${argument_status}" -eq 0 || return "${argument_status}"
    export KANOBUILD_TYPED_UAT_MODE=run
    pixi run --manifest-path Build/Base/pixi.toml bash \
        Build/Script/win64/editor/test-typed-uat.sh 2>&1 | tee "${qa_dir}/wrapper.log"
    gauntlet_status=${PIPESTATUS[0]}
}
```

### Capture producer: 119 cases

```sh
qa_manifest='Build/Script/Validation/ue59-editor-shards.json'
shard_values="$(pixi run --manifest-path Build/Base/pixi.toml python -c \
    'import json,sys; m=json.load(open(sys.argv[1])); s=m["shards"][0]; print(s["expectedCount"],s["automationFilter"],s["evidenceFilter"],sep="\n")' \
    "${qa_manifest}")" || exit $?
mapfile -t shard_fields <<< "${shard_values}"
prepare_qa_run editor-producer
editor_shard_key=editor-producer
expected="${shard_fields[0]}"
qa_filter="${shard_fields[1]}"
evidence_filter="${shard_fields[2]}"
export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:EditorContext -TempDir=${qa_root}/temp"
qa_args+=" -WeightDemoInputQaOutput=${qa_root}/viewport"
qa_args+=" -trace=net,bookmark,frame -NetTrace=3 -traceautostart=1"
qa_args+=" -tracefile=${qa_root}/network.utrace -notraceserver"
test ! -e "${qa_dir}/network.utrace" || exit 1
export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${qa_args} -ExecCmds=\"automation RunTests ${qa_filter};SoftQuit\""
run_typed_editor || exit $?
```

Keep the comma-bearing trace flags in `AdditionalCommandLine`. The pinned runner
passes it as one separate argument; only `-testparam:` values are comma-joined into
the node request. Verify the actual child's intact `-trace=net,bookmark,frame` and
`;SoftQuit` command rather than inferring transport from the requested environment.
The typed route bypasses batch caret parsing; do not encode native selectors.
Require the actual Editor command line to contain each single anchored selector.
The rejected batch attempts and their no-engine escape probe remain historical
evidence; a replacement count alone is insufficient to qualify a launch.

Run the report acceptance block below before continuing. Require the actual producer
PID to exit, then retain the capture path and hash. The serial lane must have no live
Editor when the consumer begins:

```sh
powershell.exe -NoProfile -Command \
    'if (Get-Process -Name UnrealEditor,UnrealEditor-Cmd -ErrorAction SilentlyContinue) { exit 1 }' || exit $?
test -s "${qa_dir}/network.utrace" || exit 1
producer_dir="${qa_dir}"
producer_root="${qa_root}"
producer_trace_sha="$(pixi run --manifest-path Build/Base/pixi.toml python -c \
    'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' \
    "${qa_dir}/network.utrace")" || exit $?
```

Installed UE 5.9 supports these direct-file flags in `TraceAuxiliary.cpp`; explicit
`-notraceserver` prevents automatic TraceServer startup. Omit `tracehost`,
`tracefiletrunc` and `tracefiletimestamps`. The compiled Development Editor definitions
enable tracing. `AutomationCommandline.cpp` supports `SoftQuit`, which requests an
ordinary exit rather than forced termination. It does not guarantee unconditional
final trace-buffer flushing; process exit and a nonempty file alone cannot qualify
the capture. The synchronous consumer's content assertions remain mandatory.

### Standalone asset audit: one case

The original G1 baseline and candidate launchers selected only this leaf in a fresh
NullRHI `UnrealEditor-Cmd.exe` process. Their forced `-TestExit` receipts prove isolated
selection and audit output, not proper WorldPartition cleanup. This route instead
uses explicit `SoftQuit`, forbids `-TestExit`, and requires observed normal shutdown.
It audits current asset semantics without compilation, saving or fixture generation.

```sh
prepare_qa_run asset-defaults
asset_dir="${qa_dir}"
asset_root="${qa_root}"
editor_shard_key=asset-defaults
expected=1
qa_filter='^Plugin.HorizonRPG.Inventory.LayoutAssetDefaults.FrozenBlueprintCanonicalDefaults$'
evidence_filter='StartsWith:Plugin.HorizonRPG.Inventory.LayoutAssetDefaults'
(
    source Build/Base/Script/common.sh
    export KANOBUILD_GAUNTLET_BUILD_KIND=Editor KANOBUILD_GAUNTLET_TEST_BUILD_PATH=-build=editor
    build_prepare_context
    build_prepare_gauntlet_project_root_junction_workaround
    MSYS2_ARG_CONV_EXCL='*' MSYS_NO_PATHCONV=1 build_python - \
        "${qa_manifest}" "${qa_root}" "${g1_input}" <<'AUDIT'
import json, os, subprocess, sys
from pathlib import Path
manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
shard = next(item for item in manifest["shards"] if item["key"] == "asset-defaults")
root = Path(sys.argv[2])
project = Path(os.environ["PROJECT_FILE"])
engine = Path(os.environ["UNREAL_ENGINE_ROOT"])
if project.drive.casefold() != root.drive.casefold() or not project.is_file():
    raise SystemExit("FAIL: standalone audit requires the same H: project identity")
argv = [str(engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), str(project),
    "-nullrhi", "-unattended", "-nop4", "-nosplash", "-NoSound", "-NoLiveCoding",
    "-AutoDeclinePackageRecovery", "-stdout", "-FullStdOutLogOutput", "-forcelogflush",
    "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
    "-ExecCmds=automation RunTests " + shard["automationFilter"] + ";SoftQuit",
    "-ReportExportPath=" + str(root / "report/Result"), "-userdir=" + str(root / "user"),
    "-abslog=" + str(root / "engine.log"), "-HrrG1AssetDefaultsInput=" + sys.argv[3],
    "-HrrG1AssetDefaultsOutput=" + str(root / "asset-cdo-audit.tsv")]
with (root / "standalone-launch.json").open("x", encoding="utf-8") as output:
    json.dump({"shard": shard["key"], "argv": argv}, output, indent=2)
completed = subprocess.run(argv, shell=False, check=False)
with (root / "standalone-result.json").open("x", encoding="utf-8") as output:
    json.dump({"exit_code": completed.returncode, "argv": argv}, output, indent=2)
raise SystemExit(completed.returncode)
AUDIT
) 2>&1 | tee "${qa_dir}/wrapper.log"
gauntlet_status=${PIPESTATUS[0]}
```

The status variable retains the common acceptance block's name; it contains the
direct Editor child status here. Run that block before continuing. Require its exact
one-case success, a fresh 126-asset/two-grid TSV with zero compiles/errors, and actual
`RequestExitWithStatus(0,0)`, ThirdPersonMap cleanup, WorldPartition uninitialization
and object-subsystem closure. The process must fully exit before the next shard.

### Trace consumer: one case

```sh
shard_values="$(pixi run --manifest-path Build/Base/pixi.toml python -c \
    'import json,sys; m=json.load(open(sys.argv[1])); s=next(s for s in m["shards"] if s["key"]=="trace-export"); print(s["expectedCount"],s["automationFilter"],s["evidenceFilter"],sep="\n")' \
    "${qa_manifest}")" || exit $?
mapfile -t shard_fields <<< "${shard_values}"
prepare_qa_run trace-export
consumer_dir="${qa_dir}"
consumer_root="${qa_root}"
editor_shard_key=trace-export
expected="${shard_fields[0]}"
qa_filter="${shard_fields[1]}"
evidence_filter="${shard_fields[2]}"
export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:EditorContext -TempDir=${qa_root}/temp"
mkdir -p "${qa_dir}/trace-export"
qa_args+=" -HRRNetTraceInput=${producer_root}/network.utrace"
qa_args+=" -HRRNetTraceOutput=${qa_root}/trace-export/network-spans.csv"
export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${qa_args} -ExecCmds=\"automation RunTests ${qa_filter};SoftQuit\""
run_typed_editor || exit $?
```

Run the acceptance block for this exact one-case report, then the Editor union gate.
`TraceExport` requires exactly one Begin/End bookmark for each Legacy/Iris mode,
non-overlapping intervals of at least 60 seconds, one server game and two outgoing
client connections per mode, attributed `NumFreeSlot`/`SlotDatas` content in both
modes and Iris container content. Invalid ancestry, bit spans or unresolved container
owners fail the case. A failed capture must be diagnosed; do not relax these assertions.

## Additional unattended demo cases: 13

These cases use existing authored assets and transient worlds, with no provider or
operator fixture. Keep the default Client role.

```sh
prepare_qa_run demo-extra
expected=13
qa_filter='StartsWith:_Validation.HorizonRPGDemo.ContentWarnings+'
qa_filter+='StartsWith:_Validation.HorizonRPGDemo.CookWarnings+'
qa_filter+='StartsWith:Project.HorizonRPGDemo.ItemAction.OrderedCompositePotion'
export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${qa_args} -ExecCmds=\"automation RunTests ${qa_filter};Quit\""
pixi run --manifest-path Build/Base/pixi.toml run-win64-editor-gauntlet-test-no-coverage \
    2>&1 | tee "${qa_dir}/wrapper.log"
gauntlet_status=${PIPESTATUS[0]}
```

## Headless Grid UI demo cases: 6

These cases require NullRHI, initialized Slate and the original local managers in
`RPGDemo_Main`. Keep the default Client role. The inherited Gauntlet `[AutoParam] Map`
sets the Client's positional game map before launch; no project map-routing code is needed.
Do not put a bare map path in `AdditionalCommandLine`: UE 5.9's option-only parser drops it.
Do not add `-noslate` or use a commandlet. Test outputs use fresh GUIDs.

```sh
prepare_qa_run grid-ui
expected=6
qa_filter='StartsWith:_Validation.HorizonRPGDemo.GridWeightUI'
game_map='/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main'
export KANOBUILD_GAUNTLET_EXTRA_ARGS="-testparam:Map=${game_map} -TempDir=${qa_root}/temp"
export KANOBUILD_GAUNTLET_ADDITIONAL_COMMAND_LINE="${qa_args} -nullrhi -ExecCmds=\"automation RunTests ${qa_filter};Quit\""
pixi run --manifest-path Build/Base/pixi.toml run-win64-editor-gauntlet-test-no-coverage \
    2>&1 | tee "${qa_dir}/wrapper.log"
gauntlet_status=${PIPESTATUS[0]}
```

The unqualified `_Input` and guarded `_Manual` cases remain outside these automation
invocations. Their source guards reject an ordinary ExecCmds/TestExit route.

## Win64 Development package

Use the existing named Pixi entrypoint from the repository root. Select a fresh stage
directory, retain other versioned archives and keep the preferred-toolchain guards enabled:

```sh
export UNREAL_ENGINE_ROOT='H:/EpicGames/Installed/UE_5.9'
export KANOBUILD_PROJECT_ROOT="$(pwd)"
export PROJECT_NAME=HorizonRPGDemo
export PROJECT_FILE="${KANOBUILD_PROJECT_ROOT}/HorizonRPGDemo.uproject"
export PROJECT_BRANCH=dev/5.9
export KANOBUILD_SKIP_SUBST=1
unset KANOBUILD_UBT_ARGS PROJECT_UBT_ARGS BUILD_GRAPH_TARGET GRAPH_PATH KANOBUILD_GRAPH_PATH
unset KANOBUILD_DISABLE_AUTOSDK_TOOLCHAIN_PREFLIGHT KANOBUILD_DISABLE_UBT_TOOLCHAIN_LOG_GUARD
unset KANOBUILD_ACCEPT_TEST_FAILURE_EXIT_CODES
package_stage="${KANOBUILD_PROJECT_ROOT}/Saved/StagedBuilds/UE59-$(date -u +%Y%m%dT%H%M%SZ)"
test ! -e "${package_stage}" || exit 1
export KANOBUILD_SKIP_ARCHIVE_PLATFORM_CLEAN=1
export KANOBUILD_SKIP_TAR=1
export KANOBUILD_EXTRA_BUILDCOOKRUN_ARGUMENTS="-stagingdirectory=${package_stage}"
pixi run --manifest-path Build/Base/pixi.toml build-win64-standalone-development
```

The qualified run completed in 480.75 seconds with exit zero and `BUILD SUCCESSFUL`.
Game Development compiled four actions; BuildCookRun took 453.91 seconds, including
137.67 seconds of cooking, 9.23 seconds of staging and 0.79 seconds of archiving.
UE 5.9.0 changelist 60351404 used preferred MSVC 14.50.35740 and Windows SDK
10.0.26100.0; all four Editor/Standalone preflight and log guards passed.

The cook processed 1,109 packages, excluded 16 for the platform and incrementally
skipped zero packages. It recorded zero errors and ten unique warnings: one existing
LegacyIterative/unversioned-content profile warning and nine authored chunk-zero policy
warnings covering `DR_GameItem`, `DTC_GameItem`, the DLC01 feature and six item tables.
This was a full cook. The profile and chunk policy warnings remain recorded; no assets
or packaging policy were rewritten to suppress them.

The fresh stage is `Saved/StagedBuilds/UE59-20261111-RPG-final/Windows`. The flattened
directory archive is
`Intermediate/BuildArtifacts/BuildPackage/Win64/dev-5.9/5.9.0.148.283/Development/Standalone`.
All three `HorizonRPGDemo.exe` files at source, stage and archive are 357,146,112 bytes
and share SHA256 `d89a564de341c0f04afba3017df9439062d2d1842cb7de37e273e9b95f0c691a`.
`package-final-acceptance.json` pins command, target receipt, guards, cook outcomes,
paths and hashes; `artifact-hashes.json` records the three executable identities.
All owned Unreal processes exited before delivery. This qualifies build/cook/stage/archive
and executable equivalence; the limitations above still apply.

## Authoritative report acceptance

A wrapper exit code alone is insufficient. Preserve its result, then run both commands
below in the same shell after each lane. The existing evidence verifier proves that
selected cases executed; it permits failed cases and is not a pass/completion gate.
The additional read-only index check requires a fresh final report, exact unique count,
successful terminal states and zero failed/skipped/in-process/not-run cases.
The Gauntlet log check also requires the supported TempDir. Every route requires the
actual child userdir under the new run root; shared `GauntletTemp` reuse cannot qualify
as fresh evidence. The direct audit additionally proves normal engine shutdown.

```sh
pixi run --manifest-path Build/Base/pixi.toml python \
    Build/Base/Script/reports/common/validate_required_test_evidence.py \
    --report-dir "${qa_dir}/report/Result" --suite ue59 \
    --required-reason 'UE 5.9 upgrade acceptance' --filter "${evidence_filter:-${qa_filter}}"
evidence_status=$?

pixi run --manifest-path Build/Base/pixi.toml python - \
    "${qa_dir}/report/Result/index.json" "${expected}" "${qa_dir}/run.started" \
    "${gauntlet_status}" "${evidence_status}" "${qa_root}" "${qa_dir}/wrapper.log" \
    "${qa_manifest:-}" "${default_shard_key:-${editor_shard_key:-}}" <<'PY'
import hashlib
import json
import re
import sys
from pathlib import Path

report, expected, started = Path(sys.argv[1]), int(sys.argv[2]), Path(sys.argv[3])
def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)

require(int(sys.argv[4]) == 0, "runner or child failed")
require(int(sys.argv[5]) == 0, "selected-filter evidence verifier failed")
run_root = sys.argv[6].replace("\\", "/").rstrip("/").casefold()
log = Path(sys.argv[7]).read_text(encoding="utf-8-sig", errors="replace")
normalized_log = log.replace("\\", "/").casefold()
shard_key = sys.argv[9]
if shard_key == "asset-defaults":
    terminal = json.loads((started.parent / "standalone-result.json").read_text(encoding="utf-8"))
    require(terminal["exit_code"] == 0, "standalone Editor did not exit cleanly")
    command = " ".join(terminal["argv"])
    require("-nullrhi" in command.lower() and "-TestExit" not in command
        and "-HrrG1CompileAssets" not in command and "-HrrG1SaveV1Fixture" not in command,
        "wrong standalone audit context or mutation mode")
    compact_log = re.sub(r"\s+", "", log)
    request_match = re.search(r"RequestExitWithStatus\(0,\s*0(?:,|\))", log)
    request = request_match.start() if request_match else -1
    cleanup = log.find("UWorld::CleanupWorld for ThirdPersonMap")
    uninitialize = next((match.start() for match in re.finditer(
        r"UWorldPartition::Uninitialize[^\r\n]*ThirdPersonMap", log)), -1)
    closed = log.find("Object subsystem successfully closed.")
    require(0 <= request < cleanup and request < uninitialize and closed > max(cleanup, uninitialize),
        "normal audit WorldPartition/object shutdown proof missing")
    require("RequestExit(1" not in compact_log and "RequestExitWithStatus(1," not in compact_log,
        "forced exit cannot qualify the asset audit")
    manifest = json.loads(Path(sys.argv[8]).read_text(encoding="utf-8"))
    contract = manifest["assetAuditContract"]
    source = Path(contract["input"])
    require(hashlib.sha256(source.read_bytes()).hexdigest() == contract["inputSha256"],
        "original asset selector input changed")
    audit = started.parent / "asset-cdo-audit.tsv"
    require(audit.is_file() and audit.stat().st_mtime_ns >= started.stat().st_mtime_ns,
        "standalone asset audit TSV is missing or stale")
    rows = [line.split("\t") for line in audit.read_text(encoding="utf-8-sig").splitlines()]
    assets = [row[1] for row in rows if row[0] == "ASSET" and row[-1] == "LOADED"]
    grids = [row for row in rows if row[0] == "GRID"]
    require(len(assets) == len(set(assets)) == 126
        and set(assets) == set(source.read_text(encoding="utf-8-sig").splitlines()),
        "standalone asset audit did not load the exact 126 packages")
    require(len(grids) == 2 and all(row[3] == "0" for row in grids)
        and not any(row[0] in ("COMPILE", "SETUP_RAW_V1") for row in rows),
        "standalone asset audit changed runtime membership or generated assets/fixtures")
    result = next((row for row in rows if row[0] == "RESULT"), [])
    require(all(field in result for field in
        ("Assets=126", "GridArchetypes=2", "CompiledBlueprints=0", "HasErrors=0")),
        "standalone asset audit did not complete cleanly in read-only mode")
else:
    require("-tempdir=" + run_root + "/temp" in normalized_log, "fresh supported TempDir missing from UAT")
child_commands = "\n".join(line for line in log.splitlines() if "LogInit: Command Line:" in line)
userdirs = [quoted or bare for quoted, bare in re.findall(r'-userdir=(?:"([^"]+)"|(\S+))',
    child_commands, flags=re.IGNORECASE)]
require(bool(userdirs), "actual child userdir command line missing")
require(all(path.replace("\\", "/").casefold().startswith(run_root + "/") for path in userdirs),
    "child userdir is outside the fresh run root")
require(report.is_file() and started.is_file(), "missing final index or run-start marker")
require(report.stat().st_mtime_ns >= started.stat().st_mtime_ns, "stale final report")
data = json.loads(report.read_text(encoding="utf-8-sig"))
tests = data.get("tests")
require(isinstance(tests, list) and len(tests) == expected, "incomplete or unexpected case count")
names = [item.get("fullTestPath", "") for item in tests]
require(all(names) and len(set(names)) == expected, "missing or duplicate case identities")
require(all(item.get("state") == "Success" for item in tests), "failed, skipped or unfinished case")
for key in ("succeeded", "succeededWithWarnings", "failed", "notRun", "inProcess"):
    require(isinstance(data.get(key), int), "missing summary counter: " + key)
require(data["succeeded"] + data["succeededWithWarnings"] == expected, "incomplete success summary")
require(all(data[key] == 0 for key in ("failed", "notRun", "inProcess")), "nonzero failure/incomplete summary")
require(data.get("skipped", 0) == 0, "nonzero skipped summary")
if shard_key:
    manifest = json.loads(Path(sys.argv[8]).read_text(encoding="utf-8"))
    shard = next(item for item in manifest["shards"] if item["key"] == shard_key)
    require(set(names) == set(shard["expectedNames"]), "shard identity omission or unexpected case")
receipt = {"status": "PASS", "shard": shard_key, "index": str(report.resolve()),
    "indexSha256": hashlib.sha256(report.read_bytes()).hexdigest(), "count": expected}
(started.parent / "acceptance.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
print(f"PASS: {expected} unique successful cases; fresh complete report: {report}")
PY
acceptance_status=$?
test "${acceptance_status}" -eq 0 || exit "${acceptance_status}"
if [[ -n "${default_shard_key:-}" ]]; then
    default_receipts+=("${qa_dir}/acceptance.json")
elif [[ -n "${editor_shard_key:-}" ]]; then
    editor_receipts+=("${qa_dir}/acceptance.json")
fi
```

The index check does not modify the raw report; it writes a task acceptance receipt.
After all eight default shards pass in the same shell, require the exact union:

```sh
pixi run --manifest-path Build/Base/pixi.toml python - \
    Build/Script/Validation/ue59-default-shards.json "${default_receipts[@]}" <<'UNION'
import hashlib, json, sys
from pathlib import Path
manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
expected = {item["key"]: set(item["expectedNames"]) for item in manifest["shards"]}
seen_keys, completed = set(), []
for filename in sys.argv[2:]:
    receipt = json.loads(Path(filename).read_text(encoding="utf-8"))
    key = receipt["shard"]
    if receipt["status"] != "PASS" or key not in expected or key in seen_keys:
        raise SystemExit("FAIL: missing, duplicate or unknown shard acceptance")
    report = Path(receipt["index"])
    if hashlib.sha256(report.read_bytes()).hexdigest() != receipt["indexSha256"]:
        raise SystemExit("FAIL: accepted report changed")
    data = json.loads(report.read_text(encoding="utf-8-sig"))
    names = [item["fullTestPath"] for item in data["tests"]]
    if set(names) != expected[key] or any(item["state"] != "Success" for item in data["tests"]):
        raise SystemExit("FAIL: shard names or states changed")
    seen_keys.add(key)
    completed.extend(names)
baseline_names = set().union(*expected.values())
if seen_keys != set(expected) or len(completed) != 807 or len(set(completed)) != 807 or set(completed) != baseline_names:
    raise SystemExit("FAIL: 807-name union has omissions or duplicates")
print("PASS: exact 807-name union across eight fresh processes")
UNION
```

After all three Editor shards pass, require the exact 121-name union, an unchanged
producer capture and the fresh nonempty CSV written by the trace consumer:

```sh
pixi run --manifest-path Build/Base/pixi.toml python - \
    Build/Script/Validation/ue59-editor-shards.json \
    "${producer_dir}/network.utrace" "${producer_trace_sha}" \
    "${consumer_dir}/trace-export/network-spans.csv" "${asset_dir}/asset-cdo-audit.tsv" \
    "${g1_input}" "${editor_receipts[@]}" <<'EDITOR'
import hashlib, json, sys
from pathlib import Path
manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
expected = {item["key"]: set(item["expectedNames"]) for item in manifest["shards"]}
trace, csv = Path(sys.argv[2]), Path(sys.argv[4])
if not trace.is_file() or trace.stat().st_size == 0:
    raise SystemExit("FAIL: missing producer capture")
if hashlib.sha256(trace.read_bytes()).hexdigest() != sys.argv[3]:
    raise SystemExit("FAIL: producer capture changed during consumption")
if not csv.is_file() or csv.stat().st_size == 0:
    raise SystemExit("FAIL: missing trace-consumer CSV")
for name in ("02-overfill.png", "03-exact-fit.png", "04-reset.png"):
    picture = trace.parent / "viewport" / name
    if not picture.is_file() or picture.stat().st_size < 24:
        raise SystemExit("FAIL: missing viewport screenshot: " + name)
audit = Path(sys.argv[5])
if not audit.is_file() or audit.stat().st_mtime_ns < (audit.parent / "run.started").stat().st_mtime_ns:
    raise SystemExit("FAIL: asset-defaults case did not write its audit")
rows = [line.split("\t") for line in audit.read_text(encoding="utf-8-sig").splitlines()]
assets = [row[1] for row in rows if row[0] == "ASSET" and row[-1] == "LOADED"]
grids = [row for row in rows if row[0] == "GRID"]
required_hosts = {
    "/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_GameState",
    "/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState",
}
expected_assets = set(Path(sys.argv[6]).read_text(encoding="utf-8-sig").splitlines())
if (len(assets) != 126 or len(set(assets)) != 126 or set(assets) != expected_assets
        or len(grids) != 2 or not required_hosts.issubset({row[1] for row in grids})):
    raise SystemExit("FAIL: incomplete asset/default-host audit")
if any(row[3] != "0" for row in grids) or any(row[0] in ("COMPILE", "SETUP_RAW_V1") for row in rows):
    raise SystemExit("FAIL: authored runtime memberships or unexpected asset/fixture generation")
result = next((row for row in rows if row[0] == "RESULT"), [])
if not all(field in result for field in ("Assets=126", "CompiledBlueprints=0", "HasErrors=0")):
    raise SystemExit("FAIL: asset audit did not complete cleanly without compilation")
if "GridArchetypes=" + str(len(grids)) not in result:
    raise SystemExit("FAIL: inconsistent grid-archetype audit count")
seen_keys, completed = set(), []
for filename in sys.argv[7:]:
    receipt = json.loads(Path(filename).read_text(encoding="utf-8"))
    key = receipt["shard"]
    if receipt["status"] != "PASS" or key not in expected or key in seen_keys:
        raise SystemExit("FAIL: missing, duplicate or unknown Editor acceptance")
    report = Path(receipt["index"])
    if hashlib.sha256(report.read_bytes()).hexdigest() != receipt["indexSha256"]:
        raise SystemExit("FAIL: accepted Editor report changed")
    data = json.loads(report.read_text(encoding="utf-8-sig"))
    names = [item["fullTestPath"] for item in data["tests"]]
    if set(names) != expected[key] or any(item["state"] != "Success" for item in data["tests"]):
        raise SystemExit("FAIL: Editor names or states changed")
    seen_keys.add(key)
    completed.extend(names)
if seen_keys != set(expected) or len(completed) != 121 or len(set(completed)) != 121:
    raise SystemExit("FAIL: 121-name Editor union has omissions or duplicates")
print("PASS: exact 121-name Editor union; immutable capture consumed successfully")
EDITOR
```

Review warning successes separately; they remain successful terminal cases. A missing
report, count drift, duplicate identity, unfinished state or any failure blocks acceptance.
Do not re-label a partial run or adjust its expected count to the observed completions.

## Qualification history

The first default run was gracefully aborted after the known stale snapshot-pointer
fixture failure: 312/807 unique cases completed (311 success, one failure), leaving 495
unvalidated and no final `index.json`. Preserve `Intermediate/q59/tests.log`, the partial
`r1` report and `tests-aborted-result.json` as non-passing evidence. The pinned wrapper
returned zero after interruption; this is a known false-green limitation, not acceptance.
`Build/Base` is unchanged; the complete-report gate above is mandatory before commit.

The later full run crashed before completion: 357 unique cases succeeded and 450
remained unvalidated, with no final index (wrapper 152, evidence verifier 65,
acceptance 2). Preserve `tests-full.log`, the partial `r3` report and
`tests-full-crash-result.json` as non-passing evidence. Replayed log lines do not
increase the unique completed count. The focused resolver rerun passed 9/9 cases;
its actual userdir was under shared engine `GauntletTemp`, so it is not fresh-userdir
qualified and does not replace the incomplete 807-case lane.

The leaf-level SlotBased diagnostic filter matched zero tests (`tests-slot-control.log`,
partial `r7`, wrapper 152, evidence verifier 65, no final index). Do not infer a case
pass from a requested filter. The known matching registration prefix is
`StartsWith:Plugin.HorizonRPG.Inventory.SlotBased`.

Fresh supported TempDir controls then passed:

- `tests-slot-prefix.log` / `r8`: all five SlotBased leaves, three clean successes
  and two warning successes; final report and both acceptance gates passed.
- `tests-registry-slot.log` / `r9`: eleven RegistryDiagnostic leaves plus the same
  five SlotBased leaves, 15 clean successes and one warning success. The active-corpus
  case executed at start index 1 before the preference cases at 13 and 14.
- Both diagnostic JSON files contain eleven unique IDs with row, owner, currentness
  and verified provenance present, availability `Available`, and empty diagnostics.
  At this checkpoint, no rejected ID or original null-return trigger was established.

These controls support the fixture's ownership/prerequisite correction, not a
production resolver fix. `GetGameItemTableRow` returns nullable borrowed native-cache
memory. The three SlotBased metadata reads now retain an owned `DefinitionView`,
assert a non-null row, owner and current availability before dereference, and report
the exact ID/status/provenance on failure. All IDs and AddItem assertions are retained;
no row is skipped and no readiness wait was added. The unrelated snapshot fixture
checks pointer identity within one owner and independently compares public resolution
values/provenance across snapshots. The strict fresh 807-name union remains required.

The complete `r10` run later executed all 807 cases but failed acceptance: 699 clean
successes, 82 warning successes and 26 failures; wrapper 152, evidence verifier zero,
strict gate 2. The SlotBased diagnostics identify `DR_GameItem:DLC01_Weapon01` with
verified physical provenance but unavailable provider/row/owner/currentness.
Controlled DefinitionValidation fixtures had replaced then removed the singleton
provider hook, deliberately leaving previously governed roots blocked. The same
mixed process entered 22 real-DLC fixtures with native state `Active`, contrary to
their fresh `Registered` contract. These are execution-isolation violations, not
permission to restore hooks or weaken provider guards. The Adapter failure was an
older partial-return expectation superseded by the October 21 public contract;
the frozen-V2 failure lacked its required original fixture argument. Preserve the
complete failed report and `full-final-failure-summary.json`; the eight-process
partition replaces the invalid single-process acceptance assumption, not its evidence.

The eight fresh reports `r12` through `r19` subsequently passed the exact default
807-name union: 710 clean successes and 97 warning successes, with no failures,
skips, unfinished cases, omissions or overlaps. Every wrapper, selected-evidence
and strict completion gate returned zero. `default-shards-union-acceptance.json`
pins the tracked manifest, baseline and all final report hashes. These warning
successes remain visible; no warning cleanup or asset resave is part of this upgrade.

The first targeted Editor attempt executed 116 cases rather than the static 121
inventory and failed four cases. Its `r4` report and `editor-failure-summary.json`
remain non-passing evidence. Five requested leaf prefixes matched zero cases;
actual selected names and anchored leaf corrections must be checked before acceptance.
The later focused Editor diagnostic selected five predeclared names, all successful
(two clean, three with warnings), but its runner preset expected four. Its strict gate
returned 2; preserve this supplemental non-passing qualification rather than changing
the expected count after execution. All 121 original names remain mandatory.
The trace-producer attempts `r21` and `r23` lost the leading anchors in Windows batch
transport. Both were closed before test work and remain non-passing evidence; the
second candidate's intended encoding replacement had not applied. Their trace commas
and `SoftQuit` arrived intact. Caret transport is qualified separately from the
immutable native selectors and still requires final argv and child-command proof.
The typed-argument producer `r29` preserved the canonical filter and trace flags,
then crashed in PIE teardown garbage collection after 39 unique successes, leaving
81 unvalidated cases and no final index. Wrapper zero, evidence verifier 65 and
strict gate 2 are non-passing evidence. Preserve its log, partial trace and three
screenshots; neither artifact existence nor successful transport qualifies the run.
The fresh debug-collector Cold-only control `r31` passed, but the four-case
Viewport/Magnet/Cold replay `r32` reproduced the crash after three successes. Its
diagnostic identifies the editor world's `WorldSettings.DefaultGameMode` member.
Installed CQ saves that original class in an untracked native `TSubclassOf`, then
replaces the map and restores the class after the cold test's forced GC. The project
fixtures in both LayoutComposition and LogicalSnapshot now retain exactly that
pre-Build class in a `TStrongObjectPtr<UClass>` declared before their Network member.
Reverse member destruction retains the class through CQ restoration and PIE teardown.
The fixtures also assert that forced source GC preserves the saved class's exact
identity. No AFTER_EACH reset, engine patch, global rooting or production change is
used. Original forced-GC and weak source-collection assertions remain intact. The
previously crashing four-case debug-collector replay passed with the LayoutComposition
correction; this focused control does not qualify the final normal 121-name union.
Both class-lifetime corrections still require that complete runtime requalification.
The later normal 120-case producer `r38` crashed after 39 successes during cold forced
GC of the inactive ThirdPersonMap loaded by the real asset audit. Its fresh TSV records
126 assets, two grid archetypes, zero compiles and no audit errors, but the partial run
has no complete passing index and remains NONPASS. The former two-process manifest
SHA256 `7df3d3235d4d1fe9b443b7e99fb8a85921e1f8177d74f354de3fd29b05a68bf0` is preserved
at `Intermediate/q59/ue59-editor-shards-two-process-superseded.json`. The replacement
119+1+1 partition preserves its exact 121-name inventory and all normal GC assertions.
Historical G1 launchers already isolated this audit in a one-leaf Editor process, but
used forced TestExit. They establish selection/output provenance only; the new audit
must prove nonforced PreExit cleanup. No engine, asset filter or production code is changed.
The first 119-case producer `r40` then failed during startup: zero discovered and zero
completed tests, with all 119 still unvalidated and no final index. Wrapper 152, evidence
verifier 65 and strict gate 2 remain NONPASS in `tests-editor-producer-split-startup.json`.
Its primary failure was the native 528-pixel width and `PlatformPreInit.ResolutionTooLow`
exit request. The subsequent DDC-unavailable fatal occurred after that request. No DDC
cache cleanup, engine bypass or runtime-test qualification is established by this attempt.
The fresh 119-case producer `r43` subsequently completed in 350.43 seconds with
86 clean successes, 32 warning successes and one failure; no case remained unfinished.
Its complete report has the exact 119 expected names, but wrapper 152 and strict
acceptance remain NONPASS despite selected-evidence verifier zero. The sole failure
is `BackpackCapacityAdmission`: its two required owned definition views were unavailable.
Provider/world/order triage was then pending; this attempt had no GC or WorldPartition crash.
Retain its complete report and `tests-editor-producer-split-r2-acceptance.json` unchanged.
The independent one-case asset audit may qualify separately; `TraceExport` still requires
a qualified complete producer capture before it can establish the final 121-name union.
The isolated asset audit `r41` subsequently qualified with one clean success in
59.25 seconds: child exit zero, positive-evidence verifier zero and exact one-case
report. Its fresh TSV contains all 126 original selected assets, exactly two grid
archetypes, zero runtime memberships, zero Blueprint compiles and no errors. TSV SHA256:
`5a7b53b0a7101982446a1a38b9ae590739624ba5f0b119688a97bd321d825e1c`.
The actual nonforced zero-status exit request preceded ThirdPersonMap cleanup and
WorldPartition uninitialization; object-subsystem closure followed both, and all owned
processes exited. Preserve `asset-audit-v2-acceptance.json`, its child proof and the
complete `r41` report. This qualifies the standalone SoftQuit/PreExit lifecycle; it does
not establish safety of an asset audit followed by mid-process cold forced GC.
The focused `r44` baseline reproduced the Backpack failure with exactly two cases:
Legacy LogicalSnapshot cold reconstruction succeeded, then Backpack admission failed
with both required definition rows reporting `RegistryUnavailable`. Both cases completed;
the report contains one clean success, one failure and no unfinished case. This short
sequence preserves the original cold forced-GC behavior and establishes the failing
order without the other 117 producer cases. Preserve `r44` as NONPASS baseline evidence;
the production resolver and provider guards remain unchanged.
The Backpack fixture now loads and strongly retains the exact shipped `DR_GameItem`
asset before opening its map. Editor registry-map entries are weak; after an earlier
cold-GC case, the fixture reloads this prerequisite and owns it through map launch
and its latent work.
It verifies that the subsystem selects the same initialized registry, resolves and
requests both original row IDs, and retains owned definition views with the existing
row/owner/currentness/provenance assertions. The strong registry owner is released on
early failure and after the case; no hook restoration, skipped ID, readiness polling,
extended timeout, duplicate registry or production resolver change is introduced.
The exact corrected Legacy-then-Backpack sequence `r45` passed both cases in 291.51
seconds: one clean and one warning success, wrapper zero, no failed or unfinished case,
and no remaining Unreal process. Diagnostics show no selected registry before setup,
then retained and selected pointers to the same exact initialized `DR_GameItem` asset.
Both IDs resolved and acquired with available, owned, current, verified definition
views and empty diagnostics. `backpack-predecessor-fixed-summary.json` pins source
SHA256 `8ca1fc60396c71a1ae0a33b1d11ff279a504624f7d8d5d20f3a7ad9872c65133`.
The final Editor compile also passed in 74.79 seconds. These focused results qualify
the fixture correction; at that checkpoint, the full rendered producer and trace union
still required their own complete passing evidence.
The final normal rendered producer `r46` then qualified all 119 exact expected names
in 393.43 seconds: 86 clean and 33 warning successes, zero failed, skipped or unfinished
cases, and zero wrapper/evidence/strict gate statuses. Backpack diagnostics retained
available, owned, current and verified rows with empty diagnostics. The producer fully
exited and preserved its 9,844,506-byte capture, SHA256
`450f59760312252e08c599bf027b482d10d8d35556c08a309ca5f84169b18eb4`.
The fresh named viewport artifacts `02-overfill.png`, `03-exact-fit.png` and
`04-reset.png` qualified under `v46`; `tests-editor-producer-split-r3-acceptance.json`
records their hashes and the frozen manifest hash. Visual review of these automated
rendered captures confirmed overfill rejection at 5.75/6 kg with `WeightCapacityExceeded`,
accepted zero/remainder one; exact fit at 6/6 kg and zero remaining with `Committed`,
accepted one/remainder zero; and reset weights of source 6.50/12 kg and target 0.50/6 kg.
This evidence does not claim manual input acceptance. The failed `r43` and `r44` reports
remain NONPASS history. At that checkpoint, the exact 121-name union still required
`TraceExport` content assertions against the accepted immutable capture.
The fresh `TraceExport` consumer `r42` subsequently passed as one warning success in
78.48 seconds, with wrapper/evidence/strict gates zero. Its content analysis covered
88,151 raw events and 1,920 container events, with zero invalid spans or unresolved
owners, and passed the mandatory Legacy/Iris workload bookmark, interval, connection
and attributed-content assertions. The producer capture remained unchanged. The fresh
6,350,193-byte CSV has SHA256
`c9ba65d2207f80ee1770784cbc3c1e3f86cc7abe9b74c7d91fdb4c7ec02df5af`.
`editor121-union-acceptance.json` then qualified the exact 119+1+1 partition: 121 unique
successes, comprising 87 clean and 34 warning successes, with zero failed, skipped,
unfinished, omitted or overlapping names and zero overlap with the default 807 corpus.
It pins all three complete raw reports, the unchanged capture, consumer CSV, accepted
asset audit and three viewport images. Warning successes remain visible. This trace
qualification applies to the immutable task-owned capture and authored Legacy/Iris
workloads. The subsequent Win64 Development package passed its separate
build/cook/stage/archive and artifact-hash gates, as recorded in the package section.
`LayoutAssetDefaults.FrozenBlueprintCanonicalDefaults` returns its authored no-audit
result without an explicit frozen inventory input. These commands do not claim a
frozen asset/CDO baseline audit.
The additional 13-case route and final Grid UI six-case route passed their complete
gates. Preserve the earlier failed Grid transport attempt, whose converted virtual
map and false-zero wrapper are not passing evidence.

Earlier Editor attempts also remain non-passing evidence: `editor.log` selected the
unsupported Matrix graph, `editor-final.log` encountered the stale `UMGToolSet`
requirement, and `editor-final2.log` encountered the unused moved Cascade header.
Their scoped corrections do not turn those earlier attempts into successful runs.
