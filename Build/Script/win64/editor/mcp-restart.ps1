<#
.SYNOPSIS
Validates or executes the supported UE 5.9 Editor restart and MCP reconnect workflow.

.DESCRIPTION
HorizonRPGDemo does not support in-process package reload during Blueprint migration.
Supplying PackagePath is always rejected before mutation. Use Restart with a UE 5.9
EngineRoot to close only the Editor running this exact project, relaunch it without
Live Coding, and prove MCP initialize plus tools/list on the project-owned listener.

.EXAMPLE
./mcp-restart.ps1 -ProjectPath ../../../../HorizonRPGDemo.uproject

.EXAMPLE
./mcp-restart.ps1 -Restart -EngineRoot $env:UNREAL_ENGINE_ROOT
#>
[CmdletBinding()]
param(
    [string]$ProjectPath,
    [string[]]$PackagePath = @(),
    [switch]$Restart,
    [string]$EngineRoot = $env:UNREAL_ENGINE_ROOT,
    [string]$UserDir,
    [ValidateRange(10, 900)]
    [int]$TimeoutSeconds = 180
)

$ErrorActionPreference = "Stop"
$ExpectedEngineAssociation = "5.9"
$ProtocolVersion = "2025-11-25"

function Get-NormalizedPath {
    param([Parameter(Mandatory = $true)][string]$Path)

    return [System.IO.Path]::GetFullPath($Path).TrimEnd('\', '/').Replace('\', '/').ToLowerInvariant()
}

function Get-ProjectMcpAutoStartSettings {
    param([Parameter(Mandatory = $true)][string]$SettingsText)

    $settingsSection = '/Script/ModelContextProtocol.ModelContextProtocolSettings'
    if ($SettingsText -match '(?m)^\[/Script/ModelContextProtocolEngine\.ModelContextProtocolSettings\][ \t]*\r?$') {
        throw "Obsolete MCP settings section; UE 5.9 requires [$settingsSection]."
    }
    $sectionMatches = [regex]::Matches($SettingsText,
        '(?ms)^\[' + [regex]::Escape($settingsSection) + '\][ \t]*\r?\n(?<Settings>.*?)(?=^\[|\z)')
    if ($sectionMatches.Count -ne 1) {
        throw "Expected exactly one UE 5.9 MCP settings section [$settingsSection]."
    }
    $section = $sectionMatches[0].Groups['Settings'].Value
    $portMatches = [regex]::Matches($section, '(?m)^ServerPortNumber=([^\r\n]*)')
    $pathMatches = [regex]::Matches($section, '(?m)^ServerUrlPath=([^\r\n]*)')
    $autoStartMatches = [regex]::Matches($section, '(?m)^bAutoStartServer=([^\r\n]*)')
    $port = 0
    if ($portMatches.Count -ne 1 -or $pathMatches.Count -ne 1 -or $autoStartMatches.Count -ne 1 -or
        -not [int]::TryParse($portMatches[0].Groups[1].Value.Trim(), [ref]$port) -or
        $port -lt 1 -or $port -gt 65535 -or
        $pathMatches[0].Groups[1].Value.Trim() -notmatch '^/\S*$' -or
        $autoStartMatches[0].Groups[1].Value.Trim() -ne 'True') {
        throw "Project MCP auto-start settings are incomplete in [$settingsSection]."
    }
    return [pscustomobject]@{
        Port = $port
        Path = $pathMatches[0].Groups[1].Value.Trim()
    }
}

function Test-WindowsFullyQualifiedPath {
    param([Parameter(Mandatory = $true)][string]$Path)

    if ([string]::IsNullOrWhiteSpace($Path)) {
        return $false
    }
    if ($Path -match '^[A-Za-z]:[\\/]') {
        return $true
    }
    return $Path -match '^(?:\\\\|//)[^\\/]+[\\/][^\\/]+(?:[\\/].*)?$'
}

function ConvertFrom-WindowsCommandLine {
    param([Parameter(Mandatory = $true)][string]$CommandLine)

    if ([string]::IsNullOrWhiteSpace($CommandLine)) {
        return
    }

    $argvPointer = [IntPtr]::Zero
    try {
        if (-not ('McpRestartNativeCommandLine' -as [type])) {
            Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class McpRestartNativeCommandLine
{
    [DllImport("shell32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CommandLineToArgvW(string commandLine, out int argumentCount);

    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr LocalFree(IntPtr memory);
}
'@
        }

        $sentinel = '__MCP_RESTART_COMMAND_LINE_END_6E6A9B3D__'
        $argumentCount = 0
        $argvPointer = [McpRestartNativeCommandLine]::CommandLineToArgvW(
            $CommandLine + ' "' + $sentinel + '"',
            [ref]$argumentCount
        )
        if ($argvPointer -eq [IntPtr]::Zero -or $argumentCount -lt 2) {
            return
        }

        $arguments = @()
        for ($index = 0; $index -lt $argumentCount; $index++) {
            $argumentPointer = [System.Runtime.InteropServices.Marshal]::ReadIntPtr(
                $argvPointer,
                $index * [IntPtr]::Size
            )
            if ($argumentPointer -eq [IntPtr]::Zero) {
                return
            }

            $argument = [System.Runtime.InteropServices.Marshal]::PtrToStringUni($argumentPointer)
            if ($null -eq $argument) {
                return
            }
            $arguments += $argument
        }

        if ($arguments[-1] -cne $sentinel) {
            return
        }
        return $arguments[0..($arguments.Count - 2)]
    } catch {
        return
    } finally {
        if ($argvPointer -ne [IntPtr]::Zero) {
            [void][McpRestartNativeCommandLine]::LocalFree($argvPointer)
        }
    }
}

function Test-ProjectPathInCommandLine {
    param(
        [Parameter(Mandatory = $true)][string]$CommandLine,
        [Parameter(Mandatory = $true)][string]$NormalizedProjectPath
    )

    if ([string]::IsNullOrWhiteSpace($CommandLine)) {
        return $false
    }

    try {
        if (-not (Test-WindowsFullyQualifiedPath -Path $NormalizedProjectPath)) {
            return $false
        }
        $expectedProjectPath = Get-NormalizedPath -Path $NormalizedProjectPath
    } catch {
        return $false
    }

    $arguments = @(ConvertFrom-WindowsCommandLine -CommandLine $CommandLine)
    if ($arguments.Count -eq 0) {
        return $false
    }

    $projectCandidates = New-Object System.Collections.Generic.List[string]
    for ($index = 0; $index -lt $arguments.Count; $index++) {
        $argument = [string]$arguments[$index]
        if ($argument -match '^(?i)[-/]project=(.*)$') {
            $projectCandidates.Add($matches[1])
            continue
        }

        if ($argument -match '^(?i)[-/]project$') {
            if ($index + 1 -ge $arguments.Count) {
                return $false
            }
            $index++
            $projectCandidates.Add([string]$arguments[$index])
            continue
        }

        if ($argument -match '^(?i)[-/]project') {
            return $false
        }
        if ($argument.StartsWith('-') -or $argument.StartsWith('/')) {
            continue
        }

        try {
            if ([System.IO.Path]::GetExtension($argument) -ieq '.uproject') {
                $projectCandidates.Add($argument)
            }
        } catch {
            return $false
        }
    }

    if ($projectCandidates.Count -eq 0) {
        return $false
    }

    foreach ($candidate in $projectCandidates) {
        if ([string]::IsNullOrWhiteSpace($candidate) -or
            -not (Test-WindowsFullyQualifiedPath -Path $candidate)) {
            return $false
        }

        try {
            $normalizedCandidate = Get-NormalizedPath -Path $candidate
        } catch {
            return $false
        }
        if (-not [string]::Equals(
            $normalizedCandidate,
            $expectedProjectPath,
            [System.StringComparison]::OrdinalIgnoreCase
        )) {
            return $false
        }
    }

    return $true
}

function Get-EditorLaunchArguments {
    param(
        [Parameter(Mandatory = $true)][string]$ProjectPath,
        [string]$UserDir
    )

    $arguments = @(
        ('"{0}"' -f $ProjectPath)
        '-NoSplash'
        '-LiveCoding=false'
    )
    if (-not [string]::IsNullOrWhiteSpace($UserDir)) {
        $arguments += '-userdir="{0}"' -f $UserDir
    }
    return $arguments
}

function Get-ProjectEditorProcesses {
    param([Parameter(Mandatory = $true)][string]$ResolvedProjectPath)

    $normalizedProjectPath = Get-NormalizedPath -Path $ResolvedProjectPath
    return @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" -ErrorAction Stop |
        Where-Object {
            return (Test-ProjectPathInCommandLine -CommandLine $_.CommandLine -NormalizedProjectPath $normalizedProjectPath)
        })
}

function Get-PortListeners {
    param([Parameter(Mandatory = $true)][int]$Port)

    return @(Get-NetTCPConnection -State Listen -ErrorAction Stop |
        Where-Object { $_.LocalPort -eq $Port })
}

function Get-McpRequestTimeoutSeconds {
    param(
        [Parameter(Mandatory = $true)][DateTime]$Now,
        [Parameter(Mandatory = $true)][DateTime]$Deadline
    )

    $remaining = $Deadline - $Now
    if ($remaining.TotalSeconds -le 0) {
        throw "MCP request deadline exhausted before HTTP invocation."
    }
    return [int][Math]::Ceiling($remaining.TotalSeconds)
}

function Test-McpJsonObject {
    param([AllowNull()][object]$Value)

    return ($null -ne $Value -and
        $Value.GetType() -eq [System.Management.Automation.PSCustomObject])
}

function Test-McpJsonNumber {
    param([AllowNull()][object]$Value)

    return ($Value -is [byte] -or
        $Value -is [sbyte] -or
        $Value -is [int16] -or
        $Value -is [uint16] -or
        $Value -is [int32] -or
        $Value -is [uint32] -or
        $Value -is [int64] -or
        $Value -is [uint64] -or
        $Value -is [single] -or
        $Value -is [double] -or
        $Value -is [decimal])
}

function Get-McpOptionalJsonObjectProperty {
    param(
        [Parameter(Mandatory = $true)][object]$Object,
        [Parameter(Mandatory = $true)][string]$PropertyName,
        [Parameter(Mandatory = $true)][string]$FieldPath
    )

    $property = $Object.PSObject.Properties[$PropertyName]
    if ($null -eq $property) {
        return $null
    }
    if (-not (Test-McpJsonObject -Value $property.Value)) {
        throw "$FieldPath must be a JSON object when present."
    }
    return $property.Value
}

function Assert-McpOptionalJsonBooleanProperty {
    param(
        [Parameter(Mandatory = $true)][object]$Object,
        [Parameter(Mandatory = $true)][string]$PropertyName,
        [Parameter(Mandatory = $true)][string]$FieldPath
    )

    $property = $Object.PSObject.Properties[$PropertyName]
    if ($null -ne $property -and $property.Value -isnot [bool]) {
        throw "$FieldPath must be a boolean when present."
    }
}

function Assert-McpJsonSchemaObjectRoot {
    param(
        [AllowNull()][object]$Schema,
        [Parameter(Mandatory = $true)][string]$FieldPath
    )

    if (-not (Test-McpJsonObject -Value $Schema)) {
        throw "$FieldPath must be a JSON object."
    }
    $typeProperty = $Schema.PSObject.Properties['type']
    if ($null -eq $typeProperty -or
        $typeProperty.Value -isnot [string] -or
        $typeProperty.Value -cne 'object') {
        throw "$FieldPath.type must be the string 'object'."
    }
}

function Get-NegotiatedMcpProtocolVersion {
    param(
        [Parameter(Mandatory = $true)][string]$Content,
        [Parameter(Mandatory = $true)][object]$ExpectedResponseId,
        [Parameter(Mandatory = $true)][string[]]$SupportedProtocolVersions
    )

    $payload = $Content | ConvertFrom-Json -ErrorAction Stop
    if (-not (Test-McpJsonObject -Value $payload)) {
        throw "MCP initialize response must be a JSON object."
    }

    $jsonRpcProperty = $payload.PSObject.Properties['jsonrpc']
    if ($null -eq $jsonRpcProperty -or
        $jsonRpcProperty.Value -isnot [string] -or
        $jsonRpcProperty.Value -cne '2.0') {
        throw "MCP initialize response is not JSON-RPC 2.0."
    }
    if ($null -ne $payload.PSObject.Properties['error']) {
        throw "MCP initialize returned a JSON-RPC error."
    }

    $idProperty = $payload.PSObject.Properties['id']
    if ($null -eq $idProperty -or
        -not (Test-McpJsonNumber -Value $idProperty.Value) -or
        -not (Test-McpJsonNumber -Value $ExpectedResponseId) -or
        [decimal]$idProperty.Value -ne [decimal]$ExpectedResponseId) {
        throw "MCP initialize response id did not match '$ExpectedResponseId'."
    }

    $resultProperty = $payload.PSObject.Properties['result']
    if ($null -eq $resultProperty -or
        -not (Test-McpJsonObject -Value $resultProperty.Value)) {
        throw "MCP initialize response result must be a JSON object."
    }
    $protocolVersionProperty = $resultProperty.Value.PSObject.Properties['protocolVersion']
    if ($null -eq $protocolVersionProperty -or
        $protocolVersionProperty.Value -isnot [string] -or
        [string]::IsNullOrWhiteSpace($protocolVersionProperty.Value)) {
        throw "MCP initialize result is missing protocolVersion."
    }
    $negotiatedProtocolVersion = [string]$protocolVersionProperty.Value
    if ($negotiatedProtocolVersion -notin $SupportedProtocolVersions) {
        throw "MCP initialize negotiated unsupported protocolVersion '$negotiatedProtocolVersion'."
    }

    $capabilitiesProperty = $resultProperty.Value.PSObject.Properties['capabilities']
    if ($null -eq $capabilitiesProperty -or
        -not (Test-McpJsonObject -Value $capabilitiesProperty.Value)) {
        throw "MCP initialize result capabilities must be a JSON object."
    }
    $capabilities = $capabilitiesProperty.Value
    $recognizedCapabilityObjects = @{}
    foreach ($capabilityName in @(
        'experimental',
        'logging',
        'completions',
        'prompts',
        'resources',
        'tools',
        'tasks'
    )) {
        $recognizedCapabilityObjects[$capabilityName] = Get-McpOptionalJsonObjectProperty `
            -Object $capabilities `
            -PropertyName $capabilityName `
            -FieldPath "MCP initialize result capabilities.$capabilityName"
    }

    $experimentalCapabilities = $recognizedCapabilityObjects['experimental']
    if ($null -ne $experimentalCapabilities) {
        foreach ($experimentalProperty in $experimentalCapabilities.PSObject.Properties) {
            if (-not (Test-McpJsonObject -Value $experimentalProperty.Value)) {
                throw "MCP initialize result capabilities.experimental.$($experimentalProperty.Name) must be a JSON object."
            }
        }
    }

    $promptCapabilities = $recognizedCapabilityObjects['prompts']
    if ($null -ne $promptCapabilities) {
        Assert-McpOptionalJsonBooleanProperty `
            -Object $promptCapabilities `
            -PropertyName 'listChanged' `
            -FieldPath 'MCP initialize result capabilities.prompts.listChanged'
    }
    $resourceCapabilities = $recognizedCapabilityObjects['resources']
    if ($null -ne $resourceCapabilities) {
        Assert-McpOptionalJsonBooleanProperty `
            -Object $resourceCapabilities `
            -PropertyName 'subscribe' `
            -FieldPath 'MCP initialize result capabilities.resources.subscribe'
        Assert-McpOptionalJsonBooleanProperty `
            -Object $resourceCapabilities `
            -PropertyName 'listChanged' `
            -FieldPath 'MCP initialize result capabilities.resources.listChanged'
    }
    $toolCapabilities = $recognizedCapabilityObjects['tools']
    if ($null -ne $toolCapabilities) {
        Assert-McpOptionalJsonBooleanProperty `
            -Object $toolCapabilities `
            -PropertyName 'listChanged' `
            -FieldPath 'MCP initialize result capabilities.tools.listChanged'
    }

    $taskCapabilities = $recognizedCapabilityObjects['tasks']
    if ($null -ne $taskCapabilities) {
        [void](Get-McpOptionalJsonObjectProperty `
            -Object $taskCapabilities `
            -PropertyName 'list' `
            -FieldPath 'MCP initialize result capabilities.tasks.list')
        [void](Get-McpOptionalJsonObjectProperty `
            -Object $taskCapabilities `
            -PropertyName 'cancel' `
            -FieldPath 'MCP initialize result capabilities.tasks.cancel')
        $taskRequests = Get-McpOptionalJsonObjectProperty `
            -Object $taskCapabilities `
            -PropertyName 'requests' `
            -FieldPath 'MCP initialize result capabilities.tasks.requests'
        if ($null -ne $taskRequests) {
            $taskRequestTools = Get-McpOptionalJsonObjectProperty `
                -Object $taskRequests `
                -PropertyName 'tools' `
                -FieldPath 'MCP initialize result capabilities.tasks.requests.tools'
            if ($null -ne $taskRequestTools) {
                [void](Get-McpOptionalJsonObjectProperty `
                    -Object $taskRequestTools `
                    -PropertyName 'call' `
                    -FieldPath 'MCP initialize result capabilities.tasks.requests.tools.call')
            }
        }
    }

    $serverInfoProperty = $resultProperty.Value.PSObject.Properties['serverInfo']
    if ($null -eq $serverInfoProperty -or
        -not (Test-McpJsonObject -Value $serverInfoProperty.Value)) {
        throw "MCP initialize result serverInfo must be a JSON object."
    }
    $serverNameProperty = $serverInfoProperty.Value.PSObject.Properties['name']
    if ($null -eq $serverNameProperty -or
        $serverNameProperty.Value -isnot [string]) {
        throw "MCP initialize result serverInfo.name must be a string."
    }
    $serverVersionProperty = $serverInfoProperty.Value.PSObject.Properties['version']
    if ($null -eq $serverVersionProperty -or
        $serverVersionProperty.Value -isnot [string]) {
        throw "MCP initialize result serverInfo.version must be a string."
    }
    return $negotiatedProtocolVersion
}

function Get-ValidatedMcpToolNames {
    param(
        [Parameter(Mandatory = $true)][string]$Content,
        [Parameter(Mandatory = $true)][object]$ExpectedResponseId,
        [Parameter(Mandatory = $true)][string[]]$RequiredToolNames
    )

    $payload = $Content | ConvertFrom-Json -ErrorAction Stop
    if (-not (Test-McpJsonObject -Value $payload)) {
        throw "MCP tools/list response must be a JSON object."
    }

    $jsonRpcProperty = $payload.PSObject.Properties['jsonrpc']
    if ($null -eq $jsonRpcProperty -or
        $jsonRpcProperty.Value -isnot [string] -or
        $jsonRpcProperty.Value -cne '2.0') {
        throw "MCP tools/list response is not JSON-RPC 2.0."
    }
    if ($null -ne $payload.PSObject.Properties['error']) {
        throw "MCP tools/list returned a JSON-RPC error."
    }

    $idProperty = $payload.PSObject.Properties['id']
    if ($null -eq $idProperty -or
        -not (Test-McpJsonNumber -Value $idProperty.Value) -or
        -not (Test-McpJsonNumber -Value $ExpectedResponseId) -or
        [decimal]$idProperty.Value -ne [decimal]$ExpectedResponseId) {
        throw "MCP tools/list response id did not match '$ExpectedResponseId'."
    }

    $resultProperty = $payload.PSObject.Properties['result']
    if ($null -eq $resultProperty -or
        -not (Test-McpJsonObject -Value $resultProperty.Value)) {
        throw "MCP tools/list result must be a JSON object."
    }
    $nextCursorProperty = $resultProperty.Value.PSObject.Properties['nextCursor']
    if ($null -ne $nextCursorProperty -and
        $nextCursorProperty.Value -isnot [string]) {
        throw "MCP tools/list result.nextCursor must be a string when present."
    }
    $toolsProperty = $resultProperty.Value.PSObject.Properties['tools']
    if ($null -eq $toolsProperty -or $toolsProperty.Value -isnot [System.Array]) {
        throw "MCP tools/list result.tools must be an array."
    }

    $toolNames = New-Object System.Collections.Generic.List[string]
    foreach ($tool in $toolsProperty.Value) {
        if (-not (Test-McpJsonObject -Value $tool)) {
            throw "MCP tools/list entries must be JSON objects."
        }

        $nameProperty = $tool.PSObject.Properties['name']
        if ($null -eq $nameProperty -or
            $nameProperty.Value -isnot [string] -or
            [string]::IsNullOrWhiteSpace($nameProperty.Value)) {
            throw "MCP tools/list entry name must be a nonempty string."
        }
        $toolName = [string]$nameProperty.Value
        if (@($toolNames | Where-Object { $_ -ceq $toolName }).Count -gt 0) {
            throw "MCP tools/list contains duplicate tool name '$toolName'."
        }

        $inputSchemaProperty = $tool.PSObject.Properties['inputSchema']
        if ($null -eq $inputSchemaProperty) {
            throw "MCP tool '$toolName' inputSchema is required."
        }
        Assert-McpJsonSchemaObjectRoot `
            -Schema $inputSchemaProperty.Value `
            -FieldPath "MCP tool '$toolName' inputSchema"
        $outputSchemaProperty = $tool.PSObject.Properties['outputSchema']
        if ($null -ne $outputSchemaProperty) {
            Assert-McpJsonSchemaObjectRoot `
                -Schema $outputSchemaProperty.Value `
                -FieldPath "MCP tool '$toolName' outputSchema"
        }
        $toolNames.Add($toolName)
    }

    foreach ($requiredToolName in $RequiredToolNames) {
        if (@($toolNames | Where-Object { $_ -ceq $requiredToolName }).Count -ne 1) {
            throw "MCP tools/list is missing exact-case required tool '$requiredToolName'."
        }
    }
    return $toolNames.ToArray()
}

function Invoke-McpRequest {
    param(
        [Parameter(Mandatory = $true)][string]$Uri,
        [Parameter(Mandatory = $true)][string]$Body,
        [Parameter(Mandatory = $true)][DateTime]$Deadline,
        [string]$SessionId,
        [string]$ProtocolVersion
    )

    $timeoutSec = Get-McpRequestTimeoutSeconds -Now ([DateTime]::UtcNow) -Deadline $Deadline

    $headers = @{ Accept = "application/json, text/event-stream" }
    if (-not [string]::IsNullOrWhiteSpace($SessionId)) {
        $headers["Mcp-Session-Id"] = $SessionId
    }
    if (-not [string]::IsNullOrWhiteSpace($ProtocolVersion)) {
        $headers["MCP-Protocol-Version"] = $ProtocolVersion
    }

    return Invoke-WebRequest -UseBasicParsing -Method Post -Uri $Uri -Headers $headers `
        -ContentType "application/json" -Body $Body -TimeoutSec $timeoutSec
}

function Start-ReplacementEditorBeforeDeadline {
    param(
        [Parameter(Mandatory = $true)][string]$EditorPath,
        [Parameter(Mandatory = $true)][string]$ProjectRoot,
        [Parameter(Mandatory = $true)][object[]]$EditorArguments,
        [string]$UserDir,
        [Parameter(Mandatory = $true)][DateTime]$Deadline,
        [scriptblock]$UtcNowProvider = { return [DateTime]::UtcNow }
    )

    $beforeUserDir = [DateTime](& $UtcNowProvider)
    if ($beforeUserDir -ge $Deadline) {
        throw "Restart deadline exhausted before optional user directory creation."
    }
    if (-not [string]::IsNullOrWhiteSpace($UserDir)) {
        [void](New-Item -ItemType Directory -Path $UserDir -Force)
    }

    $beforeLaunch = [DateTime](& $UtcNowProvider)
    if ($beforeLaunch -ge $Deadline) {
        throw "Restart deadline exhausted immediately before Editor launch."
    }
    return Start-Process -FilePath $EditorPath -WorkingDirectory $ProjectRoot -PassThru `
        -ArgumentList $EditorArguments
}

function Close-ReplacementEditorWithoutForce(
    [Parameter(Mandatory = $true)]$EditorProcess,
    [Parameter(Mandatory = $true)][DateTime]$Deadline
) {
    if ($EditorProcess.HasExited) {
        return $true
    }

    while ([DateTime]::UtcNow -lt $Deadline) {
        [void]$EditorProcess.CloseMainWindow()
        $EditorProcess.Refresh()
        if ($EditorProcess.HasExited) {
            return $true
        }

        $remainingMilliseconds = ($Deadline - [DateTime]::UtcNow).TotalMilliseconds
        if ($remainingMilliseconds -le 0) {
            break
        }
        $sleepMilliseconds = [int][Math]::Min(2000.0, [Math]::Ceiling($remainingMilliseconds))
        Start-Sleep -Milliseconds $sleepMilliseconds
        $EditorProcess.Refresh()
        if ($EditorProcess.HasExited) {
            return $true
        }
    }

    $EditorProcess.Refresh()
    if ($EditorProcess.HasExited) {
        return $true
    }
    throw "Replacement Editor PID $($EditorProcess.Id) remained alive; no force kill was used or allowed."
}

function Invoke-ReplacementEditorMcpOrchestration {
    param(
        [Parameter(Mandatory = $true)]$EditorProcess,
        [Parameter(Mandatory = $true)][int]$McpPort,
        [Parameter(Mandatory = $true)][string]$McpEndpoint,
        [Parameter(Mandatory = $true)][DateTime]$Deadline,
        [Parameter(Mandatory = $true)][string]$ProtocolVersion,
        [Parameter(Mandatory = $true)][string[]]$RequiredToolNames
    )

    try {
        while ($true) {
            if ($EditorProcess.HasExited) {
                throw "UE 5.9 Editor exited with code $($EditorProcess.ExitCode) before MCP became ready."
            }

            $currentListeners = @(Get-PortListeners -Port $McpPort)
            $foreignListeners = @($currentListeners |
                Where-Object { $_.OwningProcess -ne $EditorProcess.Id })
            if ($foreignListeners.Count -gt 0) {
                throw "MCP port $McpPort has foreign listener PID $($foreignListeners[0].OwningProcess)."
            }

            $ownedListeners = @($currentListeners |
                Where-Object { $_.OwningProcess -eq $EditorProcess.Id })
            $nonLoopbackListeners = @($ownedListeners |
                Where-Object { $_.LocalAddress -notin @('127.0.0.1', '::1') })
            if ($nonLoopbackListeners.Count -gt 0) {
                throw "Editor PID $($EditorProcess.Id) owns MCP port $McpPort on non-loopback local address '$($nonLoopbackListeners[0].LocalAddress)'."
            }
            if ($ownedListeners.Count -eq 1) {
                break
            }
            if ($ownedListeners.Count -gt 1) {
                throw "Editor PID $($EditorProcess.Id) owns multiple MCP listeners on port $McpPort; exactly one is required."
            }
            if ([DateTime]::UtcNow -ge $Deadline) {
                throw "Editor PID $($EditorProcess.Id) did not own exactly one loopback MCP listener on port $McpPort before the readiness deadline."
            }
            Start-Sleep -Milliseconds 500
        }

        $initializeBody = @{
            jsonrpc = '2.0'
            id = 1
            method = 'initialize'
            params = @{
                protocolVersion = $ProtocolVersion
                capabilities = @{}
                clientInfo = @{ name = 'HorizonRPGDemo-mcp-restart'; version = '1' }
            }
        } | ConvertTo-Json -Depth 6 -Compress
        $initializeResponse = Invoke-McpRequest `
            -Uri $McpEndpoint -Body $initializeBody -Deadline $Deadline
        $negotiatedProtocolVersion = Get-NegotiatedMcpProtocolVersion `
            -Content ([string]$initializeResponse.Content) `
            -ExpectedResponseId 1 `
            -SupportedProtocolVersions @($ProtocolVersion)

        $sessionId = [string]$initializeResponse.Headers['Mcp-Session-Id']
        if ([string]::IsNullOrWhiteSpace($sessionId)) {
            throw "MCP initialize did not return Mcp-Session-Id."
        }

        $initializedBody = @{ jsonrpc = '2.0'; method = 'notifications/initialized' } |
            ConvertTo-Json -Compress
        [void](Invoke-McpRequest `
            -Uri $McpEndpoint `
            -Body $initializedBody `
            -Deadline $Deadline `
            -SessionId $sessionId `
            -ProtocolVersion $negotiatedProtocolVersion)

        $toolsBody = @{ jsonrpc = '2.0'; id = 2; method = 'tools/list' } |
            ConvertTo-Json -Compress
        $toolsResponse = Invoke-McpRequest `
            -Uri $McpEndpoint `
            -Body $toolsBody `
            -Deadline $Deadline `
            -SessionId $sessionId `
            -ProtocolVersion $negotiatedProtocolVersion
        $validatedToolNames = @(Get-ValidatedMcpToolNames `
            -Content ([string]$toolsResponse.Content) `
            -ExpectedResponseId 2 `
            -RequiredToolNames $RequiredToolNames)

        $EditorProcess.Refresh()
        if ($EditorProcess.HasExited) {
            throw "Editor PID $($EditorProcess.Id) exited after MCP handshake before final listener validation."
        }

        $finalListeners = @(Get-PortListeners -Port $McpPort)
        if ($finalListeners.Count -ne 1) {
            throw "MCP listener count changed after MCP handshake: expected exactly 1 listener on port $McpPort, observed $($finalListeners.Count)."
        }
        $finalListener = $finalListeners[0]
        if ($finalListener.OwningProcess -ne $EditorProcess.Id) {
            throw "MCP listener ownership changed after MCP handshake: expected Editor PID $($EditorProcess.Id), observed PID $($finalListener.OwningProcess)."
        }
        if ($finalListener.LocalAddress -notin @('127.0.0.1', '::1')) {
            throw "MCP listener address changed after MCP handshake: observed non-loopback address '$($finalListener.LocalAddress)'."
        }

        $EditorProcess.Refresh()
        if ($EditorProcess.HasExited) {
            throw "Editor PID $($EditorProcess.Id) exited during final post-handshake listener validation."
        }
        return $validatedToolNames
    } catch {
        $primaryErrorRecord = $_
        $cleanupFailure = ''
        $cleanupDeadline = [DateTime]::UtcNow.AddSeconds(30)
        try {
            [void](Close-ReplacementEditorWithoutForce `
                -EditorProcess $EditorProcess `
                -Deadline $cleanupDeadline)
            $EditorProcess.Refresh()
            if (-not $EditorProcess.HasExited) {
                throw "Replacement Editor PID $($EditorProcess.Id) is still alive after clean-close cleanup."
            }
        } catch {
            $cleanupFailure = $_.Exception.Message
        }

        if (-not [string]::IsNullOrWhiteSpace($cleanupFailure)) {
            $primaryErrorRecord.Exception.Data['McpRestartCleanupFailure'] = $cleanupFailure
        }
        throw $primaryErrorRecord
    }
}

if ($PackagePath.Count -gt 0) {
    [Console]::Error.WriteLine(
        "UNSAFE_BLUEPRINT_PACKAGE_RELOAD_REJECTED: reload_packages is unsupported for migration; use -Restart."
    )
    exit 2
}

if ([string]::IsNullOrWhiteSpace($ProjectPath)) {
    $ProjectPath = Join-Path $PSScriptRoot "..\..\..\..\HorizonRPGDemo.uproject"
}
$ProjectPath = (Resolve-Path -LiteralPath $ProjectPath).Path
$ProjectRoot = Split-Path -Parent $ProjectPath

$projectDescriptor = Get-Content -LiteralPath $ProjectPath -Raw | ConvertFrom-Json
if ($projectDescriptor.EngineAssociation -ne $ExpectedEngineAssociation) {
    throw "Expected EngineAssociation=$ExpectedEngineAssociation, got '$($projectDescriptor.EngineAssociation)'."
}

$mcpSettingsPath = Join-Path $ProjectRoot "Config\DefaultEditorPerProjectUserSettings.ini"
$engineSettingsPath = Join-Path $ProjectRoot "Config\DefaultEngine.ini"
$mcpSettings = Get-Content -LiteralPath $mcpSettingsPath -Raw
$engineSettings = Get-Content -LiteralPath $engineSettingsPath -Raw

$projectMcpSettings = Get-ProjectMcpAutoStartSettings -SettingsText $mcpSettings
$McpPort = $projectMcpSettings.Port
$McpPath = $projectMcpSettings.Path
if ($engineSettings -notmatch [regex]::Escape("+ListenerOverrides=(Port=$McpPort,BindAddress=localhost)")) {
    throw "MCP listener $McpPort is not explicitly bound to localhost."
}

$McpEndpoint = "http://127.0.0.1:$McpPort$McpPath"
if (-not $Restart) {
    Write-Output "SAFE_RELOAD_CONTRACT EngineAssociation=$ExpectedEngineAssociation McpEndpoint=$McpEndpoint Policy=RestartOnly"
    exit 0
}

if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    throw "EngineRoot or UNREAL_ENGINE_ROOT is required for -Restart."
}
$EngineRoot = (Resolve-Path -LiteralPath $EngineRoot).Path
$buildVersionPath = Join-Path $EngineRoot "Engine\Build\Build.version"
$editorPath = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor.exe"
$buildVersion = Get-Content -LiteralPath $buildVersionPath -Raw | ConvertFrom-Json
if ($buildVersion.MajorVersion -ne 5 -or $buildVersion.MinorVersion -ne 9) {
    throw "Only UE 5.9 is supported; EngineRoot reports $($buildVersion.MajorVersion).$($buildVersion.MinorVersion)."
}
if (-not (Test-Path -LiteralPath $editorPath -PathType Leaf)) {
    throw "UE 5.9 Editor executable not found: $editorPath"
}

$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
$projectProcesses = @(Get-ProjectEditorProcesses -ResolvedProjectPath $ProjectPath)
Write-Verbose "Found $($projectProcesses.Count) Editor process(es) for ${ProjectPath}: $(@($projectProcesses.ProcessId) -join ', ')"
if ($projectProcesses.Count -gt 1) {
    throw "Multiple Unreal Editors are running this project; refusing ambiguous restart."
}

$listeners = @(Get-PortListeners -Port $McpPort)
if ($listeners.Count -gt 0) {
    if ($projectProcesses.Count -ne 1 -or @($listeners | Where-Object OwningProcess -ne $projectProcesses[0].ProcessId).Count -gt 0) {
        throw "Port $McpPort is not exclusively owned by this project's Editor; refusing restart."
    }
}

if ($projectProcesses.Count -eq 1) {
    $existingProcessId = $projectProcesses[0].ProcessId
    Write-Verbose "Requesting clean shutdown of Editor PID $existingProcessId."
    $closeRequested = $false
    while ($null -ne ($closingProcess = Get-Process -Id $existingProcessId -ErrorAction SilentlyContinue)) {
        if ([DateTime]::UtcNow -ge $deadline) {
            throw "Editor PID $existingProcessId did not close cleanly within ${TimeoutSeconds}s; no force kill or replacement was attempted."
        }
        $closeSent = $closingProcess.CloseMainWindow()
        if (-not $closeRequested -and -not $closeSent) {
            throw "Editor PID $existingProcessId has no closable main window; refusing forced termination."
        }
        $closeRequested = $true
        Start-Sleep -Seconds 2
    }
    Write-Verbose "Editor PID $existingProcessId is no longer present."

    Start-Sleep -Seconds 3
    if ($null -ne (Get-Process -Id $existingProcessId -ErrorAction SilentlyContinue) -or
        @(Get-PortListeners -Port $McpPort | Where-Object OwningProcess -eq $existingProcessId).Count -gt 0) {
        throw "Editor PID $existingProcessId did not remain closed; no replacement was launched."
    }
}

while (@(Get-PortListeners -Port $McpPort).Count -gt 0) {
    if ([DateTime]::UtcNow -ge $deadline) {
        throw "Port $McpPort did not become free after clean Editor shutdown."
    }
    Start-Sleep -Milliseconds 250
}

if (-not [string]::IsNullOrWhiteSpace($UserDir)) {
    $UserDir = [System.IO.Path]::GetFullPath($UserDir)
}
$editorArguments = @(Get-EditorLaunchArguments -ProjectPath $ProjectPath -UserDir $UserDir)
$editorProcess = Start-ReplacementEditorBeforeDeadline `
    -EditorPath $editorPath `
    -ProjectRoot $ProjectRoot `
    -EditorArguments $editorArguments `
    -UserDir $UserDir `
    -Deadline $deadline
Write-Verbose "Launched replacement Editor PID $($editorProcess.Id)."

$requiredTools = @("list_toolsets", "describe_toolset", "call_tool")
[void]@(Invoke-ReplacementEditorMcpOrchestration `
    -EditorProcess $editorProcess `
    -McpPort $McpPort `
    -McpEndpoint $McpEndpoint `
    -Deadline $deadline `
    -ProtocolVersion $ProtocolVersion `
    -RequiredToolNames $requiredTools)

[ordered]@{
    result = "MCP_RECONNECTED"
    engine = "5.9"
    project = $ProjectPath
    editorPid = $editorProcess.Id
    listener = "127.0.0.1:$McpPort"
    endpoint = $McpEndpoint
    tools = $requiredTools
} | ConvertTo-Json -Compress | Write-Output
