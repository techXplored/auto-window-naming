@echo off
setlocal
if not defined LLVM_MINGW (
  echo Set LLVM_MINGW to the extracted LLVM-MinGW folder first.
  exit /b 1
)
if not exist "%LLVM_MINGW%\bin\x86_64-w64-mingw32-clang.exe" (
  echo LLVM-MinGW x64 compiler was not found.
  exit /b 1
)
pushd "%~dp0"
if not exist build mkdir build
"%LLVM_MINGW%\bin\llvm-windres.exe" -I resources resources\app.rc -O coff -o build\app.res
if errorlevel 1 goto failed
"%LLVM_MINGW%\bin\x86_64-w64-mingw32-clang.exe" -std=c11 -Os -Wall -Wextra -Werror -Wframe-larger-than=3072 -ffreestanding -fno-builtin -fno-stack-protector -ffunction-sections -fdata-sections -nostdlib -mwindows -Wl,--entry,mainCRTStartup -Wl,--gc-sections -Wl,--no-insert-timestamp -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va src\auto_window_naming.c src\window_rules.c src\manage_windows.c build\app.res -o build\TaskbarTitleManager.exe -lkernel32 -luser32 -lshell32 -lole32 -loleaut32 -loleacc -ladvapi32 -lgdi32 -lcomctl32
if errorlevel 1 goto failed
echo Built build\TaskbarTitleManager.exe
popd
exit /b 0
:failed
popd
exit /b 1
