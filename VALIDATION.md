# Validation for version 1.0.0

Validated on Windows 11 x64, build 26100. The release is unsigned.

The release executable passed 20 integration checks using an original synthetic Windows accessibility provider. The checks covered initial caption updates, chat title changes, newly opened windows, exclusion of tool windows and other executable names, read-only inspection, pause/resume, manual refresh while paused, Unicode/line-break handling, empty/unavailable titles, document-ID filtering, minimized/restore behavior, duplicate launches, startup registration/removal, stable process handle count during repeated refresh, clean exit, and preservation of the global screen-reader setting.

The packaged executable also read available document titles from live ChatGPT desktop windows and corrected an intentionally stale caption on the Auto Window Naming chat window. This caption-only test did not navigate or edit any conversation. In the live inspection, 5 out of 10 windows exposed a readable title; others were minimized or temporarily unavailable.

The EXE launched successfully from a fresh folder containing only that EXE, with PATH restricted to the Windows system directory. PE import inspection found only seven Windows system DLLs, no delay-load imports, and no CLR header. The freestanding build links no C runtime or compiler runtime. ASLR, high-entropy address space, and NX flags are present. A second build produced identical bytes.

No separate clean Windows VM was tested. Windows 10 and ARM64 have not been tested on separate machines. The DLL audit covers direct imports; Windows supplies the internal dependencies of its own accessibility/COM components. These checks do not prove compatibility with every Windows/ChatGPT version or eliminate unsigned-download reputation warnings.

SHA-256 of AutoWindowNaming.exe: `dfc9e927ae34317f6bf6edc94bcca5388ed8984a085cf04e80c5b1d14ea14c23`

## Repeat the integration checks

Close any running Auto Window Naming instance and any earlier title-update script. Build with `build.cmd`, set `LLVM_MINGW`, then run `python tests/integration_test.py` using a development Python installation. The test fixture runs under the names ChatGPT.exe and OtherApp.exe so executable-name filtering is exercised. It does not run a real ChatGPT instance or alter conversation contents. Test outputs are written under the ignored `build/test-results/` directory.
