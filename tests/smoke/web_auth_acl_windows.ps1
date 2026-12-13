<#
.SYNOPSIS
    Verify the Windows authenticated Web data directory uses private DACLs.

.DESCRIPTION
    Runs the real web_auth.exe on a real NTFS host and checks:
      - the data directory and users/sessions files have protected DACLs;
      - only the process user, LOCAL SYSTEM and Administrators are granted;
      - an existing directory with an inherited Users ACE is replaced;
      - an existing permissive users.tsv/sessions.tsv is replaced on rewrite;
      - no .tmp-* file is left behind;
      - a second standard local user cannot read either private file.

    This is a real Windows NTFS runtime test, not a GUI or shared-core test.
    It fails closed when the host cannot create a second local user or the
    second-user probe cannot be executed.
#>
[CmdletBinding()]
param(
    [string]$BinDir,
    [string]$OutDir
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location $Root
if (-not $BinDir) { $BinDir = Join-Path $Root 'build-win\web' }
if (-not $OutDir) { $OutDir = Join-Path $Root 'build-win\smoke\web-acl' }
New-Item -ItemType Directory -Force -Path $BinDir, $OutDir | Out-Null

if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    Write-Host 'SKIP Web auth ACL: this test requires a real Windows NTFS host.'
    exit 2
}

$principal = [System.Security.Principal.WindowsPrincipal]::new(
    [System.Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole(
        [System.Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'SKIP Web auth ACL: administrator rights are required to create the second-user probe.'
    exit 2
}

$currentSid = [System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$allowedSids = @($currentSid, 'S-1-5-18', 'S-1-5-32-544')
$script:Failures = @()
$script:Server = $null
$script:ProbeUser = $null
$script:TempRoot = $null
$script:ProbePort = 0
$script:UserName = 'alice'
$script:Password = 'NaxUI-Acl-Test-Password-2026!'
$script:ServerCounter = 0

function Fail([string]$Message) {
    Write-Host "FAIL $Message"
    $script:Failures += $Message
}

function Pass([string]$Message) {
    Write-Host "PASS $Message"
}

function Get-SidString([object]$IdentityReference) {
    if ($IdentityReference -is [System.Security.Principal.SecurityIdentifier]) {
        return $IdentityReference.Value
    }
    try {
        return $IdentityReference.Translate(
            [System.Security.Principal.SecurityIdentifier]).Value
    } catch {
        $value = [string]$IdentityReference.Value
        if ($value -match '^S-1-[0-9-]+$') { return $value }
        return $value
    }
}

function Assert-PrivateAcl([string]$Path, [string]$Label) {
    $acl = Get-Acl -LiteralPath $Path
    $rules = @($acl.GetAccessRules(
        $true, $true, [System.Security.Principal.SecurityIdentifier]))
    if (-not $acl.AreAccessRulesProtected) {
        Fail "${Label}: DACL is not protected from parent inheritance"
    } else {
        Pass "${Label}: DACL is protected"
    }
    if ($rules.Count -eq 0) {
        Fail "${Label}: DACL has no access rules"
    }
    $seenSids = @()
    foreach ($rule in $rules) {
        $sid = Get-SidString $rule.IdentityReference
        $seenSids += $sid
        if ($rule.IsInherited) {
            Fail "${Label}: inherited ACE present for $sid"
        }
        if ($rule.AccessControlType.ToString() -ne 'Allow') {
            Fail "${Label}: unexpected non-allow ACE for $sid"
        } elseif ($sid -notin $allowedSids) {
            Fail "${Label}: unexpected allow ACE for $sid"
        } else {
            Pass "${Label}: allow ACE for $sid"
        }
    }
    foreach ($required in $allowedSids) {
        if ($seenSids -notcontains $required) {
            Fail "${Label}: missing required allow ACE for $required"
        }
    }
}

function Test-AllowSid([string]$Path, [string]$Sid) {
    $acl = Get-Acl -LiteralPath $Path
    $rules = @($acl.GetAccessRules(
        $true, $true, [System.Security.Principal.SecurityIdentifier]))
    foreach ($rule in $rules) {
        if ($rule.AccessControlType.ToString() -eq 'Allow' -and
            (Get-SidString $rule.IdentityReference) -eq $Sid) {
            return $true
        }
    }
    return $false
}

function Grant-UsersFullControl([string]$Path, [bool]$Container) {
    $grant = if ($Container) {
        '*S-1-5-32-545:(OI)(CI)F'
    } else {
        '*S-1-5-32-545:F'
    }
    $output = & icacls $Path /grant $grant 2>&1
    $exitCode = $LASTEXITCODE
    if ($output) { $output | Out-File -LiteralPath (Join-Path $OutDir 'icacls.log') -Append -Encoding utf8 }
    if ($exitCode -ne 0) {
        throw "icacls failed to grant Users on ${Path}: $output"
    }
}

function Save-AclDump([string]$Path, [string]$Name) {
    $output = & icacls $Path 2>&1
    $exitCode = $LASTEXITCODE
    $output | Out-File -LiteralPath (Join-Path $OutDir "$Name.icacls.txt") -Encoding utf8
    $output | Out-File -LiteralPath (Join-Path $OutDir 'icacls.log') -Append -Encoding utf8
    if ($exitCode -ne 0) {
        Fail "icacls dump failed for ${Name}"
    }
}

function Assert-NoTempFiles([string]$DataDir) {
    $temps = @(Get-ChildItem -LiteralPath $DataDir -Force |
        Where-Object { $_.Name -like '*.tmp-*' })
    if ($temps.Count -ne 0) {
        Fail "temporary files remain: $($temps.Name -join ', ')"
    } else {
        Pass 'no .tmp-* files remain'
    }
}

function Wait-Until([scriptblock]$Condition, [int]$TimeoutMs, [string]$Message) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        if (& $Condition) { return $true }
        Start-Sleep -Milliseconds 100
    }
    Fail $Message
    return $false
}

function Start-AuthServer([string]$DataDir) {
    $script:ServerCounter += 1
    $stdout = Join-Path $OutDir ("server-{0}.out.txt" -f $script:ServerCounter)
    $stderr = Join-Path $OutDir ("server-{0}.err.txt" -f $script:ServerCounter)
    $listener = [System.Net.Sockets.TcpListener]::new(
        [System.Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $script:ProbePort = ([System.Net.IPEndPoint]$listener.LocalEndpoint).Port
    $listener.Stop()

    $env:NAXUI_WEB_AUTH_DIR = $DataDir
    $env:NAXUI_WEB_BOOTSTRAP_USER = $script:UserName
    $env:NAXUI_WEB_BOOTSTRAP_PASSWORD = $script:Password
    $process = Start-Process -FilePath $script:AuthExe -ArgumentList @($script:ProbePort) `
        -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $script:Server = $process
    for ($i = 0; $i -lt 200; $i++) {
        Start-Sleep -Milliseconds 100
        $code = & $script:Curl -s -o NUL -w '%{http_code}' `
            "http://127.0.0.1:$($script:ProbePort)/health" 2>$null
        if ($code -eq '200') {
            Pass (("server-{0} healthy on port {1}") -f $script:ServerCounter, $script:ProbePort)
            return $process
        }
        if ($process.HasExited) { break }
    }
    $serverOut = if (Test-Path -LiteralPath $stdout) { Get-Content -LiteralPath $stdout -Raw } else { '' }
    $serverErr = if (Test-Path -LiteralPath $stderr) { Get-Content -LiteralPath $stderr -Raw } else { '' }
    Fail (("server-{0} did not become healthy; stdout=$serverOut stderr=$serverErr") -f $script:ServerCounter)
    return $null
}

function Stop-AuthServer([System.Diagnostics.Process]$Process) {
    if ($Process -and -not $Process.HasExited) {
        Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
        try { $Process.WaitForExit(5000) } catch { }
    }
}

try {
    $script:AuthExe = Join-Path $BinDir 'web_auth.exe'
    if (-not (Test-Path -LiteralPath $script:AuthExe)) {
        & (Join-Path $Root 'scripts\build-web.ps1') `
            -Source 'tests/web_auth/web_auth.n' -Output $script:AuthExe
        if ($LASTEXITCODE -ne 0) { throw 'failed to build web_auth.exe' }
    }
    $script:Curl = (Get-Command curl.exe -ErrorAction SilentlyContinue).Source
    if (-not $script:Curl) { throw 'curl.exe is required for the Web auth ACL test' }

    $script:TempRoot = Join-Path ([System.IO.Path]::GetTempPath()) `
        ("naxui-web-auth-acl-" + [Guid]::NewGuid().ToString('N'))
    $dataDir = Join-Path $script:TempRoot 'data'
    New-Item -ItemType Directory -Force -Path $dataDir | Out-Null
    Grant-UsersFullControl $dataDir $true
    if (Test-AllowSid $dataDir 'S-1-5-32-545') {
        Pass 'pre-created auth directory has the inherited Users ACE fixture'
    } else {
        Fail 'failed to create the inherited Users ACE fixture on the auth directory'
    }
    Pass 'pre-created auth directory with an inherited Users ACE'

    $usersPath = Join-Path $dataDir 'users.tsv'
    $sessionsPath = Join-Path $dataDir 'sessions.tsv'
    $server = Start-AuthServer $dataDir
    if (-not $server) { throw 'first auth server failed to start' }
    if (-not (Wait-Until { Test-Path -LiteralPath $usersPath } 15000 'users.tsv was not created')) {
        throw 'users.tsv missing after first start'
    }
    if (-not (Wait-Until {
            (Test-Path -LiteralPath $sessionsPath) -and
            [System.IO.File]::ReadAllText($sessionsPath).Length -gt 0
        } 15000 'sessions.tsv was not created')) {
        throw 'sessions.tsv missing after first start'
    }
    Save-AclDump $dataDir 'first-data-dir'
    Save-AclDump $usersPath 'first-users'
    Save-AclDump $sessionsPath 'first-sessions'
    Assert-PrivateAcl $dataDir 'first data directory'
    Assert-PrivateAcl $usersPath 'first users.tsv'
    Assert-PrivateAcl $sessionsPath 'first sessions.tsv'
    $usersText = [System.IO.File]::ReadAllText($usersPath)
    if ($usersText -match [regex]::Escape($script:UserName + "`t")) {
        Pass 'bootstrap user row written to users.tsv'
    } else {
        Fail 'bootstrap user row missing from users.tsv'
    }
    if ($usersText -match [regex]::Escape($script:Password)) {
        Fail 'users.tsv contains the bootstrap password'
    } else {
        Pass 'users.tsv does not contain the bootstrap password'
    }
    Assert-NoTempFiles $dataDir
    Stop-AuthServer $server
    $script:Server = $null

    [System.IO.File]::WriteAllText($usersPath, '')
    Grant-UsersFullControl $usersPath $false
    Grant-UsersFullControl $sessionsPath $false
    Grant-UsersFullControl $dataDir $true
    foreach ($fixturePath in @($usersPath, $sessionsPath)) {
        if (Test-AllowSid $fixturePath 'S-1-5-32-545') {
            Pass "pre-created permissive Users ACE on $(Split-Path -Leaf $fixturePath)"
        } else {
            Fail "failed to create the permissive Users ACE fixture on $(Split-Path -Leaf $fixturePath)"
        }
    }
    Pass 'pre-created permissive existing users.tsv/sessions.tsv and directory ACLs'

    $server = Start-AuthServer $dataDir
    if (-not $server) { throw 'second auth server failed to start' }
    if (-not (Wait-Until {
            [System.IO.File]::ReadAllText($usersPath).Contains($script:UserName)
        } 15000 'users.tsv was not rewritten with the bootstrap user')) {
        throw 'users.tsv was not rewritten after restart'
    }
    if (-not (Wait-Until {
            [System.IO.File]::ReadAllText($sessionsPath).StartsWith('naxui-web-sessions-v1')
        } 15000 'sessions.tsv was not rewritten after restart')) {
        throw 'sessions.tsv was not rewritten after restart'
    }
    Assert-PrivateAcl $dataDir 'rewritten data directory'
    Assert-PrivateAcl $usersPath 'rewritten users.tsv'
    Assert-PrivateAcl $sessionsPath 'rewritten sessions.tsv'
    Save-AclDump $dataDir 'rewritten-data-dir'
    Save-AclDump $usersPath 'rewritten-users'
    Save-AclDump $sessionsPath 'rewritten-sessions'
    Assert-NoTempFiles $dataDir

    Grant-UsersFullControl $script:TempRoot $true
    $controlPath = Join-Path $script:TempRoot 'probe-control.txt'
    [System.IO.File]::WriteAllText($controlPath, 'CONTROL_OK')
    $aclAfterParentGrant = Get-Acl -LiteralPath $dataDir
    if ($aclAfterParentGrant.AreAccessRulesProtected) {
        Pass 'parent directory Users grant did not re-enable inheritance on data directory'
    } else {
        Fail 'parent directory Users grant made the data directory inheritable'
    }
    Assert-PrivateAcl $dataDir 'data directory after parent Users grant'
    Assert-PrivateAcl $usersPath 'users.tsv after parent Users grant'
    Assert-PrivateAcl $sessionsPath 'sessions.tsv after parent Users grant'

    $probeName = 'NaxUIACL' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
    $probePasswordText = 'NaxUI!' + [Guid]::NewGuid().ToString('N').Substring(0, 16) + 'aA1!'
    $probeSecure = ConvertTo-SecureString $probePasswordText -AsPlainText -Force
    $script:ProbeUser = New-LocalUser -Name $probeName -Password $probeSecure `
        -PasswordNeverExpires -AccountNeverExpires `
        -Description 'NaxUI Web auth ACL probe'
    $probeCredential = [System.Management.Automation.PSCredential]::new(
        $probeName, $probeSecure)
    $probeScript = Join-Path $script:TempRoot 'read-probe.ps1'
    $probeResult = Join-Path $script:TempRoot 'probe-result.txt'
    @'
param([string]$ControlPath, [string]$UsersPath, [string]$SessionsPath, [string]$ResultPath)
$ErrorActionPreference = 'Stop'
$lines = New-Object System.Collections.Generic.List[string]
try {
    $control = [IO.File]::ReadAllText($ControlPath)
    if ($control -eq 'CONTROL_OK') { $lines.Add('CONTROL_OK') }
    else { $lines.Add('CONTROL_MISMATCH') }
} catch {
    $lines.Add('CONTROL_DENIED ' + $_.Exception.GetType().FullName)
}
foreach ($path in @($UsersPath, $SessionsPath)) {
    try {
        [IO.File]::ReadAllText($path) | Out-Null
        $lines.Add('READ_OK ' + $path)
    } catch {
        $lines.Add('DENIED ' + $path + ' ' + $_.Exception.GetType().FullName)
    }
}
[IO.File]::WriteAllLines($ResultPath, $lines)
'@ | Set-Content -LiteralPath $probeScript -Encoding utf8
    $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $argLine = '-NoProfile -ExecutionPolicy Bypass -File "{0}" "{1}" "{2}" "{3}" "{4}"' -f
        $probeScript, $controlPath, $usersPath, $sessionsPath, $probeResult
    $probe = Start-Process -FilePath $powershell -Credential $probeCredential `
        -LoadUserProfile -WindowStyle Hidden -ArgumentList $argLine -Wait -PassThru
    if ($probe.ExitCode -ne 0) {
        Fail "second-user probe exited $($probe.ExitCode)"
    }
    if (-not (Test-Path -LiteralPath $probeResult)) {
        Fail 'second-user probe did not produce a result file'
    } else {
        $probeText = [System.IO.File]::ReadAllText($probeResult)
        if ($probeText -notmatch 'CONTROL_OK') {
            Fail "second-user probe could not read the control file: $probeText"
        } else {
            Pass 'second-user probe read the control file'
        }
        foreach ($privatePath in @($usersPath, $sessionsPath)) {
            $ok = $probeText -match ('(?m)^READ_OK ' + [regex]::Escape($privatePath) + '$')
            $denied = $probeText -match ('(?m)^DENIED ' + [regex]::Escape($privatePath) + '')
            if ($ok) {
                Fail "second user could read $privatePath"
            } elseif ($denied) {
                Pass "second user denied $privatePath"
            } else {
                Fail "second-user probe did not report access for ${privatePath}: ${probeText}"
            }
        }
    }
} catch {
    Fail "unexpected error: $($_.Exception.Message)"
    Write-Host $_
} finally {
    Stop-AuthServer $script:Server
    if ($script:ProbeUser) {
        Remove-LocalUser -Name $script:ProbeUser.Name -ErrorAction SilentlyContinue
    }
    if ($script:TempRoot -and (Test-Path -LiteralPath $script:TempRoot)) {
        Remove-Item -LiteralPath $script:TempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($script:Failures.Count -gt 0) {
    Write-Host "SUMMARY FAIL ($($script:Failures -join '; '))"
    exit 1
}
Write-Host 'SUMMARY PASS: Windows NTFS private DACL, inherited-ACE replacement, no temp leftovers, and second-user denial verified'
exit 0
