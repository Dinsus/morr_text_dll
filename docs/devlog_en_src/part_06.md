## 11. v3.02.3 — Bilingual Support, Dictionaries, and mark_topic for Plain M (November 24, 2026)
A return to the old.
**Task.** Three separate pieces of work that converged on one day:

1. **Full bilingual support.** The same `text.dll` must work equally well with Russian localization enabled and without it: everything we show the player ourselves — in-game popups, error windows, console command output, our logs — must exist in two variants and be selected by `EnableRussianLocalization` (1 — Russian, 0 — English). The engine's own texts, release files, and game dictionaries are out of scope. The format, structure, and output order are identical in both languages, the logs remain machine-readable (ASCII tags such as `[corr]` and `Rematch:` are not translated), and hot paths must not pay for language selection: it is a ternary over prebuilt literals.
2. **File dictionaries in plain M.** Drop the mandatory `topdata.bin`/`celldata.bin`: if `*.top`/`*.mrk`/`*.cel` files are present alongside, the game must use them, and `angel.ini` keys must control this.
3. **mark_topic for M.** In M, translation goes through ordinals `text_1..text_5`, but the function that searches for a topic in text (`mark_topic`) does not use the ordinals — so `.mrk` was loaded but never applied.

**Done.**

- **Bilingual support.** The work proceeded in phases 0–5 according to `Luna`'s plan (under strict supervision; sometimes she scares me) and was finished in one day, November 24, 2026. The foundation is the shared `include\Headers_2HelperFunctions\AngelLocalization.h` with the `TEXT_RUEN(ru, en)` macro; it provides a self-contained declaration `extern bool g_EnableRussianLocalization` (it does not pull in `DialogEngineMaster.h`, otherwise `savecleaner_selftest` would not build), is included in `stdafx.h` and in the self-test stub, and the self-test defines the flag as `true`. The console stayed on its own `CONSOLE_TEXT` — both macros look at the same flag. All user-facing strings in `src\` are wrapped: 843 `TEXT_RUEN` pairs, 72 `CONSOLE_TEXT`, 50 `roleEn` fields (33+17, English variants) in the static role tables of `CellLoadMonitor`/`PhysicsMonitor`, and 11 places where analyzers search for strings via `strstr` — 1096 literals in total. `CreateFirstLightLog` has 33 pairs, SaveCleaner has 98; the keyboard-layout popup in `mw_input` was left untouched: it is bilingual by design (it shows the selected language).
- **Beyond strings.** Phase 1 — the memory watchdog popup in `ScriptMonitor.cpp:607`; phase 2 — all console commands were already on `CONSOLE_TEXT`, `ConsoleEngine.cpp:120/122` were finished; phase 3 — logs of all modules monitors/analysis/savecleaner/legacy + group A; phase 4 — `FatalErrorReporter.cpp:70,89` (MessageBox title + error log), `mw_layout.cpp`, `Console.cpp`, `MorrowindEngineDiagnostic.cpp`, and other MessageBox/OutputDebugString calls. Separately — `mw_exepatches.cpp` L137–176: 8 `ANGEL_LOG` lines (MoviePathPatch*) and 4 comments were broken mojibake (due to saving cp1251 data as UTF-8); we wrote a decoding script `_work\decode_mojibake.ps1` (cp1251 bytes 0x80–0xF4 with strict UTF-8 validation, threshold 2 bytes), restored cp1251+CRLF, and checked it by eye and by hand. Final audit `_work\audit_cyrillic.ps1`: 72 files, 3183 literals, 58 unwrapped — 52 data tables (33+17 roles + 2 alphabets), 1 popup «Русский» [Russian] by design, 3 RU needles with an EN twin, and 2 parser false positives; missed user-facing strings — 0.
- **Bilingual acceptance (phase 5).** At `=1` — the previous Russian mode. At `=0` on Russian stand 4 — readable Russian game text (the esm files are Russian, after all) and English service strings from the DLL; a fully English picture is only possible on an English game (with English esm files). On an English Steam installation (`Morrowind.exe`, `angel.ini`, and `text.dll` copied from stand 4) — normal English. The final `text.dll` is 566 272 bytes, SHA-256 `AFC6B8AD07429D65BC96188363E341DA96006041D3E3EB3CDCDFAB32E969FC82`; EN strings added +57 KiB. During acceptance, `angel.ini` had `HeapHygiene=1`, `EnableAll=1`, `EnableRussianLocalization=0`.
- **File dictionaries.** `VanillaDataLoader.cpp` (`InitVanillaData`): keys `LoadTopdataForPlugins`→`.top`, `LoadMarkTopicForPlugins`→`.mrk`, `LoadCellsForPlugins`→`.cel`; if the file is missing, the M version falls back to `.bin`; if nothing is there — a quiet message. `g_ForceLoadPluginDicts` was removed; `CreateFirstLightLog` became global. Build 566 784 bytes, SHA-256 `2957D6E6…`; self-test 89/89. In-game runs: dictionary files + `.bin`; dictionary files only; all missing — all PASS. The MT/MB signatures were not changed.
- **mark_topic.** In 1.6.1820, site `0x4B1FF5` (`sub_4B1FC0`) is the function that searches for a topic name in page text; in 1.2.0722, the structural analogue is site `0x4ABD85` in `sub_4ABD50` (global `dword_7BA484`, the same word-boundary classifier). The hook was placed in M; it is enabled only with `LoadMarkTopicForPlugins=1`. Acceptance on November 24.

**Problems and solutions.**

- **Mojibake at `=0`.** The Russian game stores esm texts in CP866, and the exe runs them through `char_convert_tbl1/2`, which are deliberately incomplete in the exe: 1C counted on its `text.dll` restoring the tables (it always did that; it had no `=0` switch). At `=0` we skipped `ApplyMemoryPatches` entirely — including writing the tables — and all game text went through broken tables. Fix: three `newmemcpy` calls (`tbl1` 0x775AFC, `tbl2` 0x7934B8, `sPage` 0x776CD0) were moved into `ApplyBaseCharTables()`, which is called from `InitDialogEngine` ALWAYS; the translation hooks remained under the flag. After that, `=0` on the Russian game — readable Russian text + English DLL strings.
- **Static string tables.** `TEXT_RUEN` inside a static table would freeze Russian forever (the tables are initialized before `angel.ini` is read) — so the roles got paired `roleEn` fields (33+17), and the language is selected at the point of printing.
- **String needles in analyzers.** Correlation rules compare `e.message` against Russian needles («ОШИБКА» [ERROR], «НЕУДАЧА» [FAILURE], «ФАЙЛ НЕ НАЙДЕН» [FILE NOT FOUND], «Искали: \"» [Searched: "], «Перехвачен вызов CreateFile» [CreateFile call intercepted]); at `=0` the ring messages became English, and the rules would silently die. The needles are wrapped in `TEXT_RUEN` at the comparison site (`PatternMatcher.cpp`, `ConflictReporter.cpp`, `CorrelationEngine.cpp` — the twin table `kCorrelEventMarksEn[]`); in `ExtractNotFoundPath`, the hardcoded `p += 9` was replaced with `strlen(needle)`. The exception is `PatternMatcher.cpp:91` («Ошибка» [Error]): it is compared against engine text from the Russian 1C executable and is not translated.
- **Identical structure.** The EN log must be comparable to the RU one by structure (same lines/fields); anchor ASCII tags (`[corr]`, «СЕЙВ-ИНСПЕКТОР» [SAVE INSPECTOR], `Rematch:`, `[TEST]`) are intentionally left the same in both languages.
- **The M branch.** In M, `InitDialogEngine` is not called — the flag is read separately in `morr_text_dll.cpp:187`; this path is easy to lose during edits. In M, translation hooks are not needed (the `text_1..5` import is covered by ordinals), and `mark_topic` is the exception; hence the separate hook.

**Summary.** One `text.dll` speaks two languages: all our user-facing strings — popups, MessageBox, console, logs — exist as RU/EN pairs. Plain M can read file dictionaries without `.bin`; `mark_topic` in M is implemented and disabled by default. For new features, `Zvezda` added a simple rule: any new string is immediately written as a pair via `TEXT_RUEN`/`CONSOLE_TEXT`, the string registry is updated, and the build, self-test, and `=1`/`=0` runs are mandatory.

---

## 12. v3.02.3 — The 1.4.1313 Stand and the Cell-Change Hook (November 25, 2026)

**Task.** Two tasks:

1. Fully support the fifth stand — Morrowind + Tribunal 1.4.1313 (exe 3 940 697 bytes, `.text` CRC `0x6E8390C1`, FileVersion 1.4.1313, SHA-256 `14E5EB34…`). This is Bethesda's official patch from February 3, 2003 (`tribunal_v1.4.1313-rus.exe`): it fixed Mournhold's sound, the disappearance of Clockwork City sounds, and a crash when stealing from a companion.
2. Teach CellLoadMonitor to catch "interior ↔ interior" and "exterior ↔ interior" transitions, not just exterior cell changes.

**Done.**

- **1.4.1313.** The old `TRIBUNAL_CRC` `0x6E8390C1` turned out to be exactly it. In `src\mw_layout.cpp` lay a commented-out "legacy table" for this CRC; it was attributed to a different build, but it matched 1.4.1313 at all 28 addresses. `MW_TRIBUNAL14` was added to the version enum (between MT and MB), `TRIBUNAL14_CRC` is `0x6E8390C1`; the version is determined by `Version=MT14` and by auto-detection. NoCD, videos, levelup, SaveCleaner, and monitors were ported. FixLoadBsa, as with 1.3.1029, is skipped: the 1C reference did not patch BSA. The SaveCleaner return address was searched structurally — the finalization in 1.4 had 55 call sites, only one matched; the shift from 1.3 did not fit here.
- **How we searched.** The shifts between 1.3.1029 and 1.4.1313 were uneven — from +0x30 (`GetKeyData`) to +0x2CA0 (menu/`update_ac`), the data shifted by +0x10C0…+0x1300, so each address was searched separately; `Zvezda` delegated part of the work to AI. 1.4.1313 is not just an address shift: the patch changed the sound engine and the companion-stealing code, so the AudioMonitor and item_info/enter_menu areas were checked separately; `.text` grew by 0x1000 (3 338 240 bytes versus 3 328 000 in 1.3.1029), all SEH handlers in 1.4 are different (their imm bytes in signatures had to be changed), and the video patch region shifted by +0x2AF0 — the +0x40 shift, as with the disk function and the player, did not work there: the area is occupied by other code. In `Landishi`'s plan, the work proceeded in groups: A (NoCD and videos), B (levelup), C (SaveCleaner), D (28 monitor addresses), E (other: old hooks where the `>= MW_TRIBUNAL` gate already covers the new version) — all closed. As a result, the MT14 stand works on par with the others (it has its own "garbage" menu-exit code 0x6F6E — this is normal for 1.4, not a crash).
- **Cell-change hook.** Six hooks went into the cell monitor: A, B, and A2 are basic (cell change and 3D loading); C is the universal teleport (8 arguments, `__cdecl`, 13 call sites in each version: coc, save loading, AI resync); D is door activation (`__thiscall` with an SEH prologue), which was initially considered a door transition; E is a seven-argument "twin" of C for fast travel (ship owner, guild, silt strider, mark/recall). The three upper functions are independent, end with a call to A or A2, and do not call each other; the engine chooses C or E based on the number of cores. Validation 28/28, byte verification 8/8, build rc=0, `Zvezda`'s self-test 89/89.
- Filter for D: only a call that changes the current cell is counted as a transition (`world+0xAC`, `oldCell != newCell`); everything else goes to `g_doorInitCalls` (door initialization noise; only the first 5 are logged, with a marker). Result: D is not a door transition but the initialization of door objects when cells load.
- **Auto-detection without `Version`.** The `Version` line was removed from `angel.ini`, and the DLL was deployed to 6 points — all six were identified correctly: M, MT (CRC `0x84938628`), MB and MTB (`0x385688AF`), MT14 (`0x6E8390C1`), and MFR as MTB by 25/25 Bloodmoon signatures (its CRC is `0x44A78664`).

**Problems and solutions.**

- **RVA error of 0x1000 in SaveCleaner.** In the first acceptance run (November 25, 19:18), SaveCleaner did not install: the code had RVA `0xB1480`/`0xB9E76` instead of `0xB2480`/`0xBAE76`. Byte verification caught it; after the fix, a rebuild (`6E6E35B0…`, 576 512 bytes) and a second run (19:24–19:25): the finalization hook installed, 3 saves caught (F5, F5, F5 after F9), 9576 interceptions, 3 filter matches (return `0x004BAE76`), «проблем не найдено» [no problems found].
- **Call shift in `kCellChangeExtSigMT14`.** The signature for 1.4.1313 was copied from MT, replacing only the trailing imm (`A1 20 CE`→`A1 20 E1`), while the relative call offset remained from 1.3 (`E8 7B 5D 00 00` instead of `E8 FB 5D 00 00`) — the "EXTERIOR cell change" hook did not install (`RVA 0x872F0`). The shift information was in the document but did not make it into the code. Fixed (`0x7B`→`0xFB`), rebuilt (`AEB582E4…`), self-test 89/89. Repeated run on stand 5 (save loading, F5/F9, teleport Balmora→Ald'ruhn): 3 hooks in place, 3 exterior cell changes, 1040 3D calls, 32 real loads, `SilentExit` 0x0.
- **Startup crash `0xc0000142`.** The D/E addresses in `kLayout` were written as VA instead of RVA (`0x487600` instead of the image RVA) → access violation while checking door bytes inside `InitCellLoadMonitor`. The addresses were fixed to RVA (door 0x87600/0x886E0/0x8AAA0/0x8CFB0, twin 0x586F0/0x589F0/0x5AC20/0x5C9B0).
- **Doors went past C** — through D; fast travel on multicore machines — through E. Both were added, otherwise the transition matrix would not add up.
- **D turned out to be noise** (13 152 calls at startup, 0 transitions, all 0.00 ms) — it was not removed but filtered: otherwise rare real calls would be lost.

**Verification (all stands, November 25, DLL SHA `836036A3…`, 587 776 bytes):**

- Stand 1 (M) — 9 transitions (C=1, E=8);
- Stand 2 (MT 1.3.1029) — 5 (C=1, E=4);
- Stand 3 (MB) — 5 (C=1, E=4);
- Stand 4 (MTB) — 5 (C=5, E=0 — the engine chose C for all transitions, including doors);
- Stand 5 (MT14) — 6 (C=1, E=5).

Everywhere 6/6 hooks, 0 D transitions (noise 2207–6419 filtered out), 0 transitions not attributed to known paths, clean exit.

**Summary.** Five stands — five versions (M, MT, MB, MTB, MT14) plus MCP; the cell-change monitor covers interiors and doors. This is the last major feature of the 3.02.3 line.

---

## 13. v3.02.3 — Code Audit (November 28, 2026)

**Task.** After the rapid changes — a full audit by the team of the `.cpp`/`.h` sources: what we have accumulated, where the errors are, what can be fixed without changing behavior.

**Done.**

- 3 critical, 24 medium, 100 cosmetic issues, broken down by module, with counters and encoding notes.
- False alarms were noted separately

**Summary.** A list of work for December 16 appeared. Critical and medium fixes went into G.7–G.10; cosmetic ones into G.10.28–127. At the same time (November 28), the Polish localization was frozen by a decision of `Luna and Zvezda`: "too much hassle, and there's little time left, we'll leave it until next year".

---

