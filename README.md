# Auto Window Naming

A small, free Windows utility from [TechXplored](https://techxplored.xyz/tools/auto-window-naming.html) that keeps each ChatGPT desktop window's taskbar and Alt+Tab caption matched to its active chat.

**Download the EXE and run it. No installer, AutoHotkey, .NET, Python, Visual C++ Redistributable, or other runtime installation is required.**

## Download and use

Get `AutoWindowNaming.exe` from the [latest GitHub release](https://github.com/techXplored/auto-window-naming/releases/latest), or use the [TechXplored download page](https://techxplored.xyz/tools/auto-window-naming.html). The optional portable ZIP contains the same EXE and documentation. The EXE works by itself.

1. Save the EXE in a folder where you want to keep it, then double-click it.
2. Open ChatGPT desktop windows as usual. Their taskbar and Alt+Tab captions follow their active chat titles.
3. Right-click the window icon in the Windows notification area for **Update titles now**, **Pause automatic titles**, **Start when I sign in**, and **Exit**. The icon may be in the notification area's overflow menu.

Automatic startup is off by default. Enabling it writes one setting for your current Windows account; no administrator access is needed. Choose the EXE's permanent folder before enabling it. If you move the file later, run it from its new location and enable startup again.

For removal, turn off **Start when I sign in**, choose **Exit**, and delete the EXE. Launching a second copy refreshes titles and exits without starting another watcher.

If you previously used an AutoHotkey title updater, exit that script and remove its startup shortcut before using this utility. AutoHotkey does not have to be uninstalled if you use it for other scripts.

## Requirements and limits

- Windows 10 or Windows 11, **x64**, and the ChatGPT Windows desktop app. ARM64 and 32-bit Windows have not been validated.
- Run under the same Windows account and at the same privilege level as ChatGPT. The EXE requests normal user privileges.
- The normal polling interval is 750 milliseconds. Actual refresh time also depends on ChatGPT and Windows accessibility responding.
- Minimized, suspended, or loading windows can temporarily retain an older caption. They refresh when restored and their accessibility title becomes available.
- This changes the Windows caption, not the conversation name in ChatGPT. Browser tabs and other applications are outside its scope.
- ChatGPT updates may change its accessibility structure and require a utility update.
- The current release is unsigned. Windows may display an unknown-publisher or reputation warning. Release checksums are provided to verify the downloaded bytes; a checksum is not a code-signing certificate.

## Privacy

The utility reads the accessibility **document title**, which ChatGPT exposes as the active chat name. It does not collect message text, send keystrokes, change conversations, or make network requests. It leaves the global Windows screen-reader setting unchanged. No logs or chat titles are saved during normal use.

The optional `--inspect` command writes captions and document titles to the report path you explicitly supply; those titles can contain private information. Diagnostic reports are not included in release archives.

## Command line

```text
AutoWindowNaming.exe                       Run the tray utility
AutoWindowNaming.exe --inspect report.tsv  Read titles into a UTF-8 TSV report
AutoWindowNaming.exe --once                Update captions once and exit
AutoWindowNaming.exe --refresh             Refresh the running utility
AutoWindowNaming.exe --pause               Pause the running utility
AutoWindowNaming.exe --resume              Resume the running utility
AutoWindowNaming.exe --quit                Exit the running utility
```

Exit codes: `0` success, `2` initialization or argument error, `3` diagnostic report could not be opened, `4` no running instance for a control command. A successful inspection can contain unavailable titles; check each row's status.

## Build from source

Development tools are needed only to build the program, not to run a release download. The reference build uses the open-source **LLVM/Clang and MinGW-w64** toolchain. Visual Studio and the Microsoft .NET SDK are not used.

Download [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261202), extract it, set `LLVM_MINGW` to that folder, and run:

```bat
set "LLVM_MINGW=C:\tools\llvm-mingw-20261202-ucrt-x86_64"
build.cmd
```

The result is `build\AutoWindowNaming.exe`. The freestanding C build links no C runtime, compiler runtime, C++ library, or third-party application framework. Its imported DLLs are Windows system components. `tools/verify_binary.py` checks the PE imports and security flags (Python is a development tool only).

`tests/window_fixture.c` implements a synthetic accessibility provider for integration testing; it is never included in the portable download. See [VALIDATION.md](VALIDATION.md) for the tested scope and outstanding platform coverage.

## Published checks

The [version 1.0.0 validation evidence](validation/v1.0.0/) includes the detailed pass/fail results and binary audit. The test runners and synthetic provider are public alongside the application source. Run `python tools/verify_release.py` after building to repeat the build-equality, import, and fresh-folder checks. Test outputs and diagnostic TSV files stay in the ignored build folder.

## License

Original application code and documentation are available under the [MIT license](LICENSE). See [NOTICE.md](NOTICE.md) for build tools and operating system dependencies. This is an independent TechXplored utility, unaffiliated with OpenAI or Microsoft.
