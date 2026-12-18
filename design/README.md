# design/: the single source of truth for the look of every app

| File | What it is |
|---|---|
| `LANGUAGE.md` | The language: principles, tokens, 22 patterns, do and do not, order of work. |
| `tokens.json` | The numbers, machine readable. `apps/ktokens.h` is generated from it. |
| `apps.json` | Where each app stands: language version checked, what deviates, size of the work. |
| `CHANGELOG.md` | Versions of the language. |
| `check.py` | `python3 design/check.py` prints the compliance list and fails when `apps/kui.h` drifts from the tokens; `--write` regenerates `apps/ktokens.h`. |

The design canvas (Claude artifact "Kindle Palm OS", page "Palm OS, redirected") shows the same language as boards; this folder is what the code follows. Change the folder first, then the canvas.
