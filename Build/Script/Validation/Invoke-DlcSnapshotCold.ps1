param(
    [Parameter(Mandatory)][string]$Executable,
    [ValidateSet('Produce','AbsentPackage','AbsentType','Retry')][Parameter(Mandatory)][string]$Mode,
    [Parameter(Mandatory)][string]$Payload,
    [Parameter(Mandatory)][string]$OutputRoot,
    [switch]$EnableFixture
)
$ErrorActionPreference = 'Stop'
# Run against a task-owned cooked stage. Never pass an uncooked project path.
foreach ($path in @($Executable, $Payload, $OutputRoot)) {
    if (-not [IO.Path]::IsPathFullyQualified($path)) { throw 'Absolute paths required.' }
}
if (Test-Path -LiteralPath $OutputRoot) { throw 'Preserve previous evidence.' }
if ($Mode -eq 'Produce' -and (Test-Path -LiteralPath $Payload)) { throw 'Preserve the original payload.' }
if ($Mode -ne 'Produce' -and -not (Test-Path -LiteralPath $Payload)) { throw 'Original payload required.' }
New-Item -ItemType Directory -Path $OutputRoot | Out-Null
$before = if (Test-Path -LiteralPath $Payload) { (Get-FileHash -LiteralPath $Payload).Hash } else { $null }
$args = @('/Game/_HorizonRPGDemoMinimal/Map/MainMenu', '-nullrhi', '-nosound', '-unattended', '-stdout',
    '-FullStdOutLogOutput', '-FORCELOGFLUSH', "-Dlc30Mode=$Mode", "-Dlc30Payload=$Payload",
    '-ExecCmds=Automation RunTests ^Plugin.HorizonRPGDemo.DLCSnapshot.PublicSavedPayloadInactiveRetry$',
    '-TestExit=Automation Test Queue Empty', "-ReportExportPath=$OutputRoot/report", "-abslog=$OutputRoot/engine.log")
if ($EnableFixture) { $args += '-EnablePlugins=HorizonDlcSnapshotFixture' }
$info = [Diagnostics.ProcessStartInfo]::new()
$info.FileName = $Executable; $info.WorkingDirectory = Split-Path -Parent $Executable
$info.UseShellExecute = $false; $info.CreateNoWindow = $true
$info.RedirectStandardOutput = $true; $info.RedirectStandardError = $true
foreach ($arg in $args) { $info.ArgumentList.Add($arg) }
$process = [Diagnostics.Process]::new(); $process.StartInfo = $info
if (-not $process.Start()) { throw 'Consumer did not start.' }
$stdout = $process.StandardOutput.ReadToEndAsync(); $stderr = $process.StandardError.ReadToEndAsync()
@{ pid=$process.Id; creationFileTime=$process.StartTime.ToFileTimeUtc(); executable=$Executable;
   executableSha256=(Get-FileHash -LiteralPath $Executable).Hash; arguments=$args; payloadBefore=$before } |
    ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$OutputRoot/launch.json"
if (-not $process.WaitForExit(300000)) { $process.Kill($true); $process.WaitForExit(); throw 'Owned consumer exceeded five minutes.' }
[IO.File]::WriteAllText("$OutputRoot/stdout.log", $stdout.GetAwaiter().GetResult())
[IO.File]::WriteAllText("$OutputRoot/stderr.log", $stderr.GetAwaiter().GetResult())
$code = $process.ExitCode; $process.Dispose()
$after = if (Test-Path -LiteralPath $Payload) { (Get-FileHash -LiteralPath $Payload).Hash } else { $null }
$reportPath = "$OutputRoot/report/index.json"
$report = if (Test-Path -LiteralPath $reportPath) { Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json } else { $null }
$passed = $code -eq 0 -and $report -and $report.failed -eq 0 -and
    ($report.succeeded + $report.succeededWithWarnings) -eq 1 -and $after -and ($Mode -eq 'Produce' -or $before -ceq $after)
@{ nativeExitCode=$code; nativeExited=$true; passed=[bool]$passed; mode=$Mode; payloadBefore=$before;
   payloadAfter=$after; report=$reportPath; finishedUtc=[DateTime]::UtcNow.ToString('o') } |
    ConvertTo-Json | Set-Content -LiteralPath "$OutputRoot/result.json"
if (-not $passed) { throw "Consumer failed; inspect $OutputRoot" }
Get-Content -LiteralPath "$OutputRoot/result.json"
