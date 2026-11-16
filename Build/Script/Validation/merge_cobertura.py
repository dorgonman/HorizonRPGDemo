#!/usr/bin/env python3
"""Merge per-shard Cobertura payloads into one canonical coverage report.

Why this exists
---------------
The UE 5.9 default Client corpus runs as eight fresh Gauntlet processes (see
Build/Script/lib/horizon_rpg_shard_runner.sh and docs/ue5.9-validation.md). Each
process produces its own Cobertura payload because the coverage provider wraps a
single UAT/Gauntlet run. The shared report contract still expects one canonical
``Coverage/<node>/cobertura.xml``, so the per-shard payloads are merged here.

Merge semantics (union of coverage, never a regression):

* ``hits`` are summed across shards for the same (file, line) pair.
* A line counts as covered when any shard covered it.
* ``branch`` is true when any shard reported branch information for the line.
* ``condition-coverage`` merges the covered/total counts of every shard.

The tool is fail-soft by design: a missing or unreadable input is reported and
skipped, because coverage is a report and never an assertion. A completely empty
merge is reported as a failure so the caller can log it.
"""

from __future__ import annotations

import argparse
import math
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any


CONDITION_PATTERN = re.compile(r"^\s*(\d+(?:\.\d+)?)%\s*\((\d+)/(\d+)\)\s*$")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, help="Merged cobertura.xml output path")
    parser.add_argument("inputs", nargs="+", help="Per-shard cobertura.xml payloads")
    return parser.parse_args()


def local_name(tag: str) -> str:
    return tag.rsplit("}", 1)[-1]


def parse_condition(value: str | None) -> tuple[int, int] | None:
    if not value:
        return None
    match = CONDITION_PATTERN.match(value)
    if not match:
        return None
    return int(match.group(2)), int(match.group(3))


def format_condition(covered: int, total: int) -> str:
    if total <= 0:
        return "100% (0/0)"
    return f"{100.0 * covered / total:.2f}% ({covered}/{total})"


def merge_line(existing: dict[str, Any] | None, incoming: dict[str, Any]) -> dict[str, Any]:
    if existing is None:
        merged = dict(incoming)
        merged["hits"] = int(incoming.get("hits", 0) or 0)
        merged["branch"] = str(incoming.get("branch", "false")).lower() == "true"
        merged["condition"] = parse_condition(incoming.get("condition-coverage"))
        return merged

    existing["hits"] = int(existing.get("hits", 0) or 0) + int(incoming.get("hits", 0) or 0)
    if str(incoming.get("branch", "false")).lower() == "true":
        existing["branch"] = True
    incoming_condition = parse_condition(incoming.get("condition-coverage"))
    if incoming_condition is not None:
        if existing.get("condition") is None:
            existing["condition"] = incoming_condition
        else:
            existing["condition"] = (
                existing["condition"][0] + incoming_condition[0],
                existing["condition"][1] + incoming_condition[1],
            )
    return existing


def merge_inputs(paths: list[Path]) -> tuple[dict[tuple[str, str], dict[str, Any]], list[str]]:
    classes: dict[tuple[str, str], dict[str, Any]] = {}
    warnings: list[str] = []

    for path in paths:
        try:
            tree = ET.parse(path)
        except (OSError, ET.ParseError) as error:
            warnings.append(f"skipped unreadable coverage payload {path}: {error}")
            continue
        root = tree.getroot()
        for class_element in root.iter():
            if local_name(class_element.tag) != "class":
                continue
            class_name = class_element.get("name") or ""
            file_name = class_element.get("filename") or ""
            key = (file_name, class_name)
            entry = classes.setdefault(
                key,
                {
                    "name": class_name,
                    "filename": file_name,
                    "package": "",
                    "lines": {},
                    "methods": [],
                },
            )
            for line_element in class_element:
                if local_name(line_element.tag) != "lines":
                    continue
                for line in line_element:
                    if local_name(line.tag) != "line":
                        continue
                    number = line.get("number") or "0"
                    entry["lines"][number] = merge_line(entry["lines"].get(number), dict(line.attrib))
            for method_element in class_element:
                if local_name(method_element.tag) != "methods":
                    continue
                for method in method_element:
                    if local_name(method.tag) != "method":
                        continue
                    signature = (method.get("signature") or "", method.get("name") or "")
                    if signature not in entry["methods"]:
                        entry["methods"].append(signature)
            if not entry["package"]:
                entry["package"] = class_element.get("package") or ""

    return classes, warnings


def build_document(classes: dict[tuple[str, str], dict[str, Any]]) -> ET.Element:
    coverage = ET.Element("coverage", {"line-rate": "0", "branch-rate": "0", "lines-covered": "0",
                                        "lines-valid": "0", "branches-covered": "0", "branches-valid": "0",
                                        "complexity": "0"})
    sources = ET.SubElement(coverage, "sources")
    ET.SubElement(sources, "source").text = ""

    packages_element = ET.SubElement(coverage, "packages")
    by_package: dict[str, list[dict[str, Any]]] = {}
    for entry in classes.values():
        by_package.setdefault(entry["package"] or "default", []).append(entry)

    total_lines = 0
    covered_lines = 0
    total_branches = 0
    covered_branches = 0

    for package_name in sorted(by_package):
        package_element = ET.SubElement(
            packages_element,
            "package",
            {"name": package_name, "line-rate": "0", "branch-rate": "0", "complexity": "0"},
        )
        classes_element = ET.SubElement(package_element, "classes")
        package_lines = 0
        package_covered_lines = 0
        package_branches = 0
        package_covered_branches = 0

        for entry in sorted(by_package[package_name], key=lambda item: (item["filename"], item["name"])):
            class_element = ET.SubElement(
                classes_element,
                "class",
                {
                    "name": entry["name"],
                    "filename": entry["filename"],
                    "line-rate": "0",
                    "branch-rate": "0",
                    "complexity": "0",
                },
            )
            methods_element = ET.SubElement(class_element, "methods")
            for signature, method_name in sorted(entry["methods"]):
                method_element = ET.SubElement(
                    methods_element, "method", {"signature": signature, "name": method_name}
                )
                ET.SubElement(method_element, "lines")
            lines_element = ET.SubElement(class_element, "lines")
            class_lines = 0
            class_covered_lines = 0
            class_branches = 0
            class_covered_branches = 0
            for number in sorted(entry["lines"], key=lambda value: int(value)):
                line = entry["lines"][number]
                attributes = {"number": number, "hits": str(line.get("hits", 0)), "branch": "true" if line.get("branch") else "false"}
                condition = line.get("condition")
                if condition is not None:
                    attributes["condition-coverage"] = format_condition(condition[0], condition[1])
                    class_branches += condition[1]
                    class_covered_branches += condition[0]
                ET.SubElement(lines_element, "line", attributes)
                class_lines += 1
                if int(line.get("hits", 0) or 0) > 0:
                    class_covered_lines += 1
            class_element.set("line-rate", f"{100.0 * class_covered_lines / class_lines:.2f}" if class_lines else "0")
            class_element.set("branch-rate", f"{100.0 * class_covered_branches / class_branches:.2f}" if class_branches else "0")
            package_lines += class_lines
            package_covered_lines += class_covered_lines
            package_branches += class_branches
            package_covered_branches += class_covered_branches

        package_element.set("line-rate", f"{100.0 * package_covered_lines / package_lines:.2f}" if package_lines else "0")
        package_element.set("branch-rate", f"{100.0 * package_covered_branches / package_branches:.2f}" if package_branches else "0")
        total_lines += package_lines
        covered_lines += package_covered_lines
        total_branches += package_branches
        covered_branches += package_covered_branches

    coverage.set("line-rate", f"{100.0 * covered_lines / total_lines:.2f}" if total_lines else "0")
    coverage.set("branch-rate", f"{100.0 * covered_branches / total_branches:.2f}" if total_branches else "0")
    coverage.set("lines-covered", str(covered_lines))
    coverage.set("lines-valid", str(total_lines))
    coverage.set("branches-covered", str(covered_branches))
    coverage.set("branches-valid", str(total_branches))
    coverage.set("complexity", "0")
    return coverage


def main() -> int:
    args = parse_args()
    paths = [Path(value) for value in args.inputs]
    classes, warnings = merge_inputs(paths)
    for warning in warnings:
        print(f"WARNING: {warning}", file=sys.stderr)

    if not classes:
        print("FAIL: no coverage classes could be merged from the supplied payloads", file=sys.stderr)
        return 1

    document = build_document(classes)
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    try:
        ET.indent(document)
    except AttributeError:
        pass
    ET.ElementTree(document).write(output, encoding="utf-8", xml_declaration=True)
    print(f"PASS: merged {len(classes)} coverage class(es) into {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
