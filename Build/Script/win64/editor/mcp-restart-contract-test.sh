#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd "${script_dir}/../../../.." && pwd)"
guard_script="${script_dir}/mcp-restart.ps1"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

[[ -f "${guard_script}" ]] || fail "missing crash-safe MCP restart guard: ${guard_script}"

set +e
reject_output="$({
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "${guard_script}" \
        -ProjectPath "${project_root}/HorizonRPGDemo.uproject" \
        -PackagePath "/Game/_HorizonRPGDemo/_Character/Bow/BP_Bow"
} 2>&1)"
reject_status=$?
set -e

[[ ${reject_status} -eq 2 ]] || fail "Blueprint package reload guard returned ${reject_status}, expected 2: ${reject_output}"
[[ "${reject_output}" == *"UNSAFE_BLUEPRINT_PACKAGE_RELOAD_REJECTED"* ]] || \
    fail "Blueprint package reload rejection marker missing: ${reject_output}"

validate_output="$(powershell.exe -NoProfile -ExecutionPolicy Bypass -File "${guard_script}" \
    -ProjectPath "${project_root}/HorizonRPGDemo.uproject")"
[[ "${validate_output}" == *"SAFE_RELOAD_CONTRACT"* ]] || \
    fail "safe restart contract validation marker missing: ${validate_output}"
[[ "${validate_output}" == *"EngineAssociation=5.9"* ]] || \
    fail "UE 5.9 validation marker missing: ${validate_output}"
[[ "${validate_output}" == *"McpEndpoint=http://127.0.0.1:8000/mcp"* ]] || \
    fail "project MCP endpoint validation marker missing: ${validate_output}"

# ---- Project command-line and Editor launch argument regressions ----
# Behaviorally exercise the helpers actually defined in the guard script by
# extracting every FunctionDefinitionAst from the script and invoking the
# extracted text, instead of duplicating production logic here.
# Allocate a portable temp probe under ${TMPDIR:-/tmp} and register an EXIT
# trap BEFORE writing it, so the probe is always removed on success, on
# AST parse failure, on a case mismatch, or on any other exit path.
exact_match_tmp_ps="$(mktemp "${TMPDIR:-/tmp}/mcp-restart-exact-match.XXXXXX.ps1")" || \
    fail "could not allocate temp file for exact-match probe"
trap 'rm -f "${exact_match_tmp_ps}"' EXIT

cat > "${exact_match_tmp_ps}" <<'PS_EOF'
$ErrorActionPreference = 'Stop'

$guardScript = $args[0]
$projectPath = $args[1]

$tokens = $null
$errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile(
    $guardScript, [ref]$tokens, [ref]$errors)
if ($errors -and $errors.Count -gt 0) {
    foreach ($e in $errors) { Write-Output "AST_PARSE_ERROR: $($e.Message)" }
    exit 3
}

$functionAsts = $ast.FindAll({
    param($n)
    $n -is [System.Management.Automation.Language.FunctionDefinitionAst]
}, $true)
foreach ($fn in $functionAsts) {
    Invoke-Expression $fn.Extent.Text
}

if (-not (Get-Command Test-ProjectPathInCommandLine -ErrorAction SilentlyContinue)) {
    Write-Output "MISSING_HELPER: Test-ProjectPathInCommandLine"
    exit 4
}
if (-not (Get-Command Get-NormalizedPath -ErrorAction SilentlyContinue)) {
    Write-Output "MISSING_HELPER: Get-NormalizedPath"
    exit 4
}
$failures = @()
if (-not (Get-Command Get-ProjectMcpAutoStartSettings -ErrorAction SilentlyContinue)) {
    $failures += 'missing helper: Get-ProjectMcpAutoStartSettings'
} else {
    # UE 5.9 moved this settings class into the ModelContextProtocol module.
    # Keys in the obsolete or unrelated section must never satisfy the guard.
    $currentMcpHeader = '[/Script/ModelContextProtocol.ModelContextProtocolSettings]'
    $obsoleteMcpHeader = '[/Script/ModelContextProtocolEngine.ModelContextProtocolSettings]'
    $mcpValues = "ServerUrlPath=/mcp`nServerPortNumber=8000`nbAutoStartServer=True`n"
    $mcpSettingsCases = @(
        @{ Name = 'ue59_section'; Text = "$currentMcpHeader`n$mcpValues"; Accepted = $true }
        @{ Name = 'obsolete_section'; Text = "$obsoleteMcpHeader`n$mcpValues"; Accepted = $false }
        @{
            Name = 'unrelated_section_keys'
            Text = "$currentMcpHeader`n[Unrelated]`n$mcpValues"
            Accepted = $false
        }
        @{
            Name = 'disabled_current_section'
            Text = "$currentMcpHeader`nServerUrlPath=/mcp`nServerPortNumber=8000`n" +
                "bAutoStartServer=False`n[Unrelated]`nbAutoStartServer=True`n"
            Accepted = $false
        }
        @{
            Name = 'duplicate_current_sections'
            Text = "$currentMcpHeader`n$mcpValues$currentMcpHeader`n$mcpValues"
            Accepted = $false
        }
        @{
            Name = 'obsolete_and_current_sections'
            Text = "$obsoleteMcpHeader`n$mcpValues$currentMcpHeader`n$mcpValues"
            Accepted = $false
        }
        @{
            Name = 'duplicate_auto_start_key'
            Text = "$currentMcpHeader`n${mcpValues}bAutoStartServer=False`n"
            Accepted = $false
        }
    )
    foreach ($settingsCase in $mcpSettingsCases) {
        $accepted = $false
        try {
            $settings = Get-ProjectMcpAutoStartSettings -SettingsText $settingsCase.Text
            $accepted = $true
            if ($settings.Port -ne 8000 -or $settings.Path -ne '/mcp') {
                $failures += "MCP section $($settingsCase.Name): wrong listener settings"
            }
        } catch {
            if ($settingsCase.Accepted) {
                $failures += "MCP section $($settingsCase.Name): $($_.Exception.Message)"
            }
        }
        if ($accepted -ne $settingsCase.Accepted) {
            $failures += "MCP section $($settingsCase.Name): expected Accepted=$($settingsCase.Accepted), got $accepted"
        }
    }
}
if (-not (Get-Command ConvertFrom-WindowsCommandLine -ErrorAction SilentlyContinue)) {
    $failures += 'missing helper: ConvertFrom-WindowsCommandLine'
}
if (-not (Get-Command Get-EditorLaunchArguments -ErrorAction SilentlyContinue)) {
    $failures += 'missing helper: Get-EditorLaunchArguments'
}
$fullyQualifiedPathHelperAsts = @($functionAsts | Where-Object Name -eq 'Test-WindowsFullyQualifiedPath')
if ($fullyQualifiedPathHelperAsts.Count -ne 1) {
    $failures += "windows fully-qualified path: Test-WindowsFullyQualifiedPath definition count expected 1, got $($fullyQualifiedPathHelperAsts.Count)"
}

$normalizedProject = Get-NormalizedPath -Path $projectPath
$projectDirectory = [System.IO.Path]::GetDirectoryName($projectPath)
$projectName = [System.IO.Path]::GetFileName($projectPath)
$altProject = [System.IO.Path]::Combine($projectDirectory, 'OtherGameDemo.uproject')
$sameNameSibling = [System.IO.Path]::Combine($projectDirectory, 'SiblingProject', $projectName)
$spacedProject = [System.IO.Path]::Combine($projectDirectory, 'Project With Spaces', 'Horizon RPG Demo.uproject')
$normalizedSpacedProject = Get-NormalizedPath -Path $spacedProject
$slashAndCaseVariant = $normalizedProject.Replace('/', '\').ToUpperInvariant()
$dotSegmentVariant = [System.IO.Path]::Combine($projectDirectory, 'UnusedSegment', '..', $projectName)
$quotedEditor = '"C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"'
$driveAbsoluteProject = 'D:\Projects\Fully Qualified\Game.uproject'
$uncProject = '\\server\share\Projects\Game.uproject'
$driveRelativeProject = 'D:project.uproject'
$rootRelativeProject = '\project.uproject'
$slashRootRelativeProject = '/project.uproject'
$relativeProject = 'project.uproject'

if ($fullyQualifiedPathHelperAsts.Count -eq 1) {
    $fullyQualifiedPathCases = @(
        @{ Name = 'drive_absolute'; Path = $driveAbsoluteProject; Expected = $true }
        @{ Name = 'standard_unc'; Path = $uncProject; Expected = $true }
        @{ Name = 'drive_relative'; Path = $driveRelativeProject; Expected = $false }
        @{ Name = 'root_relative'; Path = $rootRelativeProject; Expected = $false }
        @{ Name = 'slash_root_relative'; Path = $slashRootRelativeProject; Expected = $false }
        @{ Name = 'ordinary_relative'; Path = $relativeProject; Expected = $false }
    )
    foreach ($pathCase in $fullyQualifiedPathCases) {
        try {
            $pathResult = Test-WindowsFullyQualifiedPath -Path $pathCase.Path
            if ($pathResult -ne $pathCase.Expected) {
                $failures += "windows fully-qualified path $($pathCase.Name): expected $($pathCase.Expected), got $pathResult for '$($pathCase.Path)'"
            }
        } catch {
            $failures += "windows fully-qualified path $($pathCase.Name): pure helper threw for '$($pathCase.Path)': $($_.Exception.Message)"
        }
    }
}

$normalizedDriveRelativeProject = Get-NormalizedPath -Path $driveRelativeProject
$normalizedRootRelativeProject = Get-NormalizedPath -Path $rootRelativeProject
$normalizedSlashRootRelativeProject = Get-NormalizedPath -Path $slashRootRelativeProject
$normalizedRelativeProject = Get-NormalizedPath -Path $relativeProject

$cases = @(
    @{
        Name = 'fully_qualified_drive_absolute'
        CommandLine = $quotedEditor + ' -project="' + $driveAbsoluteProject + '"'
        NormalizedProject = $driveAbsoluteProject
        Expected = $true
    }
    @{
        Name = 'fully_qualified_standard_unc'
        CommandLine = $quotedEditor + ' -project="' + $uncProject + '"'
        NormalizedProject = $uncProject
        Expected = $true
    }
    @{
        Name = 'reject_drive_relative_even_when_normalization_matches'
        CommandLine = $quotedEditor + ' -project="' + $driveRelativeProject + '"'
        NormalizedProject = $normalizedDriveRelativeProject
        Expected = $false
    }
    @{
        Name = 'reject_root_relative_even_when_normalization_matches'
        CommandLine = $quotedEditor + ' -project="' + $rootRelativeProject + '"'
        NormalizedProject = $normalizedRootRelativeProject
        Expected = $false
    }
    @{
        Name = 'reject_slash_root_relative_even_when_normalization_matches'
        CommandLine = $quotedEditor + ' -project="' + $slashRootRelativeProject + '"'
        NormalizedProject = $normalizedSlashRootRelativeProject
        Expected = $false
    }
    @{
        Name = 'reject_ordinary_relative_even_when_normalization_matches'
        CommandLine = $quotedEditor + ' -project="' + $relativeProject + '"'
        NormalizedProject = $normalizedRelativeProject
        Expected = $false
    }
    @{
        Name = 'positional_path_with_spaces_and_unrelated_args'
        CommandLine = $quotedEditor + ' -NoSplash "' + $normalizedSpacedProject + '" -log="C:\Logs\Editor Session.log"'
        NormalizedProject = $normalizedSpacedProject
        Expected = $true
    }
    @{
        Name = 'project_switch_equals'
        CommandLine = $quotedEditor + ' -project="' + $normalizedSpacedProject + '" -NoSplash'
        NormalizedProject = $normalizedSpacedProject
        Expected = $true
    }
    @{
        Name = 'slash_project_switch_equals'
        CommandLine = $quotedEditor + ' /project="' + $normalizedSpacedProject + '" -NoSplash'
        NormalizedProject = $normalizedSpacedProject
        Expected = $true
    }
    @{
        Name = 'project_switch_separated'
        CommandLine = $quotedEditor + ' -project "' + $normalizedSpacedProject + '" -NoSplash'
        NormalizedProject = $normalizedSpacedProject
        Expected = $true
    }
    @{
        Name = 'slash_project_switch_separated'
        CommandLine = $quotedEditor + ' /project "' + $normalizedSpacedProject + '" -NoSplash'
        NormalizedProject = $normalizedSpacedProject
        Expected = $true
    }
    @{
        Name = 'slash_and_case_variation'
        CommandLine = $quotedEditor + ' "' + $slashAndCaseVariant + '" -NoSplash'
        NormalizedProject = $normalizedProject
        Expected = $true
    }
    @{
        Name = 'rooted_dot_segment_variation'
        CommandLine = $quotedEditor + ' "' + $dotSegmentVariant + '" -NoSplash'
        NormalizedProject = $normalizedProject
        Expected = $true
    }
    @{
        Name = 'escaped_quote_in_unrelated_arg'
        CommandLine = $quotedEditor + ' -ExecCmds="LogMessage\"" "' + $normalizedProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $true
    }
    @{
        Name = 'duplicate_matching_forms'
        CommandLine = $quotedEditor + ' "' + $normalizedProject + '" -project="' + $slashAndCaseVariant + '"'
        NormalizedProject = $normalizedProject
        Expected = $true
    }
    @{
        Name = 'unrelated_embedded_log_value'
        CommandLine = $quotedEditor + ' -log="C:\Logs\HorizonRPGDemo.uproject.log" "' + $normalizedProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $true
    }
    @{
        Name = 'backup_suffix'
        CommandLine = $quotedEditor + ' "' + $normalizedProject + '.backup"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'project_switch_backup_suffix'
        CommandLine = $quotedEditor + ' -project="' + $normalizedProject + '.backup"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'same_name_sibling'
        CommandLine = $quotedEditor + ' "' + $sameNameSibling + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'embedded_log_value_is_not_project'
        CommandLine = $quotedEditor + ' -log="' + $normalizedProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'missing_separated_project_value'
        CommandLine = $quotedEditor + ' -project -NoSplash'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'missing_separated_value_before_positional_project'
        CommandLine = $quotedEditor + ' -project -NoSplash "' + $normalizedProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'missing_equals_project_value'
        CommandLine = $quotedEditor + ' -project= -NoSplash'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'relative_positional_project'
        CommandLine = $quotedEditor + ' "HorizonRPGDemo.uproject"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'relative_equals_project_value'
        CommandLine = $quotedEditor + ' -project="HorizonRPGDemo.uproject"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'relative_separated_project_value'
        CommandLine = $quotedEditor + ' -project "..\HorizonRPGDemo.uproject"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'conflicting_project_forms'
        CommandLine = $quotedEditor + ' "' + $normalizedProject + '" -project="' + $altProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'different_project'
        CommandLine = $quotedEditor + ' "' + $altProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'malformed_unclosed_project_quote'
        CommandLine = $quotedEditor + ' -project="' + $normalizedProject
        NormalizedProject = $normalizedProject
        Expected = $false
    }
    @{
        Name = 'malformed_unclosed_executable_quote'
        CommandLine = '"C:\Program Files\UnrealEditor.exe -project="' + $normalizedProject + '"'
        NormalizedProject = $normalizedProject
        Expected = $false
    }
)

foreach ($c in $cases) {
    $got = Test-ProjectPathInCommandLine `
        -CommandLine $c.CommandLine `
        -NormalizedProjectPath $c.NormalizedProject
    if ($got -ne $c.Expected) {
        $failures += "$($c.Name): expected $($c.Expected), got $($got) for '$($c.CommandLine)'"
    }
}

$argvHelperAst = $functionAsts | Where-Object Name -eq 'ConvertFrom-WindowsCommandLine'
if ($argvHelperAst.Count -ne 1) {
    $failures += "native argv helper definition count: expected 1, got $($argvHelperAst.Count)"
} else {
    $argvHelperText = $argvHelperAst[0].Extent.Text
    if ($argvHelperText -notmatch 'CommandLineToArgvW') {
        $failures += 'native argv helper does not call CommandLineToArgvW'
    }
    if ($argvHelperText -notmatch '(?s)finally\s*\{.*LocalFree') {
        $failures += 'native argv helper does not call LocalFree from finally'
    }
    if ($argvHelperText -match '\$inQuotes|StringBuilder') {
        $failures += 'native argv helper still contains manual quote splitting'
    }
}

if (Get-Command Get-EditorLaunchArguments -ErrorAction SilentlyContinue) {
    $launchProject = [System.IO.Path]::Combine($projectDirectory, 'Launch Project With Spaces', 'Launch Project.uproject')
    $launchUserDir = [System.IO.Path]::Combine($projectDirectory, 'User Data With Spaces')
    $launchArguments = @(Get-EditorLaunchArguments -ProjectPath $launchProject -UserDir $launchUserDir)
    $expectedProjectArgument = '"' + $launchProject + '"'
    $expectedUserDirArgument = '-userdir="' + $launchUserDir + '"'
    $liveCodingArguments = @($launchArguments | Where-Object { $_ -imatch '^-LiveCoding(?:=|$)' })
    if ($liveCodingArguments.Count -ne 1 -or $liveCodingArguments[0] -cne '-LiveCoding=false') {
        $failures += "launch Live Coding args: expected exactly '-LiveCoding=false', got '$($liveCodingArguments -join ', ')'"
    }
    if (@($launchArguments | Where-Object { $_ -ieq '-NoLiveCoding' }).Count -ne 0) {
        $failures += "launch args retain forbidden -NoLiveCoding: '$($launchArguments -join ', ')'"
    }
    if (@($launchArguments | Where-Object { $_ -ceq $expectedProjectArgument }).Count -ne 1) {
        $failures += "quoted project launch arg: expected '$expectedProjectArgument', got '$($launchArguments -join ', ')'"
    }
    if (@($launchArguments | Where-Object { $_ -ceq $expectedUserDirArgument }).Count -ne 1) {
        $failures += "quoted userdir launch arg: expected '$expectedUserDirArgument', got '$($launchArguments -join ', ')'"
    }
    $launchArgumentsWithoutUserDir = @(Get-EditorLaunchArguments -ProjectPath $launchProject)
    if (@($launchArgumentsWithoutUserDir | Where-Object { $_ -imatch '^-userdir=' }).Count -ne 0) {
        $failures += "launch args unexpectedly include userdir when omitted: '$($launchArgumentsWithoutUserDir -join ', ')'"
    }
}

# ---- Pre-launch deadline and side-effect ordering regression ----
$launchHelperAsts = @($functionAsts | Where-Object Name -eq 'Start-ReplacementEditorBeforeDeadline')
$launchHelperCalls = @($ast.FindAll({
    param($node)
    return ($node -is [System.Management.Automation.Language.CommandAst] -and
        $node.GetCommandName() -eq 'Start-ReplacementEditorBeforeDeadline')
}, $true))
if ($launchHelperAsts.Count -ne 1) {
    $failures += "pre-launch deadline: Start-ReplacementEditorBeforeDeadline definition count expected 1, got $($launchHelperAsts.Count)"
}
if ($launchHelperCalls.Count -ne 1) {
    $failures += "pre-launch deadline: restart flow must invoke Start-ReplacementEditorBeforeDeadline exactly once, got $($launchHelperCalls.Count)"
}
if ($launchHelperAsts.Count -eq 1) {
    $script:NewItemCalls = New-Object System.Collections.Generic.List[hashtable]
    $script:StartProcessCalls = New-Object System.Collections.Generic.List[hashtable]
    function New-Item {
        param(
            [string]$ItemType,
            [string]$Path,
            [string]$LiteralPath,
            [switch]$Force
        )
        $script:NewItemCalls.Add(@{
            ItemType = $ItemType
            Path = if ([string]::IsNullOrWhiteSpace($LiteralPath)) { $Path } else { $LiteralPath }
            Force = [bool]$Force
        })
        return [pscustomobject]@{ FullName = $Path }
    }
    function Start-Process {
        param(
            [string]$FilePath,
            [string]$WorkingDirectory,
            [switch]$PassThru,
            [object[]]$ArgumentList
        )
        $script:StartProcessCalls.Add(@{
            FilePath = $FilePath
            WorkingDirectory = $WorkingDirectory
            PassThru = [bool]$PassThru
            ArgumentList = @($ArgumentList)
        })
        return [pscustomobject]@{ Id = 42001; HasExited = $false }
    }

    $script:LaunchDeadline = [DateTime]::Parse('2026-01-01T00:00:10.000Z').ToUniversalTime()
    $stubEditorArguments = @('"C:\Stub\Project.uproject"', '-NoSplash', '-LiveCoding=false')
    $launchArguments = @{
        EditorPath = 'C:\Stub\UnrealEditor.exe'
        ProjectRoot = 'C:\Stub'
        EditorArguments = $stubEditorArguments
        UserDir = 'C:\Stub\UserDir'
        Deadline = $script:LaunchDeadline
    }

    $script:NewItemCalls.Clear()
    $script:StartProcessCalls.Clear()
    $expiredBeforeUserDirThrew = $false
    try {
        [void](Start-ReplacementEditorBeforeDeadline @launchArguments `
            -UtcNowProvider { return $script:LaunchDeadline })
    } catch {
        $expiredBeforeUserDirThrew = $true
    }
    if (-not $expiredBeforeUserDirThrew) {
        $failures += 'pre-launch deadline before user-dir: expired deadline must throw'
    }
    if ($script:NewItemCalls.Count -ne 0) {
        $failures += "pre-launch deadline before user-dir: New-Item expected 0 calls, got $($script:NewItemCalls.Count)"
    }
    if ($script:StartProcessCalls.Count -ne 0) {
        $failures += "pre-launch deadline before user-dir: Start-Process expected 0 calls, got $($script:StartProcessCalls.Count)"
    }

    $script:NewItemCalls.Clear()
    $script:StartProcessCalls.Clear()
    $script:LaunchClockCall = 0
    $expiresImmediatelyBeforeLaunchThrew = $false
    try {
        [void](Start-ReplacementEditorBeforeDeadline @launchArguments -UtcNowProvider {
            $script:LaunchClockCall++
            if ($script:LaunchClockCall -eq 1) {
                return $script:LaunchDeadline.AddMilliseconds(-1)
            }
            return $script:LaunchDeadline
        })
    } catch {
        $expiresImmediatelyBeforeLaunchThrew = $true
    }
    if (-not $expiresImmediatelyBeforeLaunchThrew) {
        $failures += 'pre-launch deadline immediately before launch: expired deadline must throw'
    }
    if ($script:NewItemCalls.Count -ne 1) {
        $failures += "pre-launch deadline immediately before launch: New-Item expected 1 call before expiry, got $($script:NewItemCalls.Count)"
    }
    if ($script:StartProcessCalls.Count -ne 0) {
        $failures += "pre-launch deadline immediately before launch: Start-Process expected 0 calls, got $($script:StartProcessCalls.Count)"
    }
}

# ---- Deterministic request-timeout ceiling regression ----
# Keep the arithmetic independently testable with fixed UTC values. In
# particular, Windows PowerShell 5.1 must not depend on wall-clock tolerances.
$timeoutHelperAsts = @($functionAsts | Where-Object Name -eq 'Get-McpRequestTimeoutSeconds')
if ($timeoutHelperAsts.Count -ne 1) {
    $failures += "MCP timeout helper: Get-McpRequestTimeoutSeconds definition count expected 1, got $($timeoutHelperAsts.Count)"
} else {
    $fixedNow = [DateTime]::Parse('2026-01-01T00:00:00.000Z').ToUniversalTime()
    $timeoutCases = @(
        @{ Name = 'plus_one_millisecond'; Deadline = $fixedNow.AddMilliseconds(1); Expected = 1 }
        @{ Name = 'plus_one_thousand_one_milliseconds'; Deadline = $fixedNow.AddMilliseconds(1001); Expected = 2 }
    )
    foreach ($timeoutCase in $timeoutCases) {
        try {
            $timeoutResult = Get-McpRequestTimeoutSeconds -Now $fixedNow -Deadline $timeoutCase.Deadline
            if ($timeoutResult -ne $timeoutCase.Expected) {
                $failures += "MCP timeout helper $($timeoutCase.Name): expected $($timeoutCase.Expected), got $timeoutResult"
            }
        } catch {
            $failures += "MCP timeout helper $($timeoutCase.Name): unexpectedly threw: $($_.Exception.Message)"
        }
    }

    $nonFutureTimeoutCases = @(
        @{ Name = 'equal'; Deadline = $fixedNow }
        @{ Name = 'expired'; Deadline = $fixedNow.AddMilliseconds(-1) }
    )
    foreach ($timeoutCase in $nonFutureTimeoutCases) {
        $timeoutThrew = $false
        try {
            [void](Get-McpRequestTimeoutSeconds -Now $fixedNow -Deadline $timeoutCase.Deadline)
        } catch {
            $timeoutThrew = $true
        }
        if (-not $timeoutThrew) {
            $failures += "MCP timeout helper $($timeoutCase.Name): expected exhausted deadline to throw"
        }
    }
}

# ---- Initialize result and negotiated-version validation regression ----
$negotiatedVersionHelperAsts = @($functionAsts | Where-Object Name -eq 'Get-NegotiatedMcpProtocolVersion')
if ($negotiatedVersionHelperAsts.Count -ne 1) {
    $failures += "MCP negotiated version: Get-NegotiatedMcpProtocolVersion definition count expected 1, got $($negotiatedVersionHelperAsts.Count)"
} else {
    $versionParserArguments = @{
        ExpectedResponseId = 1
        SupportedProtocolVersions = @('2025-11-25')
    }
    function New-ContractInitializeResponse {
        param([Parameter(Mandatory = $true)][string]$CapabilitiesJson)
        return '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":' +
            $CapabilitiesJson +
            ',"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}'
    }
    $validInitializeCases = @(
        @{ Name = 'ordinary_server_metadata'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'empty_server_info_name'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"","version":"1.0.0"}}}' }
        @{ Name = 'whitespace_server_info_name'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"   ","version":"1.0.0"}}}' }
        @{ Name = 'empty_server_info_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":""}}}' }
        @{ Name = 'whitespace_server_info_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":"   "}}}' }
        @{ Name = 'minimal_recognized_capabilities'; Content = (New-ContractInitializeResponse -CapabilitiesJson '{"experimental":{},"logging":{},"completions":{},"prompts":{},"resources":{},"tools":{},"tasks":{}}') }
        @{ Name = 'complete_recognized_capabilities'; Content = (New-ContractInitializeResponse -CapabilitiesJson '{"experimental":{"featureA":{},"featureB":{"enabled":true}},"logging":{},"completions":{},"prompts":{"listChanged":true},"resources":{"subscribe":false,"listChanged":true},"tools":{"listChanged":false},"tasks":{"list":{},"cancel":{},"requests":{"tools":{"call":{}}}}}') }
        @{ Name = 'unknown_capability_extensions'; Content = (New-ContractInitializeResponse -CapabilitiesJson '{"vendorTop":{"enabled":true},"experimental":{"vendorFeature":{"mode":"extended"}},"prompts":{"vendorPrompt":"accepted"},"resources":{"vendorResource":{"enabled":true}},"tools":{"vendorTool":[1,2]},"tasks":{"vendorTask":false,"requests":{"vendorRequest":42,"tools":{"vendorTools":null,"call":{"vendorCall":"accepted"}}}}}') }
    )
    foreach ($validInitializeCase in $validInitializeCases) {
        try {
            $negotiatedVersion = Get-NegotiatedMcpProtocolVersion `
                -Content $validInitializeCase.Content @versionParserArguments
            if ($negotiatedVersion -cne '2025-11-25') {
                $failures += "MCP negotiated version valid initialize $($validInitializeCase.Name): expected '2025-11-25', got '$negotiatedVersion'"
            }
        } catch {
            $failures += "MCP negotiated version valid initialize $($validInitializeCase.Name): unexpectedly threw: $($_.Exception.Message)"
        }
    }

    $invalidInitializeCases = @(
        @{ Name = 'malformed_json'; Content = '{' }
        @{ Name = 'missing_json_rpc_version'; Content = '{"id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'wrong_json_rpc_version'; Content = '{"jsonrpc":"1.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'json_rpc_error'; Content = '{"jsonrpc":"2.0","id":1,"error":{"code":-32602,"message":"unsupported"}}' }
        @{ Name = 'missing_result'; Content = '{"jsonrpc":"2.0","id":1}' }
        @{ Name = 'mismatched_response_id'; Content = '{"jsonrpc":"2.0","id":2,"result":{"protocolVersion":"2025-11-25"}}' }
        @{ Name = 'empty_protocol_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":""}}' }
        @{ Name = 'missing_protocol_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{}}' }
        @{ Name = 'unsupported_protocol_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-03-26"}}' }
        @{ Name = 'missing_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'null_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":null,"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'non_object_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":[],"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'string_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":"tools","serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'number_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":42,"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'boolean_capabilities'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":true,"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}' }
        @{ Name = 'missing_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{}}}' }
        @{ Name = 'null_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":null}}' }
        @{ Name = 'non_object_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":[]}}' }
        @{ Name = 'string_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":"Stub MCP Server"}}' }
        @{ Name = 'number_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":42}}' }
        @{ Name = 'boolean_server_info'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":true}}' }
        @{ Name = 'missing_server_info_name'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"version":"1.0.0"}}}' }
        @{ Name = 'null_server_info_name'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":null,"version":"1.0.0"}}}' }
        @{ Name = 'non_string_server_info_name'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":42,"version":"1.0.0"}}}' }
        @{ Name = 'missing_server_info_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server"}}}' }
        @{ Name = 'null_server_info_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":null}}}' }
        @{ Name = 'non_string_server_info_version'; Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":42}}}' }
    )
    $nonObjectCapabilityValues = @(
        @{ Name = 'null'; Json = 'null' }
        @{ Name = 'string'; Json = '"invalid"' }
        @{ Name = 'number'; Json = '42' }
        @{ Name = 'boolean'; Json = 'true' }
        @{ Name = 'array'; Json = '[]' }
    )
    foreach ($capabilityField in @('experimental', 'logging', 'completions', 'prompts', 'resources', 'tools', 'tasks')) {
        foreach ($invalidValue in $nonObjectCapabilityValues) {
            $invalidInitializeCases += @{
                Name = "capabilities_${capabilityField}_$($invalidValue.Name)"
                Content = (New-ContractInitializeResponse `
                    -CapabilitiesJson ('{"' + $capabilityField + '":' + $invalidValue.Json + '}'))
            }
        }
    }
    foreach ($invalidValue in $nonObjectCapabilityValues) {
        $invalidInitializeCases += @{
            Name = "capabilities_experimental_named_value_$($invalidValue.Name)"
            Content = (New-ContractInitializeResponse `
                -CapabilitiesJson ('{"experimental":{"feature":' + $invalidValue.Json + '}}'))
        }
    }
    $booleanCapabilityLeaves = @(
        @{ Name = 'prompts_listChanged'; Prefix = '{"prompts":{"listChanged":'; Suffix = '}}' }
        @{ Name = 'resources_subscribe'; Prefix = '{"resources":{"subscribe":'; Suffix = '}}' }
        @{ Name = 'resources_listChanged'; Prefix = '{"resources":{"listChanged":'; Suffix = '}}' }
        @{ Name = 'tools_listChanged'; Prefix = '{"tools":{"listChanged":'; Suffix = '}}' }
    )
    $nonBooleanCapabilityValues = @(
        @{ Name = 'null'; Json = 'null' }
        @{ Name = 'string'; Json = '"invalid"' }
        @{ Name = 'number'; Json = '42' }
        @{ Name = 'array'; Json = '[]' }
        @{ Name = 'object'; Json = '{}' }
    )
    foreach ($leaf in $booleanCapabilityLeaves) {
        foreach ($invalidValue in $nonBooleanCapabilityValues) {
            $invalidInitializeCases += @{
                Name = "capabilities_$($leaf.Name)_$($invalidValue.Name)"
                Content = (New-ContractInitializeResponse `
                    -CapabilitiesJson ($leaf.Prefix + $invalidValue.Json + $leaf.Suffix))
            }
        }
    }
    $taskCapabilityNodes = @(
        @{ Name = 'tasks_list'; Prefix = '{"tasks":{"list":'; Suffix = '}}' }
        @{ Name = 'tasks_cancel'; Prefix = '{"tasks":{"cancel":'; Suffix = '}}' }
        @{ Name = 'tasks_requests'; Prefix = '{"tasks":{"requests":'; Suffix = '}}' }
        @{ Name = 'tasks_requests_tools'; Prefix = '{"tasks":{"requests":{"tools":'; Suffix = '}}}' }
        @{ Name = 'tasks_requests_tools_call'; Prefix = '{"tasks":{"requests":{"tools":{"call":'; Suffix = '}}}}' }
    )
    foreach ($node in $taskCapabilityNodes) {
        foreach ($invalidValue in $nonObjectCapabilityValues) {
            $invalidInitializeCases += @{
                Name = "capabilities_$($node.Name)_$($invalidValue.Name)"
                Content = (New-ContractInitializeResponse `
                    -CapabilitiesJson ($node.Prefix + $invalidValue.Json + $node.Suffix))
            }
        }
    }
    foreach ($initializeCase in $invalidInitializeCases) {
        $initializeThrew = $false
        try {
            [void](Get-NegotiatedMcpProtocolVersion `
                -Content $initializeCase.Content @versionParserArguments)
        } catch {
            $initializeThrew = $true
        }
        if (-not $initializeThrew) {
            $failures += "MCP negotiated version $($initializeCase.Name): invalid initialize response must throw"
        }
    }
}

# ---- Strict tools/list response validation regression ----
$validatedToolNamesHelperAsts = @($functionAsts | Where-Object Name -eq 'Get-ValidatedMcpToolNames')
if ($validatedToolNamesHelperAsts.Count -ne 1) {
    $failures += "MCP tools validation: Get-ValidatedMcpToolNames definition count expected 1, got $($validatedToolNamesHelperAsts.Count)"
} else {
    $contractRequiredToolNames = @('list_toolsets', 'describe_toolset', 'call_tool')
    $toolParserArguments = @{
        ExpectedResponseId = 2
        RequiredToolNames = $contractRequiredToolNames
    }
    function New-ContractToolsResponse {
        param(
            [AllowNull()][string]$InputSchemaJson = '{"type":"object"}',
            [switch]$OmitInputSchema,
            [AllowNull()][string]$OutputSchemaJson = $null,
            [AllowNull()][string]$NextCursorJson = $null
        )
        $listToolJson = '{"name":"list_toolsets"'
        if (-not $OmitInputSchema) {
            $listToolJson += ',"inputSchema":' + $InputSchemaJson
        }
        if ($PSBoundParameters.ContainsKey('OutputSchemaJson')) {
            $listToolJson += ',"outputSchema":' + $OutputSchemaJson
        }
        $listToolJson += '}'
        $resultJson = '{"tools":[' + $listToolJson +
            ',{"name":"describe_toolset","inputSchema":{"type":"object"}}' +
            ',{"name":"call_tool","inputSchema":{"type":"object"}}]'
        if ($PSBoundParameters.ContainsKey('NextCursorJson')) {
            $resultJson += ',"nextCursor":' + $NextCursorJson
        }
        return '{"jsonrpc":"2.0","id":2,"result":' + $resultJson + '}}'
    }
    $validToolsContent = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"},"outputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}}]}}'
    $additionalToolsContent = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}},{"name":"diagnostic_extra","inputSchema":{"type":"object"},"outputSchema":{"type":"object"}}]}}'

    $validToolFixtures = @(
        @{ Name = 'complete_required_tools'; Content = $validToolsContent; Expected = $contractRequiredToolNames }
        @{ Name = 'additional_tool_allowed'; Content = $additionalToolsContent; Expected = @('list_toolsets', 'describe_toolset', 'call_tool', 'diagnostic_extra') }
        @{ Name = 'schema_extensions_allowed'; Content = (New-ContractToolsResponse -InputSchemaJson '{"type":"object","x-input-extension":{"enabled":true}}' -OutputSchemaJson '{"type":"object","x-output-extension":"accepted"}'); Expected = $contractRequiredToolNames }
        @{ Name = 'next_cursor_nonempty_string'; Content = (New-ContractToolsResponse -NextCursorJson '"cursor-2"'); Expected = $contractRequiredToolNames }
        @{ Name = 'next_cursor_empty_string'; Content = (New-ContractToolsResponse -NextCursorJson '""'); Expected = $contractRequiredToolNames }
        @{ Name = 'next_cursor_whitespace_string'; Content = (New-ContractToolsResponse -NextCursorJson '"   "'); Expected = $contractRequiredToolNames }
    )
    foreach ($toolFixture in $validToolFixtures) {
        try {
            $validatedToolNames = @(Get-ValidatedMcpToolNames `
                -Content $toolFixture.Content @toolParserArguments)
            if ($validatedToolNames.Count -ne $toolFixture.Expected.Count) {
                $failures += "MCP tools validation $($toolFixture.Name): expected $($toolFixture.Expected.Count) names, got $($validatedToolNames.Count)"
            } else {
                foreach ($expectedToolName in $toolFixture.Expected) {
                    if (@($validatedToolNames | Where-Object { $_ -ceq $expectedToolName }).Count -ne 1) {
                        $failures += "MCP tools validation $($toolFixture.Name): expected exact-case unique name '$expectedToolName', got '$($validatedToolNames -join ', ')'"
                    }
                }
            }
        } catch {
            $failures += "MCP tools validation $($toolFixture.Name): unexpectedly threw: $($_.Exception.Message)"
        }
    }

    $invalidToolsCases = @(
        @{ Name = 'malformed_json'; Content = '{' }
        @{ Name = 'missing_json_rpc_version'; Content = '{"id":2,"result":{"tools":[]}}' }
        @{ Name = 'wrong_json_rpc_version'; Content = '{"jsonrpc":"1.0","id":2,"result":{"tools":[]}}' }
        @{ Name = 'json_rpc_error'; Content = '{"jsonrpc":"2.0","id":2,"error":{"code":-32603,"message":"tools failed"}}' }
        @{ Name = 'json_rpc_error_with_valid_result'; Content = '{"jsonrpc":"2.0","id":2,"error":{"code":-32603,"message":"tools failed"},"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'missing_response_id'; Content = '{"jsonrpc":"2.0","result":{"tools":[]}}' }
        @{ Name = 'string_response_id'; Content = '{"jsonrpc":"2.0","id":"2","result":{"tools":[]}}' }
        @{ Name = 'mismatched_response_id'; Content = '{"jsonrpc":"2.0","id":3,"result":{"tools":[]}}' }
        @{ Name = 'missing_result'; Content = '{"jsonrpc":"2.0","id":2}' }
        @{ Name = 'null_result'; Content = '{"jsonrpc":"2.0","id":2,"result":null}' }
        @{ Name = 'non_object_result'; Content = '{"jsonrpc":"2.0","id":2,"result":[]}' }
        @{ Name = 'string_result'; Content = '{"jsonrpc":"2.0","id":2,"result":"tools"}' }
        @{ Name = 'boolean_result'; Content = '{"jsonrpc":"2.0","id":2,"result":true}' }
        @{ Name = 'missing_tools'; Content = '{"jsonrpc":"2.0","id":2,"result":{}}' }
        @{ Name = 'null_tools'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":null}}' }
        @{ Name = 'non_array_tools'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":{}}}' }
        @{ Name = 'string_tools'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":"list_toolsets"}}' }
        @{ Name = 'boolean_tools'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":true}}' }
        @{ Name = 'non_object_tool_entry'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":["list_toolsets"]}}' }
        @{ Name = 'missing_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'null_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":null,"inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'empty_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"","inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'whitespace_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"   ","inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'non_string_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":42,"inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'duplicate_tool_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'missing_input_schema'; Content = (New-ContractToolsResponse -OmitInputSchema) }
        @{ Name = 'null_input_schema'; Content = (New-ContractToolsResponse -InputSchemaJson 'null') }
        @{ Name = 'non_object_input_schema'; Content = (New-ContractToolsResponse -InputSchemaJson '[]') }
        @{ Name = 'string_input_schema'; Content = (New-ContractToolsResponse -InputSchemaJson '"object"') }
        @{ Name = 'boolean_input_schema'; Content = (New-ContractToolsResponse -InputSchemaJson 'true') }
        @{ Name = 'null_output_schema'; Content = (New-ContractToolsResponse -OutputSchemaJson 'null') }
        @{ Name = 'non_object_output_schema'; Content = (New-ContractToolsResponse -OutputSchemaJson '"object"') }
        @{ Name = 'boolean_output_schema'; Content = (New-ContractToolsResponse -OutputSchemaJson 'true') }
        @{ Name = 'missing_required_exact_case_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}}]}}' }
        @{ Name = 'wrong_case_required_name'; Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"List_Toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}}]}}' }
    )
    $invalidSchemaRootTypes = @(
        @{ Name = 'missing_type'; Json = '{}' }
        @{ Name = 'null_type'; Json = '{"type":null}' }
        @{ Name = 'number_type'; Json = '{"type":42}' }
        @{ Name = 'boolean_type'; Json = '{"type":true}' }
        @{ Name = 'array_type'; Json = '{"type":[]}' }
        @{ Name = 'object_type'; Json = '{"type":{}}' }
        @{ Name = 'array_string'; Json = '{"type":"array"}' }
        @{ Name = 'string_string'; Json = '{"type":"string"}' }
        @{ Name = 'integer_string'; Json = '{"type":"integer"}' }
        @{ Name = 'wrong_case_object_string'; Json = '{"type":"Object"}' }
    )
    foreach ($invalidRootType in $invalidSchemaRootTypes) {
        $invalidToolsCases += @{
            Name = "input_schema_root_$($invalidRootType.Name)"
            Content = (New-ContractToolsResponse -InputSchemaJson $invalidRootType.Json)
        }
        $invalidToolsCases += @{
            Name = "output_schema_root_$($invalidRootType.Name)"
            Content = (New-ContractToolsResponse -OutputSchemaJson $invalidRootType.Json)
        }
    }
    $invalidNextCursorValues = @(
        @{ Name = 'null'; Json = 'null' }
        @{ Name = 'number'; Json = '42' }
        @{ Name = 'boolean'; Json = 'true' }
        @{ Name = 'array'; Json = '[]' }
        @{ Name = 'object'; Json = '{}' }
    )
    foreach ($invalidCursor in $invalidNextCursorValues) {
        $invalidToolsCases += @{
            Name = "next_cursor_$($invalidCursor.Name)"
            Content = (New-ContractToolsResponse -NextCursorJson $invalidCursor.Json)
        }
    }
    foreach ($toolCase in $invalidToolsCases) {
        $toolCaseThrew = $false
        try {
            [void](Get-ValidatedMcpToolNames `
                -Content $toolCase.Content @toolParserArguments)
        } catch {
            $toolCaseThrew = $true
        }
        if (-not $toolCaseThrew) {
            $failures += "MCP tools validation $($toolCase.Name): invalid tools/list response must throw"
        }
    }
}

# ---- Invoke-McpRequest startup-timeout regression ----
# Behaviorally exercise the production Invoke-McpRequest loaded above by
# replacing Invoke-WebRequest with a local capture stub that accepts every
# named parameter the production function forwards, then verify that the
# caller-supplied global Deadline drives a forwarded TimeoutSec above the
# old fixed 15 seconds and that an expired Deadline throws before any HTTP
# invocation is attempted.
$invokeMcpRequestAst = $functionAsts | Where-Object Name -eq 'Invoke-McpRequest'
if ($invokeMcpRequestAst.Count -ne 1) {
    $failures += "Invoke-McpRequest definition count: expected 1, got $($invokeMcpRequestAst.Count)"
} else {
    $script:InvokeWebRequestCalls = New-Object System.Collections.Generic.List[hashtable]
    function Invoke-WebRequest {
        param(
            [switch]$UseBasicParsing,
            [string]$Method,
            [Parameter(Mandatory = $true)][string]$Uri,
            [hashtable]$Headers,
            [string]$ContentType,
            [string]$Body,
            [int]$TimeoutSec
        )
        $capturedHeaders = @{}
        foreach ($headerName in $Headers.Keys) {
            $capturedHeaders[$headerName] = $Headers[$headerName]
        }
        $script:InvokeWebRequestCalls.Add(@{
            Uri = $Uri
            Method = $Method
            TimeoutSec = $TimeoutSec
            Headers = $capturedHeaders
        })
        return [pscustomobject]@{
            Headers = @{ 'Mcp-Session-Id' = 'stub-session' }
            Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25"}}'
        }
    }

    # Future Deadline must produce a forwarded TimeoutSec above the old fixed
    # 15 seconds and bounded near the remaining time on the deadline.
    $script:InvokeWebRequestCalls.Clear()
    $futureDeadline = [DateTime]::UtcNow.AddSeconds(120)
    $futureThrew = $false
    $initializeRequestBody = '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25"}}'
    try {
        [void](Invoke-McpRequest -Uri 'http://127.0.0.1:8000/mcp' `
            -Body $initializeRequestBody -Deadline $futureDeadline)
    } catch {
        $futureThrew = $true
        $failures += "future deadline: Invoke-McpRequest must accept -Deadline and reach HTTP stub, threw: $($_.Exception.Message)"
    }
    if (-not $futureThrew) {
        if ($script:InvokeWebRequestCalls.Count -ne 1) {
            $failures += "future deadline: Invoke-WebRequest expected 1 call, got $($script:InvokeWebRequestCalls.Count)"
        } else {
            $observedTimeout = [int]$script:InvokeWebRequestCalls[0].TimeoutSec
            if ($observedTimeout -le 15) {
                $failures += "future deadline: forwarded TimeoutSec must exceed old fixed 15s, observed $observedTimeout"
            }
            if ($observedTimeout -lt 100 -or $observedTimeout -gt 125) {
                $failures += "future deadline: forwarded TimeoutSec must be bounded near remaining ~120s, observed $observedTimeout"
            }
            $initializeHeaders = $script:InvokeWebRequestCalls[0].Headers
            if ($initializeHeaders.ContainsKey('MCP-Protocol-Version')) {
                $failures += "MCP protocol headers initialize: request without negotiated version must omit MCP-Protocol-Version, got '$($initializeHeaders['MCP-Protocol-Version'])'"
            }
        }
    }

    $script:InvokeWebRequestCalls.Clear()
    $negotiatedRequestThrew = $false
    try {
        [void](Invoke-McpRequest -Uri 'http://127.0.0.1:8000/mcp' `
            -Body '{"jsonrpc":"2.0","method":"notifications/initialized"}' `
            -Deadline $futureDeadline -SessionId 'stub-session' -ProtocolVersion '2025-11-25')
    } catch {
        $negotiatedRequestThrew = $true
        $failures += "MCP protocol headers negotiated request: expected -ProtocolVersion support and HTTP stub call, threw: $($_.Exception.Message)"
    }
    if (-not $negotiatedRequestThrew) {
        if ($script:InvokeWebRequestCalls.Count -ne 1) {
            $failures += "MCP protocol headers negotiated request: Invoke-WebRequest expected 1 call, got $($script:InvokeWebRequestCalls.Count)"
        } else {
            $negotiatedHeaders = $script:InvokeWebRequestCalls[0].Headers
            if ($negotiatedHeaders['MCP-Protocol-Version'] -cne '2025-11-25') {
                $failures += "MCP protocol headers negotiated request: expected MCP-Protocol-Version '2025-11-25', got '$($negotiatedHeaders['MCP-Protocol-Version'])'"
            }
            if ($negotiatedHeaders['Mcp-Session-Id'] -cne 'stub-session') {
                $failures += "MCP protocol headers negotiated request: expected Mcp-Session-Id 'stub-session', got '$($negotiatedHeaders['Mcp-Session-Id'])'"
            }
        }
    }

    # Expired Deadline must throw before the HTTP stub is invoked.
    $script:InvokeWebRequestCalls.Clear()
    $expiredDeadline = [DateTime]::UtcNow.AddSeconds(-1)
    $expiredThrew = $false
    try {
        Invoke-McpRequest -Uri 'http://127.0.0.1:8000/mcp' -Body '{}' -Deadline $expiredDeadline
    } catch {
        $expiredThrew = $true
    }
    if (-not $expiredThrew) {
        $failures += "expired deadline: Invoke-McpRequest must throw when Deadline is in the past"
    }
    if ($script:InvokeWebRequestCalls.Count -ne 0) {
        $failures += "expired deadline: HTTP stub must not be invoked, observed $($script:InvokeWebRequestCalls.Count) call(s)"
    }
}

# ---- Fail-closed process provider regression ----
$projectProcessHelperAsts = @($functionAsts | Where-Object Name -eq 'Get-ProjectEditorProcesses')
if ($projectProcessHelperAsts.Count -ne 1) {
    $failures += "CIM provider fail-closed: Get-ProjectEditorProcesses definition count expected 1, got $($projectProcessHelperAsts.Count)"
} else {
    $script:CimProviderCall = $null
    function Get-CimInstance {
        [CmdletBinding()]
        param(
            [Parameter(Position = 0)][string]$ClassName,
            [string]$Filter
        )
        $script:CimProviderCall = [pscustomobject]@{
            ClassName = $ClassName
            Filter = $Filter
            ErrorAction = if ($PSBoundParameters.ContainsKey('ErrorAction')) {
                [string]$PSBoundParameters['ErrorAction']
            } else {
                '<not-bound>'
            }
        }
        Write-Error -Message 'stub CIM provider failure' -Category ResourceUnavailable
    }

    $cimProviderThrew = $false
    try {
        [void]@(Get-ProjectEditorProcesses -ResolvedProjectPath $projectPath -ErrorAction Stop)
    } catch {
        $cimProviderThrew = $true
    }
    if (-not $cimProviderThrew) {
        $failures += 'CIM provider fail-closed: nonterminating provider error must propagate under -ErrorAction Stop, but helper returned'
    }
    if ($null -eq $script:CimProviderCall) {
        $failures += 'CIM provider fail-closed: Get-CimInstance stub was not called'
    } elseif ($script:CimProviderCall.ErrorAction -cne 'Stop') {
        $failures += "CIM provider fail-closed: Get-CimInstance must receive ErrorAction Stop, got '$($script:CimProviderCall.ErrorAction)'"
    }
}

# ---- Fail-closed TCP provider and post-query filtering regression ----
$portListenerHelperAsts = @($functionAsts | Where-Object Name -eq 'Get-PortListeners')
if ($portListenerHelperAsts.Count -ne 1) {
    $failures += "TCP provider fail-closed: Get-PortListeners definition count expected 1, got $($portListenerHelperAsts.Count)"
} else {
    $script:TcpProviderMode = 'Failure'
    $script:TcpProviderCalls = New-Object System.Collections.Generic.List[object]
    function Get-NetTCPConnection {
        [CmdletBinding()]
        param(
            [string]$State,
            [int]$LocalPort
        )
        $script:TcpProviderCalls.Add([pscustomobject]@{
            State = $State
            HasLocalPort = $PSBoundParameters.ContainsKey('LocalPort')
            LocalPort = if ($PSBoundParameters.ContainsKey('LocalPort')) { $LocalPort } else { $null }
            ErrorAction = if ($PSBoundParameters.ContainsKey('ErrorAction')) {
                [string]$PSBoundParameters['ErrorAction']
            } else {
                '<not-bound>'
            }
        })

        if ($script:TcpProviderMode -eq 'Failure') {
            Write-Error -Message 'stub TCP provider failure' -Category ResourceUnavailable
            return
        }
        if ($script:TcpProviderMode -eq 'OtherPorts') {
            [pscustomobject]@{ State = 'Listen'; LocalPort = 7999; OwningProcess = 31001; LocalAddress = '127.0.0.1' }
            [pscustomobject]@{ State = 'Listen'; LocalPort = 8001; OwningProcess = 31002; LocalAddress = '127.0.0.1' }
            return
        }
        if ($script:TcpProviderMode -eq 'MatchingAndOtherPorts') {
            [pscustomobject]@{ State = 'Listen'; LocalPort = 7999; OwningProcess = 31001; LocalAddress = '127.0.0.1' }
            [pscustomobject]@{ State = 'Listen'; LocalPort = 8000; OwningProcess = 31003; LocalAddress = '127.0.0.1' }
            [pscustomobject]@{ State = 'Listen'; LocalPort = 8001; OwningProcess = 31002; LocalAddress = '127.0.0.1' }
        }
    }

    $tcpProviderThrew = $false
    try {
        [void]@(Get-PortListeners -Port 8000 -ErrorAction Stop)
    } catch {
        $tcpProviderThrew = $true
    }
    if (-not $tcpProviderThrew) {
        $failures += 'TCP provider fail-closed: nonterminating provider error must propagate under -ErrorAction Stop, but helper returned'
    }
    if ($script:TcpProviderCalls.Count -ne 1) {
        $failures += "TCP provider fail-closed: Get-NetTCPConnection expected 1 call, got $($script:TcpProviderCalls.Count)"
    } elseif ($script:TcpProviderCalls[0].ErrorAction -cne 'Stop') {
        $failures += "TCP provider fail-closed: Get-NetTCPConnection must receive ErrorAction Stop, got '$($script:TcpProviderCalls[0].ErrorAction)'"
    }

    $script:TcpProviderMode = 'OtherPorts'
    $script:TcpProviderCalls.Clear()
    $otherPortListeners = @(Get-PortListeners -Port 8000 -ErrorAction Stop)
    if ($otherPortListeners.Count -ne 0) {
        $failures += "TCP post-query port filter other ports: expected no port 8000 listeners, got LocalPort '$(@($otherPortListeners.LocalPort) -join ', ')'"
    }
    if ($script:TcpProviderCalls.Count -ne 1) {
        $failures += "TCP post-query port filter other ports: provider expected 1 call, got $($script:TcpProviderCalls.Count)"
    } elseif ($script:TcpProviderCalls[0].HasLocalPort) {
        $failures += "TCP post-query port filter other ports: provider must be queried without LocalPort, got $($script:TcpProviderCalls[0].LocalPort)"
    }

    $script:TcpProviderMode = 'MatchingAndOtherPorts'
    $script:TcpProviderCalls.Clear()
    $matchingPortListeners = @(Get-PortListeners -Port 8000 -ErrorAction Stop)
    if ($matchingPortListeners.Count -ne 1 -or $matchingPortListeners[0].LocalPort -ne 8000) {
        $failures += "TCP post-query port filter matching port: expected only LocalPort 8000, got '$(@($matchingPortListeners.LocalPort) -join ', ')'"
    }
    if ($script:TcpProviderCalls.Count -ne 1) {
        $failures += "TCP post-query port filter matching port: provider expected 1 call, got $($script:TcpProviderCalls.Count)"
    } elseif ($script:TcpProviderCalls[0].HasLocalPort) {
        $failures += "TCP post-query port filter matching port: provider must be queried without LocalPort, got $($script:TcpProviderCalls[0].LocalPort)"
    }
}

# ---- Foreign-listener replacement close verification regression ----
$foreignCloseHelperAsts = @($functionAsts | Where-Object Name -eq 'Close-ReplacementEditorWithoutForce')
if ($foreignCloseHelperAsts.Count -ne 1) {
    $failures += "foreign-listener close verification: Close-ReplacementEditorWithoutForce definition count expected 1, got $($foreignCloseHelperAsts.Count)"
} else {
    $foreignCloseHelperName = 'Close-ReplacementEditorWithoutForce'
    $script:StartSleepCalls = 0
    function Start-Sleep {
        param([int]$Seconds, [int]$Milliseconds)
        $script:StartSleepCalls++
    }

    $persistentProcess = [pscustomobject]@{
        Id = 41001
        HasExited = $false
        CloseMainWindowCalls = 0
        RefreshCalls = 0
    }
    $persistentProcess | Add-Member -MemberType ScriptMethod -Name CloseMainWindow -Value {
        $this.CloseMainWindowCalls++
        return $true
    }
    $persistentProcess | Add-Member -MemberType ScriptMethod -Name Refresh -Value {
        $this.RefreshCalls++
    }

    $expiredCloseDeadline = [DateTime]::UtcNow.AddMilliseconds(-1)
    $persistentCloseThrew = $false
    $persistentCloseMessage = ''
    try {
        [void](& $foreignCloseHelperName `
            -EditorProcess $persistentProcess -Deadline $expiredCloseDeadline)
    } catch {
        $persistentCloseThrew = $true
        $persistentCloseMessage = $_.Exception.Message
    }
    if (-not $persistentCloseThrew) {
        $failures += 'foreign-listener close verification persistent process: HasExited=false must throw an explicit no-force-kill failure'
    } elseif ($persistentCloseMessage -notmatch '(?i)((no|not|without|refus\w*)[^\r\n]{0,80}force|force[^\r\n]{0,80}(no|not|without|refus\w*))') {
        $failures += "foreign-listener close verification persistent process: failure must explicitly state no force kill, got '$persistentCloseMessage'"
    }

    $exitedProcess = [pscustomobject]@{
        Id = 41002
        HasExited = $true
        CloseMainWindowCalls = 0
        RefreshCalls = 0
    }
    $exitedProcess | Add-Member -MemberType ScriptMethod -Name CloseMainWindow -Value {
        $this.CloseMainWindowCalls++
        return $true
    }
    $exitedProcess | Add-Member -MemberType ScriptMethod -Name Refresh -Value {
        $this.RefreshCalls++
    }

    try {
        $closedResult = @(& $foreignCloseHelperName `
            -EditorProcess $exitedProcess -Deadline $expiredCloseDeadline)
        if ($closedResult.Count -ne 1 -or
            ($closedResult[0] -ne $true -and $closedResult[0] -cne 'REPLACEMENT_EDITOR_CLOSED')) {
            $failures += "foreign-listener close verification exited process: expected True or REPLACEMENT_EDITOR_CLOSED marker, got '$($closedResult -join ', ')'"
        }
    } catch {
        $failures += "foreign-listener close verification exited process: closed path unexpectedly threw: $($_.Exception.Message)"
    }
}

# ---- Centralized post-launch failure cleanup regression ----
$orchestrationHelperAsts = @($functionAsts | Where-Object Name -eq 'Invoke-ReplacementEditorMcpOrchestration')
$orchestrationHelperCalls = @($ast.FindAll({
    param($node)
    return ($node -is [System.Management.Automation.Language.CommandAst] -and
        $node.GetCommandName() -eq 'Invoke-ReplacementEditorMcpOrchestration')
}, $true))
if ($orchestrationHelperAsts.Count -ne 1) {
    $failures += "post-launch cleanup orchestration: Invoke-ReplacementEditorMcpOrchestration definition count expected 1, got $($orchestrationHelperAsts.Count)"
}
if ($orchestrationHelperCalls.Count -ne 1) {
    $failures += "post-launch cleanup orchestration: restart flow must invoke Invoke-ReplacementEditorMcpOrchestration exactly once, got $($orchestrationHelperCalls.Count)"
}
if ($orchestrationHelperAsts.Count -eq 1) {
    $script:OrchestrationMode = ''
    $script:OrchestrationRequestCalls = 0
    $script:OrchestrationListenerSnapshots = 0
    $script:OrchestrationSleepCalls = 0
    $script:CleanupCloseCalls = 0
    $script:CleanupLeavesProcessAlive = $false

    function Throw-ContractOrchestrationErrorRecord {
        param(
            [Parameter(Mandatory = $true)][string]$Name,
            [Parameter(Mandatory = $true)][ValidateSet('Provider', 'Http', 'Validation')][string]$Kind
        )
        $message = "PRIMARY_$Name"
        $exception = switch ($Kind) {
            'Provider' { [System.IO.IOException]::new($message) }
            'Http' { [System.Net.WebException]::new($message) }
            'Validation' { [System.FormatException]::new($message) }
        }
        $category = switch ($Kind) {
            'Provider' { [System.Management.Automation.ErrorCategory]::ResourceUnavailable }
            'Http' { [System.Management.Automation.ErrorCategory]::ConnectionError }
            'Validation' { [System.Management.Automation.ErrorCategory]::InvalidData }
        }
        $errorRecord = [System.Management.Automation.ErrorRecord]::new(
            $exception,
            "McpRestart.Primary.$Name",
            $category,
            $Name
        )
        throw $errorRecord
    }

    function Start-Sleep {
        param([int]$Seconds, [int]$Milliseconds)
        $script:OrchestrationSleepCalls++
        if ($script:OrchestrationSleepCalls -gt 3) {
            throw "BOUNDED_WAIT_EXCEEDED_$($script:OrchestrationMode)"
        }
    }
    function Get-PortListeners {
        param([int]$Port)
        $script:OrchestrationListenerSnapshots++
        if ($script:OrchestrationMode -eq 'provider_failure') {
            Throw-ContractOrchestrationErrorRecord -Name 'provider_failure' -Kind Provider
        }
        if ($script:OrchestrationMode -eq 'cleanup_verification_failure') {
            Throw-ContractOrchestrationErrorRecord -Name 'cleanup_verification_failure' -Kind Provider
        }
        if ($script:OrchestrationMode -eq 'readiness_failure') {
            return
        }
        if ($script:OrchestrationMode -eq 'same_pid_non_loopback') {
            return [pscustomobject]@{
                State = 'Listen'; LocalPort = $Port; OwningProcess = 43001; LocalAddress = '0.0.0.0'
            }
        }
        if ($script:OrchestrationMode -eq 'foreign_listener') {
            return [pscustomobject]@{
                State = 'Listen'; LocalPort = $Port; OwningProcess = 52000; LocalAddress = '127.0.0.1'
            }
        }
        if ($script:OrchestrationMode -eq 'listener_rebound_after_handshake' -and
            $script:OrchestrationRequestCalls -gt 0) {
            return [pscustomobject]@{
                State = 'Listen'; LocalPort = $Port; OwningProcess = 52000; LocalAddress = '127.0.0.1'
            }
        }
        return [pscustomobject]@{
            State = 'Listen'; LocalPort = $Port; OwningProcess = 43001; LocalAddress = '127.0.0.1'
        }
    }
    function Invoke-McpRequest {
        param(
            [string]$Uri,
            [string]$Body,
            [DateTime]$Deadline,
            [string]$SessionId,
            [string]$ProtocolVersion
        )
        $script:OrchestrationRequestCalls++
        if ($script:OrchestrationRequestCalls -eq 1) {
            if ($script:OrchestrationMode -eq 'initialize_failure') {
                Throw-ContractOrchestrationErrorRecord -Name 'initialize_failure' -Kind Http
            }
            $responseHeaders = if ($script:OrchestrationMode -eq 'session_failure') {
                @{}
            } else {
                @{ 'Mcp-Session-Id' = 'orchestration-session' }
            }
            return [pscustomobject]@{
                Headers = $responseHeaders
                Content = '{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{},"serverInfo":{"name":"Stub MCP Server","version":"1.0.0"}}}'
            }
        }
        if ($script:OrchestrationRequestCalls -eq 2) {
            if ($script:OrchestrationMode -eq 'notification_failure') {
                Throw-ContractOrchestrationErrorRecord -Name 'notification_failure' -Kind Http
            }
            return [pscustomobject]@{ Headers = @{}; Content = '' }
        }
        if ($script:OrchestrationRequestCalls -eq 3) {
            if ($script:OrchestrationMode -eq 'tools_request_failure') {
                Throw-ContractOrchestrationErrorRecord -Name 'tools_request_failure' -Kind Http
            }
            return [pscustomobject]@{
                Headers = @{}
                Content = '{"jsonrpc":"2.0","id":2,"result":{"tools":[{"name":"list_toolsets","inputSchema":{"type":"object"}},{"name":"describe_toolset","inputSchema":{"type":"object"}},{"name":"call_tool","inputSchema":{"type":"object"}}]}}'
            }
        }
        throw "UNEXPECTED_MCP_REQUEST_$($script:OrchestrationRequestCalls)"
    }
    function Get-NegotiatedMcpProtocolVersion {
        param(
            [string]$Content,
            [object]$ExpectedResponseId,
            [string[]]$SupportedProtocolVersions
        )
        if ($script:OrchestrationMode -eq 'initialize_validation_failure') {
            Throw-ContractOrchestrationErrorRecord -Name 'initialize_validation_failure' -Kind Validation
        }
        return '2025-11-25'
    }
    function Get-ValidatedMcpToolNames {
        param(
            [string]$Content,
            [object]$ExpectedResponseId,
            [string[]]$RequiredToolNames
        )
        if ($script:OrchestrationMode -eq 'tools_validation_failure') {
            Throw-ContractOrchestrationErrorRecord -Name 'tools_validation_failure' -Kind Validation
        }
        return @($RequiredToolNames)
    }
    function Close-ReplacementEditorWithoutForce(
        $EditorProcess,
        [DateTime]$Deadline
    ) {
        $script:CleanupCloseCalls++
        if (-not $script:CleanupLeavesProcessAlive) {
            $EditorProcess.HasExited = $true
        }
        return $true
    }

    $orchestrationScenarios = @(
        @{ Name = 'same_pid_non_loopback'; Deadline = 'Expired'; ExpectedPattern = '(?i)(non-loopback|loopback|local address)' }
        @{ Name = 'foreign_listener'; Deadline = 'Expired'; ExpectedPattern = '(?i)(foreign|rebound|different process|52000)' }
        @{ Name = 'provider_failure'; Deadline = 'Expired'; ExpectedPrimary = 'PRIMARY_provider_failure'; PrimaryKind = 'Provider' }
        @{ Name = 'readiness_failure'; Deadline = 'Expired'; ExpectedPattern = '(?i)(ready|readiness|did not own|deadline|loopback)' }
        @{ Name = 'initialize_failure'; Deadline = 'Future'; ExpectedPrimary = 'PRIMARY_initialize_failure'; PrimaryKind = 'Http' }
        @{ Name = 'initialize_validation_failure'; Deadline = 'Future'; ExpectedPrimary = 'PRIMARY_initialize_validation_failure'; PrimaryKind = 'Validation' }
        @{ Name = 'session_failure'; Deadline = 'Future'; ExpectedPattern = '(?i)session' }
        @{ Name = 'notification_failure'; Deadline = 'Future'; ExpectedPrimary = 'PRIMARY_notification_failure'; PrimaryKind = 'Http' }
        @{ Name = 'tools_request_failure'; Deadline = 'Future'; ExpectedPrimary = 'PRIMARY_tools_request_failure'; PrimaryKind = 'Http' }
        @{ Name = 'tools_validation_failure'; Deadline = 'Future'; ExpectedPrimary = 'PRIMARY_tools_validation_failure'; PrimaryKind = 'Validation' }
    )
    foreach ($scenario in $orchestrationScenarios) {
        $script:OrchestrationMode = $scenario.Name
        $script:OrchestrationRequestCalls = 0
        $script:OrchestrationListenerSnapshots = 0
        $script:OrchestrationSleepCalls = 0
        $script:CleanupCloseCalls = 0
        $script:CleanupLeavesProcessAlive = $false
        $fakeEditorProcess = [pscustomobject]@{
            Id = 43001
            HasExited = $false
            ExitCode = 0
            RefreshCalls = 0
            DirectCloseCalls = 0
        }
        $fakeEditorProcess | Add-Member -MemberType ScriptMethod -Name Refresh -Value {
            $this.RefreshCalls++
        }
        $fakeEditorProcess | Add-Member -MemberType ScriptMethod -Name CloseMainWindow -Value {
            $this.DirectCloseCalls++
            return $true
        }
        $scenarioDeadline = if ($scenario.Deadline -eq 'Expired') {
            [DateTime]::UtcNow.AddMilliseconds(-1)
        } else {
            [DateTime]::UtcNow.AddMinutes(5)
        }

        $orchestrationThrew = $false
        $orchestrationErrorRecord = $null
        try {
            [void](Invoke-ReplacementEditorMcpOrchestration `
                -EditorProcess $fakeEditorProcess `
                -McpPort 8000 `
                -McpEndpoint 'http://127.0.0.1:8000/mcp' `
                -Deadline $scenarioDeadline `
                -ProtocolVersion '2025-11-25' `
                -RequiredToolNames @('list_toolsets', 'describe_toolset', 'call_tool'))
        } catch {
            $orchestrationThrew = $true
            $orchestrationErrorRecord = $_
        }
        if (-not $orchestrationThrew) {
            $failures += "post-launch cleanup $($scenario.Name): scenario must throw"
        } elseif ($scenario.ContainsKey('PrimaryKind')) {
            $expectedErrorId = "McpRestart.Primary.$($scenario.Name)"
            $expectedCategory = switch ($scenario.PrimaryKind) {
                'Provider' { [System.Management.Automation.ErrorCategory]::ResourceUnavailable }
                'Http' { [System.Management.Automation.ErrorCategory]::ConnectionError }
                'Validation' { [System.Management.Automation.ErrorCategory]::InvalidData }
            }
            $expectedExceptionType = switch ($scenario.PrimaryKind) {
                'Provider' { [System.IO.IOException] }
                'Http' { [System.Net.WebException] }
                'Validation' { [System.FormatException] }
            }
            if ($orchestrationErrorRecord.Exception.Message -cne $scenario.ExpectedPrimary) {
                $failures += "post-launch cleanup $($scenario.Name): primary message expected '$($scenario.ExpectedPrimary)', got '$($orchestrationErrorRecord.Exception.Message)'"
            }
            if ($orchestrationErrorRecord.FullyQualifiedErrorId -cne $expectedErrorId) {
                $failures += "post-launch cleanup $($scenario.Name): FullyQualifiedErrorId expected '$expectedErrorId', got '$($orchestrationErrorRecord.FullyQualifiedErrorId)'"
            }
            if ($orchestrationErrorRecord.CategoryInfo.Category -ne $expectedCategory) {
                $failures += "post-launch cleanup $($scenario.Name): ErrorCategory expected '$expectedCategory', got '$($orchestrationErrorRecord.CategoryInfo.Category)'"
            }
            if ($orchestrationErrorRecord.Exception.GetType() -ne $expectedExceptionType) {
                $failures += "post-launch cleanup $($scenario.Name): exception type expected '$($expectedExceptionType.FullName)', got '$($orchestrationErrorRecord.Exception.GetType().FullName)'"
            }
        } elseif ($scenario.ContainsKey('ExpectedPattern') -and
            $orchestrationErrorRecord.Exception.Message -notmatch $scenario.ExpectedPattern) {
            $failures += "post-launch cleanup $($scenario.Name): primary error did not identify scenario, got '$($orchestrationErrorRecord.Exception.Message)'"
        }
        if ($script:CleanupCloseCalls -ne 1) {
            $failures += "post-launch cleanup $($scenario.Name): clean close expected exactly 1 call, got $($script:CleanupCloseCalls)"
        }
        if (-not $fakeEditorProcess.HasExited) {
            $failures += "post-launch cleanup $($scenario.Name): process exit was not verified after clean close"
        }
        if ($fakeEditorProcess.DirectCloseCalls -ne 0) {
            $failures += "post-launch cleanup $($scenario.Name): orchestration bypassed clean-close helper $($fakeEditorProcess.DirectCloseCalls) time(s)"
        }
    }

    $script:OrchestrationMode = 'listener_rebound_after_handshake'
    $script:OrchestrationRequestCalls = 0
    $script:OrchestrationListenerSnapshots = 0
    $script:OrchestrationSleepCalls = 0
    $script:CleanupCloseCalls = 0
    $script:CleanupLeavesProcessAlive = $false
    $reboundEditorProcess = [pscustomobject]@{
        Id = 43001
        HasExited = $false
        ExitCode = 0
        RefreshCalls = 0
        DirectCloseCalls = 0
    }
    $reboundEditorProcess | Add-Member -MemberType ScriptMethod -Name Refresh -Value {
        $this.RefreshCalls++
    }
    $reboundEditorProcess | Add-Member -MemberType ScriptMethod -Name CloseMainWindow -Value {
        $this.DirectCloseCalls++
        return $true
    }
    $reboundErrorRecord = $null
    try {
        [void](Invoke-ReplacementEditorMcpOrchestration `
            -EditorProcess $reboundEditorProcess `
            -McpPort 8000 `
            -McpEndpoint 'http://127.0.0.1:8000/mcp' `
            -Deadline ([DateTime]::UtcNow.AddMinutes(5)) `
            -ProtocolVersion '2025-11-25' `
            -RequiredToolNames @('list_toolsets', 'describe_toolset', 'call_tool'))
    } catch {
        $reboundErrorRecord = $_
    }
    if ($null -eq $reboundErrorRecord) {
        $failures += 'post-launch cleanup listener_rebound_after_handshake: post-handshake foreign listener PID 52000 must be rejected'
    } else {
        if ($reboundErrorRecord.Exception.Message -notmatch
            '(?i)((foreign|rebound|ownership).{0,80}52000|52000.{0,80}(foreign|rebound|ownership))') {
            $failures += "post-launch cleanup listener_rebound_after_handshake: ownership error for foreign PID 52000 must remain primary, got '$($reboundErrorRecord.Exception.Message)'"
        }
        if ($script:OrchestrationRequestCalls -ne 3) {
            $failures += "post-launch cleanup listener_rebound_after_handshake: expected 3 successful MCP requests before rejection, got $($script:OrchestrationRequestCalls)"
        }
        if ($script:OrchestrationListenerSnapshots -lt 2) {
            $failures += "post-launch cleanup listener_rebound_after_handshake: expected at least 2 listener snapshots, got $($script:OrchestrationListenerSnapshots)"
        }
        if ($script:CleanupCloseCalls -ne 1) {
            $failures += "post-launch cleanup listener_rebound_after_handshake: clean close expected exactly 1 call, got $($script:CleanupCloseCalls)"
        }
        if (-not $reboundEditorProcess.HasExited) {
            $failures += 'post-launch cleanup listener_rebound_after_handshake: process exit was not verified after clean close'
        }
        if ($reboundEditorProcess.DirectCloseCalls -ne 0) {
            $failures += "post-launch cleanup listener_rebound_after_handshake: orchestration bypassed clean-close helper $($reboundEditorProcess.DirectCloseCalls) time(s)"
        }
    }

    $script:OrchestrationMode = 'cleanup_verification_failure'
    $script:OrchestrationRequestCalls = 0
    $script:OrchestrationSleepCalls = 0
    $script:CleanupCloseCalls = 0
    $script:CleanupLeavesProcessAlive = $true
    $unclosedEditorProcess = [pscustomobject]@{
        Id = 43001
        HasExited = $false
        ExitCode = 0
        RefreshCalls = 0
    }
    $unclosedEditorProcess | Add-Member -MemberType ScriptMethod -Name Refresh -Value {
        $this.RefreshCalls++
    }
    $cleanupVerificationErrorRecord = $null
    try {
        [void](Invoke-ReplacementEditorMcpOrchestration `
            -EditorProcess $unclosedEditorProcess `
            -McpPort 8000 `
            -McpEndpoint 'http://127.0.0.1:8000/mcp' `
            -Deadline ([DateTime]::UtcNow.AddMilliseconds(-1)) `
            -ProtocolVersion '2025-11-25' `
            -RequiredToolNames @('list_toolsets', 'describe_toolset', 'call_tool'))
    } catch {
        $cleanupVerificationErrorRecord = $_
    }
    if ($null -eq $cleanupVerificationErrorRecord) {
        $failures += 'post-launch cleanup exit verification: scenario must throw an ErrorRecord'
    } else {
        if ($cleanupVerificationErrorRecord.Exception.Message -cne 'PRIMARY_cleanup_verification_failure') {
            $failures += "post-launch cleanup exit verification: primary message must remain unchanged, got '$($cleanupVerificationErrorRecord.Exception.Message)'"
        }
        if ($cleanupVerificationErrorRecord.FullyQualifiedErrorId -cne 'McpRestart.Primary.cleanup_verification_failure') {
            $failures += "post-launch cleanup exit verification: FullyQualifiedErrorId expected 'McpRestart.Primary.cleanup_verification_failure', got '$($cleanupVerificationErrorRecord.FullyQualifiedErrorId)'"
        }
        if ($cleanupVerificationErrorRecord.CategoryInfo.Category -ne
            [System.Management.Automation.ErrorCategory]::ResourceUnavailable) {
            $failures += "post-launch cleanup exit verification: ErrorCategory expected 'ResourceUnavailable', got '$($cleanupVerificationErrorRecord.CategoryInfo.Category)'"
        }
        if ($cleanupVerificationErrorRecord.Exception.GetType() -ne [System.IO.IOException]) {
            $failures += "post-launch cleanup exit verification: exception type expected 'System.IO.IOException', got '$($cleanupVerificationErrorRecord.Exception.GetType().FullName)'"
        }
        $cleanupFailureData = $cleanupVerificationErrorRecord.Exception.Data['McpRestartCleanupFailure']
        if ($cleanupFailureData -isnot [string] -or
            [string]::IsNullOrWhiteSpace($cleanupFailureData)) {
            $failures += 'post-launch cleanup exit verification: Exception.Data["McpRestartCleanupFailure"] must contain secondary cleanup text'
        } elseif ($cleanupFailureData -notmatch '(?i)(cleanup|close|exit|alive)') {
            $failures += "post-launch cleanup exit verification: cleanup data did not describe unverified cleanup, got '$cleanupFailureData'"
        }
    }
    if ($script:CleanupCloseCalls -ne 1) {
        $failures += "post-launch cleanup exit verification: clean close expected exactly 1 call, got $($script:CleanupCloseCalls)"
    }
}

if ($failures.Count -gt 0) {
    Write-Output 'FAIL'
    foreach ($f in $failures) { Write-Output $f }
    exit 5
}
Write-Output 'PASS'
PS_EOF

set +e
exact_match_output="$(
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "${exact_match_tmp_ps}" \
        "${guard_script}" "${project_root}/HorizonRPGDemo.uproject" 2>&1
)"
exact_match_status=$?
set -e

[[ ${exact_match_status} -eq 0 ]] || \
    fail "exact-match helper invocation failed (status=${exact_match_status}): ${exact_match_output}"
[[ "${exact_match_output}" == *"PASS"* ]] || \
    fail "exact-match regression check did not pass: ${exact_match_output}"
[[ "${exact_match_output}" != *"FAIL"* ]] || \
    fail "exact-match regression check reported failures: ${exact_match_output}"

unstaged_asset_diff="$(GIT_MASTER=1 git -C "${project_root}" diff --name-only -- '*.uasset' '*.umap')"
[[ -z "${unstaged_asset_diff}" ]] || \
    fail "guard contract changed unstaged binary assets: ${unstaged_asset_diff}"

staged_asset_diff="$(GIT_MASTER=1 git -C "${project_root}" diff --cached --name-only -- '*.uasset' '*.umap')"
[[ -z "${staged_asset_diff}" ]] || \
    fail "guard contract changed staged binary assets: ${staged_asset_diff}"

untracked_asset_diff="$(GIT_MASTER=1 git -C "${project_root}" ls-files --others --exclude-standard -- '*.uasset' '*.umap')"
[[ -z "${untracked_asset_diff}" ]] || \
    fail "guard contract created untracked binary assets: ${untracked_asset_diff}"

echo "PASS: mcp-restart-contract-test"
