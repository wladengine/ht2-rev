[CmdletBinding()]
param([Parameter(Mandatory)][string]$GameExe, [string]$RespawnProfile, [switch]$CampaignClock, [switch]$SavedWorldOnly, [switch]$CargoRulesOnly, [switch]$KeepRunAssets, [string]$FirstHireProfile, [switch]$FreightCompetitionOnly, [string]$FreightRivalProfile, [string]$RivalRoadPoint, [switch]$RingStudy, [switch]$FreightPaceOnly, [string[]]$StudyPasses)
$ErrorActionPreference='Stop'
if ($FreightPaceOnly) {
    if ($StudyPasses) { throw 'FreightPaceOnly selects the matched delivery cases' }
    $RingStudy=$true
    $StudyPasses = foreach ($model in 'daf','kamaz') {
        foreach ($step in '10ms','20ms') {
            "freight-limited-$model-paced-$step"
            "freight-limited-$model-paced-gears-$step"
            "freight-limited-$model-gears-paced-one-tonne-$step"
            "freight-limited-$model-gears-paced-eight-tonnes-$step"
        }
        "freight-limited-$model-gears-10ms"
    }
    $StudyPasses += 'freight-limited-daf-paced-10ms-delayed','freight-limited-daf-paced-20ms-delayed'
}
if ($RingStudy -and !$FreightRivalProfile) { throw "RingStudy requires the copied rival profile and road point" }
$game=(Resolve-Path -LiteralPath $GameExe).Path
$source=Split-Path $game
$repo=(Resolve-Path "$PSScriptRoot/../..").Path
if ((Get-FileHash $game).Hash -ne '31FBD1DBBE7706183F09A3688482791255DB2BFB557C02675374B96796CE2EBD' -or
    (Get-FileHash "$source/ENV/mod_ad.sch").Hash -ne 'C29F13351E779BE3C9DEF0FE447F6B42D58881100EB10E55EEB6B53265819EEA') { throw 'Expected the Russian Steam 8.1 fixture and its ENV directory.' }
if ($SavedWorldOnly -and !$RespawnProfile) { throw 'SavedWorldOnly requires the known copied -RespawnProfile.' }
$out=New-Item -ItemType Directory -Path "$repo/.local/regressions/world-event-$([guid]::NewGuid().ToString('N').Substring(0,8))"
. "$repo/tools/windows-toolchain.ps1"
$tc=Resolve-WindowsToolchain
$vc=$tc.VcDir
$sdk="$($tc.SdkRoot)/Include/$($tc.SdkVersion)"
$includes=@("/I$vc/include","/I$sdk/um","/I$sdk/shared","/I$sdk/ucrt")
$cl="$vc/bin/HostX86/x86/cl.exe"
$worker="$PSScriptRoot/world_event.cpp"
$fleetPasses = @('fleet-hire','fleet-main','fleet-empty','fleet-merge','fleet-mixed','fleet-main-mixed','fleet-main-mixed-depots','fleet-salary','call100','print-list','ini-numbers','road-heading','mixer-failure','vector-copy-failure','fill-failure','provider-copy-failure','temp-buffer-failure')
$fleetPasses += @('coordinate-bounds','message-return','elapsed-time','scalar-comparisons','diagnostic-numbers','vehicle-state','geometry','weather-terrain','player-copy','engine-torque','triangle-arithmetic','body-frame','numeric-exceptions')
$fleetPasses += @('fleet-main-mixed-depots-payments','fleet-main-mixed-depots-payments-swap')
$fleetPasses += @('fleet-deadline','fleet-vehicle-settings','campaign-state')
$fleetPasses += @('fleet-salary-light','fleet-salary-light-return','fleet-salary-grid','fleet-salary-grid-warehouse','fleet-rival-models')
if ($CampaignClock) { $fleetPasses += @('clock-a','clock-b') }
$drivePasses = foreach ($model in 'kamaz','daf') {
    foreach ($mode in 'classic','limited','limited-20ms') { "fleet-salary-grid-warehouse-drive-$model-$mode" }
}
$fleetPasses += $drivePasses
if ($RespawnProfile) {
    $profileCopy = (Resolve-Path -LiteralPath $RespawnProfile).Path
    if ((Get-FileHash -LiteralPath $profileCopy).Hash -ne $env:HT2_TEST_PROFILE_SHA256) {
        throw 'The respawn comparison uses the specified private regression profile.'
    }
    $fleetPasses += @('respawn','saved-world')
}
$passes = $fleetPasses + @('twilight-lamps','controls-ai','token-math','road-script','vector','supercargo','box','allocator','fuel','roadside','finish','finish-gradual','pickup','strong','rear','offset','center')
if ($SavedWorldOnly) { $passes = @('saved-world') }
if ($CargoRulesOnly) {
    if ($SavedWorldOnly) { throw 'Choose one focused world-event suite.' }
    $passes = @('supercargo','box','pickup','roadside','receipt-solo','receipt-second','receipt-first','receipt-repeat','receipt-ring')
}
if ($FreightCompetitionOnly) {
    if ($RespawnProfile -or $CargoRulesOnly -or $FirstHireProfile -or $CampaignClock) { throw 'Select one focused world-event suite.' }
    $passes = @('fleet-salary','fleet-salary-light','fleet-salary-light-return','fleet-salary-grid','fleet-salary-grid-warehouse','fleet-rival-models')
    $passes += @('fleet-main-mixed-depots-payments','fleet-main-mixed-depots-payments-swap')
    $passes += $drivePasses + @('finish-gradual')
}
if ($FirstHireProfile) {
    if ($RespawnProfile -or $CargoRulesOnly -or $SavedWorldOnly) { throw 'FirstHireProfile runs the separate first-dispatch comparison.' }
    $profileCopy=(Resolve-Path -LiteralPath $FirstHireProfile).Path
    if ((Get-FileHash -LiteralPath $profileCopy).Hash -ne $env:HT2_TEST_HIRE_SHA256) { throw 'Expected the archived Vitek hire profile.' }
    $passes=@('hire-dispatch','hire-loaded')
}
if ($FreightRivalProfile -or $RivalRoadPoint) {
    if (!$FreightRivalProfile -or !$RivalRoadPoint -or $RespawnProfile -or $FirstHireProfile -or $FreightCompetitionOnly -or $CargoRulesOnly -or $CampaignClock) { throw 'Supply the rival profile and recorded road point together as a separate run.' }
    $profileCopy=(Resolve-Path -LiteralPath $FreightRivalProfile).Path
    $pointCopy=(Resolve-Path -LiteralPath $RivalRoadPoint).Path
    $passes=@('rival-replay-saved','rival-replay-projected')
}
& "$repo/tools/build-windows.ps1" -GameExe $game -LogPath "$out/build.log" *> "$out/build-console.txt"
if ($LASTEXITCODE) { throw "Game build failed, see $out/build.log" }
Push-Location "$repo/.local/build"
try {
    $makeArgs=$tc.MakeArgs
    $commands=& $tc.NMake /nologo /f ..\..\Makefile /n /A @makeArgs king.exe
    $link=@($commands | Where-Object { $_ -match 'link.exe"' })
    if ($LASTEXITCODE -or $link.Count -ne 1) { throw 'Game link command unavailable' }
    $hosts = if ($RingStudy) { 'canonical' } else { 'stock','canonical' }
    foreach ($side in $hosts) {
        $run=(New-Item -ItemType Directory -Path "$out/$side").FullName
        if ($RespawnProfile -or $FirstHireProfile -or $FreightRivalProfile) { Copy-Item -LiteralPath $profileCopy -Destination "$run/respawn.pl1" }
        if ($FreightRivalProfile) { Copy-Item -LiteralPath $pointCopy -Destination "$run/rival-road-point.txt" }
        # Keep timestamps used by the game's vehicle data cache. Profiles and recordings are unnecessary.
        foreach ($item in Get-ChildItem -LiteralPath $source) {
            if ($item.PSIsContainer) {
                if ($item.Name -eq 'ENV') { Copy-Item -LiteralPath $item.FullName -Destination $run -Recurse }
            } elseif ($item.Extension -in '.sch','.ini','.dll','.cnf','.tech','.bne','.sft','.fon' -or $item.Name -eq 'DISK1') {
                Copy-Item -LiteralPath $item.FullName -Destination $run
            }
        }
        Copy-Item -LiteralPath "$PSScriptRoot/event-expression.sch" -Destination $run
        Copy-Item -LiteralPath "$PSScriptRoot/print-list.sch" -Destination $run
        if ($side -eq 'stock') {
            @('LIBRARY aiqa81','EXPORTS','Ht2Ach_Attach=WorldEvent') | Set-Content -Encoding ascii "$run/worker.def"
            $libs=@("/LIBPATH:$vc/lib/x86","/LIBPATH:$($tc.SdkRoot)/Lib/$($tc.SdkVersion)/ucrt/x86","/LIBPATH:$($tc.SdkRoot)/Lib/$($tc.SdkVersion)/um/x86")
            & $cl /nologo /LD /MT /EHs /EHc- /O2 /arch:IA32 /DSTOCK_WORLD /D_CRT_SECURE_NO_WARNINGS @includes "/Fo$run/worker.obj" $worker /link @libs "/IMPLIB:$run/worker.lib" "/DEF:$run/worker.def" "/OUT:$run/aiqa81.dll"
            if ($LASTEXITCODE) { throw 'Stock worker compile failed' }
            & $tc.Python "$repo/tests/ai_company_runs/prepare_host.py" $game "$run/event.exe"
        } else {
            & $cl /nologo /c /MT /EHs /EHc- /O2 /arch:IA32 /D_CRT_SECURE_NO_WARNINGS @includes "/Fo$run/worker.obj" $worker
            if ($LASTEXITCODE) { throw 'Canonical worker compile failed' }
            $cmd=$link[0].Trim().Replace('king.res',"`"$run/worker.obj`" king.res").Replace('/ENTRY:WinMainCRTStartup','/ENTRY:mainCRTStartup').Replace('/SUBSYSTEM:WINDOWS,5.01','/SUBSYSTEM:CONSOLE').Replace('/OUT:king.exe',"/OUT:`"$run/event.exe`"").Replace('/MAP:king.map',"/MAP:`"$run/event.map`"")
            $tokens=@([regex]::Matches($cmd,'(?:[^\s"]|"[^"]*")+') | ForEach-Object { $_.Value.Replace('"','') })
            $linkArgs=$tokens[1..($tokens.Count-1)]
            & $tokens[0] @linkArgs > "$run/link.log"
        }
        if ($LASTEXITCODE) { throw "Failed to prepare $side host" }
        if ('saved-world' -in $passes) {
            Get-FileHash -LiteralPath "$run/TRUCK.INI","$run/respawn.pl1" | Select-Object Path,Hash |
                ConvertTo-Json | Set-Content "$run/saved-world-inputs.json"
        }
        if ($RingStudy) {
            $modes = @('cycle','load2','load1','freight-classic','freight-limited','load3-economy','load3-notice5','load3-notice10','load3-notice15','load3-notice5-reverse','load3-notice10-reverse','load3-notice15-reverse','load3-notice5-track','load3-notice5-reverse-track','load3-economy-day','load3-notice10-day')
            if ($StudyPasses) { $modes=$StudyPasses }
            foreach ($mode in $modes) {
                if ($mode -notmatch '^[a-z0-9-]+$') { throw 'Invalid study pass' }
                $process=Start-Process -WindowStyle Hidden -FilePath "$run/event.exe" -WorkingDirectory $run -ArgumentList "--rival-replay-study-$mode-pass" -PassThru
                if (!$process.WaitForExit(600000)) { $process.Kill(); throw "Ring study timed out in $run" }
                if ($process.ExitCode -ne 0) { throw "Ring study $mode exited $($process.ExitCode) in $run" }
                Move-Item -LiteralPath "$run/event-result.txt" -Destination "$run/$mode.txt"
            }
            if ($FreightPaceOnly) {
                & $tc.Python "$PSScriptRoot/check_freight_pace.py" $run
                if ($LASTEXITCODE) { throw "Freight pace check failed in $run" }
            }
            Get-FileHash -LiteralPath $game,"$repo/.local/build/king.exe","$run/event.exe",$profileCopy,$pointCopy |
                Select-Object Path,Hash | ConvertTo-Json | Set-Content "$out/hashes.json"
            if (!$KeepRunAssets) {
                & $tc.Python "$repo/tools/run_assets.py" archive $run --donor $source --store "$repo/.local/asset-store/steam81"
                if ($LASTEXITCODE) { throw "Could not archive completed Ring study in $out" }
            }
            "Study reports $run"
            return
        }
        $sidePasses = $passes
        if ($side -eq 'canonical' -and $FreightRivalProfile) {
            $sidePasses += @('rival-replay-saved-gradual','rival-replay-projected-gradual')
        }
        if ($side -eq 'canonical' -and 'fleet-salary-grid-warehouse' -in $passes) {
            $sidePasses = @('fleet-salary-grid-warehouse-gradual','fleet-salary-grid-warehouse-gradual-existing','fleet-salary-grid-warehouse-gradual-deadline','fleet-salary-grid-warehouse-gradual-kiosk','fleet-salary-grid-warehouse-gradual-late-grid','fleet-salary-grid-warehouse-gradual-chassis','fleet-salary-grid-warehouse-gradual-progress','fleet-salary-grid-warehouse-gradual-checkpoint','freight-reload-open','freight-reload-expired') + $sidePasses
        }
        foreach ($pass in $sidePasses) {
            $arguments=@{}
            if ($pass -ne 'center') { $arguments.ArgumentList="--$pass-pass" }
            $process=Start-Process -WindowStyle Hidden -FilePath "$run/event.exe" -WorkingDirectory $run -PassThru @arguments
            if (!$process.WaitForExit(90000)) { $process.Kill(); throw "$side $pass timed out in $run" }
            if ($process.ExitCode -ne 0 -or !(Test-Path "$run/event-result.txt") -or (Get-Content "$run/event-result.txt" -Encoding Ascii -Tail 1) -ne 'PASS') {
                throw "$side $pass failed ($($process.ExitCode)) in $run"
            }
            if ($pass -eq 'fleet-salary-grid-warehouse-gradual-deadline' -and
                !(Select-String -Quiet -LiteralPath "$run/event-result.txt" -SimpleMatch 'second pickup past deadline, roster=1')) {
                throw "The freight deadline scenario did not exercise the late pickup in $run"
            }
            if ($pass -ne 'center') { Rename-Item -LiteralPath "$run/event-result.txt" -NewName "$pass-result.txt" }
        }
    }
    $files=@($game,"$repo/.local/build/king.exe","$out/stock/ENV/mod_ad.sch","$out/canonical/ENV/mod_ad.sch",
             "$out/stock/event-expression.sch","$out/stock/print-list.sch","$out/stock/event.exe","$out/stock/aiqa81.dll",
             "$out/canonical/event.exe","$out/canonical/event.map")
    if ($RespawnProfile -or $FirstHireProfile -or $FreightRivalProfile) { $files += @("$out/stock/respawn.pl1","$out/canonical/respawn.pl1") }
    if ($FreightRivalProfile) { $files += @("$out/stock/rival-road-point.txt","$out/canonical/rival-road-point.txt") }
    foreach ($pass in $sidePasses | Where-Object { $_ -notin $passes }) {
        $files += "$out/canonical/$pass-result.txt"
    }
    foreach ($pass in $passes) {
        $name = if ($pass -eq 'center') { 'event-result.txt' } else { "$pass-result.txt" }
        $stock = "$out/stock/$name"
        $canonical = "$out/canonical/$name"
        $files += @($stock,$canonical)
        if ($pass -eq 'hire-dispatch') { continue } # Each host asserts its own first pickup town.
        if ($pass -eq 'saved-world') {
            & $tc.Python "$PSScriptRoot/compare_saved_world.py" $stock $canonical "$out/saved-world.json"
            if ($LASTEXITCODE) { throw "Saved-world comparison failed, see $out/saved-world.json" }
        }
        if ((Get-FileHash $stock).Hash -ne (Get-FileHash $canonical).Hash) { throw "$pass mismatch, see $out" }
    }
    if ('fleet-main-mixed-depots-payments' -in $passes) {
        foreach ($side in 'stock','canonical') {
            $single = Get-FileHash "$out/$side/fleet-main-mixed-depots-payments-result.txt"
            $exchanged = Get-FileHash "$out/$side/fleet-main-mixed-depots-payments-swap-result.txt"
            if ($single.Hash -ne $exchanged.Hash) { throw "$side two-consignment exchange changed the payout" }
        }
    }
    if ('fleet-salary-light' -in $passes) {
        & $tc.Python "$PSScriptRoot/compare_rival_drive.py" $out
        if ($LASTEXITCODE) { throw "Rival acceleration comparison failed in $out" }
        $files += @(Get-ChildItem "$out/stock/rival-drive-*.txt","$out/canonical/rival-drive-*.txt" | ForEach-Object FullName)
        foreach ($side in 'stock','canonical') {
            if ((Get-FileHash "$out/$side/fleet-salary-light-result.txt").Hash -ne
                (Get-FileHash "$out/$side/fleet-salary-light-return-result.txt").Hash) {
                throw "$side salary changed after exchanging vehicles and returning"
            }
        }
    }
    if ('supercargo' -in $passes) { $files += @("$out/stock/cargo-rules.txt","$out/canonical/cargo-rules.txt") }
    Get-FileHash -LiteralPath $files | Select-Object Path,Hash | ConvertTo-Json | Set-Content "$out/hashes.json"
    if ('center' -in $passes) { Get-Content "$out/canonical/event-result.txt" }
    if (!$KeepRunAssets) {
        & $tc.Python "$repo/tools/run_assets.py" archive "$out/stock" "$out/canonical" --donor $source --store "$repo/.local/asset-store/steam81"
        if ($LASTEXITCODE) { throw "Could not archive completed world-event runs in $out" }
    }
    "PASS $out"
} finally { Pop-Location }
