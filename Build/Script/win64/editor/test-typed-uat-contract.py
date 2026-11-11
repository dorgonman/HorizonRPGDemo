#!/usr/bin/env python3
"""No-UE contract for opaque argv, proof rejection, environment and exit status."""

import importlib.util
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


helper = Path(__file__).with_name("run-uat-typed.py").resolve()
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("typed_uat_transport", helper)
transport = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = transport
spec.loader.exec_module(transport)


def rejected(action, fragment):
    try:
        action()
    except transport.TransportError as error:
        require(fragment in str(error), f"wrong rejection: {error}")
    else:
        raise RuntimeError("invalid transport input was accepted")


def check_bash_route(root, engine, opaque):
    bash = shutil.which("bash")
    require(bash is not None, "Git Bash is required for the entrypoint contract")
    fixture = root / "Bash route fixture"
    entrypoint = fixture / "Build/Script/win64/editor/test-typed-uat.sh"
    entrypoint.parent.mkdir(parents=True)
    shutil.copyfile(helper.with_name("test-typed-uat.sh"), entrypoint)
    common = fixture / "Build/Base/Script/common.sh"
    common.parent.mkdir(parents=True)
    # Construct argv inside Bash, as the unchanged shared Gauntlet function does.
    common.write_text("fixture_args=(" + " ".join(shlex.quote(arg) for arg in opaque) + ")\n" + '''
build_native_path() { cygpath -m "$1"; }
build_python() { "$TYPED_CONTRACT_PYTHON" "$TYPED_CONTRACT_CAPTURE" "$@"; }
build_log() { :; }
build_run_gauntlet_test() {
    local status=0
    build_run_uat "$TYPED_CONTRACT_ENGINE" "${fixture_args[@]}" || status=$?
    printf 'post-run reporting\\n' > "$TYPED_CONTRACT_POST"
    return "$status"
}
''', encoding="utf-8", newline="\n")
    capture = fixture / "capture.py"
    capture.write_text('''import json, os, pathlib, sys
payload = {key: os.environ.get(key) for key in (
    "KANOBUILD_GAUNTLET_TEST_BUILD_PATH", "KANOBUILD_GAUNTLET_BUILD_KIND",
    "MSYS2_ARG_CONV_EXCL", "MSYS_NO_PATHCONV",
)}
payload["argv"] = sys.argv[1:]
pathlib.Path(os.environ["TYPED_CONTRACT_OUTPUT"]).write_text(json.dumps(payload), encoding="utf-8")
raise SystemExit(int(os.environ["TYPED_CONTRACT_EXIT"]))
''', encoding="utf-8", newline="\n")
    for mode, status in (("collect", 0), ("collect", 29), ("run", 37)):
        key = f"{mode}-{status}"
        output, post, proof = (fixture / f"{key}{suffix}" for suffix in (".json", ".post", ".proof"))
        environment = dict(os.environ)
        environment.pop("BASH_ENV", None)
        environment.update(
            KANOBUILD_TYPED_UAT_MODE=mode, KANOBUILD_TYPED_UAT_PROOF=proof.as_posix(),
            KANOBUILD_GAUNTLET_TEST_BUILD_PATH="-build=stale-packaged-build",
            TYPED_CONTRACT_PYTHON=Path(sys.executable).as_posix(),
            TYPED_CONTRACT_CAPTURE=capture.as_posix(), TYPED_CONTRACT_ENGINE=engine.as_posix(),
            TYPED_CONTRACT_OUTPUT=output.as_posix(), TYPED_CONTRACT_POST=post.as_posix(),
            TYPED_CONTRACT_EXIT=str(status),
        )
        completed = subprocess.run(
            [bash, "--noprofile", "--norc", entrypoint.as_posix()],
            cwd=str(fixture), env=environment, shell=False, check=False,
        )
        require(completed.returncode == status, f"Bash {key} changed the helper exit status")
        payload = json.loads(output.read_text(encoding="utf-8"))
        require(payload["KANOBUILD_GAUNTLET_TEST_BUILD_PATH"] == "-build=editor"
                and payload["KANOBUILD_GAUNTLET_BUILD_KIND"] == "Editor", "inherited build changed Editor route")
        expected = [entrypoint.with_name("run-uat-typed.py").as_posix(), mode,
                    "--engine-root", engine.as_posix(), "--proof", proof.as_posix(), "--", *opaque]
        require(payload["argv"] == expected,
                f"Bash {key} changed fixture arguments: {payload['argv']!r} != {expected!r}")
        require(payload["MSYS2_ARG_CONV_EXCL"] == "*" and payload["MSYS_NO_PATHCONV"] == "1",
                "native Python boundary permits MSYS conversion")
        require(post.exists() == (mode == "run"), f"Bash {key} reached incorrect post-run reporting")


with tempfile.TemporaryDirectory(prefix="typed-uat-contract-") as directory:
    root = Path(directory).resolve(strict=True)
    engine = root / "Fake installed UE 5.9"
    build = engine / "Engine/Build"
    build.mkdir(parents=True)
    (build / "InstalledBuild.txt").write_text("contract fixture", encoding="utf-8")
    version = build / "Build.version"
    version.write_text(json.dumps({"MajorVersion": 5, "MinorVersion": 9}), encoding="utf-8")
    dotnet = engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"
    uat = engine / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"
    dotnet.parent.mkdir(parents=True)
    uat.parent.mkdir(parents=True)
    dotnet.write_bytes(b"dummy SDK executable; never execute")
    uat.write_bytes(b"dummy AutomationTool assembly; never execute")
    tools = transport.resolve_tools(engine)
    require(tools.dotnet == dotnet and tools.automation_tool == uat, "fixed engine-relative tools changed")
    opaque = [
        "RunUnreal", "-test=Node(Map=/Game/A,EditorContext)",
        '-AdditionalCommandLine=-ExecCmds="automation RunTests ^Case,with spaces;SoftQuit"',
        'quotes"inside"value', "single^caret", "double^^caret", "commas,a,b", "",
        "C:\\path with spaces\\trailing\\", "Unicode-測試",
    ]
    check_bash_route(root, engine, opaque)
    proof = root / "roundtrip.json"
    transport.collect(tools, opaque, proof, helper)
    receipt = json.loads(proof.read_text(encoding="utf-8"))
    require(receipt["argv"] == [str(dotnet), str(uat), *opaque], "native argv roundtrip lost characters")
    rejected(lambda: transport.collect(tools, opaque, proof, helper), "fresh proof")

    calls = []
    inherited = {
        "Path": "parent-path", "UNREAL_ENGINE_ROOT": "wrong-parent-engine", "UE_USE_SYSTEM_DOTNET": "1",
        **{name: "parent-value" for name in (
            "VisualStudioDir", "VSSKUEDITION", "PkgDefApplicationConfigFile", "VSAPPIDDIR",
            "VisualStudioEdition", "VisualStudioVersion",
        )},
    }
    before = inherited.copy()

    def stub(command, **options):
        calls.append((command, options))
        return SimpleNamespace(returncode=37)

    rejected(lambda: transport.run(tools, [*opaque, "changed"], proof, helper, stub), "argv")
    original = dotnet.read_bytes()
    dotnet.write_bytes(original + b"changed")
    rejected(lambda: transport.run(tools, opaque, proof, helper, stub), "dotnet_sha256")
    dotnet.write_bytes(original)
    original = uat.read_bytes()
    uat.write_bytes(original + b"changed")
    rejected(lambda: transport.run(tools, opaque, proof, helper, stub), "automation_tool_sha256")
    uat.write_bytes(original)
    require(not calls, "a rejected proof reached execution")

    copied_helper = root / "copied helper.py"
    shutil.copyfile(helper, copied_helper)
    copied_proof = root / "copied-proof.json"
    transport.collect(tools, opaque, copied_proof, copied_helper)
    copied_helper.write_text(copied_helper.read_text(encoding="utf-8") + "\n# changed\n", encoding="utf-8")
    rejected(lambda: transport.run(tools, opaque, copied_proof, copied_helper, stub), "helper_sha256")
    require(not calls, "changed helper reached execution")

    status = transport.run(tools, opaque, proof, helper, stub, inherited)
    require(status == 37 and len(calls) == 1, "child exit was not preserved")
    command, options = calls[0]
    require(command == receipt["argv"] and options["shell"] is False, "typed argv or shell policy changed")
    require(options["cwd"] == str(uat.parent), "AutomationTool cwd changed")
    child = options["env"]
    require(inherited == before, "parent environment mutated")
    require(child["UNREAL_ENGINE_ROOT"] == str(engine) and child["UNREAL_INSTALLED_BUILD"] == "1",
            "child engine environment missing")
    require(child["DOTNET_ROOT"] == str(dotnet.parent) and child["UE_DOTNET_VERSION"] == "10.0"
            and child["UE_DOTNET_ARCH"] == "win-x64" and child["DOTNET_MULTILEVEL_LOOKUP"] == "0"
            and child["DOTNET_ROLL_FORWARD"] == "LatestMajor", "bundled dotnet environment changed")
    require(child["PATH"].startswith(str(dotnet.parent)), "bundled dotnet not first on child PATH")
    require(all(key not in child for key in inherited if key != "Path" and key != "UNREAL_ENGINE_ROOT"),
            "Visual Studio or system-dotnet variables leaked into child")
    rejected(lambda: transport.run(tools, opaque, proof, helper, stub), "unused proof")
    rejected(lambda: transport.validate_host("Linux", "AMD64"), "Windows x64")
    rejected(lambda: transport.validate_host("Windows", "ARM64"), "Windows x64")
    version.write_text(json.dumps({"MajorVersion": 5, "MinorVersion": 8}), encoding="utf-8")
    rejected(lambda: transport.resolve_tools(engine), "UE 5.9")
    version.write_text(json.dumps({"MajorVersion": 5, "MinorVersion": 9}), encoding="utf-8")
    (build / "InstalledBuild.txt").unlink()
    rejected(lambda: transport.resolve_tools(engine), "installed-engine")

print("PASS: typed UAT no-UE contract (native roundtrip, proof, environment, exact exit)")
