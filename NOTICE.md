# Build tools and operating system components

Taskbar Title Manager is an original C implementation, previously named Auto Window Naming. It contains no AutoHotkey interpreter, AutoHotkey UIA library, .NET application code, or vendored third-party application library.

The reference release is built with LLVM-MinGW 20261202 (LLVM/Clang 23.1.7 and MinGW-w64 headers/import libraries). The toolchain is a build dependency and is not included in the release download. LLVM is licensed under Apache-2.0 with LLVM exceptions; MinGW-w64 components have their own permissive notices. Consult the exact toolchain's `LICENSE.txt`, `COPYING*`, and source notices when changing or redistributing the build tools.

The application is linked with `-nostdlib`. No MinGW C runtime startup object, LLVM compiler runtime, GCC runtime, C++ standard library, or third-party framework is linked into the application. The two small memory-copy/fill routines in `src/auto_window_naming.c` are original application code. Documented Windows API declarations, COM interface declarations, and system identifier constants are provided by the build headers.

The executable imports KERNEL32.dll, USER32.dll, SHELL32.dll, ole32.dll, OLEAUT32.dll, OLEACC.dll, ADVAPI32.dll, GDI32.dll, and COMCTL32.dll. Windows loads its own UIAutomationCore component through COM. These components are supplied and licensed as part of Windows; they are not redistributed in this package. The import audit verifies the direct executable dependencies, not every internal dependency of Windows.

The icon and application resources are original TechXplored assets. ChatGPT is an OpenAI product. This utility is independently developed and is not endorsed by OpenAI or Microsoft.

Version 1.1.0 uses the operating system's version 6 common-controls activation context for its native management panel. No GUI toolkit or additional runtime is distributed. Per-window choices use original application code and documented Windows APIs.
