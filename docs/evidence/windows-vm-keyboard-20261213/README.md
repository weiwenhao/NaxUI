# Windows VM keyboard evidence status

Owner stopped Windows VM testing on 2026-12-13 and asked that later verification use real hardware.

## Last real Session 1 run (Windows 7 SP1 7601 x86_64, QEMU TCG, UTM UUID 5428F250-21CB-48DC-ACD7-339F4475E084)

Run: 19:11:02-19:11:35 guest time. Toolchain: Nax `weekly.2026.50`, pin `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`, compiler `nax v0.7.4`. Branch base `f3d33d0`.

| item | result | detail |
| --- | --- | --- |
| button-focus | PASS | focus=click-delete-reset key=90 down=1 up=1 clicks=0 |
| key-symmetry-a | PASS | key=65 down=1 up=1 repeat=0 clicks=0 |
| key-symmetry-left | PASS | key=1001 down=1 up=1 repeat=0 clicks=0 |
| autorepeat-hold-b | FAIL (harness) | driver sent one keydown; keybd_event does not synthesize hardware auto-repeat |
| win-key-alone | PASS | down=1 up=1 downmeta=1 upmeta=0 clicks=0 |
| win-key-start-menu | PASS | foreground_lost=1 restored=1 |
| button-refocus | PASS | focus=uia-setfocus key=90 down=1 up=1 clicks=0 |
| shortcut-ctrl-a | PASS | down=1 up=1 downctrl=1 upctrl=1 clicks=0 |
| shortcut-ctrl-c | PASS | down=1 up=1 downctrl=1 upctrl=1 clicks=0 |
| win-combo-a | PASS | delivered=1 down=1 meta=1 clicks=0 |
| text-focus-typing-x | FAIL (harness) | line matcher counted focus/text-key lines; value `<x>` was captured |
| win-key-no-text | FAIL (harness) | Win down/up arrived with meta=1/0, but driver read before flush and counted wrong lines |
| close-exit | PASS | exited=1 elapsed_ms=562 exit_code=0 |

Raw stdout/stderr and screenshots are in `run-20261213-1911/`.

## Build and run commands

Host/worktree: `/Users/zc/orca/workspaces/NaxUI/naxui-windows-vm-evidence`, branch based on `f3d33d0`.

```sh
export NAX_ROOT=$PWD/.toolchain/nax-src
.toolchain/nax-src/build-host/nax build --target windows_amd64 -o build-win/keyboard_probe.exe \
  --ldflags ".naxui/build/native/win32/gnu/win32.obj .naxui/build/native/win32/gnu/image.obj \
  .naxui/build/native/win32/gnu/platform.obj .naxui/build/native/win32/gnu/diagnostics.obj \
  .naxui/build/native/win32/gnu/windows_text.obj .toolchain/sdk/gdi32.lib .toolchain/sdk/comdlg32.lib \
  .toolchain/sdk/shell32.lib .toolchain/nax-src/lib/windows_amd64/ucrtbase.lib \
  .toolchain/nax-src/lib/windows_amd64/libmingw32.lib /tmp/xn/win7_time_shim.obj /tmp/xn/swprintf_shim.obj" \
  examples/keyboard_probe/keyboard_probe.n
```

Guest run (real Session 1 desktop, WinSta0):

```bat
powershell -ex bypass -f g2.ps1
```

`g2.ps1` downloads `gui.ps1`, `kb.ps1` and `kbd.exe`, runs
`powershell -ExecutionPolicy Bypass -File kb.ps1 -Exe kbd.exe -OutDir outkb`,
then uploads the raw output folder. The driver uses real `keybd_event`
injection and real `WM_CLOSE`; no CI or shared-core result is counted.

## Limits

- Guest is native x86_64 Windows 7 SP1 under QEMU TCG on Apple M4. This is
  not Windows on Arm and makes no hardware-matrix claim.
- UTM guest agent is not installed; staging and collection use the guest FTP
  client from a logged-in Session 1 console.
- The repeat test uses an injected repeated-keydown stream because
  `keybd_event` does not synthesize hardware auto-repeat.

## Outstanding

The driver was corrected after this run (Delete reset maps to VK 46; injected repeat stream; narrower text-line matching; longer Win-key settle). That corrected driver was never rerun because the owner stopped VM testing. The owner then requested commit and merge, so this evidence, the probe and the Windows close/key fix are committed together. `scripts/kb.ps1` is the corrected driver; its repeat/text fixes were not rerun before VM testing stopped.

## Follow-up: SendInput helper

`tests/smoke/windows_gui_helpers.ps1` now injects keydown/keyup with
`SendInput`/`KEYBDINPUT`, `MapVirtualKeyW` scan codes and extended-key flags
instead of `SendMessageW` window messages. The autorepeat assertion remains an
explicit two-keydown stream, because `SendInput` does not synthesize hardware
autorepeat. This follow-up has no new interactive runtime result: the Windows
VM was stopped before it could be rerun, and Windows CI only compiles the
interop and parses the scripts.
