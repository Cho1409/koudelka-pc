<#
.SYNOPSIS
  Local test flow for Koudelka PC.

.DESCRIPTION
  Default (no game data needed, same as CI):
    1. repository hygiene (no game data, secrets or personal paths; untracked files too)
    2. launcher translation check
    3. kdtool build + tests on synthetic disc images
    4. launcher build + synthetic HD packs + headless screenshots of every page in all 5 languages

  -GameExe <exe> tests an existing build instead (implies -SkipGameBuild).
  -Game adds the smoke test with your own disc (never runs in CI):
    5. release build of the game (skip with -SkipGameBuild)
    6. headless run: intro skip, title, NEW GAME, up to the first battle,
       with captures, audio and the native/interpreted report
    7. checks: clean exit, frames captured, audio not silent, native >= -MinNative

  Outputs go to build\test\ (ignored by git). Never commit them: they hold game frames.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\test.ps1
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\test.ps1 -Game
#>
param(
    [switch]$Game,
    [switch]$SkipGameBuild,
    [string]$Disc = "",
    [string]$GameExe = "",
    [int]$Frames = 6600,
    [double]$MinNative = 99.9,
    [switch]$NoLauncherShots
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path "$PSScriptRoot\..").Path
Set-Location $Root
$Out = Join-Path $Root "build\test"
New-Item -ItemType Directory -Force $Out | Out-Null

if (-not $env:PSXRECOMP_TOOLCHAIN_DIR) {
    $env:PSXRECOMP_TOOLCHAIN_DIR = "$env:USERPROFILE\.local\share\retcomm\toolchains\cmake-clang-v1\latest"
}
$env:Path = "$env:LOCALAPPDATA\Programs\Python\Python314;$env:PSXRECOMP_TOOLCHAIN_DIR\bin;$env:Path"

# Keep the alternate generator's cache separate from the default Ninja build.
$Generator = "Ninja"
$BuildRoot = Join-Path $Root "build"
if ($env:CMAKE_GENERATOR -eq "MinGW Makefiles") {
    $Generator = $env:CMAKE_GENERATOR
    $BuildRoot = Join-Path $Out "make"
}
$KdBuild = Join-Path $BuildRoot "kdtool"
$LauncherBuild = Join-Path $BuildRoot "launcher"
$LauncherExe = Join-Path $LauncherBuild "Koudelka Launcher.exe"
$KdExe = Join-Path $KdBuild "kdtool.exe"

$results = [System.Collections.Generic.List[object]]::new()
function Invoke-Step([string]$Name, [scriptblock]$Body) {
    Write-Host "`n=== $Name" -ForegroundColor Cyan
    $t = [Diagnostics.Stopwatch]::StartNew()
    $ok = $true
    try { & $Body } catch { $ok = $false; Write-Host "  $_" -ForegroundColor Red }
    $results.Add([pscustomobject]@{ Step = $Name; Result = $(if ($ok) { "ok" } else { "FAIL" }); Seconds = [int]$t.Elapsed.TotalSeconds })
}
function Assert-Exit([string]$What) { if ($LASTEXITCODE -ne 0) { throw "$What failed (exit $LASTEXITCODE)" } }
function Invoke-Logged([string]$Log, [scriptblock]$Cmd) {
    # Windows PowerShell turns a native tool's stderr into an error record; with
    # "Stop" that aborts the step at the tool's first progress line.
    $ErrorActionPreference = "Continue"
    & $Cmd *> $Log
    $code = $LASTEXITCODE
    if ($code -ne 0) { Get-Content $Log -Tail 25 | Write-Host; throw "see $Log (exit $code)" }
}

Invoke-Step "Repository hygiene" { python tools\ci\check_repo.py --untracked; Assert-Exit "check_repo" }
Invoke-Step "Launcher translations" { python tools\ci\check_i18n.py; Assert-Exit "check_i18n" }

Invoke-Step "kdtool build + tests" {
    Invoke-Logged "$Out\kdtool-build.log" {
        cmake -S tools/kdtool -B $KdBuild -G $Generator -DCMAKE_C_COMPILER=clang
        if ($LASTEXITCODE -eq 0) { cmake --build $KdBuild }
    }
    python tools\ci\test_kdtool.py $KdExe; Assert-Exit "kdtool tests"
}

Invoke-Step "Launcher build" {
    Invoke-Logged "$Out\launcher-build.log" {
        cmake -S tools/launcher -B $LauncherBuild -G $Generator -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
            -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$env:PSXRECOMP_TOOLCHAIN_DIR\deps"
        if ($LASTEXITCODE -eq 0) { cmake --build $LauncherBuild }
    }
}

Invoke-Step "HD packs (synthetic)" {
    python -B tools\ci\test_hdpacks.py $LauncherExe $KdExe
    Assert-Exit "HD pack tests"
}

if (-not $NoLauncherShots) {
    Invoke-Step "Launcher screenshots (5 languages)" {
        $exe = $LauncherExe
        foreach ($lang in "en", "pt-BR", "ja", "ru", "zh-CN") {
            $dir = Join-Path $Out "launcher\$lang"
            Remove-Item -Recurse -Force $dir -ErrorAction SilentlyContinue
            New-Item -ItemType Directory -Force $dir | Out-Null
            $p = Start-Process -FilePath $exe -ArgumentList "--shots", "`"$dir`"", "--lang", $lang -WorkingDirectory $dir -Wait -PassThru -WindowStyle Hidden
            $n = @(Get-ChildItem $dir -Filter *.png).Count
            if ($p.ExitCode -ne 0 -or $n -ne 10 -or -not (Test-Path "$dir\page_*_hdpacks.png")) { throw "$lang : exit $($p.ExitCode), $n png" }
            Write-Host "  $lang : $n pages"
        }
    }
}

if ($Game) {
    if (-not $Disc) { $Disc = Join-Path $Root "Disc\Koudelka (USA) (Disc 1).cue" }
    if (-not (Test-Path $Disc)) { throw "disc not found: $Disc (pass -Disc <cue>)" }
    $Disc = (Resolve-Path $Disc).Path
    $exePath = if ($GameExe) { (Resolve-Path $GameExe).Path } else { Join-Path $Root "build\release\Koudelka.exe" }

    if (-not $SkipGameBuild -and -not $GameExe) {
        Invoke-Step "Game build (release)" {
            Invoke-Logged "$Out\game-build.log" {
                python psxrecomp\tools\title.py build --project-root . --mode release --disc $Disc "--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS"
            }
        }
    }

    Invoke-Step "Game smoke test (to the first battle)" {
        if (-not (Test-Path $exePath)) { throw "missing $exePath" }
        $run = Join-Path $Out "game"
        Remove-Item -Recurse -Force $run -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force "$run\frames", "$run\memcards" | Out-Null
        # START skips the intro (600), then START/CROSS through title and NEW GAME.
        $lines = @("600 START", "620 -")
        $i = 0; for ($f = 1000; $f -lt $Frames - 300; $f += 120) { $lines += "$f $(if ($i++ % 2) { 'CROSS' } else { 'START' })"; $lines += "$($f + 20) -" }
        Set-Content -Encoding ascii "$run\input.txt" $lines
        $report = Join-Path (Split-Path $exePath) "psx_last_run_report.json"
        Remove-Item $report -ErrorAction SilentlyContinue
        $gargs = @("--no-launcher", "--game", "`"$Root\game.toml`"", "--disc", "`"$Disc`"",
                  "--capture-out", "`"$run\frames`"", "--capture-every", "600", "--exit-at-frame", "$Frames",
                  "--input-script", "`"$run\input.txt`"", "--capture-wav", "`"$run\audio.wav`"",
                  "--memcard-dir", "`"$run\memcards`"")
        # Recomp Achievements Test Mode: the draft list, unlocks go to achievements.log.
        $env:RL_ACH_TEST = Join-Path $Root "docs\achievements\koudelka.json"
        $env:RL_ACH_TEST_LOG = Join-Path $run "achievements.log"
        try {
            $p = Start-Process -FilePath $exePath -ArgumentList $gargs -WorkingDirectory (Split-Path $exePath) `
                -RedirectStandardError "$run\stderr.log" -RedirectStandardOutput "$run\stdout.log" -Wait -PassThru -WindowStyle Hidden
        } finally { Remove-Item Env:RL_ACH_TEST, Env:RL_ACH_TEST_LOG -ErrorAction SilentlyContinue }
        if ($p.ExitCode -ne 0) { Get-Content "$run\stderr.log" -Tail 20 | Write-Host; throw "game exit $($p.ExitCode)" }

        $ach = Join-Path $run "achievements.log"
        if (-not (Test-Path $ach) -or -not (Select-String -Quiet -Path $ach -Pattern 'from event "new_game"')) {
            throw "achievements: no new_game unlock in $ach"
        }
        Write-Host "  achievements: new_game unlocked (Test Mode)"

        $pngs = @(Get-ChildItem "$run\frames" -Recurse -Filter *.png)
        $want = [math]::Floor($Frames / 600) - 1
        if ($pngs.Count -lt $want) { throw "only $($pngs.Count) frames captured (want >= $want)" }
        Write-Host "  frames captured: $($pngs.Count)"

        $native = $null
        if (Test-Path $report) {
            $native = (Get-Content $report -Raw | ConvertFrom-Json).native_share.native_percent
        }
        if ($null -eq $native) { throw "no native_percent in $report" }
        Write-Host ("  native: {0:N3}%" -f $native)
        if ($native -lt $MinNative) { throw "native $native% < $MinNative%" }

        $rms = python -c "import wave,struct,sys,math;w=wave.open(sys.argv[1]);n=w.getnframes();d=w.readframes(n);s=struct.unpack('<%dh'%(len(d)//2),d[:len(d)//2*2]);print(int(math.sqrt(sum(x*x for x in s[::7])/max(1,len(s[::7])))))" "$run\audio.wav"
        Assert-Exit "wav read"
        Write-Host "  audio RMS: $rms"
        if ([int]$rms -lt 50) { throw "audio looks silent (RMS $rms)" }

        # The run must leave the title screen: the last frame may not look like frame 1800 (title).
        $sorted = $pngs | Sort-Object Name
        $title = $sorted | Where-Object Name -match '0*1800\.' | Select-Object -First 1
        if ($title) {
            $diff = python -c "import sys;from PIL import Image,ImageChops,ImageStat;a,b=(Image.open(p).convert('L').resize((160,120)) for p in sys.argv[1:]);print(int(sum(ImageStat.Stat(ImageChops.difference(a,b)).mean)))" $title.FullName $sorted[-1].FullName
            Assert-Exit "frame compare"
            Write-Host "  last frame vs title frame: mean diff $diff"
            if ([int]$diff -lt 8) { throw "the game seems stuck on the title screen (diff $diff)" }
        }
        $sheet = Join-Path $run "frames_sheet.png"
        python -I tools\debug\sheet.py $sheet 4 ($pngs | Sort-Object Name | ForEach-Object FullName) | Out-Null
        if (Test-Path $sheet) { Write-Host "  contact sheet: $sheet (local only, do not commit)" }
    }
}

Write-Host ""
$results | Format-Table -AutoSize | Out-String | Write-Host
if ($results.Result -contains "FAIL") { exit 1 }
exit 0
