$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build\app"
$InstallDir = Join-Path $Root "install"
$Cmake = "C:\Qt\Tools\CMake_64\bin\cmake.exe"
$MakeNsis = "C:\Program Files (x86)\NSIS\makensis.exe"

$env:PATH = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;C:\Qt\6.11.2\mingw_64\bin;" + $env:PATH

# Check if CMakeCache points to a moved/old path; if so, reconfigure cleanly for current folder
$cacheFile = Join-Path $BuildDir "CMakeCache.txt"
$needsConfigure = $true
if (Test-Path $cacheFile) {
    $cacheText = Get-Content $cacheFile -Raw
    $expectedSrc = ($Root -replace '\\', '/')
    if ($cacheText -match [regex]::Escape("CMAKE_HOME_DIRECTORY:INTERNAL=$expectedSrc")) {
        $needsConfigure = $false
    }
}

if ($needsConfigure) {
    Write-Host "==> Project folder moved — reconfiguring CMake for $Root..." -ForegroundColor Yellow
    if (Test-Path $BuildDir) {
        Remove-Item $BuildDir -Recurse -Force
    }
    $pkgconfItem = Get-ChildItem (Join-Path $Root "cmake\vcpkg\downloads\tools\msys2") -Recurse -Filter pkgconf.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    $pkgconf = if ($pkgconfItem) { $pkgconfItem.FullName } else { "" }
    $vcpkgRoot = (Join-Path $Root "build\vcpkg_installed\x64-mingw-dynamic") -replace '\\', '/'
    $netAuthRoot = (Join-Path $Root "build\qtnetworkauth-install") -replace '\\', '/'
    $env:PKG_CONFIG_PATH = Join-Path $Root "build\vcpkg_installed\x64-mingw-dynamic\lib\pkgconfig"

    & $Cmake `
        -S $Root `
        -B $BuildDir `
        -G Ninja `
        -DCMAKE_BUILD_TYPE=Release `
        -DBUILD_TESTING=OFF `
        -DLauncher_BUILD_PLATFORM=windows-mingw-x64 `
        -DPKG_CONFIG_EXECUTABLE="$pkgconf" `
        -DQt6NetworkAuth_DIR="$netAuthRoot/lib/cmake/Qt6NetworkAuth" `
        -DCMAKE_PREFIX_PATH="C:/Qt/6.11.2/mingw_64;$netAuthRoot;$vcpkgRoot" `
        -DCMAKE_INSTALL_PREFIX="$($InstallDir -replace '\\', '/')"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "==> [1/3] Compiling Aero Launcher..." -ForegroundColor Cyan
& $Cmake --build $BuildDir --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> [2/3] Updating install folder..." -ForegroundColor Cyan
Copy-Item (Join-Path $BuildDir "aerolauncher.exe") $InstallDir -Force
Copy-Item (Join-Path $BuildDir "aerolauncher_filelink.exe") $InstallDir -Force
if (Test-Path (Join-Path $BuildDir "jars")) {
    Copy-Item (Join-Path $BuildDir "jars\*") (Join-Path $InstallDir "jars\") -Force
}

if (Test-Path $MakeNsis) {
    Write-Host "==> [3/3] Rebuilding AeroLauncher-Setup.exe..." -ForegroundColor Cyan
    Push-Location $InstallDir
    try {
        & $MakeNsis win_install.nsi
    } finally {
        Pop-Location
    }
    Write-Host "Done! Installer: $(Join-Path $Root 'AeroLauncher-Setup.exe')" -ForegroundColor Green
} else {
    Write-Host "Done! Executable: $(Join-Path $InstallDir 'aerolauncher.exe')" -ForegroundColor Green
}
