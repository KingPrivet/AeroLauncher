param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][string]$Version
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_OS -ne 'Windows' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'This registry/installer test requires a disposable GitHub-hosted Windows runner'
}
$Installer = (Resolve-Path $Installer).Path
$installDir = Join-Path $env:LOCALAPPDATA 'Programs\AeroLauncher'
$regBase = 'HKCU:\Software\Classes'
$schemes = @('curseforge', 'modrinth', 'prismlauncher', 'aerolauncher')
$thirdParty = '"C:\AeroTest\OtherLauncher.exe" "%1"'
$owned = '"' + (Join-Path $installDir 'aerolauncher.exe') + '" "%1"'
if ((Test-Path $installDir) -or (Test-Path 'HKCU:\Software\AeroLauncher')) {
    throw 'Runner has an existing AeroLauncher installation'
}
foreach ($scheme in $schemes) {
    if (Test-Path "$regBase\$scheme") { throw "Runner already has protocol $scheme" }
}
function Set-Protocol([string]$Scheme, [string]$Command) {
    $base = "$regBase\$Scheme"
    New-Item "$base\shell\open\command" -Force | Out-Null
    New-ItemProperty $base -Name 'URL Protocol' -Value '' -PropertyType String -Force | Out-Null
    Set-Item "$base\shell\open\command" -Value $Command
}
function Read-Protocol([string]$Scheme) {
    $path = "$regBase\$Scheme\shell\open\command"
    if (Test-Path $path) { return (Get-Item $path).GetValue('') }
    return $null
}
function Invoke-CheckedProcess([string]$File, [string]$Arguments) {
    $process = Start-Process -FilePath $File -ArgumentList $Arguments -PassThru
    try {
        if (!$process.WaitForExit(180000)) { throw "Timed out: $File" }
        if ($process.ExitCode -ne 0) { throw "$File exited $($process.ExitCode)" }
    } finally {
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
    }
}
function Assert-Protocols {
    foreach ($scheme in @('curseforge', 'modrinth')) {
        if ((Read-Protocol $scheme) -ne $thirdParty) { throw "$scheme was overwritten" }
    }
    if (Read-Protocol 'prismlauncher') { throw 'Legacy Aero command was not cleaned up' }
}
function Assert-Installed {
    foreach ($name in @('aerolauncher.exe', 'uninstall.exe', 'msvcp140.dll', 'vcruntime140.dll', 'platforms\qwindows.dll', 'jars\NewLaunch.jar', 'jars\NewLaunchLegacy.jar', 'jars\JavaCheck.jar')) {
        if (!(Test-Path (Join-Path $installDir $name) -PathType Leaf)) { throw "Installed package is missing $name" }
    }
    if (Test-Path (Join-Path $installDir 'aerolauncher_updater.exe')) { throw 'Unexpected updater' }
    $installedVersion = (Get-Item "$installDir\aerolauncher.exe").VersionInfo.FileVersion
    if ($installedVersion -notlike "$Version*") { throw "Installed version $installedVersion != $Version" }
}
$profileDir = Join-Path $env:RUNNER_TEMP "aero-smoke-$([guid]::NewGuid())"
New-Item $profileDir -ItemType Directory | Out-Null
@'
[General]
ConfigVersion=1.3
Language=en_US
ApplicationTheme=frutiger_aero
IconTheme=pe_colored
AutomaticJavaDownload=true
AutomaticJavaSwitch=true
UserAskedAboutAutomaticJavaDownload=true
'@ | Set-Content (Join-Path $profileDir 'aerolauncher.cfg') -Encoding ascii
$sentinel = Join-Path $profileDir 'keep-this-data.txt'
Set-Content $sentinel 'test: preserve user data'
$app = $null
try {
    Set-Protocol 'curseforge' $thirdParty
    Set-Protocol 'modrinth' $thirdParty
    Set-Protocol 'prismlauncher' $owned
    Invoke-CheckedProcess $Installer '/S /NoShortcuts'
    Assert-Installed
    Assert-Protocols
    if ((Read-Protocol 'aerolauncher') -ne $owned) { throw 'Aero scheme not installed' }

    # Use the installed libraries and Qt plugins, not the SDK on PATH.
    $env:PATH = "$installDir;$env:SystemRoot\System32;$env:SystemRoot"
    Remove-Item Env:QT_PLUGIN_PATH, Env:QT_QPA_PLATFORM_PLUGIN_PATH, Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
    $app = Start-Process -FilePath "$installDir\aerolauncher.exe" -WorkingDirectory $installDir -ArgumentList "--dir `"$profileDir`" --alive" -PassThru
    $ready = Join-Path $profileDir 'main.ready'
    $deadline = (Get-Date).AddSeconds(90)
    while (!(Test-Path $ready)) {
        if ($app.HasExited) { throw "Launcher exited prematurely: $($app.ExitCode)" }
        if ((Get-Date) -ge $deadline) { throw 'Main window did not finish startup' }
        Start-Sleep -Milliseconds 250
    }
    if (!(Test-Path (Join-Path $profileDir 'live.check'))) { throw 'Missing early liveness marker' }
    $report = ConvertFrom-StringData (Get-Content $ready -Raw)
    if ($report.title -notlike 'Aero Launcher*' -or $report.version -ne $Version -or $report.theme -ne 'frutiger_aero' -or $report.stylesheet -ne 'yes') {
        throw "Unexpected main-window readiness: $(Get-Content $ready -Raw)"
    }
    Start-Sleep -Seconds 2
    if ($app.HasExited) { throw 'Launcher crashed after creating its main window' }
    $app.Kill()
    $app.WaitForExit()
    $app.Dispose()
    $app = $null

    Invoke-CheckedProcess $Installer '/S /NoShortcuts'
    Assert-Installed
    Assert-Protocols
    if ((Read-Protocol 'aerolauncher') -ne $owned) { throw 'Aero scheme not reinstalled' }

    # User subsequently changed the Aero scheme handler: do not touch it.
    Set-Protocol 'aerolauncher' $thirdParty
    Invoke-CheckedProcess "$installDir\uninstall.exe" "/S _?=$installDir"
    if (Test-Path "$installDir\aerolauncher.exe") { throw 'Uninstall left the executable' }
    Assert-Protocols
    if ((Read-Protocol 'aerolauncher') -ne $thirdParty) { throw 'Uninstall changed the user-selected handler' }
    if ((Get-Content $sentinel -Raw).Trim() -ne 'test: preserve user data') { throw 'User data did not survive' }

    # A fresh reinstall may not overwrite that handler either.
    Invoke-CheckedProcess $Installer '/S /NoShortcuts'
    Assert-Installed
    if ((Read-Protocol 'aerolauncher') -ne $thirdParty) { throw 'Aero install overwrote a handler' }
    Invoke-CheckedProcess "$installDir\uninstall.exe" "/S _?=$installDir"
    if ((Read-Protocol 'aerolauncher') -ne $thirdParty) { throw 'Uninstall overwrote a handler' }
    Assert-Protocols
} finally {
    if ($app) {
        if (!$app.HasExited) { $app.Kill(); $app.WaitForExit() }
        $app.Dispose()
    }
    # Only fixture keys on the disposable runner.
    foreach ($scheme in $schemes) {
        Remove-Item "$regBase\$scheme" -Recurse -Force -ErrorAction SilentlyContinue
    }
}
