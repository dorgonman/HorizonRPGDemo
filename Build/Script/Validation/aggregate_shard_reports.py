#!/usr/bin/env python3
"""Merge fresh-process shard automation reports into the canonical CI report.

Why this exists
---------------
The UE 5.9 default Client corpus cannot run inside a single process. The
validated execution model (Build/Script/Validation/ue59-default-shards.json and
docs/ue5.9-validation.md) runs eight isolation shards, each in its own fresh
Gauntlet process:

* ``Plugin.HorizonRPG.GameItem.DefinitionValidation.*`` replaces and then removes
  the singleton provider hook and deliberately leaves governed roots blocked, so
  every later case in the same process observes
  ``DR_GameItem:DLC01_Weapon01`` with Availability=0/Row=0/Owner=0. That produced
  the ~114 cascading failures in Plugin.HorizonRPG.Inventory.* families
  (Jenkins Build/Development #136, Build/Test #65).
* Map-scoped tests load ``RPGDemo_Main`` 48 times, and that map auto-activates
  ``LoadGameFeaturePlugin HorizonRPGDemoDLC01``. The 22 real-DLC fixtures
  therefore entered with native state ``Active`` instead of the ``Registered``
  state they require.

The CI report contract still expects exactly one node
(``Result/index.json``, ``Result/junit-report.xml``, ``Result/ctest-report.xml``,
``Coverage/<node>/``). This tool merges the eight per-shard ``index.json``
payloads into that single canonical report and enforces the exact union gate
before anything is published. It never relaxes an assertion, never drops a
required case and never invents a case: the manifest's expected name sets are the
authority and a mismatch is a hard failure.

Usage
-----
    aggregate_shard_reports.py \
        --manifest Build/Script/Validation/ue59-default-shards.json \
        --shard main=<shard-root>/Result/index.json \
        ... \
        --output-index <report-root>/Result/index.json \
        [--output-html <report-root>/Result/index.html]

Exit codes: 0 success, 65 contract violation (missing/duplicate/unexpected case,
non-success state, shard missing), 66 unusable input.
"""

from __future__ import annotations

import argparse
import html
import json
import sys
from pathlib import Path
from typing import Any


CONTRACT_FAILURE_EXIT_CODE = 65
INPUT_FAILURE_EXIT_CODE = 66

SUCCESS_STATES = {"success", "passed"}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, help="Shard manifest JSON")
    parser.add_argument(
        "--shard",
        action="append",
        default=[],
        metavar="KEY=INDEX_JSON",
        required=True,
        help="Shard key and the per-shard index.json produced by that shard",
    )
    parser.add_argument("--output-index", required=True, help="Canonical merged index.json")
    parser.add_argument("--output-html", help="Optional canonical merged HTML report")
    parser.add_argument(
        "--summary-json",
        help="Optional machine-readable acceptance receipt for the merged union",
    )
    parser.add_argument(
        "--topology",
        default="Client",
        help="Topology whose shards are gated by this merge (default: Client)",
    )
    return parser.parse_args()


class ContractError(Exception):
    """A shard report violates the frozen shard/union contract."""


def load_json(path: Path) -> dict[str, Any]:
    try:
        return json.loads(path.read_text(encoding="utf-8-sig"))
    except OSError as error:
        raise ContractError(f"cannot read {path}: {error}") from error
    except json.JSONDecodeError as error:
        raise ContractError(f"{path} is not valid JSON: {error}") from error


def normalize_state(value: object) -> str:
    return "".join(ch for ch in str(value or "").lower() if ch.isalnum())


def test_identity(test: dict[str, Any]) -> str:
    for key in ("fullTestPath", "testDisplayName", "testName"):
        value = str(test.get(key) or "").strip()
        if value:
            return value
    return ""


def shard_rows(manifest: dict[str, Any]) -> list[dict[str, Any]]:
    shards = manifest.get("shards")
    if not isinstance(shards, list) or not shards:
        raise ContractError("shard manifest does not declare any shard")
    return shards


def shard_topology(shard: dict[str, Any]) -> str:
    return str(shard.get("topology") or "Client").strip() or "Client"


def topology_rows(
    manifest: dict[str, Any], topology: str
) -> list[dict[str, Any]]:
    """Return the shards that belong to one topology.

    The manifest keeps the Editor-only cases in their own shard so the client
    lane never expects a case that a packaged client cannot discover, while the
    Editor lane keeps the same names gated.
    """
    return [shard for shard in shard_rows(manifest) if shard_topology(shard) == topology]


def expected_names_by_key(manifest: dict[str, Any]) -> dict[str, set[str]]:
    expected: dict[str, set[str]] = {}
    for shard in shard_rows(manifest):
        key = str(shard.get("key") or "").strip()
        if not key:
            raise ContractError("shard manifest contains a shard without a key")
        names = shard.get("expectedNames")
        if not isinstance(names, list):
            raise ContractError(f"shard '{key}' does not declare expectedNames")
        expected[key] = {str(name).strip() for name in names}
    return expected


def collect_shard_reports(
    shard_arguments: list[str],
) -> dict[str, Path]:
    reports: dict[str, Path] = {}
    for argument in shard_arguments:
        if "=" not in argument:
            raise ContractError(f"--shard expects KEY=INDEX_JSON, got '{argument}'")
        key, _, value = argument.partition("=")
        key = key.strip()
        if not key:
            raise ContractError(f"--shard expects KEY=INDEX_JSON, got '{argument}'")
        if key in reports:
            raise ContractError(f"--shard key '{key}' was provided more than once")
        reports[key] = Path(value.strip())
    return reports


def validate_shard(
    key: str,
    path: Path,
    expected: set[str],
) -> tuple[list[dict[str, Any]], dict[str, Any]]:
    if not path.is_file():
        raise ContractError(f"shard '{key}' produced no authoritative report: {path}")

    payload = load_json(path)
    tests = payload.get("tests")
    if not isinstance(tests, list):
        raise ContractError(f"shard '{key}' report has no tests array: {path}")

    identities = [test_identity(test) for test in tests]
    if any(not identity for identity in identities):
        raise ContractError(f"shard '{key}' report contains a case without an identity")
    if len(set(identities)) != len(identities):
        duplicates = sorted({name for name in identities if identities.count(name) > 1})
        raise ContractError(
            f"shard '{key}' report repeats {len(duplicates)} case identity/identities: "
            + ", ".join(duplicates[:5])
        )

    observed = set(identities)
    missing = sorted(expected - observed)
    unexpected = sorted(observed - expected)
    if missing:
        raise ContractError(
            f"shard '{key}' is missing {len(missing)} required case(s): " + ", ".join(missing[:5])
        )
    if unexpected:
        raise ContractError(
            f"shard '{key}' reported {len(unexpected)} unexpected case(s): "
            + ", ".join(unexpected[:5])
        )

    failed_states = sorted(
        {
            f"{test_identity(test)}={test.get('state')}"
            for test in tests
            if normalize_state(test.get("state")) not in SUCCESS_STATES
        }
    )
    if failed_states:
        raise ContractError(
            f"shard '{key}' has {len(failed_states)} non-success case(s): "
            + ", ".join(failed_states[:5])
        )

    for counter in ("failed", "notRun", "inProcess", "skipped"):
        value = payload.get(counter, 0)
        try:
            numeric = int(value)
        except (TypeError, ValueError) as error:
            raise ContractError(
                f"shard '{key}' report has a non-numeric {counter} counter: {value!r}"
            ) from error
        if numeric != 0:
            raise ContractError(f"shard '{key}' report has a nonzero {counter} counter: {numeric}")

    return tests, payload


def merged_payload(
    manifest: dict[str, Any],
    shard_payloads: list[dict[str, Any]],
) -> dict[str, Any]:
    merged: dict[str, Any] = {
        "devices": [],
        "reportCreatedOn": "",
        "succeeded": 0,
        "succeededWithWarnings": 0,
        "failed": 0,
        "notRun": 0,
        "inProcess": 0,
        "skipped": 0,
        "totalDuration": 0.0,
        "comparisonExported": False,
        "comparisonExportDirectory": "",
        "tests": [],
    }

    devices: list[dict[str, Any]] = []
    seen_devices: set[str] = set()
    report_created_on = ""

    for payload in shard_payloads:
        for device in payload.get("devices") or []:
            if not isinstance(device, dict):
                continue
            key = str(device.get("instance") or device.get("deviceName") or "")
            if key and key in seen_devices:
                continue
            if key:
                seen_devices.add(key)
            devices.append(device)
        created = str(payload.get("reportCreatedOn") or "")
        if created > report_created_on:
            report_created_on = created
        # Keep the descriptive scalars the shared report sync writes into index.json.
        for key in ("clientDescriptor", "platform"):
            if key not in merged and payload.get(key):
                merged[key] = payload.get(key)
        try:
            merged["totalDuration"] += float(payload.get("totalDuration", 0.0) or 0.0)
        except (TypeError, ValueError):
            pass
        for counter in ("succeeded", "succeededWithWarnings", "failed", "notRun", "inProcess", "skipped"):
            try:
                merged[counter] += int(payload.get(counter, 0) or 0)
            except (TypeError, ValueError):
                raise ContractError(f"shard report has a non-numeric {counter} counter")
        merged["tests"].extend(payload.get("tests") or [])

    merged["devices"] = devices
    merged["reportCreatedOn"] = report_created_on
    merged["shardContract"] = {
        "manifest": str(manifest.get("workItem") or ""),
        "baselineCount": manifest.get("baselineCount"),
        "requiredUniqueUnion": (manifest.get("contract") or {}).get("requiredUniqueUnion"),
        "shards": [str(shard.get("key")) for shard in shard_rows(manifest)],
    }
    return merged


def render_html(merged: dict[str, Any], manifest: dict[str, Any]) -> str:
    tests = merged.get("tests") or []
    rows = []
    for test in tests:
        state = str(test.get("state") or "")
        rows.append(
            "<tr><td class=\"state state-{state}\">{state}</td><td>{name}</td><td>{duration}</td></tr>".format(
                state=html.escape(state),
                name=html.escape(test_identity(test)),
                duration=html.escape(str(test.get("duration", ""))),
            )
        )
    contract = manifest.get("contract") or {}
    header = (
        "<h1>HorizonRPGDemo UE 5.9 default Client corpus</h1>"
        "<p>Eight fresh-process shards merged into one canonical node report.</p>"
        "<ul>"
        "<li>Unique cases: {unique}</li>"
        "<li>Expected union: {expected}</li>"
        "<li>Neutral map: {map}</li>"
        "<li>Processes: {processes}</li>"
        "</ul>"
    ).format(
        unique=len({test_identity(test) for test in tests}),
        expected=html.escape(str(contract.get("requiredUniqueUnion", ""))),
        map=html.escape(str(contract.get("neutralMap", ""))),
        processes=html.escape(str(contract.get("processes", ""))),
    )
    return (
        "<!DOCTYPE html>\n"
        '<html><head><meta charset="UTF-8"><title>HorizonRPGDemo shard union</title>'
        "<style>body{font-family:Segoe UI,Arial,sans-serif;margin:24px}"
        "table{border-collapse:collapse;width:100%}"
        "td,th{border:1px solid #ccc;padding:4px 6px;font-size:13px;text-align:left}"
        "th{background:#eee}.state-Success{color:#0a0}.state-Fail{color:#b00}</style>"
        "</head><body>" + header + "<table><tr><th>State</th><th>Case</th><th>Duration</th></tr>"
        + "".join(rows)
        + "</table></body></html>\n"
    )


def main() -> int:
    args = parse_args()

    manifest_path = Path(args.manifest)
    if not manifest_path.is_file():
        print(f"FAIL: shard manifest not found: {manifest_path}", file=sys.stderr)
        return INPUT_FAILURE_EXIT_CODE

    try:
        manifest = load_json(manifest_path)
        topology = str(args.topology or "Client").strip() or "Client"
        topology_shards = topology_rows(manifest, topology)
        if not topology_shards:
            raise ContractError(f"the manifest declares no '{topology}' shard")
        expected = expected_names_by_key(manifest)
        reports = collect_shard_reports(args.shard)

        topology_keys = {str(shard.get("key")) for shard in topology_shards}
        missing_keys = sorted(topology_keys - set(reports))
        if missing_keys:
            raise ContractError(
                "shard(s) never produced a report: " + ", ".join(missing_keys)
            )
        unknown_keys = sorted(set(reports) - topology_keys)
        if unknown_keys:
            raise ContractError(
                "shard report(s) are not declared for topology "
                f"'{topology}': " + ", ".join(unknown_keys)
            )

        contract = manifest.get("contract") or {}
        required_union = contract.get(f"{topology.lower()}UniqueUnion")
        if required_union is None:
            required_union = contract.get("requiredUniqueUnion")
        neutral_map = contract.get("neutralMap")

        all_tests: list[dict[str, Any]] = []
        shard_payloads: list[dict[str, Any]] = []
        completed: list[str] = []
        for key in [str(shard.get("key")) for shard in topology_shards]:
            tests, payload = validate_shard(key, reports[key], expected[key])
            all_tests.extend(tests)
            shard_payloads.append(payload)
            completed.extend(test_identity(test) for test in tests)

        if len(completed) != len(set(completed)):
            duplicates = sorted({name for name in completed if completed.count(name) > 1})
            raise ContractError(
                f"union repeats {len(duplicates)} case identity/identities: "
                + ", ".join(duplicates[:5])
            )

        baseline = set().union(*(expected[key] for key in topology_keys)) if topology_keys else set()
        if set(completed) != baseline:
            raise ContractError(
                "union is not the exact expected name set: "
                f"missing {len(baseline - set(completed))}, "
                f"unexpected {len(set(completed) - baseline)}"
            )
        if required_union is not None and len(set(completed)) != int(required_union):
            raise ContractError(
                f"union holds {len(set(completed))} unique cases, contract requires {required_union}"
            )
        if contract.get("skippedAllowed") not in (None, 0):
            raise ContractError("shard manifest allows skipped cases; the CI lane forbids them")
        if contract.get("omissionsAllowed") not in (None, 0):
            raise ContractError("shard manifest allows omissions; the CI lane forbids them")
        if neutral_map:
            for shard in topology_shards:
                if str(shard.get("map") or "") != str(neutral_map):
                    raise ContractError(
                        f"shard '{shard.get('key')}' does not use the neutral map {neutral_map}"
                    )

        merged = merged_payload(manifest, shard_payloads)
        merged["tests"].sort(key=lambda test: test_identity(test))

        output_index = Path(args.output_index)
        output_index.parent.mkdir(parents=True, exist_ok=True)
        output_index.write_text(
            json.dumps(merged, indent=1, sort_keys=False) + "\n", encoding="utf-8"
        )

        if args.output_html:
            output_html = Path(args.output_html)
            output_html.parent.mkdir(parents=True, exist_ok=True)
            output_html.write_text(render_html(merged, manifest), encoding="utf-8")

        if args.summary_json:
            summary_path = Path(args.summary_json)
            summary_path.parent.mkdir(parents=True, exist_ok=True)
            summary_path.write_text(
                json.dumps(
                    {
                        "status": "PASS",
                        "shards": [str(shard.get("key")) for shard in shard_rows(manifest)],
                        "uniqueCases": len(set(completed)),
                        "requiredUniqueUnion": required_union,
                        "neutralMap": neutral_map,
                    },
                    indent=2,
                )
                + "\n",
                encoding="utf-8",
            )

        print(
            "PASS: exact {count}-case union merged from {shards} fresh-process shards".format(
                count=len(set(completed)),
                shards=len(shard_payloads),
            )
        )
        return 0
    except ContractError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return CONTRACT_FAILURE_EXIT_CODE


if __name__ == "__main__":
    raise SystemExit(main())
