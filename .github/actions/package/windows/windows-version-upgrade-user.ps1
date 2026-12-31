param(
    [Parameter(Mandatory)][string]$FixtureRoot,
    [Parameter(Mandatory)][string]$ExpectedSid,
    [Parameter(Mandatory)][string]$ExpectedName
)
$ErrorActionPreference = 'Stop'
$identity = [System.Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [System.Security.Principal.WindowsPrincipal]::new($identity)
if ($identity.User.Value -cne $ExpectedSid -or $ExpectedName -cnotmatch '^aerotest[0-9a-f]{10}$' -or
    $env:USERNAME -cne $ExpectedName -or $principal.IsInRole([System.Security.Principal.WindowsBuiltInRole]::Administrator) -or
    $FixtureRoot -cnotmatch '^[A-Za-z]:\\AeroUpgrade-[0-9a-f]{32}$') {
    throw 'Refusing to run installers outside the expected non-administrator fixture identity'
}
if (@(Get-ChildItem Env: | Where-Object { $_.Name -match '^(GITHUB_|ACTIONS_|RUNNER_|GH_TOKEN$)|SECRET|TOKEN|PASSWORD|CREDENTIAL' }).Count -ne 0) {
    throw 'Workflow credentials or environment unexpectedly inherited'
}
$actualProfile = (Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$ExpectedSid").ProfileImagePath
if ($actualProfile -ine $env:USERPROFILE -or !(Test-Path $actualProfile -PathType Container)) {
    throw 'The isolated local profile was not loaded'
}
New-Item $env:TEMP -ItemType Directory -Force | Out-Null
Set-Location $FixtureRoot
$installDir = Join-Path $env:LOCALAPPDATA 'Programs\AeroLauncher'
$regBase = 'HKCU:\Software\Classes'
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\AeroLauncher'
$oldCommand = '"' + (Join-Path $installDir 'aerolauncher.exe') + '" "%1"'
$foreignCommand = '"C:\AeroFixture\OtherLauncher.exe" "%1"'
$schemes = @('curseforge','modrinth','prismlauncher','aerolauncher')
function Read-Protocol([string]$Scheme) {
    $path = "$regBase\$Scheme\shell\open\command"
    if (Test-Path $path) { return (Get-Item $path).GetValue('') }
    return $null
}
function Invoke-Installer([string]$File, [string]$Arguments) {
    $p = Start-Process -FilePath $File -ArgumentList $Arguments -PassThru
    try {
        if (!$p.WaitForExit(180000)) { throw "Installer timed out: $File" }
        if ($p.ExitCode -ne 0) { throw "Installer failed: $($p.ExitCode)" }
    } finally {
        if (!$p.HasExited) { $p.Kill($true); $p.WaitForExit() }
        $p.Dispose()
    }
}
if ((Test-Path $installDir) -or (Test-Path $uninstallKey) -or (Test-Path 'HKCU:\Software\AeroLauncher')) {
    throw 'Fixture profile is not clean'
}
foreach ($scheme in $schemes) {
    if (Test-Path "$regBase\$scheme") { throw "Unexpected existing fixture registration $scheme" }
}
$oldFile = Join-Path $FixtureRoot 'old.exe'
$newFile = Join-Path $FixtureRoot 'new.exe'
# Check the pinned old bytes again inside the non-admin process before use.
if ((Get-Item $oldFile).Length -ne 19470215 -or
    (Get-FileHash $oldFile -Algorithm SHA256).Hash -ine 'dbb2f0a53f45e328a66bc7c1f7221a8b3755e91658e1590018bfff2cb9513b0e') {
    throw 'Old fixture bytes changed before execution'
}
Invoke-Installer $oldFile '/S /NoShortcuts'
$exe = Join-Path $installDir 'aerolauncher.exe'
if (!(Test-Path $exe -PathType Leaf) -or !(Test-Path "$installDir\uninstall.exe" -PathType Leaf) -or
    !(Test-Path $uninstallKey) -or (Get-Item $exe).VersionInfo.FileVersion -ne '12.0.0.0') {
    throw 'The real v1.0.0 release was not installed with its original version'
}
foreach ($scheme in $schemes) {
    if ((Read-Protocol $scheme) -ne $oldCommand) { throw "Real v1.0.0 did not create its expected $scheme registration" }
}
# Simulate the user selecting a different Modrinth handler after installing v1.0.0.
Set-Item "$regBase\modrinth\shell\open\command" -Value $foreignCommand
# Entirely synthetic data in the disposable user's real roaming data location.
$dataDir = Join-Path $env:APPDATA 'AeroLauncher'
$fixtureWorld = Join-Path $dataDir 'instances\ReviewFixture\.minecraft\saves\ReviewWorld'
New-Item $fixtureWorld -ItemType Directory -Force | Out-Null
$sentinel = Join-Path $fixtureWorld 'test-only.txt'
Set-Content -LiteralPath $sentinel -Value 'Synthetic world retention marker' -Encoding ascii
$config = Join-Path $dataDir 'aerolauncher.cfg'
Set-Content -LiteralPath $config -Value @('[General]','ConfigVersion=1.3','ApplicationTheme=frutiger_aero') -Encoding ascii
$worldHash = (Get-FileHash $sentinel).Hash
$configHash = (Get-FileHash $config).Hash
$oldExeHash = (Get-FileHash $exe).Hash
function Assert-UserData {
    if (!(Test-Path $sentinel -PathType Leaf) -or !(Test-Path $config -PathType Leaf) -or
        (Get-FileHash $sentinel).Hash -ne $worldHash -or (Get-FileHash $config).Hash -ne $configHash) {
        throw 'Upgrade or uninstall changed the fixture user data'
    }
}
Invoke-Installer $newFile '/S /NoShortcuts'
if (!(Test-Path $exe -PathType Leaf) -or (Get-Item $exe).VersionInfo.FileVersion -ne '1.0.1.0' -or
    (Get-FileHash $exe).Hash -eq $oldExeHash -or (Get-ItemProperty $uninstallKey).DisplayVersion -ne '1.0.1') {
    throw 'Upgrade did not replace v1.0.0 with version 1.0.1'
}
foreach ($file in @('uninstall.exe','vcruntime140.dll','msvcp140.dll','platforms\qwindows.dll','jars\NewLaunch.jar')) {
    if (!(Test-Path (Join-Path $installDir $file) -PathType Leaf)) { throw "Upgrade is missing $file" }
}
if ((Read-Protocol 'curseforge') -or (Read-Protocol 'prismlauncher') -or
    (Read-Protocol 'modrinth') -ne $foreignCommand -or (Read-Protocol 'aerolauncher') -ne $oldCommand) {
    throw 'Upgrade did not remove obsolete Aero commands and preserve the changed handler'
}
Assert-UserData
Invoke-Installer "$installDir\uninstall.exe" "/S _?=$installDir"
if ((Test-Path $exe) -or (Test-Path $uninstallKey) -or (Read-Protocol 'aerolauncher') -or
    (Read-Protocol 'modrinth') -ne $foreignCommand -or (Read-Protocol 'curseforge') -or (Read-Protocol 'prismlauncher')) {
    throw 'Uninstall after migration left stale Aero commands or changed a foreign handler'
}
Assert-UserData
Write-Output 'AERO_VERSION_MIGRATION_OK'
