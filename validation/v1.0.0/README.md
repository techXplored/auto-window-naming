# Version 1.0.0 validation evidence

[results.json](results.json) records all 20 integration check outcomes, binary imports/security flags, repeat-build equality, fresh-folder launch, caption-only live validation, release artifact hashes, and the exact source commit used for the released executable.

[release-audit.json](release-audit.json) is the output of the repeatable [release audit tool](../../tools/verify_release.py). [VALIDATION.md](../../VALIDATION.md) explains the scope and limits in prose.

The integration [test runner](../../tests/integration_test.py) and [synthetic accessibility provider](../../tests/window_fixture.c) are included. The [PE audit](../../tools/verify_binary.py) needs only a development Python installation. Building and integration tests also need LLVM-MinGW; download users need neither tool.

The C source passed the LLVM/Clang 23.1.7 static analyzer with no diagnostics using the command recorded in results.json. This is additional evidence, not proof that the application is free of defects.

Reports contain synthetic test labels, aggregate window counts, and public artifact hashes. Private ChatGPT titles, diagnostic TSV files, credentials, user paths, and conversation messages are not published.

Coverage limits remain explicit: no separate clean Windows VM, Windows 10 machine, or ARM64 machine was tested. Some live ChatGPT windows were minimized or unavailable. The executable is unsigned.
