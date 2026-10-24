param(
    [Parameter(Mandatory)][string]$BaseManifest,
    [Parameter(Mandatory)][string]$FullManifest,
    [Parameter(Mandatory)][string]$OutputRoot,
    [Parameter(Mandatory)][ValidateSet('Base','Matched','AbsentClient','Retry','ServerUnavailable','Withdrawal','Reconnect')][string]$Case,
    [ValidateSet('Legacy','Iris')][string]$Backend='Legacy',[int]$Port=38601
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
foreach($path in @($BaseManifest,$FullManifest,$OutputRoot)){
    if(![IO.Path]::IsPathFullyQualified($path)){throw 'Absolute manifest/output paths required'}
}
$baseInput=Get-Content -LiteralPath $BaseManifest -Raw|ConvertFrom-Json
$fullInput=Get-Content -LiteralPath $FullManifest -Raw|ConvertFrom-Json
if($baseInput.nativeExeSha256 -cne $fullInput.nativeExeSha256){throw 'Base and Full must use the same native executable build'}
$run=$OutputRoot
if(Test-Path -LiteralPath $run){throw 'Preserve prior native evidence'}
if($Port -lt 38000 -or $Port -gt 38999){throw 'Port outside loopback validation range'}
if(Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue){throw 'Selected UDP port is already owned'}
New-Item -ItemType Directory -Path $run|Out-Null
$processes=@(); $launches=@(); $result=@()
try {
    foreach($role in @('Server','Client')){
        $content=if($Case -eq 'Base' -or ($Case -eq 'AbsentClient' -and $role -eq 'Client') -or ($Case -eq 'ServerUnavailable' -and $role -eq 'Server')){'Base'}else{'Full'}
        $manifestPath=if($content -eq 'Base'){$BaseManifest}else{$FullManifest}
        $manifest=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
        if((Get-FileHash -LiteralPath $manifest.nativeExe).Hash -cne $manifest.nativeExeSha256){throw 'Stage exe differs from manifest'}
        if((Get-FileHash -LiteralPath $manifest.pak).Hash -cne $manifest.pakSha256){throw 'Stage pak differs from manifest'}
        $profile=if($Case -eq 'Base'){'BaseOnly'}else{'Dlc01Required'}
        $map=if($role -eq 'Server'){"/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main?listen?HrrDlcSession=$profile"}else{'/Game/_HorizonRPGDemoMinimal/Map/MainMenu'}
        $other=if($role -eq 'Server'){'Client'}else{'Server'}
        $iris=if($Backend -eq 'Iris'){1}else{0}
        $argv=@($map,'-nullrhi','-nosound','-unattended','-stdout','-FullStdOutLogOutput','-FORCELOGFLUSH',
            '-UDPMESSAGING_TRANSPORT_ENABLE=false',"-UseIrisReplication=$iris",'-LogCmds=LogHorizonInventory Verbose','-ExecCmds=t.MaxFPS 30',
            "-userdir=$run/$role-User","-abslog=$run/$role-engine.log","-HrrDlcNetRole=$role", "-HrrDlcNetCase=$Case",
            "-HrrDlcNetBackend=$Backend","-HrrDlcNetOutput=$run/$role.txt","-HrrDlcNetPeer=$run/$other.txt", "-HrrDlcNetAddress=127.0.0.1:$Port")
        if($role -eq 'Server'){$argv+=@('-server','-MULTIHOME=127.0.0.1',"-port=$Port")}
        $info=[Diagnostics.ProcessStartInfo]::new(); $info.FileName=$manifest.nativeExe
        $info.WorkingDirectory=Split-Path -Parent $manifest.nativeExe; $info.UseShellExecute=$false; $info.CreateNoWindow=$true
        $info.RedirectStandardOutput=$true; $info.RedirectStandardError=$true
        foreach($arg in $argv){$info.ArgumentList.Add($arg)}
        $p=[Diagnostics.Process]::new(); $p.StartInfo=$info
        if(!$p.Start()){throw 'Native process failed to start'}
        $stdout=$p.StandardOutput.ReadToEndAsync(); $stderr=$p.StandardError.ReadToEndAsync()
        $processes+=@{role=$role;process=$p;stdout=$stdout;stderr=$stderr}
        $launch=[ordered]@{role=$role;content=$content;pid=$p.Id;creationFileTime=$p.StartTime.ToFileTimeUtc();executable=$info.FileName;
            exeSha256=$manifest.nativeExeSha256;pakSha256=$manifest.pakSha256;stageManifest=$manifestPath;arguments=$argv;normalEntryProof=$false}
        $launches+=$launch
        $launch|ConvertTo-Json -Depth 6|Set-Content -LiteralPath "$run/$role-launch.json"
    }
    $deadline=[DateTime]::UtcNow.AddSeconds(210)
    while(@($processes|Where-Object{!$_.process.HasExited}).Count -gt 0 -and [DateTime]::UtcNow -lt $deadline){Start-Sleep -Milliseconds 500}
    foreach($owned in $processes){
        $p=$owned.process; $role=$owned.role; $timedOut=!$p.HasExited
        if($timedOut){$p.Kill();$p.WaitForExit()}
        [IO.File]::WriteAllText("$run/$role-stdout.log",$owned.stdout.GetAwaiter().GetResult())
        [IO.File]::WriteAllText("$run/$role-stderr.log",$owned.stderr.GetAwaiter().GetResult())
        $report=if(Test-Path -LiteralPath "$run/$role.txt"){[IO.File]::ReadAllText("$run/$role.txt")}else{''}
        $raw=if(Test-Path -LiteralPath "$run/$role-engine.log"){[IO.File]::ReadAllText("$run/$role-engine.log")}else{''}
        $semantic=$report -match '(?m)^RESULT\|Pass=1\|'
        $result+=[ordered]@{role=$role;pid=$p.Id;nativeExited=$p.HasExited;nativeExitCode=$p.ExitCode;timedOut=$timedOut;semanticPass=$semantic;
            passed=(!$timedOut -and $p.ExitCode -eq 0 -and $semantic);rawWarnings=([regex]::Matches($raw,'(?m)^.*\]Log[^\r\n]*: Warning:')).Count;
            rawErrors=([regex]::Matches($raw,'(?m)^.*\]Log[^\r\n]*: Error:')).Count;reportSHA256=if(Test-Path -LiteralPath "$run/$role.txt"){(Get-FileHash -LiteralPath "$run/$role.txt").Hash}else{''}}
    }
    $passed=@($result|Where-Object{!$_.passed}).Count -eq 0
    [ordered]@{case=$Case;backend=$Backend;passed=$passed;roles=$result;finishedUtc=[DateTime]::UtcNow.ToString('o')}|ConvertTo-Json -Depth 7|Set-Content -LiteralPath "$run/result.json"
    Get-Content -LiteralPath "$run/Server.txt","$run/Client.txt" -Tail 12
    if(!$passed){throw 'Native network semantic failure; retained per-role evidence'}
} finally {
    foreach($owned in $processes){if(!$owned.process.HasExited){$owned.process.Kill();$owned.process.WaitForExit()};$owned.process.Dispose()}
}
