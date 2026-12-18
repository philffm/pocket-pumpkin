# Design language changelog

Versions follow the language, not the Kindle release: minor for a new pattern or token, patch for wording, major when an existing token changes (every app needs a re-check). The version lives in `tokens.json`; `check.py` fails if `apps/kui.h` and the tokens disagree.

## 1.0.0 (2026-12-18)

First version of "Palm OS, redirected": seven principles with a test each, tokens in code units (48 u rows and targets, 56 u bottom bar, 12 u margin), 22 patterns (KEPT from Palm, ADAPTED, NEW), a compliance list for 15 apps, and the later boards: Quick settings, the merged Settings screen, global search, the accessibility group. Source: the design canvas page "Palm OS, redirected" and a read of `apps/kui.h` and 20 apps.
