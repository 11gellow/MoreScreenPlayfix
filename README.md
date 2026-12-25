# MoreScreenPlayfix

**English** · [简体中文](README.cn.md)

Keep windows in place on a multi-monitor Windows desktop when a fullscreen game changes the resolution of your primary display.

When the primary display shrinks, Windows can shift the desktop coordinates of your other displays. MoreScreenPlayfix moves eligible windows back to their original positions relative to each display. Optional primary display protection also moves or resizes background windows that spill onto another screen, then restores them when you return to the desktop.

The tool leaves your display arrangement, game resolution and GPU scaling settings unchanged. It does not inject code into games or install a service. Automatic startup is off by default.

## Download

[Download v2.6.3 for Windows x64](https://github.com/11gellow/MoreScreenPlayfix/releases/download/v2.6.3/MoreScreenPlayfix-v2.6.3-win-x64.zip) · [Release notes and SHA-256 checksums](https://github.com/11gellow/MoreScreenPlayfix/releases/tag/v2.6.3)

The portable ZIP supports Windows 10 version 1703 or later and Windows 11 on x64. Extract the entire archive to a writable folder. No compiler or Python installation is required for normal use.

## Quick start

1. At your usual desktop resolution, arrange your windows. Keep each window on one display. Fullscreen video on a secondary display is supported.
2. Double-click **StartProtect.cmd** and leave the console open. Wait about a second for the tool to record your layout.
3. Switch into a fullscreen game that changes the display resolution. Use Alt+Tab to return to the desktop and check that your windows return to their original positions.
4. To stop the tool, return to the desktop, let the windows settle and double-click **StopFix.cmd**.

Only one instance can run at a time. Stop the current instance before switching modes, including when leaving a preview.

| Script | What it does |
| --- | --- |
| `PreviewFix.cmd` | Preview moves on secondary displays without moving windows. |
| `PreviewProtect.cmd` | Preview changes on both primary and secondary displays. |
| `StartFix.cmd` | Reposition eligible windows on secondary displays, including fullscreen video. |
| `StartProtect.cmd` | Also protect ordinary and maximized background windows on the primary display. |
| `StartFixAdmin.cmd` / `StartProtectAdmin.cmd` | Run the corresponding mode as administrator to handle elevated applications. |
| `StopFix.cmd` | Stop the active instance, including a preview or background instance. |

## Start automatically at sign-in

Double-click **AutoStart.cmd** to view the current user's settings. The menu is in Chinese. Enter a number from the table below. Changes take effect the next time you sign in to Windows.

| Option | Effect |
| --- | --- |
| **1** Standard | Creates a shortcut in your Startup folder. Keep the extracted folder in place. If you move it, enable startup again. |
| **2** Administrator | With approval from the current administrator account, copies the background executable to a dedicated folder under Program Files and schedules it to run 10 seconds after you sign in. Use this mode for elevated applications. |
| **3** Disable | Removes automatic startup without stopping the running instance. |
| **0** Exit | Leaves the settings unchanged. |

Both startup modes enable secondary display compensation and primary display protection. They run without a console or diagnostic logs. To stop the tool for the current session only, use `StopFix.cmd`. It will start again at your next sign-in.

**Updating or uninstalling** — Run `StopFix.cmd`, then select **3** in the old folder's `AutoStart.cmd` menu. If the background executable was still in use, stop it and select **3** again. After updating, enable startup from the new folder.

If Windows blocks the unsigned PowerShell script, verify the download and review the script first. If you trust it, open the properties of `AutoStart.ps1` and select **Unblock**. On a managed device, contact your administrator if organizational policy prevents execution.

## How it works and limitations

- The tool identifies each display and calculates how far its desktop origin moved. A fullscreen window can follow its secondary display. The tool allows small frame overhangs of up to 2 pixels at 100% scaling or 3 pixels at 150%, capped at 4 pixels. Secondary display compensation requires the display's own resolution and DPI to remain unchanged. Minimized, always-on-top, tool and owned windows may be skipped, as may windows you are dragging.
- When the primary resolution shrinks, the tool submits adjustments in sequence. When it expands, it processes up to four groups concurrently, preserving the order of windows within each process. A change to the set of displays or the primary display resets the baseline.
- Primary display protection restores a window only if its identity, state and temporary bounds still match. If an adjustment times out, the tool keeps the original bounds and checks for late changes for up to five seconds after the original desktop layout returns. Applications that enforce a minimum size, rearrange themselves or reject adjustments may prevent restoration.
- Compensation happens after a display change, so a brief jump may still be visible. Window bounds can include invisible borders. Timing data measures window geometry changes and cannot establish when pixels appeared on screen or how fast the game rendered frames.

## Build from source

Install PowerShell and MinGW-w64 with a C++17-capable `g++` on your `PATH`. Return to the desktop and stop any programs you are about to replace. From the project directory, run

~~~powershell
.\build.ps1
~~~

## Diagnostics and tests

Manual sessions write `logs/fix-*.csv`. A result of `verified` means the observed window matched its target. The tool uses `verified-late` for delayed confirmation and `not-verified` when it could not confirm the change within the verification period. For the first 15 minutes, it also writes `logs/stages-*.csv`. Pair each `submit` event with its `returned` event by window handle within the same display change.

The source build includes additional diagnostic tools. Run `Start.cmd` for a 15-minute read-only observation session or `Stop.cmd` to end it early. With Python 3 installed, the observer script can generate `report.csv`. To sample the initial set of eligible windows and track foreground changes independently for 900 seconds, run

~~~powershell
.\Probe.exe 900
~~~

Logs stay on your computer. Review them before sharing because they may include application names, process IDs, window handles, hashed display identifiers, timestamps and coordinates.

To run the tests, install Python 3 alongside the build tools and run

~~~powershell
.\build.ps1 -Tests
'' | .\test_fix.exe
python -m unittest test_analysis
~~~

Use `inspect.exe` to inspect eligible windows without moving them. To replay secondary display adjustments, run `python replay.py` followed by the path to an observer session directory. The Windows API tests use their own hidden windows and leave your application windows untouched.
