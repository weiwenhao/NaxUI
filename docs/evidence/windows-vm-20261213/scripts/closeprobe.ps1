param(
    [string]$Exe,
    [string]$Title,
    [string]$OutDir,
    [int]$WaitMs = 120000
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Definition
. (Join-Path $Root 'gui.ps1')

Assert-InteractiveDesktop
$Exe = Require-File $Exe 'probe executable'
if (-not $OutDir) {
    $OutDir = Join-Path $Root 'close-run'
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$stdout = Join-Path $OutDir 'probe.stdout.txt'
$stderr = Join-Path $OutDir 'probe.stderr.txt'
Remove-Item -LiteralPath $stdout -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $stderr -ErrorAction SilentlyContinue

$process = Start-Process -FilePath $Exe -WorkingDirectory $OutDir -PassThru `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
$deadline = [DateTime]::UtcNow.AddSeconds(30)
$window = $null
while (-not $window -and [DateTime]::UtcNow -lt $deadline) {
    $window = Get-AppWindows $process.Id |
        Where-Object {
            $_.Visible -and $_.Title.StartsWith(
                $Title,
                [System.StringComparison]::OrdinalIgnoreCase)
        } |
        Select-Object -First 1
    if (-not $window) {
        Start-Sleep -Milliseconds 150
    }
}
if (-not $window) {
    try { $process.Kill() } catch {}
    throw "window '$Title' did not appear"
}
Focus-AppWindow ([IntPtr]$window.Handle)
Start-Sleep -Milliseconds 800

$watch = New-Object System.Diagnostics.Stopwatch
$watch.Start()
Send-WmClose ([IntPtr]$window.Handle)
while ($watch.ElapsedMilliseconds -lt $WaitMs -and -not $process.HasExited) {
    Start-Sleep -Milliseconds 100
}
$watch.Stop()
if ($process.HasExited) {
    $exitCode = Get-ProcessExitCode $process
    Write-Host ("RESULT close title='{0}' exited=1 elapsed_ms={1} exit_code={2}" -f `
        $Title, $watch.ElapsedMilliseconds, $exitCode)
    if ($null -eq $exitCode -or $exitCode -ne 0) {
        exit 2
    }
    exit 0
}
Write-Host ("RESULT close title='{0}' exited=0 elapsed_ms={1} wait_ms={2}" -f `
    $Title, $watch.ElapsedMilliseconds, $WaitMs)
try { $process.Kill() } catch {}
exit 1
