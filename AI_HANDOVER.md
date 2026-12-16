# AI_HANDOVER — GHOSTING / GHOSTING ADVANCE

> Project: **GHOSTING / GHOSTING ADVANCE** · Repository: https://github.com/FenerHotspur/ghosting-advance · Default branch: `main` · Docs written 2026-12-17 during the GitHub migration.

This file is written for any AI assistant (ChatGPT, Gemini, Claude, …) or human developer taking over. It is self-contained: you do not need previous chat history.

## 1. What the project does
Tiny black-and-white Game Boy-style platformer where your own motion trail becomes solid platforms; 14 rooms, room editor with share codes. Same C game code runs on Windows, browser (WASM) and Android.

## 2. Technology and architecture (short; details in ARCHITECTURE.md)
Plain C (src/game.c, audio.c, plat_win32.c, plat_wasm.c), build.sh, NSIS installer, Android wrapper (Java), Python HTML packer. GHOSTING ADVANCE is a separate HTML version (web/ghosting-advance.html).

Repository layout:
- source/ghosting/ — C source of GHOSTING 2.0.1 (README, LICENSE, src/, android/, installer/, tests/, web/)
- web/ghosting-web.html — browser build; web/ghosting-advance.html and index.html — GHOSTING ADVANCE
- itch/ — store text + screenshots

## 3. Current status
**Works (as recorded by the project files; re-verify before relying on it):**
- 2.0.1 released (installer, portable zip, APK, web)

**Does not work / known problems:**
- Not rebuilt during migration

## 4. Install, build, run
1. See source/ghosting/README.md (build.sh; MinGW for Windows, emscripten for web).

## 5. Test
- source/ghosting/src/plat_test.c and tests/solutions.txt.

CI: No CI (engine needs a licensed desktop install); see TESTING.md.

## 6. Next tasks (in order)
1. —

## 7. Important decisions already taken
- No libraries, plain C

## 8. Do not change without understanding the dependencies
- Android signing keystore + password file are NOT in the repo (kept offline)

## 9. What is NOT in this repository (and why)
- Release binaries and zips, Surumler-ve-Paketler/imza-anahtari (keystore + password)

## 10. History
Snapshot + commit adding 2.0.1 source.

## 11. Rules for whoever continues
- The owner (GitHub: FenerHotspur) makes product decisions; ask before purchases, publishing, deleting, or changing visibility.
- Work on a branch, open a pull request, describe what you tested. Never force-push the default branch.
- Never commit secrets: keystores, passwords, API keys, Plex tokens, `.env` files, `local.properties`.
- Keep this file, PROJECT_STATUS.md and CHANGELOG.md updated in the same pull request as the change.
- A successful command is not proof: re-read/re-run to verify, and write down what was not tested.
