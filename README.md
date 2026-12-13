# Taskbar Title Manager

Custom taskbar and Alt+Tab titles for selected application windows, with automatic chat titles for ChatGPT. A free, portable Windows utility from TechXplored, written in C.

**Download `TaskbarTitleManager.exe` and run it. No installer, AutoHotkey, .NET, Python, Visual C++ Redistributable, or additional runtime installation is required.**

## What changes

The utility changes the **Windows window caption** used by taskbar thumbnail previews and Alt+Tab. A standard Windows title bar can show the same caption. Applications that draw their own title bar or in-app header can keep displaying separate text; that application-drawn text is outside the utility's scope. It does not rename a document, chat, or tab inside the application.

## Download and use

Get the EXE from the [latest GitHub release](https://github.com/techXplored/auto-window-naming/releases/latest). The optional portable ZIP contains the same executable and documentation. The EXE works by itself. The TechXplored website listing is still being reviewed; GitHub is the current download location.

1. Save the EXE in a folder where you want to keep it, then double-click it to open **Manage windows**.
2. Select an open window. Use **Find a window or app** to narrow the list.
3. Choose its **Naming mode** and select **Apply**:

| Mode | Behavior |
| --- | --- |
| Leave unchanged | Stop applying titles to this window. Its current caption remains until the application changes it. |
| Automatic chat title | Follow the active chat title. This option is available for ChatGPT desktop windows. |
| Custom title | Keep the title you enter, including when the application tries to reset it. Available for ChatGPT and other eligible application windows. |

Other applications start unmanaged. **Automatic ChatGPT titles by default** is enabled initially and covers ChatGPT windows without an explicit per-window choice. Turning it off leaves your explicit choices intact.

**Stop renaming** disables the selected window's rule. **Close** hides the panel while the updater keeps running. Reopen the panel by double-clicking the EXE or the tray icon, or by choosing **Manage windows** from the tray menu. **Exit** in the tray menu stops the utility.

Choices are saved for the current open window and survive a utility restart. A different or reopened window receives the defaults; custom names are not guessed from its application or previous title. Closed-window rules are discarded. Refreshes preserve text you have entered but not yet applied.

Click any column header to sort the list. Click it again to reverse the order; the arrow shows the current direction. Sorting is case-insensitive and stays active as window titles and statuses refresh. Your selected window and any unapplied custom title stay selected while rows move.

## Startup and removal

Right-click the notification-area icon and choose **Start when I sign in** to enable startup for your current Windows account. Startup is optional and off by default. Sign-in startup runs quietly in the notification area. Choose the EXE's permanent folder first; if you move it later, run it from the new location and enable startup again. An existing startup entry for the previous AutoWindowNaming.exe in the same folder is migrated to the new filename. Earlier quiet-startup behavior is preserved.

To remove the utility, turn off **Start when I sign in**, choose **Exit**, and delete the EXE. Saved choices are local to your account under `HKEY_CURRENT_USER\Software\TechXplored\AutoWindowNaming`; uninstalling by deleting the EXE does not erase these preferences. Exiting stops title enforcement; an application can retain its last caption until it updates the caption itself.

If you previously used an AutoHotkey title updater, exit that script and remove its startup shortcut. AutoHotkey does not need to be uninstalled if you use it for other scripts.

## Requirements and limits

- Windows 10 or Windows 11, **x64**. Runtime and integration validation was performed on Windows 11 x64; a separate Windows 10 or ARM64 machine was not tested.
- Normal visible, titled application windows that Windows allows the utility to inspect. Tool windows, owned popups, and the utility's own windows are excluded. Windows can block changes to elevated or protected applications; run at the same account and privilege level as the target. The utility does not elevate itself.
- Automatic chat titles require the ChatGPT Windows desktop app's accessibility document title. Browser tabs and active documents inside other applications are not automatically detected.
- The normal polling interval is 750 ms. Refresh time also depends on Windows and ChatGPT responding. Minimized or suspended ChatGPT windows refresh when restored. Custom titles can also be applied to minimized windows.
- A custom title is limited to 511 UTF-16 code units. Empty titles are rejected; line breaks are normalized to spaces. Some applications ignore external caption changes or show separate taskbar text; their behavior is not guaranteed.
- ChatGPT updates can change its accessibility structure and require a utility update.
- The release is unsigned. Windows may display an unknown-publisher or reputation warning. Published checksums identify the downloaded bytes; they are not a signing certificate.

## Privacy

The panel reads window captions and application executable names to list open windows. Automatic ChatGPT mode reads its accessibility **document title**, not conversation messages. Custom titles, per-window identities, and the default automatic setting are saved locally for your current Windows account. Original window captions and automatic chat titles are not saved as preferences.

The utility makes no network requests, sends no keystrokes to managed applications, edits no conversations, and leaves the global Windows screen-reader setting unchanged. Normal operation creates no logs.

The optional `--inspect` command saves current ChatGPT captions and accessibility titles to the report path you explicitly supply. Reports can contain private titles; they are excluded from Git and release archives.

## Command line

```text
TaskbarTitleManager.exe                       Open Manage windows and run the updater
TaskbarTitleManager.exe --manage              Open the panel, starting the updater if needed
TaskbarTitleManager.exe --background          Run in the notification area
TaskbarTitleManager.exe --inspect report.tsv  Read ChatGPT titles without changing captions
TaskbarTitleManager.exe --once                Apply current window choices once and exit
TaskbarTitleManager.exe --refresh             Refresh the running updater, even while paused
TaskbarTitleManager.exe --pause               Pause automatic title changes
TaskbarTitleManager.exe --resume              Resume title changes
TaskbarTitleManager.exe --quit                Exit the running updater
```

Exit codes: `0` success, `2` initialization or argument error, `3` diagnostic report could not be opened, `4` no running instance for a control command. A successful inspection can still contain unavailable titles; check each row's status.

## Build and repeat the checks

Development tools are needed only to build or test the source. Release users need none of them. The reference build uses open-source **LLVM/Clang and MinGW-w64**, without Visual Studio or the .NET SDK.

Download [LLVM-MinGW 20261202](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261202), extract it, and run:

```bat
set "LLVM_MINGW=C:\tools\llvm-mingw-20261202-ucrt-x86_64"
build.cmd
```

The result is `build\TaskbarTitleManager.exe`. The freestanding C build links no C runtime, compiler runtime, C++ library, or third-party application framework. The GUI uses Windows' own common controls and drawing components.

With a development Python installation, close the running updater and run:

```text
python tests/integration_test.py
python tools/verify_release.py
```

The integration runner preserves/restores this application's settings and startup entry. Its synthetic provider verifies caption behavior without editing real conversations. The release audit repeats the build, checks the PE imports/security flags, and opens the native panel from an isolated folder with only the Windows system directory on PATH. Test outputs and private diagnostic TSV files remain under the ignored `build/` folder.

Detailed pass/fail results are public in [validation/v1.1.2](validation/v1.1.2/). [VALIDATION.md](VALIDATION.md) records tested scope and limits. Earlier results remain in the versioned [validation](validation/) folders.

## License

Original code, icon, and documentation are available under the [MIT license](LICENSE). See [NOTICE.md](NOTICE.md) for build tools and Windows dependencies. This independent TechXplored utility is unaffiliated with OpenAI or Microsoft.

The internal preferences, window identity tags, and single-instance identifiers retain their earlier names for compatibility. Existing window choices do not need to be recreated. The GitHub repository URL remains unchanged so earlier links continue to work.
