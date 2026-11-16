# AGENTS.md — HorizonRPGDemo

Unreal Engine 5.9 plugin demo project. Build/test via `Build/Script/` local overrides and `Build/Base/Script/` shared scripts.

## Quick Start

From repo root (Git Bash on Windows):
```sh
./git_submodule_update.sh
./git_checkout_main.sh
```

## Build Commands

Run from Git Bash on Windows unless noted otherwise.

**Editor (Development, compile only):**
```sh
pixi run --manifest-path Build/Base/pixi.toml bash Build/Script/win64/editor/build_development.sh
```
Run this command from the repository root. The project entrypoint explicitly routes
`CompileEditorOnly` to the existing pinned `BuildEditorAndTools.xml` graph. The shared
`build-win64-editor-development` task at this pin routes that target to its platform
matrix instead. Set `UNREAL_ENGINE_ROOT` to the selected installation root for the process.

**Plugin (Shipping):**
```sh
./Build/Script/platform/win64/plugin/build_shipping.sh
```
This is the canonical entrypoint the Jenkins shared library resolves for the
plugin build (`Build/Script/platform/<platform>/<flow>/<variant>.sh` wins over
`Build/Base/Script/...`). It packages only the shippable plugin set, which is
exactly `Plugins/HorizonRPG/HorizonRPG.uplugin`. Test-only descriptors such as
`Plugins/HorizonDlcSnapshotFixture` and the `Plugins/GameFeatures/*` game
features must never be packaged for Shipping: UAT BuildPlugin builds each
descriptor in a temporary HostProject that cannot resolve the fixture's
dependency on the `HorizonRPG` submodule plugin. The legacy
`./Build/Script/win64/plugin/shipping.sh` path delegates to the canonical
script.

**Standalone (Development):**
```sh
./Build/Base/Script/win64/standalone/development.sh
```

## Test Commands

**Run full test suite:**
```sh
./Build/Script/win64/editor/test.sh
```

**Run single automation test:**
```sh
export EXTRA_PARAMETERS='-ExecCmds="automation RunTests StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests;Quit"'
./Build/Script/win64/editor/test.sh
```

Available tests are configured via `Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs`.

The default Gauntlet node uses a Client role through EditorGame and retains its native
3000-second timeout. See [UE 5.9 validation](docs/ue5.9-validation.md) for the complete
807-name union over eight fresh Client processes, 119+1+1-case Editor capture/audit/export
lanes, focused 13/6-case demo routes,
fresh `H:` output topology and mandatory complete-report acceptance checks.
An interrupted wrapper returning zero is not passing evidence.

**CI test lane (Jenkins standalone Gauntlet):**

```sh
./Build/Script/platform/win64/standalone/gauntlet/run_gauntlet_test_with_msvc_coverage.sh
```

This is the canonical product entrypoint for the shared Win64 standalone Gauntlet lane.
It runs the eight authored isolation shards from
`Build/Script/Validation/ue59-default-shards.json`, one fresh client process
per shard with that shard's Automation filter and the neutral
`/Game/_HorizonRPGDemoMinimal/Map/MainMenu` map, and then publishes the single canonical
node report (`Result/index.json`, `Result/junit-report.xml`, `Result/ctest-report.xml`,
`Coverage/<node>/`) after the exact 807-name union gate passes.

The Jenkins shared library resolves that entrypoint with
`scriptRoot = config.scriptRoot` (`Build` in `.jenkins/config.groovy`) and checks
`<projectRoot>/Build/platform/win64/standalone/gauntlet/<entrypoint>.sh` **before**
the shared `Build/Base/Script/...` default, so the product lane is reached through
the thin shim in `Build/platform/win64/standalone/gauntlet/`, which delegates to the
canonical files above. Without that shim the shared single-process default wins and
the shard lane never runs.

Run the engine-free contract test for this lane with:

```sh
./Build/Script/contracts/horizonrpgdemo_shard_ci_contract_test.sh
```

## Code Style & Conventions

### Naming (Unreal Standard)
- `U` prefix: UObject-derived classes
- `A` prefix: AActor-derived classes
- `S` prefix: Slate widgets
- `F` prefix: structs
- `E` prefix: enums
- `T` prefix: template types
- `b` prefix: bool variables (e.g., `bIsEnabled`)

### Includes & Headers
- Use `#pragma once` in all headers
- Include generated header **last**: `#include "<File>.generated.h"`
- In `.cpp`: include matching header first, then local module headers, then engine headers
- Prefer forward declarations in headers

### Types & Ownership
- Prefer Unreal types: `int32`, `uint8`, `float`, `FString`, `FName`, `FText`, `FVector2D`
- Use UE containers: `TArray`, `TMap`, `TOptional`
- For UObjects:
  - `TObjectPtr<T>` for owning UPROPERTY references (UE5)
  - `TWeakObjectPtr<T>` for weak references
  - `TSoftObjectPtr<T>` for soft asset references

### Error Handling & Logging
- Use UE assertion macros: `check`, `checkf` (fatal), `ensure`, `ensureMsgf` (non-fatal)
- Follow existing project/module logging categories
- For editor warnings: `FMessageLog("HorizonRPG")`

### Threading & Constructor Safety
- Avoid constructor-time asset loading
- UWidget construction can happen off-game-thread in UE5
- Defer asset loads to safe runtime points (e.g., NativeConstruct, NativeOnInitialized)

### Formatting
- **Indentation:** 4 spaces (UTF-8, max line 120 chars)
- **YAML files:** 2 spaces
- See `.editorconfig` for baseline

## Module Structure

**HorizonRPG (Runtime)**
- Location: `Plugins/HorizonRPG/Source/`
- Public headers: `Public/`
- Private implementation: `Private/`

**Key Components:**
- `HorizonAbility`: gameplay ability system extensions
- `HorizonGameItem`: item definitions and GAS integration
- `HorizonInventory`: slot/grid inventory systems
- `HorizonRPG`: top-level integration module for the plugin suite

## Automation Tests

Tests are driven through Gauntlet in `Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs`.
When adding tests:
1. Follow existing automation/functional test patterns already used by the project and plugin
2. Keep filters compatible with the default `ExecCmds` configured in `HorizonRPGDemoTest.cs`
3. Name format should continue to work with `StartsWith:Plugin`, `StartsWith:_Game`, or `StartsWith:Project.Functional Tests`

## CI/CD

- Azure Pipelines: `.azure-pipelines/`
- Uses EpicGames templates (`verify-plugin-build.yml@templates`)
- UAT invoked via `RunUAT.*` in `Build/Base/Script/common.sh`

## Important Notes

- Prefer `Build/Script/` overrides first, then `Build/Base/Script/` shared scripts
- The UE 5.8 editor-only MCP `UMGToolSet` is absent from the selected UE 5.9 installation.
  Its unused descriptor enablement was removed; no replacement toolset is claimed.
  Project widgets continue to use the `UMG` and `UMGEditor` modules directly.
- Shared scripts contain MSYS/Git-Bash conditionals (`OSTYPE == msys`)
- On Windows, run scripts from **Git Bash**
- No dedicated lint command; use IDE tooling for formatting
- No Cursor/Copilot rules found (`.cursorrules`, `.github/copilot-instructions.md`)

## Useful Paths

- Plugin descriptor: `Plugins/HorizonRPG/HorizonRPG.uplugin`
- Gauntlet test config: `Build/Script/HorizonRPGDemo.Automation/HorizonRPGDemoTest.cs`
- Build scripts: `Build/Script/` (overrides) and `Build/Base/Script/` (shared)
- CI config: `.azure-pipelines/`
