#!/usr/bin/env python3
"""Verify the frozen UE 5.9 default-shard manifest contract.

Why this exists
---------------
The CI lane runs the eight authored isolation shards from
Build/Script/Validation/ue59-default-shards.json, each in its own fresh Client
process, and then gates the exact 807-name union (docs/ue5.9-validation.md). The
manifest is the authority for shard keys, Automation filters, maps and the expected
case names. This validator proves the manifest still satisfies that contract without
an engine, so a drift in the manifest fails fast instead of producing a partially
executed CI lane.

Contract (from the manifest's own "contract" block and the validated run):
  * eight shards, every one with "freshProcess": true;
  * every shard uses the neutral map /Game/_HorizonRPGDemoMinimal/Map/MainMenu;
  * the shard name sets are pairwise disjoint and their union is exactly
    "requiredUniqueUnion" (807) unique names;
  * each shard's expectedCount equals the size of its expected name set;
  * skipped, omitted and in-process cases are forbidden;
  * the main shard filter stays the validated 23-selector / 1112-character filter.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


FAILURE_EXIT_CODE = 65


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, help="Shard manifest JSON")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    path = Path(args.manifest)
    try:
        manifest = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"FAIL: cannot read the shard manifest {path}: {error}", file=sys.stderr)
        return FAILURE_EXIT_CODE

    problems: list[str] = []

    shards = manifest.get("shards")
    if not isinstance(shards, list):
        print("FAIL: the shard manifest does not declare a shards array", file=sys.stderr)
        return FAILURE_EXIT_CODE

    contract = manifest.get("contract") or {}
    neutral_map = contract.get("neutralMap")
    required_union = contract.get("requiredUniqueUnion")
    expected_processes = contract.get("processes")
    client_processes = contract.get("clientProcesses")

    if not neutral_map:
        problems.append("the contract does not declare the neutral map")
    if required_union is None:
        problems.append("the contract does not declare requiredUniqueUnion")

    for counter in ("skippedAllowed", "omissionsAllowed", "inProcessAllowed", "duplicateNamesAllowed"):
        if contract.get(counter) not in (None, 0):
            problems.append(f"the contract allows {counter}={contract.get(counter)}")

    if expected_processes is not None and len(shards) != int(expected_processes):
        problems.append(f"the manifest declares {len(shards)} shards but the contract requires {expected_processes}")
    if client_processes is not None:
        client_shards = [
            shard for shard in shards if str(shard.get("topology") or "Client") == "Client"
        ]
        if len(client_shards) != int(client_processes):
            problems.append(
                f"the manifest declares {len(client_shards)} client shards but the contract "
                f"requires {client_processes}"
            )

    seen_names: dict[str, str] = {}
    shard_names: set[str] = set()
    topology_names: dict[str, set[str]] = {}
    for shard in shards:
        key = str(shard.get("key") or "")
        if not key:
            problems.append("a shard has no key")
            continue
        if key in shard_names:
            problems.append(f"duplicate shard key '{key}'")
        shard_names.add(key)

        topology = str(shard.get("topology") or "Client")
        topology_names.setdefault(topology, set())

        if shard.get("freshProcess") is not True:
            problems.append(f"shard '{key}' is not marked freshProcess")

        if neutral_map and shard.get("map") != neutral_map:
            problems.append(f"shard '{key}' uses map {shard.get('map')!r}, expected the neutral {neutral_map!r}")

        filter_text = str(shard.get("automationFilter") or "")
        if not filter_text:
            problems.append(f"shard '{key}' has no Automation filter")

        names = shard.get("expectedNames")
        if not isinstance(names, list):
            problems.append(f"shard '{key}' has no expectedNames array")
            continue
        unique = {str(name) for name in names}
        if len(unique) != len(names):
            problems.append(f"shard '{key}' repeats an expected case name")
        if int(shard.get("expectedCount", -1)) != len(unique):
            problems.append(
                f"shard '{key}' declares expectedCount={shard.get('expectedCount')} but lists {len(unique)} names"
            )
        for name in unique:
            if name in seen_names:
                problems.append(f"case '{name}' is claimed by both '{seen_names[name]}' and '{key}'")
            seen_names[name] = key
            topology_names[topology].add(name)

    if required_union is not None and len(seen_names) != int(required_union):
        problems.append(f"the union holds {len(seen_names)} unique names, expected {required_union}")

    # Every topology keeps its own exact union: the client lane must never expect
    # a case that a packaged client cannot discover, and the Editor-only cases stay
    # gated in the Editor topology.
    for topology, names in topology_names.items():
        expected_topology_union = contract.get(f"{topology.lower()}UniqueUnion")
        if expected_topology_union is not None and len(names) != int(expected_topology_union):
            problems.append(
                f"the {topology} topology holds {len(names)} unique names, "
                f"expected {expected_topology_union}"
            )

    baseline_count = manifest.get("baselineCount")
    if baseline_count is not None and int(baseline_count) != len(seen_names):
        problems.append(f"baselineCount={baseline_count} does not match the union size {len(seen_names)}")

    main_shard = next((shard for shard in shards if shard.get("key") == "main"), None)
    if main_shard is not None:
        main_filter = str(main_shard.get("automationFilter") or "")
        expected_length = manifest.get("mainFilterLength")
        if expected_length is not None and len(main_filter) != int(expected_length):
            problems.append(
                f"the main filter is {len(main_filter)} characters, expected {expected_length}"
            )
        expected_prefix_count = manifest.get("mainPrefixCount")
        if expected_prefix_count is not None:
            actual_prefix_count = main_filter.count("+") + 1
            if actual_prefix_count != int(expected_prefix_count):
                problems.append(
                    f"the main filter selects {actual_prefix_count} groups, expected {expected_prefix_count}"
                )

    if problems:
        for problem in problems:
            print(f"FAIL: {problem}", file=sys.stderr)
        return FAILURE_EXIT_CODE

    print(
        "PASS: {shards} fresh-process shards, neutral map {map}, exact {union} unique case names".format(
            shards=len(shards),
            map=neutral_map,
            union=len(seen_names),
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
