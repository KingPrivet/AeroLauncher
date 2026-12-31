param(
    [switch]$Force,
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build'),
    [string]$Cmake = 'cmake',
    [string]$MakeNsis = 'makensis'
)
$ErrorActionPreference = 'Stop'
$Root = $PSScriptRoot
$target = Join-Path $Root 'AeroLauncher-Setup.exe'
if ((Test-Path $target) -and !$Force) { throw 'Use -Force to replace the existing installer after a successful build' }
$stage = Join-Path $Root ('.windows-staging-' + [guid]::NewGuid().ToString())
function Require-Success([string]$Step) {
    if ($LASTEXITCODE -ne 0) { throw "$Step failed ($LASTEXITCODE)" }
}
Push-Location $Root
try {
    & $Cmake --preset default -B $BuildDir -D BUILD_TESTING=ON -D Launcher_ALLOW_BUILTIN_UPDATER=OFF
    Require-Success 'Configure'
    & $Cmake --build $BuildDir --config Release --parallel
    Require-Success 'Compile'
    $env:QT_QPA_PLATFORM = 'offscreen'
    & ctest --test-dir $BuildDir -C Release --output-on-failure --no-tests=error
    Require-Success 'Tests'
    New-Item "$stage/install" -ItemType Directory -Force | Out-Null
    & $Cmake --install $BuildDir --config Release --prefix "$stage/install"
    Require-Success 'Stage'
    $nsisScript = (Resolve-Path (Join-Path $BuildDir 'program_info/win_install.nsi')).Path
    Push-Location "$stage/install"
    try {
        & $MakeNsis -NOCD $nsisScript
        Require-Success 'Installer'
    } finally { Pop-Location }
    $new = Join-Path $stage 'AeroLauncher-Setup.exe'
    if (!(Test-Path $new -PathType Leaf) -or (Get-Item $new).Length -eq 0) { throw 'Missing installer' }
    Copy-Item $new $target -Force:$Force
    Write-Host "Built installer: $target"
} finally {
    Pop-Location
    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
}
