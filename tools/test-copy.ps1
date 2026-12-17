# Monta a cópia de teste do pacote do jogador a partir da main (ou de outra ref).
#
#   powershell -ExecutionPolicy Bypass -File tools\test-copy.ps1 [-Ref origin/main] [-Clean] [-Zip]
#
# Resultado em $env:USERPROFILE\KoudelkaPC-Test:
#   src\        worktree do git na ref pedida (com submódulos), onde o launcher e o kdtool são compilados
#   KoudelkaPC\ pacote do jogador (o mesmo do release), pronto para instalar com os seus discos
#   test-copy.log
# Sem -Clean, o pacote é atualizado por cima (como uma atualização do RecompLauncher): saves,
# settings.toml e disc\ ficam. Com -Clean, a pasta KoudelkaPC\ é apagada antes (instalação do zero).
# Nada aqui é versionado; a pasta fica fora do repositório.
param(
    [string]$Ref = "origin/main",
    [string]$Dest = (Join-Path $env:USERPROFILE "KoudelkaPC-Test"),
    [switch]$Clean,
    [switch]$Zip
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$src = Join-Path $Dest "src"
$pkg = Join-Path $Dest "KoudelkaPC"
$log = Join-Path $Dest "test-copy.log"
New-Item -ItemType Directory -Force $Dest | Out-Null
Set-Content -Path $log -Value "test-copy $Ref $(Get-Date -Format s)" -Encoding utf8

function Run([string]$What, [scriptblock]$Cmd) {
    Write-Host "== $What"
    Add-Content -Path $log -Value "== $What" -Encoding utf8
    & $Cmd *>> $log
    if ($LASTEXITCODE -ne 0) { throw "$What falhou (exit $LASTEXITCODE); veja o fim de $log" }
}

if (-not $env:PSXRECOMP_TOOLCHAIN_DIR) {
    $env:PSXRECOMP_TOOLCHAIN_DIR = "$env:USERPROFILE\.local\share\retcomm\toolchains\cmake-clang-v1\latest"
    $env:Path = "$env:LOCALAPPDATA\Programs\Python\Python314;$env:PSXRECOMP_TOOLCHAIN_DIR\bin;$env:Path"
}

Run "git fetch" { git -C $repo fetch origin main --tags }
if (Test-Path (Join-Path $src ".git")) {
    Run "checkout $Ref" { git -C $src checkout --detach --force $Ref }
} else {
    Run "worktree $Ref" { git -C $repo worktree add --force --detach $src $Ref }
}
Run "submódulos" { git -C $src submodule update --init --recursive }

Push-Location $src
try {
    Run "kdtool" {
        cmake -S tools/kdtool -B build/kdtool -G Ninja -DCMAKE_C_COMPILER=clang
        if ($LASTEXITCODE -eq 0) { cmake --build build/kdtool }
    }
    Run "launcher" {
        cmake -S tools/launcher -B build/launcher -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
            -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$env:PSXRECOMP_TOOLCHAIN_DIR\deps"
        if ($LASTEXITCODE -eq 0) { cmake --build build/launcher }
    }
    if ($Clean -and (Test-Path $pkg)) {
        Write-Host "== apagando $pkg"
        Remove-Item -Recurse -Force $pkg
    }
    # Reaproveita o libwebp já baixado pelo build de release do repositório principal, se houver.
    $webp = Join-Path $repo "build\release\_deps\psx_libwebp-src"
    $pkgArgs = @("tools\launcher\package.py", $pkg)
    if (Test-Path $webp) { $pkgArgs += @("--webp", $webp) }
    if ($Zip) { $pkgArgs += "--zip" }
    Run "package.py" { python @pkgArgs }
} finally {
    Pop-Location
}

$rev = (git -C $src rev-parse --short HEAD).Trim()
Write-Host "ok: $pkg ($Ref = $rev). Rode 'Koudelka Launcher.exe' de lá para testar como jogador."
