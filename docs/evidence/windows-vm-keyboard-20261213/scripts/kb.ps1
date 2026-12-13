<#
.SYNOPSIS
    Drive the NaxUI keyboard probe with real Windows keybd_event input.

.DESCRIPTION
    Runs in the active Windows console session, focuses the probe window, and
    injects real key down/up events through keybd_event. It checks normal key
    symmetry, arrow keys, auto-repeat, the Win key, Ctrl+A / Ctrl+C, and an
    explicit Win+A combo result. It writes raw probe stdout/stderr separately
    and stores PNG screenshots next to the logs.
#>
param(
    [string]$Exe,
    [string]$OutDir,
    [int]$TimeoutSeconds = 30
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Definition
. (Join-Path $Root 'gui.ps1')

Assert-InteractiveDesktop

if (-not $Exe) {
    $Exe = Join-Path $Root 'kbd.exe'
}
if (-not $OutDir) {
    $OutDir = Join-Path $Root 'out'
}
$Exe = Require-File $Exe 'keyboard probe executable'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$TranscriptPath = Join-Path $OutDir 'kb-console.txt'
Start-Transcript -Path $TranscriptPath -Force | Out-Null
$Stdout = Join-Path $OutDir 'probe.stdout.txt'
$Stderr = Join-Path $OutDir 'probe.stderr.txt'
Remove-Item -LiteralPath $Stdout -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $Stderr -ErrorAction SilentlyContinue

if (-not ('NaxUIHid' -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class NaxUIHid {
    [DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);
    [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint uCode, uint uMapType);
}
"@
}

$script:failures = 0
$script:results = @()

function Add-Result([string]$Item, [bool]$Pass, [string]$Detail) {
    if ($Pass) {
        $state = 'PASS'
    } else {
        $state = 'FAIL'
        $script:failures = $script:failures + 1
    }
    $line = "RESULT item=$Item state=$state detail=$Detail"
    Write-Host $line
    $script:results = @($script:results) + $line
}

function Get-NewLines([string]$Path, [string]$Pattern, [int]$StartCount) {
    $lines = @(Get-MatchingLines $Path $Pattern)
    if ($lines.Count -le $StartCount) {
        return @()
    }
    return @($lines[$StartCount..($lines.Count - 1)])
}

function Get-Count([string]$Path, [string]$Pattern) {
    return @(Get-MatchingLines $Path $Pattern).Count
}

function Wait-Focus([string]$Name, [int]$TimeoutMs = 5000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        if ((Get-Count $Stdout ('keyboard-probe focus=' + $Name)) -gt 0) {
            return
        }
        Start-Sleep -Milliseconds 100
    }
    Fail-Assertion ("timed out waiting for keyboard-probe focus=$Name")
}

function Test-ButtonRouting([IntPtr]$Hwnd) {
    $d0 = Get-Count $Stdout 'keyboard-probe event=down'
    $u0 = Get-Count $Stdout 'keyboard-probe event=up'
    Send-HidKey 90
    Start-Sleep -Milliseconds 300
    $downs = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
        Where-Object { (Get-LineField $_ 'key') -eq '90' })
    $ups = @(Get-NewLines $Stdout 'keyboard-probe event=up' $u0 |
        Where-Object { (Get-LineField $_ 'key') -eq '90' })
    $clicks = ''
    if ($downs.Count -gt 0) { $clicks = Get-LineField $downs[0] 'clicks' }
    $ok = ($downs.Count -ge 1) -and ($ups.Count -ge 1) -and ($clicks -eq '0')
    return @{
        Ok = $ok
        Detail = "key=90 down=$($downs.Count) up=$($ups.Count) clicks=$clicks"
        Hwnd = $Hwnd
    }
}

function Focus-ButtonTarget([IntPtr]$Hwnd) {
    $mode = 'initial'
    $element = Find-UiaByName $Hwnd @('Keyboard key target')
    if ($element) {
        try {
            $element.SetFocus()
            Start-Sleep -Milliseconds 350
            $mode = 'uia-setfocus'
        } catch {
            $mode = 'uia-unavailable'
        }
    }
    $routing = Test-ButtonRouting $Hwnd
    if ($routing.Ok) {
        $routing.Detail = "focus=$mode " + $routing.Detail
        return $routing
    }
    if ($element) {
        $center = Get-UiaCenter $element
        Invoke-RealClick $center.X $center.Y
        Start-Sleep -Milliseconds 350
        Send-HidKey 46
        Start-Sleep -Milliseconds 350
        $mode = 'click-delete-reset'
        $routing = Test-ButtonRouting $Hwnd
        $routing.Detail = "focus=$mode " + $routing.Detail
    }
    return $routing
}

function Focus-TextTarget([IntPtr]$Hwnd) {
    $element = Find-UiaByName $Hwnd @('Keyboard text target')
    if (-not $element) {
        Fail-Assertion 'UIA could not find the keyboard text target'
    }
    $center = Get-UiaCenter $element
    Invoke-RealClick $center.X $center.Y
    Start-Sleep -Milliseconds 400
    $t0 = Get-Count $Stdout 'keyboard-probe text len='
    Send-HidKey 88
    Start-Sleep -Milliseconds 400
    $lines = @(Get-NewLines $Stdout 'keyboard-probe text len=' $t0)
    $len = ''
    if ($lines.Count -gt 0) { $len = Get-LineField $lines[0] 'len' }
    $ok = ($lines.Count -ge 1) -and ($len -eq '1')
    Add-Result 'text-focus-typing-x' $ok ("events=$($lines.Count) len=$len")
    return $element
}

function Get-Scan([int]$Vk) {
    $scan = [int][NaxUIHid]::MapVirtualKey([uint32]$Vk, 0)
    if ($scan -le 0) { $scan = -1 }
    return $scan
}

function Send-HidDown([int]$Vk, [switch]$Extended) {
    $flags = [uint32]0
    if ($Extended) { $flags = $flags -bor [uint32]1 }
    [NaxUIHid]::keybd_event([byte]$Vk, [byte](Get-Scan $Vk), $flags, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
}

function Send-HidUp([int]$Vk, [switch]$Extended) {
    $flags = [uint32]2
    if ($Extended) { $flags = $flags -bor [uint32]1 }
    [NaxUIHid]::keybd_event([byte]$Vk, [byte](Get-Scan $Vk), $flags, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 100
}

function Send-HidKey([int]$Vk, [switch]$Extended) {
    Send-HidDown $Vk -Extended:$Extended
    Send-HidUp $Vk -Extended:$Extended
}

function Send-HidHold([int]$Vk, [int]$HoldMs) {
    # keybd_event does not synthesize hardware auto-repeat. Inject the same
    # repeated keydown stream the Windows keyboard stack produces while a key
    # is physically held, then a final keyup.
    Send-HidDown $Vk
    $deadline = [DateTime]::UtcNow.AddMilliseconds($HoldMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        Start-Sleep -Milliseconds 120
        Send-HidDown $Vk
    }
    Send-HidUp $Vk
}

function Send-HidChord([int]$Modifier, [int]$Vk, [switch]$Extended) {
    Send-HidDown $Modifier
    Send-HidDown $Vk -Extended:$Extended
    Send-HidUp $Vk -Extended:$Extended
    Send-HidUp $Modifier
}

function Save-StageShot([IntPtr]$Hwnd, [string]$Name) {
    $client = Join-Path $OutDir ($Name + '.png')
    [void](Save-ClientShot $Hwnd $client)
    $window = Join-Path $OutDir ($Name + '-window.png')
    [void](Save-WindowShot $Hwnd $window)
    return $client
}

function Get-KeyField([object[]]$Lines, [string]$Name) {
    return @($Lines | ForEach-Object { Get-LineField $_ $Name })
}

function Assert-SingleKey([string]$Item, [int]$Key, [int]$DownStart,
                         [int]$UpStart, [string]$ExtraField, [int]$ExpectedExtra) {
    $newDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $DownStart |
        Where-Object { (Get-LineField $_ 'key') -eq ([string]$Key) })
    $newUps = @(Get-NewLines $Stdout 'keyboard-probe event=up' $UpStart |
        Where-Object { (Get-LineField $_ 'key') -eq ([string]$Key) })
    $ok = ($newDowns.Count -eq 1) -and ($newUps.Count -eq 1)
    $detail = "key=$Key down=$($newDowns.Count) up=$($newUps.Count)"
    if ($ok -and $ExtraField) {
        $value = Get-LineField $newDowns[0] $ExtraField
        $ok = ($value -eq ([string]$ExpectedExtra))
        $detail = $detail + " $ExtraField=$value"
    }
    $clicks = Get-LineField $newDowns[0] 'clicks'
    $ok = $ok -and ($clicks -eq '0')
    $detail = $detail + " clicks=$clicks"
    Add-Result $Item $ok $detail
}

$process = $null
$hwnd = [IntPtr]::Zero
try {
    $process = Start-Process -FilePath $Exe -WorkingDirectory $OutDir `
        -PassThru -RedirectStandardOutput $Stdout -RedirectStandardError $Stderr
} catch {
    [Console]::Error.WriteLine(("error: start failed: " + $_.Exception.Message))
    Stop-Transcript | Out-Null
    exit 2
}

$appWindow = Wait-AppWindow $process.Id 'NaxUI Keyboard Probe' ($TimeoutSeconds * 1000)
if (-not $appWindow) {
    [Console]::Error.WriteLine('error: keyboard probe window did not appear')
    Stop-Transcript | Out-Null
    exit 2
}
$hwnd = $appWindow.Handle
Focus-AppWindow $hwnd
Assert-ForegroundWindow $hwnd 'keyboard probe window'
[void](Wait-NewMatchingLine $Stdout 'keyboard-probe ready' 0 ($TimeoutSeconds * 1000))
Start-Sleep -Milliseconds 600
[void](Save-StageShot $hwnd '00-initial')

Assert-ForegroundWindow $hwnd 'keyboard probe window'
$buttonFocus = Focus-ButtonTarget $hwnd
Add-Result 'button-focus' $buttonFocus.Ok $buttonFocus.Detail
[void](Save-StageShot $hwnd '01-button-focused')

# Normal character key: exactly one down and one up, no click.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidKey 65
Start-Sleep -Milliseconds 200
Assert-SingleKey 'key-symmetry-a' 65 $d0 $u0 'repeat' 0
[void](Save-StageShot $hwnd '02-key-a')

# Arrow key: exactly one down and one up, no click.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidKey 37 -Extended
Start-Sleep -Milliseconds 200
Assert-SingleKey 'key-symmetry-left' 1001 $d0 $u0 'repeat' 0
[void](Save-StageShot $hwnd '03-arrow-left')

# Auto-repeat: holding a real key produces repeat=1 downs and a final
# repeat=0 key-up.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidHold 66 1800
Start-Sleep -Milliseconds 300
$bDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
    Where-Object { (Get-LineField $_ 'key') -eq '66' })
$bUps = @(Get-NewLines $Stdout 'keyboard-probe event=up' $u0 |
    Where-Object { (Get-LineField $_ 'key') -eq '66' })
$firstRepeat = ''
if ($bDowns.Count -gt 0) { $firstRepeat = Get-LineField $bDowns[0] 'repeat' }
$repeatCount = @($bDowns | Where-Object { (Get-LineField $_ 'repeat') -eq '1' }).Count
$lastUpRepeat = ''
if ($bUps.Count -gt 0) { $lastUpRepeat = Get-LineField $bUps[$bUps.Count - 1] 'repeat' }
$repeatOk = ($bDowns.Count -ge 2) -and ($firstRepeat -eq '0') -and
    ($repeatCount -ge 1) -and ($lastUpRepeat -eq '0')
Add-Result 'autorepeat-hold-b' $repeatOk ("down=$($bDowns.Count) repeatdown=$repeatCount first=$firstRepeat up=$($bUps.Count) uprepeat=$lastUpRepeat")
[void](Save-StageShot $hwnd '04-autorepeat')

# Win key alone: reports modifier state, injects no click.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidDown 91 -Extended
Start-Sleep -Milliseconds 150
Send-HidUp 91 -Extended
Start-Sleep -Milliseconds 700
$winDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
    Where-Object { (Get-LineField $_ 'key') -eq '91' })
$winUps = @(Get-NewLines $Stdout 'keyboard-probe event=up' $u0 |
    Where-Object { (Get-LineField $_ 'key') -eq '91' })
$winMeta = ''
if ($winDowns.Count -gt 0) { $winMeta = Get-LineField $winDowns[0] 'meta' }
$winUpMeta = ''
if ($winUps.Count -gt 0) { $winUpMeta = Get-LineField $winUps[0] 'meta' }
$winClicks = ''
if ($winDowns.Count -gt 0) { $winClicks = Get-LineField $winDowns[0] 'clicks' }
$winOk = ($winDowns.Count -eq 1) -and ($winUps.Count -eq 1) -and
    ($winMeta -eq '1') -and ($winUpMeta -eq '0') -and ($winClicks -eq '0')
Add-Result 'win-key-alone' $winOk ("down=$($winDowns.Count) up=$($winUps.Count) downmeta=$winMeta upmeta=$winUpMeta clicks=$winClicks")
[void](Save-DesktopShot (Join-Path $OutDir '05-win-key-desktop.png'))
# The Win key may open the Start menu. Record whether the probe lost the
# foreground and restore focus with Escape.
$lostFocus = ([NaxUIWin32]::GetForegroundWindow() -ne $hwnd)
Send-HidKey 27
Start-Sleep -Milliseconds 400
Focus-AppWindow $hwnd
Add-Result 'win-key-start-menu' $true ("foreground_lost=$([int]$lostFocus) restored=1")

Focus-AppWindow $hwnd
Assert-ForegroundWindow $hwnd 'keyboard probe window'
$buttonRefocus = Focus-ButtonTarget $hwnd
if (-not $buttonRefocus.Ok) {
    Add-Result 'button-refocus' $false $buttonRefocus.Detail
    Fail-Assertion 'key target did not receive key events after the Win key'
}
Add-Result 'button-refocus' $true $buttonRefocus.Detail

# Ctrl+A shortcut: correct bits, no click.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidChord 17 65
Start-Sleep -Milliseconds 250
$aDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
    Where-Object { (Get-LineField $_ 'key') -eq '1010' })
$aUps = @(Get-NewLines $Stdout 'keyboard-probe event=up' $u0 |
    Where-Object { (Get-LineField $_ 'key') -eq '1010' })
$aCtrl = ''
if ($aDowns.Count -gt 0) { $aCtrl = Get-LineField $aDowns[0] 'ctrl' }
$aUpCtrl = ''
if ($aUps.Count -gt 0) { $aUpCtrl = Get-LineField $aUps[0] 'ctrl' }
$aClicks = ''
if ($aDowns.Count -gt 0) { $aClicks = Get-LineField $aDowns[0] 'clicks' }
$aOk = ($aDowns.Count -eq 1) -and ($aUps.Count -eq 1) -and
    ($aCtrl -eq '1') -and ($aUpCtrl -eq '1') -and ($aClicks -eq '0')
Add-Result 'shortcut-ctrl-a' $aOk ("down=$($aDowns.Count) up=$($aUps.Count) downctrl=$aCtrl upctrl=$aUpCtrl clicks=$aClicks")
[void](Save-StageShot $hwnd '07-ctrl-a')

# Ctrl+C shortcut: correct bits, no click.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidChord 17 67
Start-Sleep -Milliseconds 250
$cDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
    Where-Object { (Get-LineField $_ 'key') -eq '1020' })
$cUps = @(Get-NewLines $Stdout 'keyboard-probe event=up' $u0 |
    Where-Object { (Get-LineField $_ 'key') -eq '1020' })
$cCtrl = ''
if ($cDowns.Count -gt 0) { $cCtrl = Get-LineField $cDowns[0] 'ctrl' }
$cUpCtrl = ''
if ($cUps.Count -gt 0) { $cUpCtrl = Get-LineField $cUps[0] 'ctrl' }
$cClicks = ''
if ($cDowns.Count -gt 0) { $cClicks = Get-LineField $cDowns[0] 'clicks' }
$cOk = ($cDowns.Count -eq 1) -and ($cUps.Count -eq 1) -and
    ($cCtrl -eq '1') -and ($cUpCtrl -eq '1') -and ($cClicks -eq '0')
Add-Result 'shortcut-ctrl-c' $cOk ("down=$($cDowns.Count) up=$($cUps.Count) downctrl=$cCtrl upctrl=$cUpCtrl clicks=$cClicks")
[void](Save-StageShot $hwnd '08-ctrl-c')

# Explicit Win+A combo result. Windows may consume the combo before the app;
# record either the delivered meta event or the not-delivered result.
$d0 = Get-Count $Stdout 'keyboard-probe event=down'
$u0 = Get-Count $Stdout 'keyboard-probe event=up'
Send-HidDown 91 -Extended
Send-HidDown 65
Send-HidUp 65
Send-HidUp 91 -Extended
Start-Sleep -Milliseconds 700
$waDowns = @(Get-NewLines $Stdout 'keyboard-probe event=down' $d0 |
    Where-Object { (Get-LineField $_ 'key') -eq '65' })
$waMeta = ''
if ($waDowns.Count -gt 0) { $waMeta = Get-LineField $waDowns[0] 'meta' }
$waClicks = ''
if ($waDowns.Count -gt 0) { $waClicks = Get-LineField $waDowns[0] 'clicks' }
$waDelivered = ($waDowns.Count -ge 1) -and ($waMeta -eq '1') -and ($waClicks -eq '0')
Add-Result 'win-combo-a' $waDelivered ("delivered=$([int]$waDelivered) down=$($waDowns.Count) meta=$waMeta clicks=$waClicks")
Send-HidKey 27
Start-Sleep -Milliseconds 300
Focus-AppWindow $hwnd
[void](Save-DesktopShot (Join-Path $OutDir '09-win-combo-desktop.png'))

# Win key must inject no text: click the text target, prove it has keyboard
# focus with a real character, then compare the text log across the Win key.
$textElement = Focus-TextTarget $hwnd
$t0 = Get-Count $Stdout 'keyboard-probe text len='
$k0 = Get-Count $Stdout 'keyboard-probe text-key'
Send-HidDown 91 -Extended
Start-Sleep -Milliseconds 150
Send-HidUp 91 -Extended
Start-Sleep -Milliseconds 1200
Send-HidKey 27
Start-Sleep -Milliseconds 900
$newText = @(Get-NewLines $Stdout 'keyboard-probe text len=' $t0)
$winTextDowns = @(Get-NewLines $Stdout 'keyboard-probe text-key event=down' $k0 |
    Where-Object { (Get-LineField $_ 'key') -eq '91' })
$winTextUps = @(Get-NewLines $Stdout 'keyboard-probe text-key event=up' $k0 |
    Where-Object { (Get-LineField $_ 'key') -eq '91' })
$winTextDownMeta = ''
if ($winTextDowns.Count -gt 0) { $winTextDownMeta = Get-LineField $winTextDowns[0] 'meta' }
$winTextUpMeta = ''
if ($winTextUps.Count -gt 0) { $winTextUpMeta = Get-LineField $winTextUps[0] 'meta' }
$noTextOk = ($newText.Count -eq 0) -and ($winTextDowns.Count -ge 1) -and
    ($winTextUps.Count -ge 1) -and ($winTextDownMeta -eq '1') -and ($winTextUpMeta -eq '0')
Add-Result 'win-key-no-text' $noTextOk ("text_events=$($newText.Count) keys_down=$($winTextDowns.Count) keys_up=$($winTextUps.Count) downmeta=$winTextDownMeta upmeta=$winTextUpMeta")
[void](Save-StageShot $hwnd '09-win-no-text')

# Real WM_CLOSE must exit normally with code 0.
$closeStart = [DateTime]::UtcNow
[void](Save-StageShot $hwnd '10-before-close')
Send-WmClose $hwnd
$exited = Wait-ProcessExit $process ($TimeoutSeconds * 1000)
$elapsed = [int]([DateTime]::UtcNow - $closeStart).TotalMilliseconds
$code = Get-ProcessExitCode $process
$closeOk = $exited -and ($code -eq 0)
Add-Result 'close-exit' $closeOk ("exited=$([int]$exited) elapsed_ms=$elapsed exit_code=$code")

Stop-Transcript | Out-Null
if ($script:failures -gt 0) {
    [Console]::Error.WriteLine(("FAIL keyboard probe: {0} failed checks" -f $script:failures))
    exit 1
}
Write-Host 'PASS keyboard probe'
exit 0
