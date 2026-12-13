# Validation for version 1.1.2

Validated on Windows 11 x64, build 26100. The release is unsigned.

All **63 integration checks passed**. They cover ascending/descending header clicks on all four columns, selection and draft preservation during sorting and live refreshes, the original automatic ChatGPT behavior, and the native Manage windows panel: choosing individual windows, rejecting empty titles, preserving unsaved edits, maintaining custom titles on another application and ChatGPT, excluding one ChatGPT window, restoring automatic mode, changing default policy while keeping explicit choices, closing/reopening the panel, persistence across updater restarts, rejection of stale window identities, unmanaged replacement windows, startup registration and quiet-startup migration, pause/resume, Unicode, minimized/restore behavior, clean exit, and preservation of the global screen-reader setting.

The repeated-refresh resource check uses one controlled synthetic accessibility provider so activity in the user's other ChatGPT windows does not distort the handle comparison. The test runner preserves and restores this application's existing preferences and startup setting. Its test fixtures do not navigate or edit real conversations.

The management layout was visually inspected for 1.1.0 using synthetic windows. Version 1.1.2 adds column sorting. Native header-click checks verified all four columns in ascending and descending order at the current display configuration, including live row movement and preservation of the selected window and unapplied custom text. The current native-panel smoke check also verifies the panel title and all expected controls. No private window screenshots or diagnostic title reports are published.

The release audit rebuilt identical bytes, inspected the PE, and opened the actual native management panel from a folder containing only the EXE, with PATH limited to Windows System32. Direct imports are nine Windows system DLLs, including the operating system's GDI and common-controls components. No CLR header, delay imports, C runtime, or compiler runtime is linked. ASLR, high-entropy address space, and NX are enabled. The C sources passed the LLVM/Clang 23.1.7 static analyzer without diagnostics.

The diagnostic reader also read 7 available titles from 12 live ChatGPT windows; others were minimized or unavailable. Live inspection read document titles without editing conversations. Individual inaccessible/elevated/protected applications and applications that ignore external captions remain subject to Windows/application restrictions.

No separate clean Windows VM, Windows 10 machine, or ARM64 machine was tested. Native layout was inspected at the current display configuration; multiple physical DPI configurations were not exhaustively tested. The DLL audit covers direct imports rather than every internal dependency of Windows. Static analysis and passing tests do not prove the absence of defects.

SHA-256 of TaskbarTitleManager.exe: `673e107684d4b09fa8c332e0995f28f5fa2c60b02055f92eeddfacbbd70a313c`

Detailed outcomes and provenance: [validation/v1.1.2](validation/v1.1.2/). Repeat checks with `python tests/integration_test.py` and `python tools/verify_release.py` after building. Development Python and LLVM-MinGW are needed for these source checks; download users need neither.
