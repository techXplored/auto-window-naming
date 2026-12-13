# Version 1.1.0 checks

[results.json](results.json) contains all 51 integration outcomes, native panel/isolated-folder checks, reproducible build and binary dependency/security-flag audit, static-analysis result, and the exact code commit used for the executable. It contains no private chat titles or screenshots.

See [VALIDATION.md](../../VALIDATION.md) for the tested scope and limitations. The [integration runner](../../tests/integration_test.py), [synthetic accessibility provider](../../tests/window_fixture.c), [binary auditor](../../tools/verify_binary.py), and [release smoke/rebuild tool](../../tools/verify_release.py) are public.

The resource check isolates a selected synthetic UIA provider from other live application activity. Existing user settings and startup registration are restored by the test runner. The source commit in results.json precedes this evidence-only commit; application code is identical in both.
