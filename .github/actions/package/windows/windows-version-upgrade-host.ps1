param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][string]$ChildScript
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_OS -ne 'Windows' -or
    $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or $env:GITHUB_REPOSITORY -ne 'KingPrivet/AeroLauncher') {
    throw 'The v1.0.0 migration requires its own disposable GitHub-hosted Windows runner'
}
$Installer = (Resolve-Path $Installer).Path
$ChildScript = (Resolve-Path $ChildScript).Path
if (!(Test-Path $Installer -PathType Leaf) -or (Get-Item $Installer).Length -le 0 -or
    (Get-Item $Installer).VersionInfo.FileVersion -ne '1.0.1.0') {
    throw 'The matching CI run did not provide the new installer'
}

# Public owner release. Validate pinned expectations, not merely a hash
# supplied alongside whichever binary happens to be returned at runtime.
$oldUrl = 'https://github.com/KingPrivet/AeroLauncher/releases/download/v1.0.0/AeroLauncher-Setup.exe'
$oldHash = 'dbb2f0a53f45e328a66bc7c1f7221a8b3755e91658e1590018bfff2cb9513b0e'
$release = Invoke-RestMethod -Uri 'https://api.github.com/repos/KingPrivet/AeroLauncher/releases/tags/v1.0.0' -Headers @{ Accept = 'application/vnd.github+json'; 'User-Agent' = 'AeroLauncher-upgrade-fixture' } -TimeoutSec 60
if ($release.id -ne 486001808 -or $release.tag_name -ne 'v1.0.0' -or $release.draft -or $release.prerelease) {
    throw 'The published v1.0.0 release metadata changed'
}
$assets = @($release.assets | Where-Object { $_.name -ceq 'AeroLauncher-Setup.exe' })
if ($assets.Count -ne 1 -or $assets[0].id -ne 895782471 -or $assets[0].size -ne 19470215 -or
    $assets[0].state -ne 'uploaded' -or $assets[0].digest -cne "sha256:$oldHash" -or $assets[0].browser_download_url -cne $oldUrl) {
    throw 'The v1.0.0 installer is not the previously verified published asset'
}

$unique = [guid]::NewGuid().ToString('N')
$root = Join-Path $env:SystemDrive "AeroUpgrade-$unique"
$name = 'aerotest' + $unique.Substring(0, 10)
$account = $null
$child = $null
$password = ConvertTo-SecureString ("aA9!" + [guid]::NewGuid().ToString('N')) -AsPlainText -Force
try {
    New-Item $root -ItemType Directory | Out-Null
    $oldInstaller = Join-Path $root 'old.exe'
    Invoke-WebRequest -Uri $oldUrl -OutFile $oldInstaller -TimeoutSec 120 -MaximumRedirection 5
    if ((Get-Item $oldInstaller).Length -ne 19470215 -or
        (Get-FileHash $oldInstaller -Algorithm SHA256).Hash -ine $oldHash) {
        throw 'Published v1.0.0 installer SHA256 or byte count failed verification'
    }
    # The old release tag is v1.0.0 but its original PE metadata is 12.0.0.0.
    if ((Get-Item $oldInstaller).VersionInfo.FileVersion -ne '12.0.0.0' -or
        (Get-Item $oldInstaller).VersionInfo.ProductName -ne 'Aero Launcher') {
        throw 'Unexpected v1.0.0 embedded version or product name'
    }
    Copy-Item $Installer (Join-Path $root 'new.exe')
    Copy-Item $ChildScript (Join-Path $root 'test.ps1')
    $account = New-LocalUser -Name $name -Password $password -Description 'Disposable Aero version-upgrade test'
    $usersGroup = Get-LocalGroup -SID 'S-1-5-32-545'
    if (!(@(Get-LocalGroupMember $usersGroup.Name | Where-Object { $_.SID -eq $account.SID }).Count)) {
        Add-LocalGroupMember -Group $usersGroup.Name -Member $account
    }
    # The standard-user test account can read, but not modify, this payload.
    $acl = Get-Acl -LiteralPath $root
    $acl.SetAccessRuleProtection($true, $false)
    foreach ($pair in @(
        @([System.Security.Principal.SecurityIdentifier]::new('S-1-5-18'), 'FullControl'),
        @([System.Security.Principal.SecurityIdentifier]::new('S-1-5-32-544'), 'FullControl'),
        @([System.Security.Principal.WindowsIdentity]::GetCurrent().User, 'FullControl'),
        @($account.SID, 'ReadAndExecute')
    )) {
        $rule = [System.Security.AccessControl.FileSystemAccessRule]::new(
            $pair[0], [System.Security.AccessControl.FileSystemRights]$pair[1],
            [System.Security.AccessControl.InheritanceFlags]'ContainerInherit,ObjectInherit',
            [System.Security.AccessControl.PropagationFlags]::None,
            [System.Security.AccessControl.AccessControlType]::Allow)
        $acl.AddAccessRule($rule)
    }
    Set-Acl -LiteralPath $root -AclObject $acl

    # Load a brand-new local profile and run the test at that standard user's
    # privilege level. Explicitly construct the environment: do not inherit
    # workflow tokens, secrets, SDK paths, checkout credentials or runner state.
    # The temporary local password goes only to the OS logon API, not arguments,
    # environment, installer, transcript or an external endpoint.
    $profile = Join-Path "$env:SystemDrive\Users" $name
    $psi = [System.Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = (Get-Command pwsh -ErrorAction Stop).Source
    $psi.WorkingDirectory = $root
    $psi.UseShellExecute = $false
    $psi.UserName = $name
    $psi.Domain = $env:COMPUTERNAME
    $psi.Password = $password
    $psi.LoadUserProfile = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $psi.Environment.Clear()
    foreach ($key in @('SystemRoot','windir','SystemDrive','ComSpec','PATHEXT','ProgramData','ProgramFiles','ProgramFiles(x86)','CommonProgramFiles','PUBLIC','COMPUTERNAME')) {
        $value = [Environment]::GetEnvironmentVariable($key)
        if ($value) { $psi.Environment[$key] = $value }
    }
    $psi.Environment['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    $psi.Environment['USERNAME'] = $name
    $psi.Environment['USERDOMAIN'] = $env:COMPUTERNAME
    $psi.Environment['USERPROFILE'] = $profile
    $psi.Environment['HOMEDRIVE'] = $env:SystemDrive
    $psi.Environment['HOMEPATH'] = "\Users\$name"
    $psi.Environment['APPDATA'] = Join-Path $profile 'AppData\Roaming'
    $psi.Environment['LOCALAPPDATA'] = Join-Path $profile 'AppData\Local'
    $psi.Environment['TEMP'] = Join-Path $profile 'AppData\Local\Temp'
    $psi.Environment['TMP'] = $psi.Environment['TEMP']
    $psi.Environment['POWERSHELL_TELEMETRY_OPTOUT'] = '1'
    foreach ($arg in @('-NoLogo','-NoProfile','-NonInteractive','-File',(Join-Path $root 'test.ps1'),
                       '-FixtureRoot',$root,'-ExpectedSid',$account.SID.Value,'-ExpectedName',$name)) {
        $psi.ArgumentList.Add($arg)
    }
    $child = [System.Diagnostics.Process]::Start($psi)
    $outTask = $child.StandardOutput.ReadToEndAsync()
    $errTask = $child.StandardError.ReadToEndAsync()
    if (!$child.WaitForExit(600000)) { throw 'Version migration test timed out' }
    $output = $outTask.GetAwaiter().GetResult()
    $errors = $errTask.GetAwaiter().GetResult()
    Write-Host $output
    if ($child.ExitCode -ne 0) { throw "Non-elevated migration test failed ($($child.ExitCode)): $errors" }
    if ($output -notmatch '(?m)^AERO_VERSION_MIGRATION_OK\s*$') { throw 'Missing migration completion marker' }
} finally {
    if ($child) {
        if (!$child.HasExited) { $child.Kill($true); $child.WaitForExit() }
        $child.Dispose()
    }
    if ($account) { Remove-LocalUser -SID $account.SID -ErrorAction SilentlyContinue }
    if (Test-Path $root) { Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue }
    $password.Dispose()
}
