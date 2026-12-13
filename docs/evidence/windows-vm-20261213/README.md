# NaxUI Windows interactive GUI evidence (Orca item 149)

Date: 2026-12-13

## Scope and result

This directory records interactive Windows evidence from a logged-in Session 1
desktop. It is not CI, static analysis, shared-core testing, or a Linux/macOS
run.

The main window-state matrix passed every action assertion through
`restore from minimized`, but the probe did not exit normally on `WM_CLOSE`.
The multiwindow click/isolation checks passed, while the final-window close did
not exit the process. Monitor/DPI enumeration matched Windows Forms and passed,
but the monitor probe also did not exit on `WM_CLOSE`. Transform hit testing
passed for both transformed clicks and the original-only miss; the script's
extra "second click changes pixels" assertion failed because the fixture does
not render a click count (the click log itself reached `click=2`).

No pull request was opened. `origin/main` and PR #71 were not modified.

## VM / OS / architecture

- Host: Apple M4, macOS; UTM.app with QEMU TCG.
- UTM VM: `Windows`, UUID
  `5428F250-21CB-48DC-ACD7-339F4475E084`, 4 GB RAM, 1 vCPU,
  `virtio-vga-gl`, no guest agent.
- Guest: Windows 7 Service Pack 1, build 7601
  (`Microsoft Windows NT 6.1.7601 Service Pack 1`), Administrator.
- Guest architecture: x86_64. The QEMU process is
  `qemu-x86_64-softmmu` with `-cpu Skylake-Client`; the evidence binaries are
  `PE32+ executable (console) x86-64`.
- Execution mode: x86_64 Windows guest under QEMU TCG emulation on an ARM Mac.
  This is not a Windows-on-Arm VM and not x86_64-on-Arm Windows emulation.
- Interactive session: `PASS interactive desktop session=1
  window-station=WinSta0`.
- Guest IP: `192.168.64.3`; host FTP staging address: `10.213.58.116`.

## Repository and toolchain identity

- Worktree:
  `/Users/zc/orca/workspaces/NaxUI/naxui-windows-vm-evidence`
- Branch: `wzzc-dev/naxui-windows-vm-evidence`
- NaxUI commit: `ce0cea18fd7daf1016e80c497ef3f90714ee1c83`
  (= `origin/main` at the start of the run)
- Pinned Nax: `weekly.2026.50`, upstream pin
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`
- Nax tarball SHA-256:
  `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`
- Local Nax compiler: `nax v0.7.4 - release build 2026-12-13`
- Rebuilt Windows runtime:
  `.toolchain/nax-src/lib/windows_amd64/libruntime.a`,
  SHA-256 `78fa3eec1c101cd14809462bd07b2fcd6f6e2b0b04c36bd794406ce2f9755ca9`

Windows probe binaries staged in the guest:

| Binary | Guest name | SHA-256 |
| --- | --- | --- |
| `build-win/window_state_probe.exe` | `wsp.exe` | `92219354456f8f31fecd6a00037accd5fd0ff585228f98c751b490ba781f3b9a` |
| `build-win/multiwindow.exe` | `mw.exe` | `69406f89d37e6d856873bff457acd4c3c02049dbe51aef61262d0b3c8eb6d942` |
| `build-win/monitor_probe.exe` | `mp.exe` | `616a4cd0ecb9e772897018842512a7190c6654709093a5124c5f2a30391f149a` |
| `build-win/transform_probe.exe` | `tp.exe` | `80c3171ff244e08f060e1281451baec2e6656dfeeb901d49f169edd2e70cd24a` |

## Guest commands

The evidence driver was run from `C:\Users\Administrator` in the Session 1
console:

```powershell
powershell -ExecutionPolicy Bypass -File ws.ps1 -Exe .\wsp.exe -OutDir .\outws
powershell -ExecutionPolicy Bypass -File ds.ps1 -MultiwindowExe .\mw.exe -MonitorExe .\mp.exe -TransformExe .\tp.exe -OutDir .\outall
powershell -ExecutionPolicy Bypass -File ds.ps1 -SkipMultiwindow -MultiwindowExe .\mw.exe -MonitorExe .\mp.exe -TransformExe .\tp.exe -OutDir .\outmt
```

The tested scripts and Windows 7 time shim are preserved under `scripts/`.

## Windows 7 compatibility notes

The pinned Nax runtime used imports that are not available on Windows 7, and
the original drivers used PowerShell features unavailable in Windows 7
PowerShell 2.0. The host-side compatibility work was:

- Replaced the runtime's `GetSystemTimePreciseAsFileTime` path with
  `GetSystemTimeAsFileTime` in the Windows runtime source.
- Added `scripts/win7_time_shim.c` because the prebuilt libuv object still
  imports the Win8-only time API; the shim forwards it to the Win7 API.
- Linked the shim and the needed prebuilt Windows objects/libraries:
  `win7_time_shim.obj`, `diagnostics.obj`, `image.obj`, `platform.obj`,
  `win32.obj`, `windows_text.obj`, `swprintf_shim.obj`, `gdi32.lib`,
  `comdlg32.lib`, `shell32.lib`.
- Changed PowerShell PNG parsing from `-shl`/`-bor` to arithmetic for
  PowerShell 2.0.
- Used `SystemInformation.VirtualScreen` instead of `Screen.AllScreens` for
  desktop screenshots.
- Added a real-click fallback for Windows 7 because UI Automation exposes no
  text nodes on this image.

D3D11 hardware acceleration is unavailable in the VM. The probes fell back to
D3D11 WARP and then to `windows-win32-gdi` where noted in the raw stderr.

## Window-state probe matrix

The driver PASS/FAIL lines are visible in the host screenshots
`03-window-state-action-sequence.png` and
`04-window-state-matrix-final.png`; the raw probe output is
`window-state/probe.out`. Screenshots are under `window-state/`.

`ws.ps1` printed `PASS interactive desktop session=1
window-station=WinSta0` and then passed each action assertion:

| Action | Expected/asserted result | Observed mode and geometry | Screenshot |
| --- | --- | --- | --- |
| `report-left` | `ok`, restored | mode 0, `120,90`, `420x360` | `initial.png` |
| `maximize` | `ok`, maximized | mode 1, `-8,-8`, `1024x706` | `maximize.png` |
| `restore` | `ok`, restored | mode 0, `120,90`, `420x360` | `restore.png` |
| `fullscreen` | `ok`, fullscreen | mode 3, `0,0`, `1024x768` | `fullscreen.png` |
| `move` while fullscreen | `unsupported`, `fullscreen-move-conflict` | mode 3, unchanged `0,0`, `1024x768` | `fullscreen-move.png` |
| `borderless-on` while fullscreen | `unsupported`, `fullscreen-borderless-conflict` | mode 3, `borderless=0` | `fullscreen-borderless.png` |
| `restore` | `ok`, restored | mode 0, `120,90` | reuses restore state |
| `move` | `ok` | mode 0, `40,60`, `420x360` | `move.png` |
| `borderless-on` | `ok` | mode 0, `borderless=1`, `40,60`, `420x360` | `borderless-on.png` |
| `maximize` while borderless | `unsupported`, `borderless-maximize-conflict` | mode 0, `borderless=1` | `borderless-maximize.png` |
| `fullscreen` while borderless | `unsupported`, `borderless-fullscreen-conflict` | mode 0, `borderless=1` | `borderless-fullscreen.png` |
| `borderless-off` | `ok` | mode 0, `borderless=0`, `40,60`, `420x360` | `borderless-off.png` |
| `minimize` | `ok`, minimized | mode 2, `width=0 height=0` | `minimize-desktop.png` |
| `restore` from minimized | `ok`, restored | mode 0, `40,60`, `420x360` | `restore-minimized.png` |

Final close check:

- `FAIL window-state-windows-smoke: ASSERT: window state probe exited`.
- The probe did not return a normal exit status. The observed process status was
  Windows `0xC0000005` (`ASSERT: window state probe exited`), and the driver
  killed the remaining process.
- Raw stderr is `window-state/probe.err`; host screenshots
  `03-window-state-action-sequence.png` and
  `04-window-state-matrix-final.png` show the matrix and final failure.

## Multiwindow smoke

Driver output: `console/multiwindow-monitor.txt`.
Raw stdout/stderr and client screenshots: `multiwindow/`.

| Check | Actual result | Evidence |
| --- | --- | --- |
| Session 1 / WinSta0 | PASS | console transcript |
| Two real NaxUI windows side by side | PASS `A=40,60 B=516,60` | `initial-a.png`, `initial-b.png` |
| Client size | PASS both `420x520` | screenshot metadata in console |
| UIA text nodes | SKIP: Windows 7 build 7601 exposes no UIA text nodes | console transcript |
| Real click on A increment | PASS at screen `161,395`; A count `1`, B stdout stayed at `10` | `after-a-click-a.png`, `after-a-click-b.png`, stdout |
| Real click on B increment | PASS at screen `637,395`; B stdout reached `11`; A stayed at `1` | `after-close-a-b.png`, stdout |
| Close A, keep B alive | PASS; B remained responsive with counter `11` | `after-close-a-b.png` |
| Last-window close | `FAIL multi-window process exited`; process did not exit within 10 s and was killed | console transcript |

Raw stdout:

```text
multiwindow-probe window=A action=increment count=1
multiwindow-probe window=B action=increment count=11
```

Note: `after-b-click-b.png` was captured before the B repaint and still shows
`B counter: 10`; `after-close-a-b.png` shows the settled `B counter: 11`. The
captured pixel hash is therefore not a reliable immediate-post-click signal for
B, but the settled screenshot and stdout agree.

## Monitor / DPI smoke

Driver output: `console/monitor-transform.txt`.
Raw output and screenshot: `monitor/`.

Observed:

```text
monitor-probe: count=1 primary=0 window_monitor=0 window_scale_milli=1000
monitor-probe: monitor=0 primary=1 x=0 y=0 width=1024 height=768 work_x=0 work_y=0 work_width=1024 work_height=728 scale_milli=1000 valid=1
```

The driver cross-checked the probe against
`System.Windows.Forms.Screen.AllScreens` and `PrimaryScreen`; geometry and work
area matched. It printed:

```text
PASS monitor/DPI count=1 primary=0 window-monitor=0 window-scale=1000
```

`monitor.png` is a complete `480x320` client screenshot with 67 colors. The
monitor process then failed to exit on `WM_CLOSE` within 10 seconds, so the
driver recorded `FAIL monitor probe exited` and killed it.

## Transformed GUI click smoke

Driver output: `console/monitor-transform.txt`.
Raw output and screenshots: `transform/`.

Observed:

```text
[NaxUI] transform-probe ready
[NaxUI] transform-probe click=1
[NaxUI] transform-probe click=2
```

The driver found a transformed purple region of 4979 pixels at physical
centroid `505,389` in a `640x560` client, verified the original-only miss point
was background RGB `20,24,32`, clicked the transformed button twice, and
clicked the original-only miss once. The miss did not increment; both
transformed clicks registered as `click=1` and `click=2`.

The script's extra assertion that the second transformed click must change
pixels failed because `hit-1.png` and `hit-2.png` have the same hash
`88b74b8679ad6394fdaa59d5678bad074762511a3f4daa07952592594de570d83`. The fixture
only updates a click signal and prints the log line; the button's visual state
does not depend on that count. This is a driver-assertion mismatch, not a
failed transformed hit test. The transformed hit test itself passed twice.

## Raw evidence index

- `host-screenshots/01-windows7-desktop.png` - logged-in Windows desktop.
- `host-screenshots/02-window-state-probe-running.png` - probe launched.
- `host-screenshots/03-window-state-action-sequence.png` - maximize/action
  sequence.
- `host-screenshots/04-window-state-matrix-final.png` - final matrix and close
  failure.
- `host-screenshots/05-multiwindow-side-by-side.png` - two live NaxUI windows.
- `host-screenshots/06-monitor-probe-running.png` - monitor probe live.
- `host-screenshots/07-transform-first-click.png` - transformed fixture live.
- `host-screenshots/08-windows7-watermark-and-transform-final.png` - Windows 7
  build 7601 watermark and transform final state.
- `window-state/probe.out`, `window-state/probe.err` - raw probe output.
- `window-state/probe.stdout.txt`, `window-state/probe.stderr.txt` - driver
  copies.
- `multiwindow/stdout*.txt`, `multiwindow/stderr*.txt` - raw process output.
- `monitor/stdout*.txt`, `monitor/stderr*.txt` - raw process output.
- `transform/stdout*.txt`, `transform/stderr*.txt` - raw process output.
- `console/*-utf16le.txt` - original PowerShell transcripts.
- `console/*.txt` - UTF-8 conversions of the transcripts.
- `SHA256SUMS` - hashes for every evidence file except itself.

## Leftovers and blockers

- Multiwindow and monitor did not terminate on `WM_CLOSE`; the window-state
  probe crashed on close (`0xC0000005`).
- Windows 7 build 7601 exposes no UI Automation text nodes for these fixtures,
  so the multiwindow text assertions were skipped and replaced by client-space
  real clicks plus pixel/stdout checks.
- D3D11 hardware is unavailable in the VM; probes used WARP or GDI fallback.
- No pull request was opened.
