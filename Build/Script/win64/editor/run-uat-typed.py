#!/usr/bin/env python3
"""Direct installed UE 5.9 UAT transport with a collect-only native argv proof."""

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys


class TransportError(RuntimeError):
    pass


def require(condition, message):
    if not condition:
        raise TransportError(message)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def write_new_json(path, payload):
    with path.open("x", encoding="utf-8", newline="\n") as destination:
        json.dump(payload, destination, indent=2, ensure_ascii=False)
        destination.write("\n")


@dataclass(frozen=True)
class Tools:
    engine: Path
    dotnet: Path
    automation_tool: Path


def validate_host(system, architecture):
    require(system == "Windows" and architecture.casefold() in {"amd64", "x86_64"},
            "typed UAT requires Windows x64")


def resolve_tools(engine_root):
    validate_host(platform.system(), platform.machine())
    engine = Path(engine_root)
    require(engine.is_absolute(), "engine root must be absolute")
    engine = engine.resolve(strict=True)
    build_dir = engine / "Engine/Build"
    require((build_dir / "InstalledBuild.txt").is_file(), "installed-engine marker missing")
    version = json.loads((build_dir / "Build.version").read_text(encoding="utf-8-sig"))
    require(version.get("MajorVersion") == 5 and version.get("MinorVersion") == 9,
            "typed UAT requires UE 5.9")
    dotnet = engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"
    uat = engine / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"
    require(dotnet.is_file() and uat.is_file(), "bundled .NET 10.0 x64 or AutomationTool missing")
    return Tools(engine, dotnet, uat)


def child_environment(tools, inherited):
    child = dict(inherited)
    cleared = {name.casefold() for name in (
        "VisualStudioDir", "VSSKUEDITION", "PkgDefApplicationConfigFile", "VSAPPIDDIR",
        "VisualStudioEdition", "VisualStudioVersion", "UE_USE_SYSTEM_DOTNET",
    )}
    settings = {
        "DOTNET_ROOT": str(tools.dotnet.parent),
        "DOTNET_MULTILEVEL_LOOKUP": "0",
        "DOTNET_ROLL_FORWARD": "LatestMajor",
        "UE_DOTNET_VERSION": "10.0",
        "UE_DOTNET_DIR": str(tools.dotnet.parent),
        "UE_DOTNET_ARCH": "win-x64",
        "UNREAL_ENGINE_ROOT": str(tools.engine),
        "UNREAL_INSTALLED_BUILD": "1",
    }
    inherited_path = next((value for key, value in child.items() if key.casefold() == "path"), "")
    settings["PATH"] = str(tools.dotnet.parent) + os.pathsep + inherited_path
    replaced = cleared | {key.casefold() for key in settings}
    child = {key: value for key, value in child.items() if key.casefold() not in replaced}
    child.update(settings)
    return child


def bindings(tools, uat_args, helper):
    command = [str(tools.dotnet), str(tools.automation_tool), *uat_args]
    return {
        "argv": command,
        "helper_path": str(helper),
        "helper_sha256": sha256(helper),
        "dotnet_sha256": sha256(tools.dotnet),
        "automation_tool_sha256": sha256(tools.automation_tool),
        "build_version_sha256": sha256(tools.engine / "Engine/Build/Build.version"),
        "installed_marker_sha256": sha256(tools.engine / "Engine/Build/InstalledBuild.txt"),
    }


def proof_paths(proof):
    require(proof.is_absolute(), "proof path must be absolute")
    require(proof.parent.is_dir(), "proof parent directory must exist")
    return proof.with_suffix(".argv.json"), proof.with_suffix(".actual.json")


def collect(tools, uat_args, proof, helper):
    sink, actual = proof_paths(proof)
    require(not any(path.exists() for path in (proof, sink, actual)), "collect requires fresh proof paths")
    expected = bindings(tools, uat_args, helper)
    completed = subprocess.run(
        [sys.executable, str(helper), "argv-sink", str(sink), "--", *expected["argv"]],
        cwd=str(tools.automation_tool.parent), shell=False, check=False,
    )
    require(completed.returncode == 0, f"native argv sink exited {completed.returncode}")
    require(json.loads(sink.read_text(encoding="utf-8")) == expected["argv"],
            "native argument-list round trip changed UAT argv")
    receipt = {
        **expected,
        "schema": "kano-typed-uat-v1",
        "status": "COLLECT_ONLY_VALID_ARGS",
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "no_unreal_executed": True,
        "argv_round_trip_equal": True,
        "sink_sha256": sha256(sink),
    }
    write_new_json(proof, receipt)
    print(json.dumps({"status": receipt["status"], "proof": str(proof), "no_unreal_executed": True}))
    return 0


def run(tools, uat_args, proof, helper, runner=subprocess.run, inherited=None):
    sink, actual = proof_paths(proof)
    require(not actual.exists(), "run requires an unused proof")
    receipt = json.loads(proof.read_text(encoding="utf-8"))
    expected = bindings(tools, uat_args, helper)
    require(receipt.get("schema") == "kano-typed-uat-v1"
            and receipt.get("status") == "COLLECT_ONLY_VALID_ARGS"
            and receipt.get("no_unreal_executed") is True
            and receipt.get("argv_round_trip_equal") is True, "invalid collect-only proof")
    for key, value in expected.items():
        require(receipt.get(key) == value, f"reviewed proof binding changed: {key}")
    require(sink.is_file() and sha256(sink) == receipt.get("sink_sha256")
            and json.loads(sink.read_text(encoding="utf-8")) == expected["argv"], "argv sink proof changed")
    execution = {**expected, "status": "TYPED_UAT_STARTED", "proof_sha256": sha256(proof)}
    write_new_json(actual, execution)
    completed = runner(
        expected["argv"], cwd=str(tools.automation_tool.parent), shell=False, check=False,
        env=child_environment(tools, os.environ if inherited is None else inherited),
    )
    execution.update(status="TYPED_UAT_FINISHED", exit_code=completed.returncode)
    actual.write_text(json.dumps(execution, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return completed.returncode


def main(arguments):
    if arguments and arguments[0] == "argv-sink":
        require(len(arguments) >= 3 and arguments[2] == "--", "invalid argv sink invocation")
        write_new_json(Path(arguments[1]), arguments[3:])
        return 0
    require("--" in arguments, "separate opaque UAT argv with --")
    separator = arguments.index("--")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("collect", "run"))
    parser.add_argument("--engine-root", required=True)
    parser.add_argument("--proof", required=True)
    options = parser.parse_args(arguments[:separator])
    tools = resolve_tools(options.engine_root)
    proof = Path(options.proof)
    helper = Path(__file__).resolve(strict=True)
    action = collect if options.mode == "collect" else run
    return action(tools, arguments[separator + 1:], proof, helper)


if __name__ == "__main__":
    try:
        raise SystemExit(main(sys.argv[1:]))
    except (TransportError, OSError, ValueError) as error:
        print(f"Typed UAT transport rejected: {error}", file=sys.stderr)
        raise SystemExit(2)
