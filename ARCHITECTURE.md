# Architecture — GHOSTING / GHOSTING ADVANCE
> Project: **GHOSTING / GHOSTING ADVANCE** · Repository: https://github.com/FenerHotspur/ghosting-advance · Default branch: `main` · Docs written 2026-12-17 during the GitHub migration.

## Stack
Plain C (src/game.c, audio.c, plat_win32.c, plat_wasm.c), build.sh, NSIS installer, Android wrapper (Java), Python HTML packer. GHOSTING ADVANCE is a separate HTML version (web/ghosting-advance.html).

## Components / folders
- source/ghosting/ — C source of GHOSTING 2.0.1 (README, LICENSE, src/, android/, installer/, tests/, web/)
- web/ghosting-web.html — browser build; web/ghosting-advance.html and index.html — GHOSTING ADVANCE
- itch/ — store text + screenshots

## Key decisions
- No libraries, plain C

## Sensitive areas
- Android signing keystore + password file are NOT in the repo (kept offline)
