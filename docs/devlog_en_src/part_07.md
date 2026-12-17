## 14. v3.02.3 — G.7–G.11: Closing the Audit and the Release Pipeline (December 16, 2026)

**Task.** Close the audit findings: 3 critical, 24 medium, 100 cosmetic; along the way, three separate operational improvements (G.7–G.9) and one feature (G.11); then rebuild and re-verify the release.

**Done.**

- **G.7.** The `HeapHygiene` and `SaveInspector` keys are now independent of `SaveLoadMonitor` — they can be enabled without enabling the save/load monitor.
- **G.8.** "Silent exit": if the game was closed by a script via `MWSE.dll` (os.exit / Expeditious Exit functions), no dump is taken and the `CrashDumps` folder is not created.
- **G.9.** Added the `LoadGameMenu` hook (the menu with the save list) for MB (`0xC4EB0`); now three menu points are hooked: `SaveGame` (save) 0xC4250, `LoadGame` (load) 0xC4800, `LoadGameMenu` (load menu) 0xC4EB0.
- **G.10 — 3 critical:**
  - `va_list` (variable argument list) in the engine's printf: we form the ready string before the call;
  - `_snprintf_s(…, _TRUNCATE, …)` in the console extension and popup — **an old bug is closed**: a crash on long scripts in Tamriel Rebuilt dialogues with `EnableConsole=1`;
  - SaveCleaner: `MoveFileExA(tmp, fullPath, MOVEFILE_REPLACE_EXISTING)` instead of `DeleteFileA` + rename (the save is no longer lost on a failure between steps).
  Commit `1303af7`.
- **G.10.4–27 — 24 medium.** Concurrency and `InitOnce`/`SRWLOCK` (one-time initialization and read-write locks in Windows), cooperative stop of ModConflictAnalyzer, the console, `objectId < subSize` checks in EspParser, `PatternMatcher` for TEXT_RUEN, bounds and `result != 0` in SaveCleaner, 500 ms ScriptMonitor throttling, etc. Commit `6e5dbc8`.
- **G.10.28–127 — 100 cosmetic** (seven groups): SEH memory-read protection, bounds, races, dead code; `Zvezda`'s false alarms. Commits `08acfb7` and `8426e8d`.
- **G.11.** During topic lookup (the `.top`/`.mrk` keys), Cyrillic is no longer normalized — only Latin A-Z→a-z, as in 1C (`checktopic sub_10004FB0`). This fixes "@поручениях#" [about errands] for Sellus in 1.2 and dialogue topics in 1.3. Commit `84eff19`, build `CB9373F1…`.
- **Release pipeline 3.02.3.** Staging: `text.dll` 593 408 bytes, SHA-256 `CB9373F1C51EA4C3186A89D81DDA467D1C45C148B88D2B2B19EA25BE3097931B` (build December 16, 19:47:23). The sources are synchronized (138 files, 0 discrepancies), the archives `text_dll_3.02.3.zip` (555 046 bytes) and `Source code (исходный код) 3.02.3.7z` (335 529 bytes) are rebuilt, the old ones are moved to `release\backup`. The DLL is deployed to all 5 stands and MFR. Descriptions of all keys are moved to `what_it_do.txt` (RU/EN); only bare keys remain in `angel.ini`. For complete silence in the logs, the master key `Logging=0` is set in `[General]`.
- **Tests.** SaveCleanerSelfTest: 89 checks, 0 errors. `Luna`'s MFR run on build G.10.28–127 (`95A666AB`, 19:08:07) was clean; after G.11, 1.2.0722 and 1.3.1029 were confirmed (December 16).
- **Retro releases.** On December 16, 2026, the 2025 history was restored: the `history` branch of three orphan commits (commits without a parent, with the original dates October 13, 2025, October 27, 2025, November 6, 2025; `text_dll_*` archives and sources, `build/` excluded, documentation re-encoded to UTF-8), annotated tags `v3.01.1`, `v3.01.2`, `v3.01.3`, GitHub Releases with assets and verified SHA-256.

**Problems and solutions.**

- **66–67 — audit false alarms**; cancelled by `Landishi` so as not to "fix" what works.
- **ScriptMonitor observation:** on December 16 at 18:21:03 a tick of 6038 ms was recorded with 0 active scripts (the last VM command was End). It did not recur on 1.2/1.3 or on MFR at 19:09 — left under observation, not fixed.
- **Regression after G.11:** only 1.2 and 1.3 were confirmed; 1.6.1820 and 1.4.1313 awaited re-verification (see the status below).
- **APPCRASH on exit** (`0xc0000005` in ntdll.dll 10.0.26100.10248; offsets 1.2 `0x4F4D9`, 1.3 `0x4E938`) — not a regression (a known game crash on exit), deferred by `Landishi`.

**Summary.** 3.02.3 is a public release with an update. The list of changes is huge, but behind it is a simple thing: bugs that had lived in the code for years are closed, and the release pipeline has become reproducible (build → stands → archives → sources → tags).

---

## 15. v3.02.3 — Status as of December 16, 2026

**Open.**

- Regression of stands **3 and 4 (M+B / M+T+B, 1.6.1820)** and **5 (M+T 1.4.1313)** after G.11: 1.2.0722 and 1.3.1029 have already been confirmed on December 16; MFR was checked on the previous build `95A666AB`. A final run on `CB9373F1…` is needed.
- Loose ends from `HealthMonitorCheck.md` (§7 — audit results for 12 monitors): ModelMonitor — the interior path is not checked; GraphicsMonitor — Release VB/IB and the texture table >1024; ObjectCollisionMonitor — planar/raycast/CollisionResolver; MemoryMonitor — two unidentified regions; FileSystemMonitor — the CreateFileW branch. The texture cache and NoteCellUnloaded are already closed in G.5–G.6.
- ScriptMonitor observation (6038 ms, December 16) — does not reproduce.
- Roadmap: MWSE integration, MCP memory map, the `.help` command, multilingual support.
- An idea from early chats (porting MCP fixes): **translate the text the player reads, not the text the game engine reads for animations and scripts.** Find where Morrowind stores race IDs and normalize the checks (Argonian swimming, helmets, shoes) so that translated names do not break mechanics — not by crude string replacement in memory, as in MCP.
- MCP: steps 5.3–5.5 — "MCP on top of our DLL", smoke tests on clean installs, closure.

**Deferred.**

- APPCRASH on exit (0xc0000005 in ntdll; offsets above) — not a regression; it is a known vanilla crash on exiting the menu, MCP fixes it with a separate patch.
- Experiments NativeCellEvict (−54 MB in game, exit crash 3/3, MFR does not start) and ModelCacheEvict (UAF on the 4th teleport) — the gates default to 0, left as research.
- Polish localization — frozen on November 28, 2026.

---

## 16. v3.02.3 — Developer tools and CI (December 17, 2026)

**Why.** So contributors can verify layouts, signatures, and encodings locally
without launching the game, while CI catches build and documentation drift.

**What was added.** The repository now tracks and documents the tools in [tools/README.md](../tools/README.md):

- `tools/verify_layout.py` — checks address and patch tables against `Morrowind.exe`;
- `tools/sig_search.py` — masked byte-signature search;
- `tools/check_encodings.py` — encoding and line-ending checks;
- `tools/test_ordinals.cpp`, `tools/he_load_host.cpp`, `tools/he_crash_host.cpp`, `tools/he_audio_host.cpp` — console test hosts for a test build of `text.dll`;
- `tools/scripts/save_inspector.py` — `.ess` inspection with no external dependencies;
- `tools/scripts/gen_sigs.py` and `verify_sigs.py` — signature generation and verification; paths are passed as arguments, and a mismatch returns a nonzero code;
- `tools/scripts/backup_1c.py` — local backup of the original `Text.dll` files; the DLLs are proprietary and are not committed.
Commits: `50d9d77` (SaveCleaner self-test), `5bafcc3` (tools), `4dcdcb7` (script cleanup).

**Checks.** CI builds `text.dll` and `savecleaner_selftest` (compile check only),
and separately validates the English devlog and RU/EN structural parity.
Running the game, the self-test, and the stands remains manual — see [TESTING.md](../TESTING.md).

**What was removed.** One-off RE scripts with local paths and the built
`test_ordinals.exe` were moved from `tools/` into ignored `_work/`; only maintained
tools remain in the repository.

---

