# NaxUI Windows interactive GUI evidence (Orca item 149)

Date: 2026-12-13

## Scope and result

This directory records interactive Windows evidence from a logged-in Session 1
desktop. It is not CI, static analysis, shared-core testing, or a Linux/macOS
run. The `post-fix/` tree is the final evidence for this item; the top-level
`window-state/`, `multiwindow/`, `monitor/`, `transform/`, and `console/` trees
preserve the initial pre-fix run.

The final run passed every driver assertion:

- Window-state: all 14 action assertions passed, including fail-closed
  fullscreen/borderless conflicts, minimized restore, and a normal
  `WM_CLOSE` exit.
- Multiwindow: real side-by-side windows, independent counters, close-one-keep-
  the-other, and last-window exit all passed.
- Monitor/DPI: enumeration matched Windows Forms; the probe exited normally.
- Transform: both transformed clicks hit the button, the original-only miss did
  not increment, and the second click changed the fixture pixels.

The initial close failures were a harness bug, not a NaxUI window-close defect.
On Windows 7 PowerShell 2.0, `System.Diagnostics.Process.ExitCode` was empty
unless `WaitForExit()` was called. The driver therefore treated a successful
exit as a failure. `scripts/gui.ps1` now calls `WaitForExit()` in
`Get-ProcessExitCode`; the native Windows close path was not changed. A clean
rebuild of the unchanged `native/win32.c` and `native/native.n` exited in
`132-214 ms` with code 0.

No Linux/macOS code, `origin/main`, or PR #71 was modified.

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
- NaxUI base commit: `ce0cea18fd7daf1016e80c497ef3f90714ee1c83`
  (= `origin/main` at the start of the run)
- Pinned Nax: `weekly.2026.50`, upstream pin
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`
- Nax tarball SHA-256:
  `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`
- Local Nax compiler: `nax v0.7.4 - release build 2026-12-13`
- Rebuilt Windows runtime:
  `.toolchain/nax-src/lib/windows_amd64/libruntime.a`,
  SHA-256 `78fa3eec1c101cd14809462bd07b2fcd6f6e2b0b04c36bd794406ce2f9755ca9`
- Native object used for the final link:
  `.naxui/build/native/win32/gnu/win32.obj`,
  SHA-256 `258122036ff5dfff0d8eab94fb76d5c6050aa0b337740ef145f87062f6736f2c`
  from unchanged `native/win32.c`, SHA-256
  `f9e002636acaf2af40f30b8a9fe97ff47a5ba187dae407ecc3e605d2232b703c`.

Final Windows probe binaries staged in the guest:

| Binary | Guest name | SHA-256 |
| --- | --- | --- |
| `build-win/window_state_probe.exe` | `wsp.exe` | `88a71859d31fbd0c332e3dcfad3a20264bb422076d817b01ba2d5502692693ca` |
| `build-win/multiwindow.exe` | `mw.exe` | `c28219d192f55c4913d7ec2f2f862f2498d712773f3c881f8d69c7970c22e642` |
| `build-win/monitor_probe.exe` | `mp.exe` | `46abcdf722adbdf9d36d9ade825a25300014373a99c381f670b8ed8f9605038b` |
| `build-win/transform_probe.exe` | `tp.exe` | `0a6000ea335d9f447982bf294a155c4900b8531165e7ba8eca131a1b77fed912` |

Build commands used on the host:

```sh
zig cc -target x86_64-windows-gnu -O2 -c native/win32.c \
  -o .naxui/build/native/win32/gnu/win32.obj

NAX_ROOT=$PWD/.toolchain/nax-src \
.toolchain/nax-src/build-host/nax build --target windows_amd64 \
  -o build-win/window_state_probe.exe --ldflags "<objects and Win7 shims>" \
  examples/window_state_probe/window_state_probe.n
```

The same command shape built `multiwindow.exe`, `monitor_probe.exe`, and
`transform_probe.exe` from their respective `examples/` sources.

## Guest commands

The evidence driver ran from `C:\Users\Administrator` in the Session 1 console:

```powershell
powershell -ExecutionPolicy Bypass -File ws.ps1 -Exe .\wsp.exe -OutDir .\outws2
powershell -ExecutionPolicy Bypass -File ds.ps1 -MultiwindowExe .\mw.exe -MonitorExe .\mp.exe -TransformExe .\tp.exe -OutDir .\outall2
powershell -ExecutionPolicy Bypass -File closeprobe.ps1 -Exe .\wsp.exe -Title nax -OutDir .\closefinal2 -WaitMs 120000
```

The tested scripts and Windows 7 time shim are preserved under `scripts/`.

## Close behavior and root cause

`closeprobe.ps1` sends real `WM_CLOSE`, waits for process exit, and measures
elapsed time. Final runs:

| Probe | WM_CLOSE latency | Exit code | Result |
| --- | --- | --- | --- |
| `window_state_probe.exe` | `132-214 ms` | 0 | PASS |
| `multiwindow.exe` last window | `228 ms` | 0 | PASS |
| `monitor_probe.exe` | `163 ms` | 0 | PASS |
| `transform_probe.exe` | `274 ms` | 0 | PASS |

Raw close output is `post-fix/close-probe/probe.stdout.txt` and
`post-fix/close-probe/probe.stderr.txt`; the host screenshot
`post-fix/host-screenshots/00-close-probe-exit-0.png` shows
`RESULT close title='nax' exited=1 elapsed_ms=133 exit_code=0`.

The native close path was diagnosed with temporary `WM_CLOSE`/`WM_DESTROY`
logging and an unhandled-exception reporter. It queued and handled the close
event, ran the loop-exit path, and reported no unhandled exception. Removing
the diagnostics and rebuilding produced the same normal exit, so no Windows
close fix was retained. The harness fix is the `WaitForExit()` call in
`scripts/gui.ps1`.

## Window-state probe matrix

Raw probe output: `post-fix/window-state/probe.out` and `probe.err`.
Screenshots are under `post-fix/window-state/`; the final host screenshot is
`post-fix/host-screenshots/02-window-state-close-pass.png`.

| Action | Result | Mode and geometry | Screenshot |
| --- | --- | --- | --- |
| `report-left` | `ok` | restored, `120,90`, `420x360` | `initial.png` |
| `maximize` | `ok` | maximized, `-8,-8`, `1024x706` | `maximize.png` |
| `restore` | `ok` | restored, `120,90`, `420x360` | `restore.png` |
| `fullscreen` | `ok` | fullscreen, `0,0`, `1024x768` | `fullscreen.png` |
| `move` while fullscreen | `unsupported`, `fullscreen-move-conflict` | unchanged fullscreen | `fullscreen-move.png` |
| `borderless-on` while fullscreen | `unsupported`, `fullscreen-borderless-conflict` | fullscreen, `borderless=0` | `fullscreen-borderless.png` |
| `restore` | `ok` | restored, `120,90`, `420x360` | reuses restore state |
| `move` | `ok` | restored, `40,60`, `420x360` | `move.png` |
| `borderless-on` | `ok` | restored, `borderless=1`, `40,60`, `420x360` | `borderless-on.png` |
| `maximize` while borderless | `unsupported`, `borderless-maximize-conflict` | restored, `borderless=1` | `borderless-maximize.png` |
| `fullscreen` while borderless | `unsupported`, `borderless-fullscreen-conflict` | restored, `borderless=1` | `borderless-fullscreen.png` |
| `borderless-off` | `ok` | restored, `borderless=0`, `40,60`, `420x360` | `borderless-off.png` |
| `minimize` | `ok` | minimized, `width=0 height=0` | `minimize-desktop.png` |
| `restore` from minimized | `ok` | restored, `40,60`, `420x360` | `restore-minimized.png` |

Final close: `PASS WM_CLOSE exited 0 elapsed_ms=214`.

## Multiwindow smoke

Driver transcript: `post-fix/console/ds.txt`. Raw stdout/stderr and client
screenshots: `post-fix/multiwindow/`.

| Check | Result | Evidence |
| --- | --- | --- |
| Session 1 / WinSta0 | PASS | `PASS interactive desktop session=1 window-station=WinSta0` |
| Two real windows side by side | PASS `A=40,60 B=516,60` | `initial-a.png`, `initial-b.png` |
| Client size | PASS both `420x520` | console transcript |
| UIA text nodes | SKIP: Windows 7 build 7601 exposes no UIA text nodes | console transcript |
| Real click A increment | PASS at screen `161,395`; A `1`, B stayed `10` | `after-a-click-a.png`, `after-a-click-b.png` |
| Real click B increment | PASS at screen `637,395`; B `11`, A stayed `1` | `after-b-click-b.png`, stdout |
| Close A, keep B alive | PASS; B remained responsive with counter `11` | `after-close-a-b.png` |
| Last-window close | PASS `elapsed_ms=228`, exit 0 | `post-fix/multiwindow/` |

Raw increment output:

```text
multiwindow-probe window=A action=increment count=1
multiwindow-probe window=B action=increment count=11
```

## Monitor / DPI smoke

Raw output and screenshot: `post-fix/monitor/`. Observed:

```text
monitor-probe: count=1 primary=0 window_monitor=0 window_scale_milli=1000
monitor-probe: monitor=0 primary=1 x=0 y=0 width=1024 height=768 work_x=0 work_y=0 work_width=1024 work_height=728 scale_milli=1000 valid=1
```

The driver cross-checked against `System.Windows.Forms.Screen` and printed
`PASS monitor/DPI count=1 primary=0 window-monitor=0 window-scale=1000`.
`monitor.png` is a complete `480x320` client screenshot with 67 colors. Close
passed in `163 ms`, exit 0.

## Transformed GUI click smoke

Raw output and screenshots: `post-fix/transform/`. Observed:

```text
[NaxUI] transform-probe ready
[NaxUI] transform-probe click=1
[NaxUI] transform-probe click=2
```

The driver found 4979 purple pixels at physical centroid `505,389` in a
`640x560` client, verified the original-only miss point was background RGB
`20,24,32`, and clicked the transformed button twice. The miss did not
increment. The second click repainted because `examples/transform_probe` now
derives the button color from the click count:

| Stage | Client screenshot | SHA-256 |
| --- | --- | --- |
| initial | `initial.png`, `640x560`, 25 colors | `e8c0796d5aeaf4cb8532be4cfc6c0b90fe4d3a4e9f7bfef029cd7f3bafe61343` |
| first hit (`click=1`) | `hit-1.png`, 26 colors | `76ebdfe704408acc71db1395de11c48c7d21a39ca0bd56c09595f042fc912e47` |
| miss | `miss.png`, 25 colors | `f2f98ce1dfd791e174348075edd8dd7b35193772c8dd67a6eb08c9c8f405791a` |
| second hit (`click=2`) | `hit-2.png`, 26 colors | `6a4e4a34a627d1cdf281b72ef4c291e3746e666058e256bd16c5983d94f06675` |

`initial != hit-1` and `hit-1 != hit-2`, so the pixel-change assertion is
meaningful and passes. Close passed in `274 ms`, exit 0.

## Raw evidence index

Pre-fix baseline:

- `host-screenshots/`, `window-state/`, `multiwindow/`, `monitor/`,
  `transform/`, `console/` - initial run before the harness and fixture fixes.

Final post-fix run:

- `post-fix/host-screenshots/` - Win7 desktop, close probe, window-state, and
  transform screenshots.
- `post-fix/window-state/` - final probe stdout/stderr and 14 action shots.
- `post-fix/multiwindow/` - final process logs and client screenshots.
- `post-fix/monitor/` - final monitor output and screenshot.
- `post-fix/transform/` - final initial/hit-1/miss/hit-2 output and shots.
- `post-fix/close-probe/` - real WM_CLOSE latency and exit-code output.
- `post-fix/console/ds.txt` - UTF-8 transcript of the final full driver run;
  `ds-utf16le.txt` is the original PowerShell transcript.
- `SHA256SUMS` - hashes for every evidence file except itself.

## Leftovers and blockers

- Windows 7 build 7601 exposes no UI Automation text nodes for these fixtures,
  so multiwindow text assertions were skipped and replaced by client-space
  real clicks plus pixel/stdout checks.
- D3D11 hardware is unavailable in the VM; probes used WARP or GDI fallback.
- No remaining NaxUI close defect was found on Windows in this VM.
