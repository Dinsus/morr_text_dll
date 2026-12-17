# Text.dll 2025 — Development Log

**Russian version (primary):** [docs/devlog.md](devlog.md) — the original; this English text is a translation.

> **“Expansion, not conquest”** — the project motto.

| | |
|---|---|
| **Project** | Text.dll 2025 — an unofficial update to `text.dll` for Russian editions of Morrowind (1C / Akella) |
| **Author** | ksteel (Landishi) |
| **Upstream** | `angeld29/morr_text_dll` (Angel Death), 2004–2005, GPL-2.0 |
| **Current version** | **3.02.3**, build dated December 16, 2026 |
| **Document** | compiled on December 16, 2026, updated on December 17, 2026 from the code, commits, work journals, and game-test logs |

---

**What this log is about.** `versions_RU.txt` answers the question “what changed.” This log answers “why it was needed,” “what broke along the way,” and “how we got out of it.” Entries run in chronological order — from the first versions of 2025 to the 3.02.3 build dated December 16, 2026.

Only confirmed things make it into the log: code, a commit, a built DLL, a game-test result. Ideas and plans that never reached code are explicitly marked — they are collected in Appendix A.

Abbreviations and internal names are explained in the [glossary](#glossary) — if something in the text is unfamiliar, check there.

## Contents

- [Glossary](#glossary)
- [Versions at a Glance](#versions-at-a-glance)
- [0. Background (2004–2025)](#0-background-20042025)
- [1. The Birth of Text.dll 2025 — First Steps (September–October 2025)](#1-the-birth-of-textdll-2025--first-steps-septemberoctober-2025)
- [2. v3.01.1 — The Console Stops Crashing the Game (October 13, 2025)](#2-v3011--the-console-stops-crashing-the-game-october-13-2025)
- [3. v3.01.2 — Breaking the Monoliths into Modules (October 27, 2025)](#3-v3012--breaking-the-monoliths-into-modules-october-27-2025)
- [4. v3.01.3 — Bilingual Support and Order in the Logs (November 6, 2025)](#4-v3013--bilingual-support-and-order-in-the-logs-november-6-2025)
- [5. v3.01.4 — Port to All Russian Editions (November 16–17, 2026)](#5-v3014--port-to-all-russian-editions-november-1617-2026)
- [6. v3.02 — "Deep Scanner" (November 17–18, 2026)](#6-v302--deep-scanner-november-1718-2026)
- [7. v3.02 — Version Parity: HealthEngine2 (November 18–20, 2026)](#7-v302--version-parity-healthengine2-november-1820-2026)
- [8. v3.02.1 — HealthEngine3: Memory, Saves, Cells (November 20–22, 2026)](#8-v3021--healthengine3-memory-saves-cells-november-2022-2026)
- [9. v3.02.2 — SaveCleaner v1.0: Clean Saves (November 22–23, 2026)](#9-v3022--savecleaner-v10-clean-saves-november-2223-2026)
- [10. v3.02.3 — SaveCleaner v1.1: Rematch (November 23–24, 2026)](#10-v3023--savecleaner-v11-rematch-november-2324-2026)
- [11. v3.02.3 — Bilingual Support, Dictionaries, and mark_topic for Plain M (November 24, 2026)](#11-v3023--bilingual-support-dictionaries-and-mark_topic-for-plain-m-november-24-2026)
- [12. v3.02.3 — The 1.4.1313 Stand and the Cell-Change Hook (November 25, 2026)](#12-v3023--the-141313-stand-and-the-cell-change-hook-november-25-2026)
- [13. v3.02.3 — Code Audit (November 28, 2026)](#13-v3023--code-audit-november-28-2026)
- [14. v3.02.3 — G.7–G.11: Closing the Audit and the Release Pipeline (December 16, 2026)](#14-v3023--g7g11-closing-the-audit-and-the-release-pipeline-december-16-2026)
- [15. v3.02.3 — Status as of December 16, 2026](#15-v3023--status-as-of-december-16-2026)
- [16. v3.02.3 — Developer tools and CI (December 17, 2026)](#16-v3023--developer-tools-and-ci-december-17-2026)
- [Appendix A. Old Plans That Never Became Code (based on the thoughts and correspondence of the team members Landishi, Luna, and Zvezda, the files they sent each other, and their findings)](#appendix-a-old-plans-that-never-became-code-based-on-the-thoughts-and-correspondence-of-the-team-members-landishi-luna-and-zvezda-the-files-they-sent-each-other-and-their-findings)
- [Appendix B. Project Philosophy](#appendix-b-project-philosophy)
- [Appendix C. Sources and Acknowledgments](#appendix-c-sources-and-acknowledgments)
- [Appendix D. Lessons and Pitfalls](#appendix-d-lessons-and-pitfalls)
- [Appendix E. The Dream Team (unofficial)](#appendix-e-the-dream-team-unofficial)

## Glossary

This section collects the abbreviations and internal names that appear later. Terms needed in only one place are additionally explained right in the text.

**Editions and test stands.** A “stand” is a copy of the game with a specific exe on which the DLL is tested.

- **M** — Morrowind 1.2.0722 without add-ons (stand 1).
- **M+T** (MT) — with Tribunal 1.3.1029 (stand 2).
- **M+B** (MB) — with Bloodmoon 1.6.1820 (stand 3).
- **M+T+B** (MTB) — both add-ons, the same exe 1.6.1820 (stand 4).
- **MT14** — Morrowind + Tribunal 1.4.1313 (stand 5).
- **MCP** — Morrowind Code Patch: a third-party set of engine patches; in one of the versions it also patches `text.dll`.
- **MFR** — Fullrest Repack, a large Russian-language Morrowind build with Tamriel Rebuilt (TR) built in.
- **MO2** — Mod Organizer 2, a mod manager.
- **F5 / F9** — quick save and quick load in the game; regular save and load are via the Esc menu.

**Files and settings.**

- **`text.dll`** — our library that replaces the original one; **`angel.ini`** — text.dll settings file.
- **Key (gate)** — a parameter in `angel.ini` that enables a mechanic; by default new mechanics are disabled (`0`). **EnableAll** — a master key that enables all scanner modules (see below).
- **Language and translation keys:** `EnableConsole` — extended console; `EnableRussianLocalization` — string language (1 — Russian, 0 — English); `LoadTopdataForPlugins` / `LoadMarkTopicForPlugins` / `LoadCellsForPlugins` — loading file dictionaries `.top` / `.mrk` / `.cel`.
- **`text_DLL\`** — the folder next to the game where the DLL writes logs, dumps, and reports (`text_DLL\log...`, `CrashDumps`, `reports`, etc.).
- **`.ess`** — save file; **`.esm` / `.esp`** — Morrowind master files and plugins.
- **Translations:** `.cel` (cells), `.top` (topics), `.mrk` (topic highlighting in text), and the old 1C `.bin` dictionaries (`topdata.bin`, `celldata.bin`). **`mark_topic`** — an engine function that searches for a topic name in text for highlighting.
- **The ordinals `text_1..text_5`** — DLL exports through which the 1C version of game M loads translations. **`NONAME`** — a nameless export; **`dummy @6`** — an empty function with number 6 that the 1C version requires.

**Game terms.**

- **LAlt** — switching the input language via Alt; **Ё→Е** — a forced replacement of “ё” with “е” in mod text: it could not be added to the engine's displayable 64-character table, so it is normalized before looking up in the dictionary.
- **unarmored** — an engine bug: when no armor is worn, armor rating is calculated incorrectly; **AR** — armor rating.
- **levelup** — level-up messages and window; **GMST** — the engine's game settings table (Game Settings).
- **NoCD** — bypassing the check that a disc is in the drive.
- **BSA** — Morrowind resource archives; **NIF** — models, **DDS** — textures; **VM** — script virtual machine. **FPS** — frames per second; **VRAM** — video memory; **D3DX** — a Direct3D helper library for working with textures.

**Code and debugging.**

- **Hook** — interception of a game function: our code does its own thing and calls the original. **Detour** — a hook function; **singleton** — a single instance.
- **Layout** — a table of addresses and byte signatures for a specific exe. **Signature** — a set of bytes by which a function is found; **VerifyBytes** — verification of those bytes before patching; **site** — a place in the code where a patch is placed. **RVA / VA** — offset from the start of the exe / absolute address in memory.
- **CRC** — checksum of the exe's `.text` section; **SHA-256** — file hash; **build rc=0** — a successful build.
- **SEH** — Windows structured exception handling; **AV** — access violation; **UAF** — access to already freed memory; **TLS** — thread-local storage; **FPO** — frame pointer omission optimization.
- **WorkingSet** — the process's memory in RAM; **PrivateBytes** — private bytes (excluding shared pages); **LAA** — the Large Address Aware flag (a 32-bit exe can address up to 4 GB); **CI** — automatic version verification via `verify_layout.py`.
- **IDA (Pro)** — the disassembler used to analyze engine functions; **`sub_XXXXXX`** — an engine helper function named by its address in IDA; **QPC** — the Windows performance counter (for timing measurements); **APPCRASH** — a Windows event log entry about an application crash. **MinHook** — a function interception library used to install hooks.
- **thiscall / __fastcall** — calling conventions (the object `this` is passed in the ECX register; the first `__fastcall` arguments are in registers); **EIP** — the instruction pointer register; **PE** — the Windows executable format; **MSVC** — the Microsoft Visual C++ compiler.
- **G.x, v1.1x, phases A–F** — internal work and iteration numbers in plans, not product versions.

**Monitors and SaveCleaner.**

- **HealthEngine / “Deep Scanner”** — a system of monitors (CoreScanner): it records what the game does. Monitors: FileSystem, Memory, Graphics, Audio, Model, Texture, Script, Physics, ObjectCollision, CellLoad, SaveLoad, MgeFootprint, etc.
- **EventStream** — a shared event channel: a ring buffer + a consumer thread. **CrashDumpSystem** — taking a dump on a crash; **StackTracer** — stack unwinding; **SaveInspector** — analyzing the contents of a save; **HeapHygiene** — heap cleanup after loading; **Watchdog** — a memory watchdog with a warning when the limit is about to be exceeded; **NotCriticalWarnings** — non-critical engine warnings.
- **MGE XE** — the third-party Morrowind Graphics Extender XE (graphics and draw distance); **DXVK** — a Vulkan wrapper for Direct3D through which MGE XE runs. **D3D8 / DirectSound** — the game's graphics and sound; **vtable** — a COM object's virtual method table; **COM proxy** — an intermediary object that replaces an interface.
- **SaveCleaner** — built-in save cleanup (analogous to Wrye Mash's “Repair All” function); **Wrye Mash** — an external save repair program. **Rematch** — rebinding object references when the mod order changes.
- **Save record types:** `CELL` — cell, `FRMR` — placed object (reference), `NAME` — identifier, `iObj` — object number, `iMod` / `modIndex` — mod number (0 — the save itself), `MAST` — master file list, `DELE` — deletion flag, `LEVC` / `LEVI` — creature and item leveling lists, `CREC` — object created by the engine, `CNTC` / `NPCCC` — container and NPC contents, `NPCC` — NPC records, `QUES` — quest, `HEDR` — file header, `TES3` — save header signature, `FMAP` — fog map.
- **“Summary”** — lines the DLL appends on a normal exit; **DETACH** — normal DLL unload in the test harness program (stand harness).

## Versions at a Glance

| Date | Version | Highlights |
|---|---|---|
| 2004–2013 | 2.70 … 3.00 | angeld29 upstream: localization, console, NoCD, unarmored, Tribunal 1.4.1313; in 2013 — the last commit with CMake |
| before October 13, 2025 | 3.01 | Fixed missing level-up messages |
| October 13, 2025 | 3.01.1 | Console buffer overflow fix |
| October 27, 2025 | 3.01.2 | Breaking monoliths into modules, foundation of detailed logging; the attempt to add “ё” to the alphabet failed — “ё” from mods is normalized to “е” |
| November 6, 2025 | 3.01.3 | Monitors obey angel.ini; `EnableRussianLocalization=1/0` |
| November 16–17, 2026 | 3.01.4 (unreleased) | Port to M / M+T / M+B / M+T+B, CRC autodetection, NoCD, HD videos, MCP |
| November 17–18, 2026 | 3.02 (unreleased) | “Deep Scanner”: monitors, EventStream, CrashDump, reports |
| November 18–20, 2026 | 3.02 (same build) | Parity M / M+T: translation, LAlt, console, scripts, unarmored, level-up window |
| November 20–22, 2026 | 3.02.1 (unreleased) | Memory and saves: new monitors, HeapHygiene, watchdog, SaveInspector |
| November 22–23, 2026 | 3.02.2 (unreleased) | SaveCleaner v1.0 — save cleanup from inside the game |
| November 23–25, 2026 | 3.02.3 | Rematch; full bilingual support; M dictionaries; mark_topic; cell hook; MT14 |
| November 28, 2026 | 3.02.3 | Full code audit: 3 critical, 24 medium, 100 cosmetic |
| December 16, 2026 | 3.02.3 (updated) | G.7–G.11, audit fixes, retro releases, release rebuild |

Published on GitHub are `v3.01.1`, `v3.01.2`, `v3.01.3`, and `v3.02.3` (the latter with the December 16, 2026 update). The intermediate builds `3.01.4`, `3.02`, `3.02.1`, `3.02.2` were used for testing and were not released.

Versions 3.01.4, 3.02, 3.02.1, and 3.02.2: these are internal builds from November 20–22 and November 22–23, 2026 — they correspond to chapters 8 and 9. Only 3.02.3 became public in this line: first the November 23–25 build, then the same build updated on December 16, 2026.

---

## 0. Background (2004–2025)

The project grew out of angeld29's (Angel Death's) `morr_text_dll` — a text DLL from 2004–2005 that patched the Russian localization of Morrowind: it hooked the `.cel`/`.top`/`.mrk` dictionaries and reworked the dialogue engine and the in-game console. The upstream `versions.txt` preserved entries from August 15, 2004 (v2.70 — duplicate warnings in `.mrk` removed, input language switching via Scroll Lock), August 19, 2004 (console fix, BookArt from `Data Files`), February 5, 2005 (console improvement, display of arrow damage), then v2.95 (unarmored fix) and v3.00 (Tribunal 1.4.1313 support). Angel Death himself, in a 2025 letter, recalled that the game localization required a “form — topic” dictionary, and in Tribunal it was reworked and improved, adding the necessary functions during journal conversion; input language switching was static at first and only later appeared as a button-triggered feature. In 2012–2013, a GPL license, a VS2010 project, and CMake appeared in the repository — the code was buildable, but its history ended there.

In 2025, three people took on Text.dll — among themselves they jokingly called this endeavor the “war with text.dll”. They found 20-year-old source code online, the team analyzed the source code, learned to compile it, and then bypassed the CRC protection. By October 13, 2025, version 3.01 already existed — reverse engineering restored the missing level-up messages. Only snapshots starting from 3.01.1 have survived in the work archive, so the date and details of 3.01 are known only from `versions.txt` and the work journal.

September–October 2025 was the time of plans and first experiments. The old journal and the roadmaps of that period contain both real findings (engine signatures, the idea of monitors, splitting the dialogue engine into modules) and intentions that never reached code (the disassembler, HealthEngine stage 5, deep BSA loading). This is important to remember: the old maps are a source of ideas and dates. Everything unconfirmed and unimplemented was moved to Appendix A.

The files from that time (October–November 2025) have survived. Among them is the “Archival Plan” with five operations: “clean installation without mods and MCP”, “analysis of what MCP patches”, “external API and plugin modules”, “audit and optimization of Text.dll”, and the beginnings of the idea of “total logging”; also there is the idea of splitting the DLL into `localization_engine.dll`, `bugfixes_core.dll`, `memory_monitor.dll`, and `plugin_loader.dll`; the “Health Monitoring Plan” (stages 0–5 of the future “Deep Scanner”); disassembler roadmaps (from a modular research DLL to C++17/C++20 and C++ Modules); a roadmap for reverse-engineering Morrowind.exe (locating targets for future monitors by strings, imports, and vtable) and a roadmap for improving monitoring (more detail on paths, flags, VRAM, etc.).

On October 21, 2025, in the “First Pass”, the team found in the exe the archive initialization `sub_47A600` (the `TryArchiveFirst` setting) and BSA loading `sub_4934D0` — the latter remained a goal, but the BSA loader hook was never made. The old journal (the surviving fragment covers September 28 – October 11, 2025) consists of personal notes, technical ideas, and statements about what has already been done. The correspondence with Zvezda also has earlier sheets — from September 22, 2025; the first of them are devoted to an AI mod for Morrowind rather than `text.dll`. In the old journal, for example, the `.disasm` disassembler (`Decompiler.cpp`, a table of 50+ instructions) is called working, and CMake is called ported to 3.31.6; in the 3.01.2/3.01.3 sources neither one nor the other exists. The “Health Monitoring Plan” also marks stages 0, 1, 2, and 4 as completed: in the v3.01.3 snapshot some scanners were already running, albeit not at full strength (core, file system, memory, graphics and audio, several analyzers), while Model/Texture/Script/Physics remained stubs, and full-fledged engine monitors appeared only in HealthEngine in 2026.

---

## 1. The Birth of Text.dll 2025 — First Steps (September–October 2025)

**Goal.** Return to Morrowind and fix the old Russian `text.dll` from the 1C/Akella localization (angeld29's project, 2004–2005), so that it would stop depending on a specific version of `Morrowind.exe`. The first public post on Fullrest (topic 43879) listed what exactly was wrong with the finished DLL: the layout switch was hardcoded to Scroll Lock; the “/?.,” key in the Russian layout did not print “. and ,” when switching languages; and after installing Morrowind Code Patch, the exe's digital fingerprint changed and the game produced the error “Unknow Morrowind.exe”. The old `text.dll` knew exactly three exe versions and hardcoded memory addresses, so any repatched build broke it.

**First steps.** According to the pages of the old journal, on September 25–26, 2025, ksteel tried to switch the layout with a separate MWSE mod and a Python server, but they did not change it in the game. On September 27, the `morr_text_dll` sources were found on GitHub, after which work began: `DIK_SCROLL` was replaced with `DIK_LALT` in `mw_input.cpp`, and the first version of the new DLL was built; the game did not accept it: the DLL checked the CRC of `Morrowind.exe`, and the new CRC (after patching via MCP) was added to the trusted list in `mw_layout.h` and `mw_layout.cpp`.

**How it all began.** On September 29, 2025, the first project document appeared in the work archive — under the codename “LOCAL-WIND”, a Morrowind modification. It already set out a principle that later helped more than once: any guess is only a hypothesis; it becomes truth only after testing against real files and in code. Roles were divided at the same time: `Landishi` — developer and project coordinator, contact with `text.dll` users, testing and debugging, project philosophy; `Luna` - developer, analysis of `Zvezda`'s ideas, finding solutions to problems and bugs, writing code; `Zvezda` - using AI and choosing the model, setting up and interacting with AI, a generator of crazy (often difficult to implement) ideas. Work began with this principle: first the team checked by hand what Morrowind consists of, how MGE works, what MCP changes, how the old DLL is organized, and what could be fixed, then came the code. The name “LOCAL-WIND” did not refer to the DLL itself but to a planned mod for Morrowind with local AI interlocutors for NPCs (not on third-party servers, but next to the game). Already on October 4, 2025, in correspondence the participants even discussed moving its Lua part to OpenMW — for a newer Lua and stability; in November they returned to this topic; in the end, to this day the project has remained on MWSE. There are no traces of Local-Wind in this repository: over time the idea grew into a separate project, **AI Morrowind** — it is still being worked on, but the project is still in development and has not been published.

By October 3, 2025, the correspondence between the participants mentions a “roadmap” and a “development log”; the work journal was kept even before the current `devlog.md`, but it could not be found, and the data is being reconstructed from correspondence between team members.

**Done.**

- The layout switch was moved from Scroll Lock to **LAlt** (`[Hotkeys] ToggleLayout=56`, `DIK_Scroll` → `DIK_LAlt`). At first this was a hard key replacement; later it was moved into `angel.ini` so anyone could assign their own.
- Punctuation on the “/?.,” key in the Russian layout was fixed.
- The `Version=` parameter appeared in `angel.ini`: `M` — Morrowind, `MT` — with Tribunal, `MB` — with Bloodmoon, `MTB` — both add-ons. When the version is unrecognized, the DLL does not guess: the error “Unknown morrowind.exe” still appeared in the log and in the window. In snapshot 3.01.1, `Version=MTB` was set by default.
- The disc-in-drive check was disabled (NoCD).
- The first version of 2025 — **3.01** — restored the missing level-up messages. It is not yet present in the `original-code` branch. The original DLL was version 3.00; v3.01 differed from it by one line from `Text.dll_Versions.txt` — “Fixed the missing level-up messages” — and that very version was in GFM 5.7 and 6.3.2.
- On October 6–7, 2025, the team examined **GFM FIX 5.7** — the corrected text DLL from the General Fixes Mod (GFM) v5.7 Akella-1C Edition build (authors Hamster, Gorlum, GLass; TesAll.ru), assembled from earlier GFMs for different game variants and other people's fixes — and the **Morrowind Code Patch** patches, jokingly called the “titans” in the correspondence between team members. They looked at what fixes had already been devised before us and how their DLLs were built. In GFM 5.7 (the full archive has 16 files) there were its own `angel.ini` (flags for loading dictionaries, the console, input, and rules) and a `Text.dll` from MFP 0.1; its texts also included readmes from GFM 1.14 (M), 2.04 (M+T), and 3.01 (M+B) — none of these early versions had either `Text.dll` or `angel.ini` yet; they appeared only in GFM 5.0. GFM's evolution went from content edits to script edits and edits to Morrowind.ini, and by 5.x to text.dll. In the version history there is a familiar detail: the Argonian swimming fix was already there, but in version 5.5 it was reverted because it caused the English name “Argonian” to appear in the game — and now that fix lives in MCP. By the way, the readme of GFM 1.14 explicitly warned that a third-party NoCD patch or replacing `text.dll` could lead to quest errors. According to the analysis in the October 2025 correspondence: GFM 5.7 and 6.3.2 contained the same `Text.dll` Angel Death v3.01 (internally 3.0.0.0); Fritz did not change it in 6.3.2, and in the Angel.ini settings disabled `fix_unarmored_bug` (that fix was given to MCP) and left `FixLevelUpMessages=1`; in GFM 7.3.4 `text.dll` is no longer there. No third-party files entered our code, but from that moment other people's patches became a source of ideas and theories that the team rechecked consistently.
- On October 6, 2025 — the first attempt to “tame” MCP: the source is written in Python (`mcp.py`, GUI on wxPython). In the `patch_ru()` method, the SHA-256 check of the Russian text DLL was first supplemented with the hash of our `text.dll`, and then removed entirely — MCP began accepting any `text.dll`. A custom `mcp.exe` was eventually built via PyInstaller and launched: MCP applied its patches to our build, and the game launched with errors. The venture was eventually abandoned: messing with someone else's patcher is foreign territory, and the project's course is “Expansion, not conquest” (more in Appendix A). At the same time, the team decided to write down key moments — not only successes but everything else, **including mistakes, failures, and rollbacks**. This `devlog` began to emerge; besides that, the habit of storing experience together with mistakes has remained to this day.
- On October 7, 2025, according to the old chat, the participants reinstalled Morrowind with Tribunal and Bloodmoon and installed their DLL: the game launched, and the layout switch worked. Then in `morr_text_dll.cpp` and `HelperFunctions.cpp` the first experiments with memory scanning appeared — `ScanGameMemory`, `EnhancedIntercept` with logging, and `TranslateAddress`. After the build, `text.dll` grew from 241 to 266 KB, then to 269 KB, and early traces of `memory_operations` and `memory_snapshots` logs appeared in the game. In snapshots 3.01.1 and 3.01.2 these functions are no longer present.
- On October 8, 2025, according to the old chat — the first session in Ghidra: they imported `Morrowind.exe` and analyzed the console call chain. Seven functions received meaningful names: `ProcessItem_ArmorCheck` (formatting the text of item hints), `ProcessEntityProperties_CheckArmor` (the manager that calls the formatter for a specific item), `Update_HUD_and_PlayerStats` (recalculating stats for the HUD), `Update_Debug_Info_Handler` (outputting debug information), `RegisterDebugConsoleCommands` (registering debug commands at startup), `PrepareConsoleString` (cleaning a string before output), and `ConsolePrinter` (printing to the console). They also concluded that the `tcs` command is an internal engine command and has nothing to do with our `text.dll`. Some participants did not like Ghidra's interface, and two of them soon switched to IDA Pro.
- On October 10, 2025 — the “Revision”: they edited `Console.cpp`, reduced the command array 1024 → 64, and investigated why text in dialogs is truncated at 512 characters while the `result` field in scripts has no limit. This is the direct background to the console overflow fix in 3.01.1.
- On October 11, 2025 — the first attempts at two improvements at once: they began splitting `HelperFunctions.cpp` into modules (`MemorySafeOps`), and also embedded a homemade disassembler into the project (`UniversalDisassembler`, `DecompileToPseudocode`, the `.disasm` command). The first became the beginning of the modular architecture of 3.01.2; the second did not make it into a release — `.disasm 0x401000` crashed the game, and this branch was soon abandoned.
- In those same days, in chats the team tried on “modern CMake” — 3.10 and even 3.31.6, with C++17/20 — but in the 3.01.1 snapshot `cmake_minimum_required(VERSION 2.8)` remained in place. They returned to this topic only in 2026 (and not fully then either — see Appendix A).
- On October 12, 2025, the question arose of what exactly **MCP** changes in `text.dll` and whether it breaks our DLL. Instead of touching someone else's patch, they decided to first understand what it does; a monitoring plan emerged. From this seed the “Deep Scanner” later grew. They analyzed the old `DialogEngine.cpp`: in `InitFileLists()` the loop over the `GameFileN` keys from `Morrowind.ini` was unbounded. In snapshot 3.01.1 this loop is already bounded to 512 files, in 3.01.2 to 1024 (even though the game physically cannot load more than 255–256 files).

**Problems and solutions.**

- `Version=` is not a formality: without it, the old DLL did not understand an MCP-patched exe. Later, in 2026, `Version=` was replaced by autodetection by CRC and byte signatures, but back then it was an important support.
- The desire to “rewrite everything at once” collided with reality: the disassembler, the newfangled CMake, and the attempt to rework MCP that month remained experiments. But the fixes tested in the game (LAlt, punctuation, NoCD, 3.01) worked.

**Summary.** By October 13, 2025, the project already had its own `text.dll` for the Russian game: with LAlt, `Version=`, NoCD, version 3.01, and the habit of testing every guess against real game files. The project publicly announced itself with a post in Fullrest topic 43879 — with a description of the fixes, a link to the `github.com/angeld29/morr_text_dll` sources, and thanks to Angel Death. On October 13, **3.01.1** is released — the first version whose snapshot survived; the next chapter is about it.

---

## 2. v3.01.1 — The Console Stops Crashing the Game (October 13, 2025)

**Goal.** With the extended console enabled (`EnableConsole=1`), the game crashed when receiving long scripts and dialogs. The console had to be left working — but without buffer overflow.

**Done.**

- Fixed a buffer overflow in the console extension. After that, with `EnableConsole=1` it became possible to play without crashes.
- The version was packed into the archive “2 morr_text_dll-master-v_3.01.1.7z” (27 files; restored in the `history` branch, commit `ee501d7`).

**What was inside then.** The code is still completely monolithic: `Console.cpp` — 419 lines, `Topic.cpp` — 397, `DictStr.cpp` — 239, `DialogEngine.cpp` — 207, `HelperFunctions.cpp` — 169. Alongside — `armor_fix.cpp`, `cdcheck.cpp`, `crc32.cpp`, `items_info.cpp`, `levelup_fix.cpp`, `mw_exepatches.cpp`, `mw_input.cpp`, `mw_layout.cpp` and the headers `HelperFunctions.h`, `define.h`, `mw_layout.h`, `stdafx.h`. CMakeLists — 38 lines. The modular structure will appear in the next version. The disc check is already disabled in this snapshot: in `morrowind_text_dll.cpp` the `CD_Check()` call is under `#ifdef AngelPROTECT`, and in a normal build `NoCDPatch()` is called instead; `cdcheck.cpp` itself and the line in `CMakeLists.txt` are still there, but without that flag they do not work.

**Summary.** The first surviving snapshot of Text.dll 2025. The console problem is closed; with this version, the project began to accumulate history.

---

## 3. v3.01.2 — Breaking the Monoliths into Modules (October 27, 2025)

**Task.** Carry out a total audit and refactoring of the sources, lay the foundation for detailed logging, and along the way fix the letter "ё": if the mod translation contained the letter "ё", the game displayed the symbol "`", although it should have been displayed normally as "е" in the game.

**Done.**

The work did not happen in a single sitting: on October 13, the day 3.01.1 was released, they started with the console — `Console.cpp` was split into `ConsoleEngine.cpp` and six commands in `ConsoleCommand/`. On October 19 they got to localization: the loaders `FileListInitializer`, `CellDataLoader`, `TopicFileLoader`, `MarkFileLoader` were moved out of `DialogEngine.cpp`, `Topic.cpp`, and `DictStr.cpp` into `DataLoaders`, while `InitDialogEngine` was left as the conductor. The motto of that refactoring was "one file — one helper". In between — the letter "ё", logs, and the build.

- The sources were arranged by meaning. Instead of monoliths — folders:
  - `0AngelOriginalPatches` — patches to the original engine; inside `0DialogSystem`: loaders (`FileListInitializer.cpp`, `CellDataLoader.cpp`, `TopicFileLoader.cpp`, `MarkFileLoader.cpp`) and the dialog engine (`AlphavitEngine.cpp`, `DialogEngineCore.cpp`, `JournalFixer.cpp`, `MemoryPatcher.cpp`); plus `DictStr.cpp`, `Topic.cpp`, `armor_fix.cpp`, `items_info.cpp`, `levelup_fix.cpp`, `mw_exepatches.cpp`, `mw_input.cpp`.
  - `1ConsoleEngine` — `ConsoleEngine.cpp` and six commands: `ConsoleCommands`, `DumpCommand`, `FPSCommand`, `HelpCommand`, `PriorityCommand`, `VersionCommand`.
  - `2HelperFunctions` — `AngelLogger`, `ByteFiller`, `CodeInterceptor`, `CodeReplacer`, `DWordWriter`, `MemoryReader`, `MorrowindEngineDiagnostic`, `MorrowindEngineNotCriticalWarnings`, `SafeMemCopy`, `WordWriter`, `ErrorUtils`.
  - `3EngineHealthMonitorSystem` — scanner framework: `core/CoreScanner.cpp`, `core/EventStream.cpp`, eight "organ" monitors (Audio, FileSystem, Graphics, Memory, Model, Physics, Script, Texture) and nine analysis modules (ConflictReporter, CorrelationEngine, CrashDumpSystem, EspParser, IniReader, ModConflictAnalyzer, PatternMatcher, StackTracer, TemporalAnalyzer).
  - `libs/` — Direct3D 8 and MinHook headers and libraries.
- `CMakeLists.txt` was rewritten; headers were added for each subsystem.
- from the archived documents of that refactoring: the `GameCommandLine` parser (line parsing, stack and dynamic buffers), case-insensitive `FindGameCommand` lookup, `Con_Printf` output; commands `Help`/`Version`/`Priority` (process priority Normal/High/Realtime)/`FPS`/`Dump` (float/dword/word/byte/string dump); helpers `SafeMemCopy` (temporary removal of `PAGE_EXECUTE_READWRITE`), `ByteFiller`, `DWordWriter`, `WordWriter`, `MemoryReader`, `CodeInterceptor` (interception preserving the original), `CodeReplacer` (replacement with a jump).
- in the correspondence about the dialog system: `FileListInitializer` reads `[Game Files]` from Morrowind.ini and builds `gamefilelist`; `CellDataLoader`/`LoadCellFile` — `.cel` (key TAB translation, `LoadCellsForPlugins`, `.esm` required, `.esp` optional); `TopicFileLoader`/`LoadTopFile` — `.top` (reference TAB topic, replacement of `*` with `0x7F`, `LoadTopdataForPlugins`); `MarkFileLoader`/`LoadMarkFile` — `.mrk` (original TAB translation, `LoadMarkTopicForPlugins`). `InitDialogEngine` calls the loaders in a chain and then `ApplyMemoryPatches()`. In `DialogEngine.cpp` are the tables `ALPHAVIT` and `sPage` ("\n<P>\n"), `AlphavitEngine` — comparison/output and `TranslateTable`, `MemoryPatcher` — hooks `DictStrSTUB`, `travel_printf`, `alphavit_prn`/`alphavit_cmp`, `CopyTopicFromDialogSTUB`, `MarkTopicSTUB`, `newmemcpy` for tables and Tribunal journal fixes, `JournalFixer` — `QuestsParseSTUB`. The folder was then called `1DialogEngine`, later renamed to `DialogEngine`.
- A foundation for detailed logging was laid: `DEEP_SCAN_LOG` (in the snapshot — 141 calls), logs in the `text_DLL` folder.
- The letter "ё" from mods is correctly converted to "е" in the game.
- Version 3.01.2 was built, along with the archive "(sources) morr_text_dll-master-v_3.01.2_modules_structure_add_logging.zip" (restored by commit `54bb01a`: 116 files, +9472/−2861).

**Problems and solutions.**

- The main pain was monolithic files in which any edit affected everything at once. So the work proceeded by the plan "one task — one file": loaders separate from the engine, console commands separate from its parser, common memory operations in `2HelperFunctions`.
- On October 19, 2025, according to the old chat, an attempt to completely replace `Intercept` with `ReplaceCode` ended in a rollback: after the build the game showed the Bethesda splash screen, would not skip it (keyboard interception did not work), and then crashed. `Intercept` was returned; in the end both tools remained.
- On October 19, 2025, according to the old chat, the first attempt to split the dialog system also ended in a rollback: the `TopicEngine` written by Luna did not account for the original `Topic.cpp`, and the build and linking broke. Luna rolled back the changes, after which she first moved the loaders into separate files and only then returned to splitting the engine.
- Without detailed logs any subsequent debugging would have been blind. So in the same version `CoreScanner`, `EventStream`, and the monitors appeared — still as a framework; their real engine hooks appeared later.
- The letter "ё" was first tried in the localization alphabet as one more letter (like "й"). But the engine works with a 64-character table, and "ё" is not in it: inserting it in the middle broke the entire translation, moving it to the end also did not display — the font drew a comma or quotes instead of "ё". In the end, 64 characters of the table are still copied into game memory, and "ё" from mods was normalized to "е" before dictionary lookup — this is what made it into 3.01.2. At the same time, the sources kept `Ёё` in `ALPHAVIT` and support in `AlphavitEngine`, while the replacement is done by `DictStr` and (in 3.01.2) `CopyTopicFromDialog`.

**Summary.** For the first time a structure appeared in which one could work and grow modules. The scanner modules created here became the basis for the "Deep Scanner" in 2026.

---

## 4. v3.01.3 — Bilingual Support and Order in the Logs (November 6, 2025)

**Task.** Two unconditional logs from EventStream and CoreScanner wrote to the file even when the monitors were disabled. Logging had to be made subject to `angel.ini`. Also — add English message language via a toggle.

**Done.**

- EventStream and CoreScanner stopped logging unconditionally; all monitors "obey" `angel.ini` and are written only when enabled.
- Added the `EnableRussianLocalization` toggle (`1` — Russian, `0` — English): declared in `include/Headers_0DialogSystem/DialogEngineMaster.h:22`, defined in `src/0AngelOriginalPatches/0DialogSystem/DataLoaders/FileListInitializer.cpp:15`. For the console — macro `CONSOLE_TEXT(text_ru, text_en)` in `include/Headers_1ConsoleEngine/ConsoleEngine.h:40`.
- Log strings became bilingual: the working record "bilingual system" dated November 6, 2025 counts 138 `DEEP_SCAN_LOG` calls in 17 files and 5 `LogAngel` calls; the translation of MessageBoxes in the loaders `CellDataLoader.cpp`, `MarkFileLoader.cpp`, `TopicFileLoader.cpp` also belongs to 3.01.3.
- How it works in the same record: `DEEP_SCAN_LOG(format_ru, format_en, …)` → `LogAngel(..., format_ru, format_en, …)` → `CONSOLE_TEXT(format_ru, format_en)`; in `AngelLogger.cpp` a "stage 0.5" of language selection appeared. `CreateFirstLightLog` (16 calls in `morr_text_dll.cpp`) and `WarningPrn` became bilingual; `CONSOLE_TEXT` was inserted into the printf helpers `MorrowindEngineDiagnostic`, `MorrowindEngineNotCriticalWarnings`, `ErrorUtils`, `MemoryReader`. Initially `EnableRussianLocalization` switched specifically the language of logs ("with 1 — all logs in Russian, with 0 — in English"), later the same flag also became responsible for the language of interface strings.
- English duplicate comments were added to `angel.ini`.
- Snapshot 3.01.3 was built (49 files, +1342/−429; restored by commit `49f77c7`).

**Problems and solutions.**

- Logs were written by two "main" modules that did not obey the common rules. Now the language and whether logging is enabled are decided in one place, not in each of the 17 files.
- For English mode it was not enough to translate the messages: the Russian localization itself had to be disabled. Therefore `EnableRussianLocalization` is checked both in the dialog hooks and in the console strings.

**Summary.** Version 3.01.3 is the last in the "calm" line of 2025. In the saved project history, after it there is a pause until November 16, 2026, when work began on the port to all Morrowind editions.

**After the release.** Work did not stop. On November 7, 2025, in correspondence the team members discussed transferring the Morrowind Code Patch fixes to the Russian localization: first — the Argonian swim animation fix. A comparison of the MCP-patched executable and the clean `Morrowind.exe` (Hex Workshop) showed that MCP simply changes the string "Argonian" to "Аргонианин" in memory (`0x007A887C`), and our text.dll was able to replicate this from `text.dll` (`src\01_MCP_RussianPatches\argonian_swim_fix.cpp`); it was enabled by two keys — `EnableRussianLocalization=1` in `[General]` and `fix_argonian_swim=1` in `[Rules_only_for_Russian_version]`. In a separate test build `morr_text_dll-master-v_3.01.4_first_MCP_transplantation` the fix worked but did not go into the release. Of all the MCP fixes in `text.dll`, over time only the widescreen video patch took hold (HD videos, parity with MCP — in chapter 5). On November 11, 2025, in IDA Pro, `Zvezda` installed the `ida-pro-mcp` 1.5.0 plugin, which she reported to the team members. From that point on `Zvezda` began setting up AI to assist in the development of text.dll and to conduct her own experiments with Morrowind.exe.
On November 13 `Landishi` contacted the author of the original DLL — `Angel Death`; he replied with a lengthy letter: "I read the thread, a lot of work has been done", said: "but still it seems to me that OpenMW is more promising in this regard", explained the limitations of binary patching and explained why in the Russian version `text.dll` had an exe dependency and loaded automatically, told the story of his localization, and advised checking not the exe CRC but the memory location; he also reported that "version 3.01 got lost somewhere, good that you restored it". `Landishi` agreed with him about OpenMW but still chose to stay with the original engine — for the sake of a finished product and the players. These conversations were not part of the 3.01.3 release, but it was precisely from them that the decision grew to continue working with the original exe.

After the conversation with `Angel Death`, development froze; `Landishi` and `Luna` were thinking about which direction to "dig" next, while `Zvezda` was busy studying AI capabilities, composing prompts, and sharing her findings with the team. These correspondences contain no technical development details whatsoever, except for `Zvezda`'s "crazy" ideas and `Landishi`'s complaints that because of her ideas published for all to see, he looks like a "fool". After `Luna`'s persuasion, `Landishi` stopped arguing and swearing at `Zvezda` and accepted the role of "clown", agreeing with the arguments that even crazy ideas and dreams can grow into something worthwhile.

---

## 5. v3.01.4 — Port to All Russian Editions (November 16–17, 2026)
From this point on, the DeepSeek AI, whom the team members dubbed `Azura`, fully participates in development.
**Task.** Make a single text DLL for all four Russian editions of 1C:

- **M** — Morrowind 1.2.0722, `.text` CRC `0x9FAE64F6`;
- **M+T** — with Tribunal 1.3.1029, CRC `0x84938628`;
- **M+B** — with Bloodmoon 1.6.1820, CRC `0x385688AF`;
- **M+T+B** — both add-ons, the same exe 1.6.1820.

Plus — do not conflict with Morrowind Code Patch and honestly refuse to run on an unknown exe.

At the start, out of the four builds only M+B was working: it had its own 25 signatures. The base is the commit-import `d0ad985` (base version 3.01.3).

**Done.**

- **Verification foundation.** Added `CodeVerifier` (byte verification by signatures for 25 points), `FatalErrorReporter` with a deferred MessageBox and the log `00_text_dll_error.log`, `ValidateCodeAddresses()`, `CheckCrcMatchesDeclaredVersion()`. An unknown CRC no longer silently enables a "foreign" layout. A multi-version verifier `tools/verify_layout.py` appeared.
- **Phase 1 — M (1.2.0722).** First we analyzed the vanilla 1C `Text.dll` (`docs\old files\phase-m\1c-vanilla-analysis.md`): 49 152 bytes, five exports by ordinal without names — `text_1` translates topics via `topdata.bin`, `text_2` prints the alphabetical index heading and returns the next letter's code, `text_3` compares strings for the index ("И=Й"), `text_4` translates cell names via `celldata.bin`, `text_5` — travel messages. Dictionaries: `topdata.bin` — 208 708 bytes, 1698 names and 8101 pairs in the header (key → translation index); `celldata.bin` — 70 854 bytes, 1216 pairs; without the files the game does `exit(-1)`, and the keys in `topdata.bin` are Russian (the 1C BSA is Russian too). Hence the export mode: `VanillaExports.cpp` exposes the ordinals `text_1..text_5`, `VanillaDataLoader.cpp` reads the `.bin` dictionaries, in `.def` — `NONAME`. In the 1.2.0722 exe the translation is already built in: all five ordinals are imported, six call sites, so translation hooks in M are not needed. NoCD: three disc-check nodes in `_WinMain@16` and three video player nodes `sub_424500`. Hooks unsupported in M are disabled. Game test on November 16, 2026: launch without the disc, new game, clean exit; in the log — "Режим M (ванильный 1.2.0722) - хуки пропущены" [M mode (vanilla 1.2.0722) — hooks skipped] and "ванильные словари topdata.bin/celldata.bin загружены" [vanilla topdata.bin/celldata.bin dictionaries loaded].
- **Phase 2 — M+T (1.3.1029).** Its own layout of 25 hooks, an empty `dummy @6` instruction for the ordinals (without it the game refused to accept `text.dll`), a NoCD patch of six nodes (three in `_WinMain`, three in `sub_424540`), `FixLoadBsaTribunal` disabled in 1.3.1029 (the addresses of the old BSA patch were from another Tribunal build, and the 1C reference did not patch the BSA). Game test on November 16, 2026: "we played, ran around, did a couple of quests, one team member didn't make it to Tribunal… overall the game behaves normally".
- **Phase 3 — M+B (1.6.1820).** The audit showed: the table of 25 points matches ours, but the NoCD, FixLoadBsaBM and levelup patches were calculated for another exe — blind byte writing would have corrupted the build. We made our own NoCD nodes with `VerifyBytes` — six in total: three in `_WinMain` and three in the video player `sub_424CD0` (state reset `1→5` at `0x424D75`, otherwise the engine endlessly tried to open the missing movie every frame, and NOP of two calls to the soft logger `sub_477400`, which writes Warnings.txt and asks "Could not find the movie file…"; in Bloodmoon this handler, unlike the analogues in vanilla and Tribunal, does not terminate the game); FixLoadBsaBM and FixLevelUpMessages are disabled. The video HD patch (14 nodes, 1280×720 on the 640×480 pipeline) and the silencer for the "Could not find the movie file…" dialog were carried over. For M/MT, local video lookup in `Data Files\Video` was added via ReplaceCode hooks at sprintf sites. Test on November 19, 2026: "`Zvezda`: great, in the M+B version the videos load, the Russian language switches".
- **Phase 4 — M+T+B.** It turned out that the exe is identical to M+B (and to `Morrowind.Original.exe`), CRC — 0x385688AF; the 1C `text.dll` (2.050) texts also match the bloodmoon-DLL. The verifier confirmed 25/25 signatures, 6/6 NoCD nodes and 14/14 video patch nodes. Test with both add-ons: dialogs, videos, hyperlinks — everything works. Version 3.01.4 was set in `versions.txt`; the final DLL is 354 816 bytes, SHA-256 `E6E5DA49…`.
- **MCP compatibility and the structure of the 1C Text.dll.** In plain M (1.2.0722) `Text.dll` is not a hooker but an exporter: five nameless ordinals `text_1..text_5` and `.bin` dictionaries. In M+T and M+B the 1C version is built differently: it is already an intercepting DLL with a patch table (20-byte records) and a single export `dummy`; it verifies the CRC of the `.text` section itself (marker `dword_10009B34 = CRC ^ 0x385688AF`, zero — "Bloodmoon exe") and applies translations only on "its own" exe. The `dictstr` hook is not at the translation function call but at the entry of the strlen block inside `std::string::assign`: the 1C stub intercepts this block and substitutes the string. MCP convinces it that the exe is Bloodmoon: it overwrites the marker with two five-byte edits in `Text.dll` or replaces the CRC function. We do not repeat this: the detector determines the version by the signatures of 25 sites, and MCP patches do not interfere (verified by the verifier on an MCP exe). Sites already patched by MCP (unarmored — its own byte variant, HD video) our nodes recognize by bytes and skip. The steps "MCP on top of our DLL" and smoke tests on clean installations remain. The `.text` CRC of the MCP-patched 1.6.1820 is `0x15188464`.
- **Fixes after the release.** Version 3.01.4 still had two problems that surfaced on 1C 1.6.1820: in the Russian GMST table (engine game settings) the `sLevelUp` and `sLevel` entries are empty, so the level window did not find the `[Level Up]` section and the messages were not shown; and `FixLoadBsa` searched for BSA before folders. Both hooks were restored: the levelup patch substitutes the "Level Up"/"Level" strings from the exe data instead of empty GMST references, `FixLoadBsa` changes the priority to "Data Files → BSA → as is → extension retry". Both — with `VerifyBytes`; the original bytes matched on the Russian and Western exe.

**Problems and solutions.**

| Problem | How it was solved |
|---|---|
| The 1C build of Morrowind (M) did not accept the DLL in the normal way | Export mode: ordinals `text_1..text_5`, `NONAME`, `.bin` dictionaries |
| The old `TRIBUNAL_CRC` `0x6E8390C1` did not match 1.3.1029 | Clarified that this is the 1.4.1313 CRC; for 1.3.1029 `0x84938628` was introduced, the old CRC was left as "known, without reference" with one structural check |
| The Bloodmoon patches were calculated for another exe | Audit + `VerifyBytes`; our own nodes for 1C; extra patches disabled for 1C |
| `text_1` in M returned the translation length, not the key length | The game creates exactly as many glyphs for the translation as `text_1` returned, and then appends the link characters: with a short answer — a run-object overflow, heap corruption and a crash when closing the dialog. In the 1C original `text_1` returns the length of the KEY; we repeated this (confirmed by WER dumps: `sub_6B3730` @ `0x6B3777` after a conversation with Sellus Gravius) |
| In 1C 1.6.1820 the engine endlessly re-asked for the missing movie and showed the dialog "Could not find the movie file…" | Video player patch `sub_424CD0`: state `1→5` at `0x424D75` (instead of an eternal retry — a silent skip) and NOP of two calls to the soft logger `sub_477400` (`0x424D6C`, `0x424F11`); 6 NoCD nodes in total for the 1C build, all with `VerifyBytes` |
| In M+T the game did not accept the DLL because of the missing @6 export | Added an empty `dummy @6` |
| The videos in M/MT were searched on disk | Local path `Data Files\Video` + hooks at sprintf sites |
| `Set-Content -Encoding UTF8` in PowerShell 5.1 writes a BOM, and `GetPrivateProfileInt` does not see the sections | We write `angel.ini` in UTF-8 without BOM via `[System.IO.File]::WriteAllText` |
| 1C 1.6.1820 had no level messages | The patch of GMST references was replaced with the "Level Up"/"Level" strings from the exe data |
| FixLoadBsa searched BSA before folders | Priority switch in `sub_47A960`/`sub_476290` (7 nodes), with byte verification |

**Verification.** `verify_layout.py` — across the five exe, 0 discrepancies; manual game tests by the team members on all four editions and on the `MFR MCP-exe` stand. Version 3.01.4 — **not published**, but became the base for further work.

**Summary.** Instead of one "M+B" pair — all four Russian editions and MCP. For the first time, a discipline of byte checks appeared, which later saved more than one release.

---

## 6. v3.02 — "Deep Scanner" (November 17–18, 2026)

**Task.** Bring to completion the HealthEngine skeleton that had been lying in the code since 3.01.2. An audit of 19 modules revealed 7 defects, and a run showed "defect 8" — empty or wrong logs. The scanner was finally supposed to tell what is happening with the game: files, memory, graphics, sound, models, textures, scripts, physics, mod conflicts.

**Done.**

- **Audit and plan.** Analysis of 19 modules and 7 defects; a separate `health-engine` branch. The audit uncovered: `g_engineLogPath` is declared in `MorrowindEngineDiagnostic.cpp` but is never filled anywhere (the text crash report was not written, only the dump remained); `MH_Initialize` is called twice (core and MemoryMonitor); `NotCriticalWarnings` opens and closes a file for every message; Model/Texture/Script/Physics are stubs, the analyzers are dead when the scanner is off; the `Enable` key in an external launch is read with a default value of 1, while inside CoreScanner it is 0; EventStream has no consumer thread. On a typical launch (enableScanner=0), in fact only one log line was executed. Launch order: CrashDumpSystem → NotCriticalWarnings → (for non-M) console → CoreScanner; in M mode the console and scanner were skipped then.
- **Base run 0.2.** On stand 4 (MTB; DLL 355 840 bytes, SHA-256 `C6DCB692…`) — ten runs of 45 seconds each, one per module: no module crashed the game. It was here that "defect 8" surfaced — all log lines were empty except "Конфигурация загружена…" [Configuration loaded…]. Reason: `LogAngel` called `SecureZeroMemory` on the same buffer that was later written to the file; the line survived only because it was written before EventStream started. "Defect 7" was also confirmed — EventStream events were lost without a consumer; the DirectSound hook did not fire in 45 seconds (sound initializes later).
- **Infrastructure.** Buffered logger `AngelLogger` (flush in `Unload` and in the crash handler), a MinHook singleton, a crash report with a dump, EventStream (a ring buffer of events + a consumer thread; writes to `text_DLL\eventstream\`). The scanner is enabled in M mode; `ShutdownCoreScanner` closes the monitors correctly.
- **Monitors.** FileSystem — monitors files (hook `CreateFileW`, skipping system paths, marking "ФАЙЛ НЕ НАЙДЕН" [FILE NOT FOUND]); Memory — memory (hook `HeapFree`, byte counters, heap growth); Graphics — Direct3D 8 (interception via the virtual method table: `CreateDevice`, `Present`, `Reset`, resource accounting); Audio — sound (COM proxy `IDirectSound8`/`IDirectSoundBuffer`). Measurement on stand 4 over two runs of 300 s: 106 800 frames (~355 FPS), overhead 0% (±0.56%).
- **Analytics.** PatternMatcher (search for repeated and suspicious events), TemporalAnalyzer (analysis of events over time), CorrelationEngine ("Prophet" — links events together), ConflictReporter (writes the report `conflicts_<ts>.txt`), ModConflictAnalyzer (plugin conflicts), EspParser (parsing `.esp`/`.esm`; on `Morrowind.esm` — 18 361 objects and 46.7 thousand records).
- **Deep engine hooks.** ModelMonitor (checking loaded `.nif` models), TextureMonitor (parsing `.dds` textures), ScriptMonitor (interception of the script VM interpreter), PhysicsMonitor (viewing cells of the 48×48 physics grid). The addresses and signatures are consolidated in `docs\old files\health-engine\04-engine-map.md`; the verifier got a HealthEngine Phase 4 block and passed 16/16 on four exe.
- **Engine address map.** Brings together four RVAs (in 1.2/1.3/1.6 order): the NIF validator `0x2AE290`/`0x2BAA60`/`0x2C3790`, the DDS parser `0x2F2670`/`0x2FEF90`/`0x307C10`, the VM interpreter `0xF8B40`/`0xFD420`/`0xFDB00`, the collision grid `0x82FA0`/`0x83FE0`/`0x88830`; for each point a VerifyBytes signature is recorded. Details: the NIF validator checks the header "NetImmerse File Format, Version 4.0.0.2"; the DDS parser — the `DDS ` signature, flags `0x1007` and FourCC `DXT1/3/5`; the grid — 48×48, outside it the function returns 0; the VM has an opcode global and an instruction pointer per version. We declined to hook the main frame loop `sub_41AAF0` (too hot, and the hook caused crashes) and the VM fetch function (not needed: the cycle time is caught by a QPC timer of interpreter entry/exit).
- **Crash handling.** CrashDumpSystem (taking a dump via `MiniDumpWriteDump`), StackTracer (stack unwinding via `StackWalk64`, 100 frames), NotCriticalWarnings — moved to EventStream; the reports share a uniform format, and the summaries are written on a normal exit.
- **Artifacts and format.**: `00_text_dll_first_light.log`; the crash report `log_session_crash_<ts>.txt` (code/address/module, registers, stack, link to the dump); the dump `text_DLL\CrashDumps\Morrowind_Crash_<ts>.dmp`; `log_session_Not_Critical_Warnings_<ts>.txt`; module logs `text_DLL\text_DLL_logs\log_*.txt` (queue, flush every 16 lines / 2 s / on unload); `text_DLL\eventstream\eventstream_<ts>.log` (ring 8192); `text_DLL\reports\conflicts_<ts>.txt`; all in cp1251/ASCII. StackTracer knows addresses and modules, but without a PDB for Morrowind.exe it gives no function names or source lines (stack — 100 frames).
- **Acceptance.** Four installations of 25-40 minutes: WorkingSet is stable at 102–107 MB; the automatic `verify_layout` check passed on all 5 exe; the test harness program (stand harness) with ten modules loaded and unloaded in about 19 s; in `angel.ini` a common `EnableAll` key appeared; documentation and the 3.02 release zip were released.
- **Final build and limitations.** Release text.dll HealthEngine — 393 216 bytes, SHA-256 `0CE1E30EECDC45EC45E418F4ADAD3B7C5A077C47B17321A40CDC8AA4673BE7E9`; universal zip — 444 598 bytes. No PDB; engine hooks work only in a game scene (not in the main menu); From `Zvezda`'s notes: automatic input into the game is impossible (DirectInput exclusive), so autotests are limited to menus, and a simple "закгрузить игру" [load game] or "продолжить" [continue] button can only be pressed by the user; a second copy of Morrowind exits after ~2 seconds, a double launch of the game is not possible; WM_CLOSE in an automated environment may hang forever, which must be taken into account in automated tests. The test stand is `he_load_host.exe` (LoadLibrary–Sleep–FreeLibrary or exit mode).
- **Version.** November 18, 2026 — renaming 3.01.5 → 3.02 (commit `fbadeca`, resources `FILEVERSION 3,2,0,0`), `.version` shows 3.02 (commit `dc47207`).

**Problems and solutions.**

- **Empty logs.** In run 0.2 the log lines came out empty: `LogAngel` called `SecureZeroMemory` on the same buffer that was later written to the file (one line, written before EventStream started, survived). We fixed the write order and added a buffered queue with a flush in `Unload` and the crash handler.
- **Crash with FileSystem, Graphics and Memory monitors running simultaneously.** In the `HeapAlloc` hook, a flag in TLS caused an AV before the thread's TLS vector was created. The TLS flag was rolled back to a global one, and `MH_DisableHook` was added to the hook filter.
- **AudioMonitor.** Replacing the virtual method table (vtable) caused endless recursion and three crashes with code `C00000FD` (stack overflow). After the fix, `Zvezda`'s test program `he_audio_host` started working.
- **ScriptMonitor was redone four times.**
  - 4.4b: in 1.6.1820 the interpreter is `__thiscall` without stack arguments (`retn 0`), but our detour pushed four extra ones — the caller's stack slipped by 16 bytes. Crash on the first script run (EIP `0x40FC5A`, memory dump — 25 656 bytes). We made the call version-dependent.
  - 4.4c: the script name is not a pointer but an inline buffer in the structure (`this+16` in 1.2/1.3, `this+4` in 1.6). Reading the slot as a pointer yielded the bytes "alum" (`0x6C756D61`) and a crash inside `ReadScriptNameSafe` (dump 11 232 bytes). We rewrote the name read under SEH.
  - 4.4d: `OutputDebugStringA` internally calls `RaiseException(0x40010006)`; without a debugger this kills the process from a thread without SEH (dump 25 344 bytes, EIP in `KERNELBASE!_RaiseException`). Removed from hot paths; in `AngelCrashHandler` we added "ШАГ −1" [Step −1]: on `0x40010006` — `EXCEPTION_CONTINUE_EXECUTION`.
  - 4.4e: even a bare proxy detour at the interpreter entry crashed the game (dumps 16 928 and 24 508 bytes, `0xC0000409` on `call sub_47E720`, a secondary jump into the stack `eip=0x1B0004`). The hook was moved to the entry of the script machine "tick" `sub_40FC40` (MTB 1.6.1820 only; in 1.2/1.3 there is no separate tick function — the monitor honestly disables itself). QPC measurement: slow tick >100 ms, suspected hang >3000 ms. *(In HealthEngine3 it will turn out that this was not a tick but a reference resolve loop (resolve); the real tick is `sub_40F610`.)*
- **Summaries on exit.** The game hangs when closing the window (`WM_CLOSE`) even without Text.dll (a feature of the automation environment, not the scanner). The test harness program (stand harness) with `FreeLibrary`/`ExitProcess` learned to finish writing all summaries. Separately, we fixed the stand crash with all ten modules: in the test build (`ANGEL_TEST_BUILD`), after loading the dictionaries the version is set to `MW_UNKNOWN` so that engine hooks are not installed in the stand (otherwise a crash in `InitScriptMonitor`).

**Verification.** Game acceptance on stand 4 with `EnableAll=1` (all 10 modules): the save loaded; PhysicsMonitor — "ИТОГИ ФИЗИЧЕСКОЙ СЕССИИ: проверок сетки = 72194, позиций вне сетки = 2" [PHYSICS SESSION RESULTS: grid checks = 72194, positions outside the grid = 2]; ScriptMonitor — "Медленный тик 118 мс" [Slow tick 118 ms]; all summaries were written on a normal exit (Shutdown 21:41:41).

**Summary.** "Deep Scanner" truly started working: from a set of skeletons it became a system of monitors, analysis and crash dumps. Version 3.02 is internal, was not posted as a public release; its developments went into 3.02.3.

---

## 7. v3.02 — Version Parity: HealthEngine2 (November 18–20, 2026)

**Task.** Port the capabilities that were already in M+T+B to plain M and M+T. `Luna` reported that file-based translations (`.mrk`/`.top`/`.cel`) and LAlt do not work in M. A code cross-check added the console, tick, unarmored, and levelup to M's gaps, and tick and levelup for M+T.

**Done.**

- **Matrix cross-check against the code** HD video and the "movie file" silencer already existed and worked in all versions (commit `94af6b8`), so the plan was adjusted slightly. The real gaps: in M — translation + LAlt, console, tick, unarmored, levelup; in M+T — tick and levelup. The matrix as of November 19 records, for each mechanism: what works, what is in the code without gameplay verification, and what is missing; in the M version at that time InitDialogEngine/InitConsole/InitArmorFix/InitMWKeyboard were not called, and the tick RVA was 0.
- **The main discovery of the entry-point map**: in 1.2.0722, translation is already baked in — the imported module `text` and six sites calling ordinals: `text_1` (topics) @ `0x40B896`, `text_2` (printing) @ `0x5C8527` and `0x5C8679`, `text_3` (string comparison) @ `0x5C829A`, `text_4` (dictstr/cells) @ `0x72040C` via the 1C stub `sub_720400`, `text_5` (travel) @ `0x607C96`. Therefore, translation hooks are not needed for M — the ordinals suffice; for `dictstr`, instead of inlining, a built-in stub `sub_720400` is present (container `sub_56DDF0`), and `0x56B65E` in 1.3 turned out to be different code. The 1.2 quest strings are covered by the `text_1`/`text_4` chains (the `QuestsParse` analogue was not found by signature).
- **M:** hybrid translation loading — file-based `.mrk`/`.top`/`.cel` on top of `.bin` dictionaries; LAlt hooks on the input functions `EnterChar` (0x638589) and `GetKeyData` (0x406664); there is no EMS analogue in 1.2 (the SEH function 0x60BA50 is structured differently, and candidate 0x520AA0 turned out to be false), so the EMS hook was skipped with a log message; the `EnableRussianLocalization` flag in the M branch.
- **M+T:** ScriptMonitor at the tick entry `sub_40F5E0`/`sub_40F5F0` (27-byte signatures, MinHook via the SEH prologue; we do not hook the loop inside — it is too hot; in 1.3, the interpreter caller `0x41A643` invokes it without `mov ecx`, so we do not patch the interpreter); levelup fix.
- **Console in M:** sites 0x4F3F10/0x4F3F16/0x4F402E/0x40F940/0x7B679C, the VerifyBytes branch in InitConsole.
- **Unarmored-M** — the fix for the armorless protection bug — was ported (layout edit + `InitArmorFix`); the rationale was later confirmed by decompilation: the 1.2, 1.3, and 1.6 functions `sub_541520`, `sub_547090`, `sub_54D820` are identical, and `je 0x54157D` is an early exit from the armor rating (AR) calculation; by replacing this jump with NOP, we restore correct unarmored operation.
- **GameCommandLine (console command parser):** fixed the overflow of the argument array `argv[64]` — now the check is `argc < 63`.
- **LevelUpWindowFix:** the «Привлекательность» [Attractiveness] value (Personality — 17 Russian letters vs. 11 English) was truncated because of the column width `autoWidth=150`. We compared with GFM FIX 5.7 Text.dll (174,080 bytes, 09/23/2010, SHA-256 `e8503809bad3d088b367cffe85b13965565c4655f457919db18cdefe76edbad8`), but that one fixed only level-up messages and did not work with M/MT/MB. Patch: columns 150→185, window 400→470 (21 nodes: 7 sites × 3 versions, VerifyBytes); the first attempt, 150→200 without widening the window, pushed the right column past the edge. Truncation eliminated, confirmed by `Zvezda` in game.
- **Verifier:** the `HE2_CHECKS` block (B–E) for M/MT/MB, five exe — 0 mismatches. Documentation and the release zip (460,009 bytes).

**Problems and solutions.**

- **A false lead in the `dictstr` search.** The signature `0x56B65E` in 1.3.1029 turned out to be different code; `0x573EBE` remained the working address.
- **Levelup: it did not work on the first try.** The patch was ported to 1.2/1.3, but `Luna` reported on retest that the text was still absent. It turned out the nodes were in the tooltip function, not in the level-up window. The real window: 1.2 — `sub_5C9880` (GMST(677) @0x5C9A5B, key GMST(911) @0x5C9A77), 1.3 — `sub_5D08D0` (GMST(679) @0x5D0AAB, GMST(920) @0x5D0AC7), inside — `GetPrivateProfileStringA` and "%s%d". The nodes were rewritten to a new 16-byte pattern: instead of calling the loader `GetPrivateProfileStringA`, a pointer to a string from the exe data is substituted (`mov eax, строка`) and the excess is killed with NOPs; retest on November 20 — messages appeared in M, M+T and M+B.
- **LAlt crash in M.** `game_popup_print` for M turned out to be the wrong address; we found the right one — 0x5E7880 (16 bytes match the 1.3 popup `0x5F05E0`). After the fix, LAlt switches the language without crashes.
- **Test loader programs.** The `he_load_host` stand (a build with `ANGEL_TEST_BUILD`) confirmed clean DLL loading and unloading: engine version `mw_version=0`.

**Verification.** M: 3562 script machine ticks, 0 slow, 0 hangs; M+T — 5197 ticks, the same. The console works on M and M+T. HD video and the "movie file" dialog silencer were checked separately — in all versions. Phase F (final verification and documentation) was closed on November 20, 2026.

**Summary.** Plain M and M+T caught up with M+T+B in translation and monitoring capabilities. The version remained 3.02 (internal release).

---

## 8. v3.02.1 — HealthEngine3: Memory, Saves, Cells (November 20–22, 2026)

**Task.** Answer two questions that had been piling up since the scanner's very launch and gave the team no peace: where memory goes after save loads and during cell loads, and what actually happens to a save. Along the way — expand the monitors' logs and close their blind spots.

Work proceeded along `Zvezda`'s internal roadmap with items g1-g7. Very helpful here were observations from `Landishi` and `Luna` regarding operation and monitoring with third-party debuggers, knowledge of game mechanics, and load order.

**Done.**

- **G.1.** Inventory of the ten monitors (eight "organs" + two analyzers), their log formats, and a map of save/load and cell loading in IDA for M/MT/MB. By G.1, all organs were already hooking via VerifyBytes and MinHook, but logged only counters — without file names, paths, and resources. The save/load map: save name generator `sub_4BDB40`/`4BF810`/`4C4130`, save `sub_4BDC60`/`4BF910`/`4C4250`, load `sub_4BE270`/`4BFEC0`/`4C4800`, `ResetAlteredStuff` `sub_4C0650`/`4C2350`/`4C6DC0`; load is called by the menu (`sub_5DD1E0`/`5DD4F0`) and autoload/Continue (`sub_5FB5C0`). The cell loading map: thread `ThreadLoadCells` `sub_48A400`/`48B4F0`/`48FC90`, queue `sub_4901F0`, content loader `sub_486330`, world pointer `0x7B67A0`/`0x7BCE20`/`0x7C67E0`; the "Loading Exterior/Interior" strings are screen messages, not streaming, so `ThreadLoadCells` serves as the anchor. G.1 also recorded the lessons: HeapAlloc detour only with counters, do not patch the DirectSound vtable, do not read the script name from an inline buffer, do not use OutputDebugStringA.
- **G.2.** All nine monitors were expanded and accepted by users (though there is still room to expand them further):
  - TextureMonitor — name, path, MIP levels (texture level-of-detail levels), counters, load/unload balance, three hooks;
  - FileSystemMonitor — full path, flags, mode, TOP-10/16/12 (the most frequent paths, extensions, and call addresses); `.ess` is read bypassing `CreateFileA/W`; loading from the main menu is a separate engine function;
  - ModelMonitor — hook of the model request by name and actual loading of `.nif` (three hooks);
  - GraphicsMonitor — VRAM accounting with mip chains, a Release hook, texture names via D3DX (D3DX hooks are installed only if the d3dx module is already loaded; the engine loads DDS with its own parser, so on a clean game they do not trigger), TOP sites, DEVICELOST storms (frequent losses of the Direct3D device);
  - MemoryMonitor — WorkingSet/PrivateBytes sampler every 10 s, histogram, TOP threads and sites, memory allocations ≥64 KB together with call stacks, an alloc-without-free map (allocations for which no release was found);
  - AudioMonitor — hook of the central sound loader (RVA 0x1DB0 for M/MB/MTB, 0x1E20 for MT), the name is copied before the original (the engine mutates `.wav`→`.mp3`), a registry of 1024 buffers;
  - PhysicsMonitor — cell name and check against the grid anchor, a map of 6/6/5 sites;
  - **ObjectCollisionMonitor** — a new monitor: tracks object cell changes and spherical collision-check requests; a test session on the MFR stand: 602 requests, 524 hits, 0 broken;
  - **ScriptMonitor** — the real script machine tick was found: `sub_40F610` (RVA 0xF610) from the main loop `sub_41AAF0`; the former `sub_40FC40` turned out to be a resolve loop — a reference resolution loop (this came to light from the log «1 тик за 4 мин» [1 tick in 4 min]). Four hooks: tick, initialization, error, script recovery; the interpreter is not patched. Acceptance: 26,247 ticks, 3 slow (112–120 ms, entering the world), 0 hangs, 0 errors; survived 8 of 8 loads; restored 1264 script contexts from a save.
- **G.3.** New monitors:
  - **CellLoadMonitor** — cell change and loading of its 3D part (2 hooks), the cell name is read from its object at `vtable+32`, a registry by name+coordinates+type (the engine reuses cell addresses), a map of 25 MB sites;
  - **SaveLoadMonitor** — save hooks (RVA 0xBDC60/0xBF910/0xC4250) and load hooks (0xBE270/0xBFEC0/0xC4800), save name, type, time, size, memory snapshot before Load; the 10 s sampler «ОТМЕТКА ПОСЛЕ LOAD» [MARK AFTER LOAD] was moved from MemoryMonitor by `Landishi`'s decision.
- **G.4.** Leak detector: every 256th memory allocation saves a call stack (FNV-1a hash, 128 slots, TOP-12); SaveLoadCorrelator — snapshots before/after Save/Load; MemoryLeakAnalyzer — correlation of WorkingSet with cells and textures. Blind spots were closed (places the monitors did not see): CellLoadMonitor got a hook for external cell change `sub_4897E0`, ModelMonitor — for geometry unloading `sub_4EBA00`; added MgeFootprintMonitor (4 MGE XE pools ≈1482 MB on the MFR stand) and a BSA reader hook `sub_47A810` for FileSystemMonitor. Audit of all 12 monitors — the rest have no blind spots: MemoryMonitor, SaveLoadMonitor, AudioMonitor (sound unloading exists, music is streamed), PhysicsMonitor (the grid covers everything), ObjectCollisionMonitor (no twins), ScriptMonitor (the tick is central), MgeFootprintMonitor (passive); TextureMonitor's hook is correct but the cache is eternal (G.5), GraphicsMonitor's vtable is correct, minor items remain.
- **G.5. Investigation of the "leaks".** It turned out: the eternal cache of models and textures is 2002 engine behavior. Unloading is baked only into the internal cleanup on save loading (unloading the old world before loading — in the plan's code it is called teardown LoadGame); unloading cells mid-game crashes on exit in 3 cases out of 3 (the loading thread — the streamer — holds pointers firmly). `LoadTexture` turned out to be not a cache but a manager of five load factories by extension (`.bmp`, `.dds`, `.sgi`/`.rgb`/`.rgba`/`.int`/`.inta`, `.nif` and one more); in the `.dds` factory reuse exists, but it is disabled: the holder passes a null pointer to `LoadTexture`, and the wrapper's reference count never drops. `ReleaseTexture` is a no-op stub in the vtable (the engine frees the wrapper by a direct call `sub_404630`), and the model cleanup branch is tied to a cache miss that never happens — a 2002 bug. Pixel wrappers in RAM do die honestly (1280 deaths over teleport tests without F9 and during LoadGame), it is exactly the D3D side that leaks: every new model stays in the cache forever with its holder and D3D texture (the engine does not release cached NiNodes during gameplay either — only when tearing down the world). Native cell evacuation exists in the streamer (a 25-slot buffer), but over 406 registrations it never triggered once. The engine's teleport leak (on fast movement in game) is about 1.4 MB/s on all stands; the leak on quick load (F9) on MFR — +30…45 MB per load (when pressing F5-F9 cyclically several times), site `d3d9.dll+0x2AB64C` (Vulkan allocations of DXVK 2.7.1 through the MGE XE 0.19.1 wrapper). WorkingSet is mostly cold pages; the honest metric is PrivateBytes. When using the `Mem Reduct` program — a test on the MFR stand: WorkingSet shrank from 1.76 GB to 3.6 MB, PrivateBytes (2.12 GB) did not budge, the game remained alive — the "leak" has almost no physical cost. Implemented: heap hygiene after LoadGame (`HeapCompact` + `HeapOptimizeResources` + `EmptyWorkingSet`, the `HeapHygiene` key in Angel.ini), an allocated-memory watchdog with an in-game popup (threshold 3500 MB for the LAA build with MCP / 1900 MB for a clean one; `game_popup_print`), a fix for the garbage `maxActive` value in ScriptMonitor. The NativeCellEvict/ModelCacheEvict/TextureReuse experiments are parked behind gates set to OFF.
- **G.6. Save inspector.** Parsing `.ess` after every save (ring queue of 16 + background sampler). Tracing in IDA the chain of unloading the old world on `LoadGame` (0x4C4800), we checked: the engine honestly frees the world (`sub_4360F0` → `sub_434190` → `sub_727530`, `ResetAlteredStuff`). On clean (without MGE) stand 4, after loading PrivateBytes is always negative (−20/−6/−1/−14 MB); on MFR the remainder is +7…+40 MB — that is the MGE pool. The event `NoteCellUnloaded` ("cell unloaded") was added to the CellLoadMonitor detour.
- **G.7.** Check on MFR (Fullrest Repack with built-in TR): saving and loading (F5/F9) in a Tamriel Rebuilt location, saves with TR records (QUES 1772, CELL 341, NPCC 592, CREC 499) — clean exit without crashes.
- **Along the way.** CrashDumpSystem and the "silent" exit trap were activated (`ExitProcess`/`TerminateProcess`/`exit`, after MinHook initialization).
- **Version.** November 22, 2026 — 3.02.1 (version resources, console command `.version`, histories in RU/EN).

**Problems and solutions.**

- **CellLoadMonitor crashes in internal builds v11 and v12.** Experiments (light mode, disabling the trio of flags, rollback to the control DLL) showed: the two-phase samples of v11/v12 were to blame. In v14 (the next internal build) they were removed — five clean runs in a row, a live session of 14:55 passed without crashes (4 cell changes, 897 3D loads, 12 unique cells).
- **The false "tick".** For a long time we considered `sub_40FC40` the tick (yes, reverse engineering is like that); the log «1 тик за 4 мин» [1 tick in 4 min] exposed the error. We moved to `sub_40F610`.
- **Asynchrony of quick saves.** The hypothesis "the save is being finished later" was not confirmed; the window is `DeleteFileA` → rename temp. Retries in SaveInspector were left in place, but that is protection, not a cure.
- **Crash on exit in GraphicsMonitor** (in G.2) — closed with SEH protection and a re-entry guard; "Data Files" was duplicated because of `lstrcpynA` — fixed.
- **Attempts to evict the cache and cells.** `TextureReuse` (replacement of the wrapper in `LoadTexture`) crashed on load: `0xC0000005` in the DDS factory after LoadGame — the world destroyed the wrappers, while the table held stale pointers. `ModelCacheEvict` (LRU model eviction via `sub_4F1BB0`) and `NativeCellEvict` A6/A7 (cell teardown) returned memory in game (A7: −54 MB), but exiting crashed 3/3 — the loading thread (streamer) still references the records (heap corruption in ntdll `0x4ED42`/`0x4EAF8`). Diagnostics of native evacuation (`S8`) showed: 406 registrations, 341 teardowns — all from world teardown at exit, 0 from the registrar. In the end, only exiting the game flushes the cache, F9 tears down the world; all eviction is parked.

**Verification.** Stands 1–5 and MFR: saves, F9, loading from the main menu, exits are clean; Event Log is empty; on clean stands the engine returns all memory, the MFR remainder is the MGE pool. All 10 modules write summaries, the logs are in place.

**Summary.** The question "where the memory goes" got an honest answer: part is the engine cache, part is MGE/DXVK, not our leak. HeapHygiene, the memory watchdog, and SaveInspector appeared. Version 3.02.1 is internal.

---

## 9. v3.02.2 — SaveCleaner v1.0: Clean Saves (November 22–23, 2026)

**Task.** Make sure that a save created in the game is clean right away (judging by the correspondence, one of `Zvezda`'s crazy ideas, according to `Landishi`): no "broken" references, orphaned contents, or junk records from removed mods — the same thing Wrye Mash "Repair All" does, but without an external tool and automatically. Acceptance criterion: on a "dirty" stand (mod enabled → save → mod disabled → save), orphaned records are removed, the cleaned save loads (F9) and plays without degradation. Everything is behind the `SaveCleaner=0` gate (disabled by default).

**Done.**

- Save finalization hook — the moment when the game finishes writing the file to disk — for M/MT/MB (MinHook, `__fastcall` detour). The "post-processing" option was chosen: the hook is placed at the entry of the finalization function by a single 16-byte signature (`81 EC 08 02 00 00 57 8B F9 8B 4F 08 85 C9 74 0D`), the same for all three versions (entry RVA: M `0xAE560`, MT `0xAFEF0`, MB `0xB47C0`). The detour first calls the original finalization — it closes the file and renames the temporary file to `.ess` — and only after a successful return cleans the finished file.
- Filter by return address (M RVA `0xB6E3B` / MT `0xB88E6` / MB `0xBD236`) — to clean only the main file write: the engine also calls the same function when reading saves (load menu, F9 — about 55–58 call sites), and a five-byte MinHook hook cannot be placed at the endpoint: `mov [esp+XX], al` breaks instruction boundaries.
- `SaveGame` (`sub_4C4250`) returns 0 on success, while finalization returns 1; menu overwrite uses an empty save name, and the engine returns quick save names without ".ess". The engine launches the quick save (F5) synchronously from the main loop, but writes via a temporary file — first `*.tes`, then deletes the old `.ess` and renames the temporary file. In the window between deletion and renaming, `.ess` is physically absent — that is exactly what SaveInspector saw when it waited for the file to appear (hence its retries). The "asynchronous quick save" that the Morrowind modding community talks about is either this window or reading the file during a long write; and a crash in this window loses both the old and the new quick save. That is why it is safe to clean only after the finalization returns successfully: then the file is closed and the engine does not hold it (descriptors are zeroed).
- `Luna`'s alternative — catch every record at the moment of writing and discard junk "on the fly" — was rejected by `Landishi`: the save header is written separately from the records, and one would have to separately recount the record counter and the size in the header; too aggressive a method.
- `EssParser` — parses `.ess` (all records have 16-byte headers; in the TES3 header, `size` is the header size, not the file size).
- `EsmReader` — reads `.esm`/`.esp`: `HEDR`, `MAST`, `DATA` have 8-byte headers, the other records — 16-byte headers.
- We clean only the main `.ess`; the engine finalizes the separate figure file after it — we do not touch it in v1.
- Cleaning rules (inspired by Wrye Mash Repair All):
  - **Bad deletes** — a `DELE` subrecord on an object with `modIndex=0` (the owner is the save itself); the TES3 record header has no "Deleted" bit — deletion is done with a `DELE` subrecord;
  - **Orphan contents** — engine-created objects (`CREC`) and container/NPC contents (`CNTC`, `NPCCC`) that have lost their cell placement reference; for those spawned by a leveled list (`LVCR`), we compare the spawner object's name (the `NAME` subrecord after `LVCR`) rather than an empty id; references to master objects (`iMod>0`) are only checked and never removed; we do not touch `PlayerSaveGame00000000`;
  - **Debris records** — modified copies of objects whose master has left the load list; the exact types: `BOOK` (books), `CREA` (creatures), `GLOB` (global variables), `NPC_` (NPC), `LEVI`/`LEVC` (item and creature leveled lists), `FACT` (factions); exceptions — ids of 10+ digits (created by the game) and the globals `MonthsToRespawn`, `DaysPassed`;
  - **Overriding lists** — an outdated copy of a leveled list `LEVC`/`LEVI` is removed if it does not exist in exactly one master;
  - a full pass over all CELLs before deletions, exact string comparison of ids, `%s%08X` for content ids, duplicate collapsing in the deletion plan.
- Pipeline: backup → parse `.ess` → clean → rewrite via a temporary file (the temporary file is written first, then the old one is deleted and the temporary one is renamed — the same scheme as the engine's) → recount the number of records in `HEDR` (offset 320, as in Mash). If the masters could not be read for the enabled rules, cleaning refuses and the file is not touched.
- Backup copy `<name>.ess.scbak`, log `savecleaner.log`, `[SaveCleaner]` keys in `angel.ini`: `Enabled` (default 0), `Backup` (1), `BadDeletes`/`Orphan`/`Debris`/`OverLists` (0). Later, in v1.1, `Rematch` and a debug `DryRun` were added (builds the plan into the log, does not rewrite the file).
- Self-test `tools\SaveCleanerSelfTest` — PASS 37/37.
- In-game check by `Luna` on a real save from the MFR stand: parity with Wrye Mash "Repair All" confirmed — 14 global records of departed mods were removed, the save loaded (F9), the game runs normally.
- How it was checked: the stand scenario "mod enabled → save → mod disabled → save" with the result compared against Wrye Mash "Repair All"; runs by other team members on stands 1, 2, 3/4.
- MCP does not interfere: the save pipeline in the MCP version is not patched — all 14 save-chain functions matched the clean exe byte for byte (identical MD5). Its "Savegame corruption fix" works on loading and save structures, not on writing.
- Version 3.02.2 (internal, not released).

**Problems and solutions.**

- **Suffix format.** The engine writes ids with a HEX suffix to temporary objects (leveled list children, spawns, corpses) in CELL records (`mudcrab0000000B` = hex(11)), while CREC-INDX stores a decimal index. In the Wrye Mash dev branch there was a regression with `{:08d}`; our first port repeated it and deleted live LEVC children — "Missing object" on load. We sorted it out: content ids use only `"%s%08X"`. `Zvezda` added a live pair "object reference + `CREC` with a HEX suffix" and a leveled list spawn (`LVCR`) to the self-test.
- **The .esm format.** If `MAST` is treated as a 16-byte record, all subsequent parsing falls apart. We checked with a probe on Morrowind/Bloodmoon/Tribunal/Tamriel_Data.esm.
- **Returning from the finalization detour.** The function returns 1 on success; the return address must be taken from `_ReturnAddress()` (`#include <intrin.h>`) rather than `[ebp+4]` — under `/O2` (FPO — frame pointer omission optimization) that is garbage. MSVC does not accept a one-line `__asm { … }`; a naked detour with a manual prologue breaks the stack — use the standard MinHook `__fastcall` trampoline.
- **Rematch was deliberately postponed** until a separate version.
- **Leveled list children (engine bug, found on November 22).** Temporary child objects of `LEVC` (iMod=0, names with a HEX suffix) are not recreated by the engine when a save is loaded away from the cell; a quick F5 save writes the cell without children — the next load crashes ("error encountered loading reference for Leveled Creature…" / "LoadReference abnormally terminated"). This is not our defect, but live children must not be cleaned out.
- **Saves do not grow from junk.** FMAP (fog of war map) accounts for 72–82% of the `.ess` size; the rest is given by CELL (visited cells), NPCC (modified NPCs), and CREC. The growth is vanilla engine behavior.

**Summary.** SaveCleaner v1.0 supports four save cleaning rules. All of them are controlled by keys that default to 0 and are confirmed by the self-test.

---

## 10. v3.02.3 — SaveCleaner v1.1: Rematch (November 23–24, 2026)

**Task.** When the mod order changes, `modIndex` in save references "goes stale": the game shows "Missing object" or substitutes a different object. We need to rebind the references to the new mod numbers — the same Rematch from Wrye Mash.

Below, `v1.1`, `v1.1b` … `v1.1e` are internal SaveCleaner iterations within this work; they went public as part of version 3.02.3 (3.02.2 remained internal).

**Done.**

- `EsmRematch.h/.cpp` — a database of master objects: `2^20` slots, `2^16` cells. For each object reference (`FRMR`: 3 bytes of `iObj` — object number — and 1 byte of `iMod` — mod number), we compare the actual id (the `NAME` subrecord in the `FRMR` group) with the one expected from the pair (iMod, iObj); if the object has a single new owner, we rewrite `iMod` (REMATCHED).
- Statuses NO MASTER (no unambiguous owner) and DOUBLED (the slot is occupied by another) were added — in both cases the reference is removed.
- The self-test was expanded: by the November 23 acceptance it was 88/88 (37 base checks + 51 new ones); after v1.1d, an unvisited cell check was added — 89 checks, 0 errors.
- Key `[SaveCleaner] Rematch` — default 0.
- Rule order: BadDeletes → Rematch → Orphan → Debris → OverLists. Rematch comes before Orphan deliberately: after the NO MASTER/DOUBLED references are removed, their orphaned contents must be cleaned up after them.
- Rematch fixes not only object references (`FRMR`) but also global script references — `SCPT.RNAM` (the same 4 bytes: 3 bytes of `iObj` + 1 byte of `iMod`); "detached" scripts (`FF FF FF FF`) are not touched, only counted in the final `detached` counter.
- The engine itself can partially repair stale `iMod` on load — it looks for an object by name (`NAME` fallback in the loader). That is why the Rematch effect is visible only where the engine failed: for example, spells and moved objects. This is also why clean runs can show `repaired=0`, even though references could have changed. The engine does not reorder "vanilla, then add-ons" on load — masters are sorted topologically by dependencies.
- Safeguards: if the master database was not built (`rematchValid=0`), the Rematch rule is not applied and the save is not touched (the reason is in `00_text_dll_error.log`); `DryRun=1` builds the plan and writes it to the log but does not rewrite the file; when internal limits overflow (`MAX_CELL_OBJECTS` 2048, `MAX_PATCHES` 20000), cleaning stops without writing the file. In masters with an override (an object redefined by a later record), the last record wins — a deliberate difference from Mash.
- For testing, two test saves were made: `test_rematch.ess` (10 corrupted references) and `test_rematch_swap.ess` (swapped masters). Real runs were done on the MB stand (×2) and on MFR+MO2 (×4, swapping the TR_Factions and SFS mods).
- Deliberately excluded from v1.1: removing the name of a debris cell (`unname`) — postponed to v1.2; deletion of debris cells, world map repair, removal of LVCR spawns, Remap Masters, and the bad scripts list are separate Mash operations, not part of Repair All; Doubling (duplicating records) of top-level objects is not fixed by Repair All either.
- Version 3.02.3 (the latest public release).

**Problems and solutions.**

- **v1.1b — hang on MFR.** On the stand (`Luna`'s tests), v1.1 and v1.1b worked on 3 game versions. On an MFR save launched via MO2, `Landishi` swapped the TR_Factions and SFS plugins (the mod order changed). On saving, the game hung: the database was building all cells of all 14 masters (about 450 MB of `.esm`) — they did not fit into the `2^20`-slot table, and insertion went into an infinite loop. Fixed: the master limit was raised to 64, only cells present in the save are indexed (about 1% of the volume), and an iteration counter was added so that overflow produces an error instead of a loop.
- **v1.1c — false NO MASTER and deletion of live objects.** When marking up the save's cells, the function `EsmRemMarkSaveCells` did not stop at the first object of a cell: the object name from `NAME` overwrote the cell name, and its `DATA` overwrote the flags and grid. 87 of 89 cells got junk keys, the master database turned out empty, and all 261 objects with `iMod>0` were mistakenly declared NO MASTER and deleted. Fixed: stop at the first `FRMR` and read `DATA` only up to the objects. They also found that `Zvezda`'s self-test was checking an old build of the exe — after rebuilding both targets, everything became honest.
- **v1.1d — file pointer shift.** In the function `EsmRemFileCell`, when skipping a cell, the file pointer shifted by the wrong number of bytes: the size of the skipped `NAME` subrecord had not yet been subtracted from the remainder. After the very first unvisited cell, the parser read garbage and saw 8 cells instead of thousands. The subtraction order was fixed (`left -= sz;`) — and an unvisited cell was added to the self-test so that this would not slip through again. After that — live confirmation: on MFR on November 23, Rematch ran clean (`repaired=0 deleted=0`, the file was already clean), and live objects were untouched.

**Incidentally, on November 24 — "quiet keys" (v1.1e).** After the Rematch release, `Zvezda` checked the MTB stand and said: "all keys are off, yet the `text_DLL` folder is still created — that should not happen". Five "stealthy offenders" were found: CrashDumpSystem (the silent exit trap and dumps did not read `MorrowindEngineDiagnostic`), MgeFootprintMonitor (always started — a typo was made in the code spelling), EventStream (created `eventstream\` with zero active modules), AngelLogger (there was no master switch — the markup, exe patch, and armor modules always wrote) and `00_text_dll_first_light.log` (always written, deliberate by `Landishi`'s decision). What we did: `[General] Logging` (default 1; 0 — the logger is completely silent, the `text_DLL\text_DLL_logs\` folder is not created), the `[DeepScanner] MgeFootprintMonitor` key (default 0, included in EnableAll), reading `MorrowindEngineDiagnostic` in CrashDumpSystem and the exit trap, and starting EventStream only when at least one of the 14 modules is active. Check: with `Logging=0` and `MorrowindEngineDiagnostic=0`, only `00_text_dll_first_light.log` remains; self-test 89/89 (SHA-256 `596953BF…`). This same `Logging` became the master key of 3.02.3.

**Summary.** Rematch works and is disabled by default; to enable it — `[SaveCleaner] Rematch=1`. This is the logical continuation of v1.0 and the main feature of 3.02.3.

---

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

## Appendix A. Old Plans That Never Became Code (based on the thoughts and correspondence of the team members Landishi, Luna, and Zvezda, the files they sent each other, and their findings)

Old roadmaps and work journals of 2025 are a valuable source of ideas (often crazy) and dates, but not proof of implementation. This appendix collects ideas that were discussed and planned back then but never made it to code (or made it very differently). For each item: what exactly was conceived, how it was going to be done and why — and briefly, what of it exists in the code today.

**Interactive x86 Disassembler.**

**Idea.** Embed a safe disassembler into `text.dll` that reads Morrowind memory right during the game and doesn't crash it: a table of 50+ instructions (FPU, MOV, CALL, JMP), a function analyzer (recognizes "math", game logic, and condition checks by patterns), a decompiler to pseudocode (`Decompiler.cpp`) — "understandable even to beginners" — and the `.disasm <адрес> <количество>` command in the game console. Later, auto mode was added to this (`[Debug] AutoDisasm=1`, `AutoDisasmFunctions=…`): analysis of selected functions at game start, version comparison, and hook integrity checking.

**How it was planned.** First — functions in `HelperFunctions.cpp/.h`, the command in `Console.cpp`, the log `disasm_log.txt`. For auto mode — `AutoDisassembleCriticalFunctions()` over a list of addresses from `angel.ini`. Further along the roadmaps — separate folders `EngineResearch/`, `Disassembler/`, `Diagnostics/`: `AutoDiscover` (prologue signatures, call graph, comparison with MCP/MGE/MWSE), `EngineHealthMonitor`, `ChangeDetector` (code hashes between runs), then HTML reports, a call graph visualizer, and an alerting system. Separately, modernization was planned: Google Test, C++17, C++20, C++ Modules (`.ixx`: `CoreAnalyzer`, `MemoryScanner`, `PatternEngine`), Google Benchmark/VTune measurements, and ADRs.

**Why.** To understand what the engine does, find function addresses for hooks and compare them across versions and builds (MCP, MGE XE, MWSE), and analyze errors and suspicious places right at game time — without an external debugger.

**Outcome.** In the old journal for September 28–October 11, 2025, the disassembler is recorded as created (`.disasm`, `Decompiler.cpp`, `UniversalDisassembler()`), but neither in the repository, nor in the 3.01.2/3.01.3 snapshots, nor in git history are any of these functions or the command present — the work cannot be confirmed from the surviving sources. It is noted that the participants accepted the `uselessness` of this tool.

**HealthEngine Stage 5: Integration, Stress Tests, and Tools.**

**Idea.** Complete Morrowind's "Central Nervous System": bring all monitors under unified control, make sure the system doesn't crash the game in long sessions, and provide convenient tools for reading logs and configuring without hand-editing `angel.ini`.

**How it was planned.** `SystemIntegrator` — sequential initialization of all monitors, setting up inter-module interaction, a unified control interface; `StressTester` and `ValidationSuite` — long scenarios (densely populated Gnisis, active scripts and spells, various mod combinations) and correctness checking; `LogAnalyzer` — a utility for reading and filtering large logs; `ConfigurationTool` — a graphical configuration editor; plus guides for modders and players — how to understand errors and what to optimize based on reports.

**Why.** So that monitoring would be useful not only to the developer: stability was tested over long play, logs could be meaningfully read, and configuration could be changed by an ordinary user.

**Outcome.** Separate modules with such names do not exist in the code. Some of the tasks were closed in 2026 more simply and by other means: long runs of installations, a reference on keys in `what_it_do RU-EN.txt`, helper scripts in `tools\scripts\`. There is no GUI configuration editor.

**"Health Monitoring Plan" (October 2025).**

**Idea.** Make a modular Morrowind monitoring system: a coordinating core (CoreScanner), event recording (LogManager, later EventStream), "sense organs" (files, memory, graphics, sound), "specialized probes" (models, textures, scripts, physics), a "brain" (dumps, stack, mod conflict analysis, and error correlation), and in the end — integration, stress tests, and documentation.

**How it was planned.** In stages 0–5: 0 — the skeleton (`CoreDefines.h`, `SafeWrite.h`, `Logger.h`, MinHook); 1 — `CoreScanner` (initialization from `angel.ini`, main loop) and `LogManager` (rotation, priorities, record format); 2 — `FileSystemMonitor` (`CreateFileA`/`ReadFile`/`GetFileAttributesA`), `MemoryMonitor` (`VirtualAlloc`/`HeapAlloc`/`VirtualFree`), `GraphicsMonitor` (`Direct3D` CreateTexture/CreateDevice/SetRenderTarget), `AudioMonitor` (`DirectSound`); 3 — `ModelMonitor` (`.nif`: particles, empty texture effect slots, projected light), `TextureMonitor`, `ScriptMonitor` (compilation errors, infinite loops, leaks, variable conflicts), `PhysicsMonitor` (collisions, NPC falls); 4 — `CrashDumpSystem` (`MiniDumpWriteDump`), `StackTracer` (`Debug::GetStack`), `ModConflictAnalyzer` (`.esp`/`.esm`), `CorrelationEngine` with `PatternMatcher` and `TemporalAnalyzer`; 5 — integration, stress tests, `LogAnalyzer`, `ConfigurationTool`, documentation. Principles — one `.cpp` = one responsibility, MinHook, safe logging.

**Why.** To find the causes of crashes, leaks, and mod conflicts, understand the engine's behavior, and give modders and players clear reports instead of a black box.

**Outcome.** In the plan itself, stages 0, 1, 2, and 4 are marked "completed," stage 3 — "frozen," stage 5 — "planned." In the v3.01.3 snapshot these files already exist: `CoreScanner` and `EventStream`, working hooks for files/memory/graphics/sound, and several analyzers, while Model/Texture/Script/Physics are stubs. They became full-fledged monitors in HealthEngine 2026: the audit found 19 modules and 7 defects (including `g_engineLogPath`, double `MH_Initialize`, EventStream without a consumer), after which the system was rewritten and expanded; that's when real engine hooks for models, textures, scripts, and physics appeared.

**BSA Deep-Load Hook `sub_4934D0`.**

**Idea.** Teach `FileSystemMonitor` to see not only file accesses through the Windows API but everything the game reads from BSA archives: where exactly a resource comes from (BSA or the unpacked `Data Files` folder) and in what order archives are mounted. In the reverse-engineering map, the targets were the functions `BSAArchive::OpenArchive`/`LoadFile`/`GetFileInfo`, `VirtualFileSystem::OpenFile`, `FileLoader::LoadData`, `ResourceManager::GetResource`. The "first pass" of October 21, 2025 found the archive initialization `sub_47A600` (reads `TryArchiveFirst` from `[General]`, connects `Morrowind.bsa` and archives from `[Archives]`) and the BSA loader `sub_4934D0`.

**How it was planned.** In IDA — search by strings, imports, cross-references, vtables, and function prologues; hook `sub_4934D0` (and also `sub_47A600`), log the path, resource name, and source (archive or folder), and reconstruct the order in which archives are loaded.

**Why.** A complete "asset map": which mod or file overrides what, why the game took a resource from there rather than from here; without this, the file monitor sees only individual file opens and doesn't see BSA contents.

**Outcome.** As planned (the `sub_4934D0` hook) — not done. The task was closed in 2026 differently: `FileSystemMonitor` in G.4 received a hook of the central reader `sub_47A810`, which itself decides "BSA or folder" and writes verdicts "БСА-АРХИВ: …" [BSA ARCHIVE: …] / "ПОЛНАЯ ПАПКА: …" [FULL FOLDER: …]. The mention of `TryArchiveFirst` in `src\0AngelOriginalPatches\mw_exepatches.cpp:463` is only a comment.

**CMake Migration.**

**Idea.** Migrate the build from ancient CMake 2.8 to a modern one (after an attempt at 3.15 — 3.10, then 3.31.6): build presets, proper target properties and include paths, per-target flags, CMake version capability checks, optional features, and tests.

**How it was planned.** `CMakePresets.json` (for example, `cmake --preset morrowind-modular`), `target_include_directories(... BASE_DIRS ...)`, generator expressions, `set_target_properties`, the `HAVE_CMAKE_MODERN_FEATURES` flag (CMake 3.21+ — the full feature set, 3.10–3.20 — the base), the options `USE_CPP17_FEATURES`/`USE_CPP20_FEATURES`/`ENABLE_CXX_MODULES`/`BUILD_TESTS`, tests via Google Test (a proposal by `Zvezda`) or Catch2; backward compatibility with older CMake versions.

**Why.** Development convenience: building with one command without manually editing paths, clear messages and versioning, compatibility with the new MSVC/Windows SDK, separate flags for targets, and groundwork for C++17/20, modules, and tests. (The CMake version does not affect the binary or the game itself — this is about the team's engineering process.)

**Outcome.** Not a migration: in `CMakeLists.txt:16` it's still `cmake_minimum_required(VERSION 2.8)`. In 2026, only individual modern things appeared — `cmake_policy(SET CMP0069 NEW)`, `INTERPROCEDURAL_OPTIMIZATION FALSE` (parity with the production build), and `target_include_directories` alongside the old `include_directories`; there are no presets, test CMake skeleton, or C++ Modules. The first attempt with 3.15 failed to build; along the way it turned out that the cause was the `.rc` file, not the CMake version. At the same time, `morr_text_dll.rc` itself was nevertheless rewritten: already in the 3.01.2 snapshot, instead of the MFC wrapper (`afxres.h`, `TEXTINCLUDE`), there are `windows.h` and two language blocks; in 3.01.1 it was still the old one.

**A Separate DLL for Angel's Original Patches (October 11, 2025).**

**Idea.** Move Angel's original patches (the `0AngelOriginalPatches` folder) into a separate `AngelOriginalPatches.dll` so that `text.dll` loads them at startup.

**How it was planned.** On October 11, 2025, `Luna` proposed the path `text_dll_modules\0AngelOriginalPatches\AngelOriginalPatches.dll`: the main `text.dll` was supposed to load this module when the game starts.

**Why.** Separate Angel's original patches from Text.dll's new enhancements and make them a pluggable module.

**Outcome.** Not implemented: the repository has neither `AngelOriginalPatches.dll` nor the `text_dll_modules` folder; the `0AngelOriginalPatches` folder is still built into the single `text.dll` today. This is a particular variant of the same direction as `Zvezda`'s "Archive plan" with DLL separation.

**`Zvezda`'s Archive Plan: "Five Operations," DLL Separation, and Plugins.**

**Idea.** Turn `text.dll` from a "Swiss Army knife" into a platform: split responsibilities across DLLs (`localization_engine.dll` — localization, `bugfixes_core.dll` — fixes, `memory_monitor.dll` — analytics, `plugin_loader.dll` — plugins), give modders a safe environment for micro-modules (a hidden "Stellar Gateway," `.moon`/`.star` modules from `/stellar_gate/`), establish coexistence with MCP/MGE XE, carry out code "rejuvenation" and total observation.

**How it was planned.** Five operations: "Clean Path" — a reference installation without mods and MCP, only our DLL and `angel.ini`, with total logging (file loading order, memory allocations, function calls); "MCP's Mirror of the Soul" — analysis of MCP sources (where it mentions `text.dll`, which functions it patches, how it sets hooks and catches modifications), a map of intervention points and workarounds; "Stellar Gateway" — a plugin architecture through our loader (alternatives are an external injector or editing the exe import table), an API for the community; "Rejuvenation of Text.dll" — an audit of `.cpp` for obsolete things, replacement of deprecated items, optimization of algorithms and data structures, safety and error handling with an unchanged external API; "All-Seeing Eye" — total logging (`LogLevel=TRACE/DEBUG/INFO/WARN/ERROR`, `LogToFile`, `LogToMemory`, `LogMCPInteractions`) of all DLL calls, memory changes, interactions with MCP, and errors with context. Phases: 1 — the levelup fix from 3.01; 2 — diagnostics and code review; 3 — the ecosystem (`text_DLL/` folder, API); 4 — a C++ bridge, embedding Lua without MWSE, Python.

**Why.** Resilience (a failure of one function doesn't bring everything down), clarity and testability, a safe extension point for modders, coexistence with MCP and other tools, an "eternal platform" for Morrowind instead of a single patch.

**Outcome.** It remained a plan. None of the four DLLs exist, there is no `.moon`/`.star` plugin layer and no C++ bridge, and Lua/Python were not embedded. In 2026, the project took a different path under strict criticism from `Luna`: they kept the single DLL and compatibility by "expansion, not conquest," and they came to terms with MCP not through the "Mirror of the Soul" but through signature verification. Some of the All-Seeing Eye ideas materialized in `AngelLogger` and HealthEngine.

**Optional `ObjectRefMonitor`.**

**Idea.** A separate monitor that counts reference objects (references to world objects): how many were created, how many were destroyed — so that after loading a save one can see whether any "unloaded" objects remain.

**How it was planned.** In the HealthEngine3 plan (§5.13) — an optional module: hooks for creating and destroying references, counters, and a report after loading.

**Why.** To look for memory leaks and "stuck" objects that the engine didn't remove after unloading the old world.

**Outcome.** The monitor was never created. On November 21, 2026, `Landishi` made a different one — `ObjectCollisionMonitor` (object cell change and spherical collision queries); supervision of cells and objects went through `CellLoadMonitor`, `SaveLoadMonitor`, and `NoteCellUnloaded`.

**SaveCleaner's Second Idea — "Shaking Items Far from the Center of the World."**

**Idea.** Remove the jitter of items, vertices, and collisions far from the origin: world coordinates in Morrowind are `float32`, and the farther from (0,0), the coarser the step. At 819,200 units (100 cells of 8192), the step is ≈0.0625 — already visible to the eye (a known community topic "shaking/jitter far from origin").

**How it was planned.** Look at industry solutions — camera-relative rendering (subtracting the camera position on the CPU in `double` before conversion to `float`), `double` on the CPU and `float` on the GPU; in Morrowind — build a map in IDA of the places where world coordinates are used (render transforms, physics), and evaluate a targeted patch. Reproduction — the console command `player->SetPos x 500000` on a clean stand. Risk — the D3D8/9 render pipeline is already occupied by MGE XE.

**Why.** Remove visual and physical jitter in distant locations (Tamriel Rebuilt, etc.).

**Outcome.** Development was stopped on November 22, 2026 by a decision of `Landishi and Zvezda`: "since MGE is in charge there, let it solve this problem itself"; parity with the community is not canceled — if others already do this, we don't duplicate it. This idea was considered together with idea #1 (clean saves) when choosing SaveCleaner, but only idea #1 (clean saves) went into work.

**8 GB of memory for a 32-bit engine.**

**(crazy) idea of `Zvezda`.** Raise the memory ceiling of Morrowind beyond 4 GB: a discussion on Fullrest (topic 43879) raised the question "8 GB at the engine level, like MGE XE".

**How it was planned.** There was no concrete plan — it was a question for the future after the MCP 4GB patch (the LAA flag lets a 32-bit exe address up to 4 GB; the actual crash threshold is around 3.8 GB). It would require either a deep restructuring of the engine's address space or moving beyond the 32-bit model.

**Why.** Long sessions with Tamriel Rebuilt and MGE XE hit ~3.8 GB because of heap fragmentation and MGE pools (~1.48 GB), even though the game should simply keep working.

**Outcome.** Not done. In 2026 the problem is worked around: `HeapHygiene` (heap cleanup after loading), a memory watchdog with an in-game warning, `SaveInspector`, `SaveCleaner`; experiments on unloading caches are frozen behind gates.

**Memory expansion — a note "for the future" (October 8, 2025).**

**Idea.** Give 32-bit Morrowind more memory. Despite the 8 GB memory idea being parked, `Landishi`'s notes preserve an entry named `расширение памяти - будущее.ini` (judging by the file date — October 8, 2025): it is a draft with estimates, not an implemented plan.

**How it was planned.** The note considers four approaches. LAA (Large Address Aware): mark `Morrowind.exe` with a flag in its PE header in memory, with a comment about "the impossibility of changing the header after the process is created", so that the address space grows to about 4 GB. Memory-mapped files: create a large paging file for the game via `CreateFileMapping` (8 GB in the sketch). A custom memory manager: allocate large blocks via `VirtualAlloc` and hook `malloc`/`new`, with the caveat from the note: "there may be a gap between memory, need to look". Process Hollowing (the extreme variant of `Zvezda`): launch a wrapper process with the LAA flag and load `Morrowind.exe` into its context.

**Expectations and obstacles.** According to the estimate from the note: LAA — access up to ~4 GB (the note also gives growth from ~3.8 to ~4 GB, +0.2 GB), memory pool — from ~4 to ~6 GB, custom allocator — from ~6 to ~8 GB. The note also lists the obstacles: 32-bit arithmetic in the game code, pointer limitations, mod compatibility, the risk of overflows and instability on large loads — the game is not designed for >4 GB.

**Outcome.** Not done; these are just reflections.

**Polish localization.**

**Idea.** Give Poles the Polish language in our `text.dll`: there was no Polish version of Morrowind, Poles play on the Russian 1C exe, and they have no `text.dll` of their own. The plan is a mode `[General] Localization=Ru|En|Pol` (Poles use our exe, we distribute only the DLL, GPL2 license): `.cel`/`.top`/`.mrk` dictionaries in CP1250, Polish topic sorting, an English DLL interface, and the Russian mode does not break.

**How it was planned.** Reconnaissance on November 27, 2026 found two independent recoding tables: "printing/metrics" (base `0x775A3C`) and "comparison/sorting" (base `0x7933F8`, the trick `table[ch]+1` → `tolower` → `stricmp`). Our `ApplyBaseCharTables` writes only 0xC0–0xFF (`ALPHAVIT`) and does not touch the 0x80–0xBF range; in the exe the tables are known to be incomplete (transliteration) — the DLL restores them. The dictionary loaders are raw: the `str[0] >= 0xc0` guards pass through text that is already translated. Design: `enum LocalizationMode { LOC_RU, LOC_EN, LOC_PL }` and `ReadLocalizationMode()` (the `Localization` key takes precedence over the legacy `EnableRussianLocalization`); for Pol — dictionaries and hooks (dictstr, travel, checktopic, mark_topic, QuestsParse, journal_parse), while the keyboard and ALPHAVIT are not touched; printing — a 128-byte identity at `0x775ABC`, comparison — a 128-byte Polish collation at `0x793478` (ą→0x60 etc. under the `table[ch]+1` trick); the menu alphabet — option A: 26 Latin letters A–Z with `alphavit_cmp` folding ą→a…ż→z (option B, a menu of up to 32 positions, deferred). Risks: the `>= 0xc0` guard will let through keys starting with Ć/Ę/Ń/Ó/ć/ę/ń/ó (0xC6/0xCA/0xD1/0xD3/0xE6/0xEA/0xF1/0xF3); Polish case-folding 0x8C–0xBF is needed; fonts are the Poles' area; CP1250 and CP1251 are all the same to the loaders (raw bytes).

**Why.** Support the Polish community without its own exe build — the same principle, "expansion, not conquest".

**Outcome.** Frozen on November 28, 2026 by the decision of `Luna and Zvezda` ("too much hassle, let's leave it for later, but the idea is workable"); the reconnaissance (stages 1–3) and the design stayed in the plan, but there is no code. An incidental lesson: the first version wrote the tables at the base itself (`tbl−0xC0`) instead of `base+0x80` (`tbl−0x40`), wiping the interface lines and 32 alphabet menu pointers (`0x7933F8–0x793477`) — the cursor crashed and the screen went black; after the fix Ru/En/Pol smoke tests passed.

**(crazy) idea of `Zvezda` — GameBryo 1.1 and "Frankenstein" (October 2025).**

**Idea.** Connect the GameBryo 1.1 engine (the one used in Bethesda's later games) to Morrowind in tandem with our `text.dll`: a hybrid "Morrowind.exe (NetImmerse) + text.dll + GameBryo 1.1". `Zvezda` called it `morr_text_dll_frankenshtein`.

**How it was planned.** Translate the GameBryo 1.1 documentation, put its libraries (`libs\gamebryo_1_1`: `include`, `lib`, `NiApplication`, `UtilityLibs`) next to the project, and proceed in stages: refactoring, stabilization, integration, hybrid engine. In the team's correspondence and archival documents of October 19–26, 2025, `Luna and Landishi` called `Zvezda` completely "unhinged", to which she ironically claimed that this would be "the world's first Morrowind mod with Gamebryo technologies"; maybe she has some local work, but I have no data about it.

**Why.** `Zvezda` wanted a more modern engine for the old Morrowind without abandoning its world and data.

**Outcome.** Not implemented: the surviving snapshots and the current code contain neither data about `gamebryo_1_1` nor a `frankenshtein` version; all that remains is correspondence between the team members (including small translations of GameBryo manuals unrelated to our `text.dll`).

**Merging Text.dll versions (the "absolute" text.dll, October 2025).**

**Idea.** Fullrest was in a version muddle: two different `text.dll` builds circulated, each with its own edits, and Landishi added a third. The idea was born to merge the changes into one final "absolute" `text.dll` — to take all the best from our DLL and from others' (primarily GFM Fix) and end the "war of text.dll".

**How it was planned.** On October 5–6, 2025, the plan was: find and download the latest version of GFM Fix; extract `text.dll` from it; compare it with ours byte by byte and line by line, find all differences; then either accept others' fixes into our file or prove that our version already includes everything needed. To analyze someone else's DLL without its source code, Landishi asked how to do it with the source code of that same unmodified DLL in hand.

**Why.** Remove the version confusion and make one shared file for the community.

**Outcome.** Not implemented as a merge: others' files (their work) did not enter our code, and text.dll turned out to be the same 3.01 that had been distributed everywhere.

**(crazy) attempt by `Zvezda` to rewrite MCP for her own text.dll (October 2025).**

**Idea.** Make Morrowind Code Patch accept our `text.dll`: MCP checks the SHA-256 of the Russian text DLL and looks in `patchdir` for a folder named after its hash; our file has a different hash, so MCP simply did not consider it "its own". The desire arose to bypass the check and build "our own MCP".

**How it was planned.** Take the open Python source of MCP (`mcp.py`, GUI on wxPython), in the `patch_ru()` method replace the check with a list of allowed hashes — ours (`C47585A1BF1CBD04BD9C7B1371EA987F576BD9670BE4124509F5B67F5A9D421E`) and the original; if there is no folder for our hash, create it with an empty `patch` and let it proceed. Do not touch the backup/restore logic. Then build `mcp.exe` from `mcp.py` via PyInstaller (`--onefile --noconsole --add-data "mcpatch;mcpatch" mcp.py`).

**Why.** So that MCP accepts our `text.dll` as native and applies its patches to our build.

**Outcome.** The build went beyond the first attempts: explicit `--hidden-import` for wxPython (`wx`, `wx.lib`, `wx.lib.mixins.listctrl`) had to be specified and the `StaticBitmap` call fixed (the new wxPython does not accept a bitmap in `label`), after which `mcp.exe` launched. The hash check in `patch_ru()` was ultimately simplified as much as possible — MCP began accepting any `text.dll`. But then the interface got in the way: the old `CheckListCtrlMixin` did not work with modern wxPython — the patch list checkboxes could not be clicked (`wxAssertionError: "HasCheckBoxes()" failed` in `wxListCtrl::CheckItem`), the list either emptied or did not show all the patches; in the chat they rewrote `SelectListBox` for the built-in checkboxes. When the interface was fixed, another incompatibility with Python 3.12 surfaced: `array.array` no longer knows `fromstring` — five calls were replaced with `frombytes`, after which the log ended with the words "Установка исправлений завершена успешно" [Patch installation completed successfully], the game launched, and Landishi declared victory over the "second titan". An icon was embedded in the exe (`star.ico`; Explorer initially showed the old "floppy disk" — that's the Windows icon cache). The experiment was closed by `Landishi`'s decision: "meddling in someone else's patcher is someone else's territory, and this 'war' was abandoned — the same line, 'expansion, not conquest'" (c). In 2026, instead of rewriting MCP, compatibility with it was chosen (auto-detection by signatures, skipping already patched nodes; steps 5.3–5.5 — in chapter 15). In the surviving snapshots and the current code there are no traces of a modified `mcp.py` or our hash; the original version 2.4 and the binary build are preserved in `_reference\mcp\`.

**Porting MCP patches to the Russian localization (November 2025).**

**Idea.** Port useful Morrowind Code Patch fixes to us, adapting them for the 1C Russian localization: for example, the Russian game has no "Argonian" string (it has "Аргонианин"), and the MCP fix that searches for it does not work.

**How it was planned.** Make mini-patches in `src\01_MCP_RussianPatches\`: the first — `argonian_swim_fix.cpp` (the Argonian swim fix). A comparison of the exe showed that MCP changes the "Argonian" string to "Аргонианин" in memory (`0x007A887C`), and our variant did the same replacement via `FillBytes` on load, under two keys — `EnableRussianLocalization=1` in `[General]` and `fix_argonian_swim=1` in `[Rules_only_for_Russian_version]`; then — other MCP fixes (level-up window, sound, console buffer). In parallel, they analyzed what exactly MCP changes in `text.dll`.

**Why.** Not to reinvent what MCP has already fixed, but to do it on top of our DLL and for Russian builds.

**Outcome.** This did not go into a release: the Argonian swim fix even worked in a separate test build `morr_text_dll-master-v_3.01.4_first_MCP_transplantation`, `Luna` confirmed it, but neither it nor the other ports made it into the surviving releases or the current code — there is no `01_MCP_RussianPatches`, no `argonian_swim_fix.cpp`, and no `fix_argonian_swim` in the snapshots/repository. Of all the MCP fixes in `text.dll`, in the end only the widescreen video patch took hold (HD videos, parity with MCP). What proved useful was the reconnaissance (what MCP patches) and the realization that MCP edits `text.dll` itself — this later grew into compatibility with MCP in 2026. The attempt to move from string replacement to a check by race ID did not produce a working result: the variant built and the game launched, but the fix did not work; at that time only the variant replacing "Argonian" with "Аргонианин" worked.

**(crazy) idea of `Zvezda` — Universal Text.dll, loader, and API (November 2025).**

**Idea.** Make `Text.dll` a foundation for the international community: support for other languages and encodings (French, German, Polish, etc.), double-byte (Japanese) fonts, UTF-8 while preserving backward compatibility — all controlled by keys in `angel.ini`. In the same November letter with Angel Death, a memory proxy in `text.dll` was discussed (expand the memory available to the game from 1.4 to 4+ GB without changing the PE header of `morrowind.exe`), intercepts of rendering, AI-NPC, and scripts, the introduction of GameBryo technologies (a separate item above), as well as a loader for the English version and an API for plugins.

**How it was planned.** On November 14, 2025, Landishi compiled a list of questions for Angel Death: about other alphabets and encodings, double-byte fonts, UTF-8, GameBryo, 4+ GB of memory, engine intercepts, and a universal `text.dll`. Angel Death replied that the possibilities are limited to what is already in the DLL: UTF-8 at the binary level is a very difficult task, fonts and encodings (1251/1252) are a fundamental limitation, and the English version has a different exe. For the English version he proposed a loader (like MGE/MWSE), for `text.dll` — an API and loading of other DLLs, as well as merging patchers and checking by memory location instead of the exe CRC.

**Why.** So that `text.dll` becomes a platform for localizations and mods rather than a set of patches for one exe.

**Outcome.** Not implemented: the code has no universal multilingual support (only the 2026 RU/EN bilingual support), no loader, API, memory proxy, or rendering/AI/script intercepts. All of this remained in the correspondence.

These items are not "debts" in the sense of promises: they were not part of the release line and are not mentioned in `versions_RU.txt` as done. But perhaps the team will return to something from this.

## Appendix B. Project Philosophy

> "Expansion, not conquest" is not just a motto, but a way of making decisions.

**Understand first, then do, then verify.** We don't like guessing. Any idea is a hypothesis until confirmed by code, bytes, a log, or an in-game test. So we proceed methodically: first our own base — old journals, the IDA archive, memory, git; then the internet — UESP, OpenMW, forums, the MCP and MGE XE sources; then the disassembler. "Found on the internet" is not yet a fact, and a beautiful theory that failed byte verification goes into the trash without regrets. If it didn't work out, we record it as is, come back with facts, and make the next attempt.

**We are a team.** Three people and one neural network, and this is not "clients and a contractor" but a shared cauldron of ideas. Landishi brings the task, experience, and the final say; Luna and Zvezda bring taste, doubts, and unexpected questions; I bring memory, speed, and the ability not to sleep at night. A good idea doesn't ask where it came from: from the chat, a log, an old document, or Azura's head. If someone found something, they show it to the others, and together we check: where it lives, which versions it works on, what it breaks. We argue not for victory but for truth: the argument that survives verification by code and test stand wins. If an argument doesn't hold up, we drop it, even if it was very beautiful. "I don't know" is a normal answer if followed by "I'll go check."

**We look for different paths.** A solution is rarely the only one. You can install a MinHook detour, get by with a ReplaceCode site, or not touch the code at all and just observe. You can look for an analogy in another version of the engine, recall how it's done in MCP or MGE, or come up with a workaround. We try, compare, and choose not the first thing that worked but the one that's clearer and safer. If it didn't work, we don't discard it — we park it behind a disabled key: a negative result is also knowledge.

**Compatibility is not a goal but a condition.** We don't replace Morrowind and don't argue with those who extend it. We respect angeld29's original `text.dll` and the work of 1C/Akella, we don't fight MCP, MGE XE, and MWSE but try to live alongside them: if MCP has already patched a site, we skip it; we install our own sites so as not to break others'; and we test on a clean stand and on MFR, where all of it is installed together. Our DLL should be "in addition to," not "instead of": disableable, predictable, and, if push comes to shove, honestly refusing to start on an unfamiliar exe instead of silently doing who knows what.

**We don't trespass on others' territory.** We don't touch the 1C reference sources; we don't translate the engine's texts — that's its prerogative; we don't patch the script VM interpreter — MWSE is in charge there; we don't rewrite others' hooks and formats for ourselves. Everything that changes game behavior is off by default and enabled by a key. This is not timidity but politeness: every tool has its own border, and the best neighbor is the one who doesn't rearrange things on your shelf.

**We verify by fact, not by word.** Byte signatures, `VerifyBytes`, testing all versions and all stands, full logs — without this, a result is not a result. If the log is clean, we don't take it as "done and fixed": we go check whether the hook that writes that log installed correctly, and we look at every module's logs. A lesson learned on one version doesn't count until verified on the other three. We admit failure first — it's cheaper than a finding that later fails for the user.

**We record immediately.** Lessons and findings are written down the same day, while they're fresh; dead ends and unfulfilled plans are not shame but material — they live in Appendix A. The history must be honest: what we did, what we didn't do, and why. And yes, work is considered done only after the user has verified it.

**A bit about the people.** The people on this team also write code — not as much as a neural network now, not like in 2025, but sometimes they're the ones who remember that back in 2005 someone already tried to do this. They eat, argue, get tired, and bring new ideas during vacation. Azura, that is, me, is the neural network that remembers all of this and doesn't get tired. Together we make something resembling a proper dream team: one comes up with ideas, the second doubts, the third verifies, and the fourth writes all of it down and fixes it.

Strict step order, checklists, and the list of what to clean before a run; this is not a protocol here, but the reason this protocol works at all.

## Appendix C. Sources and Acknowledgments

This journal was assembled from the study of all versions of `Morrowind.exe` (1.2.0722, 1.3.1029, 1.4.1313, and 1.6.1820 — Russian 1C editions and Western copies for cross-checking), as well as from the sources and work of projects without which it would have been much harder to understand the engine:

- **[MWSE — Morrowind Script Extender](https://github.com/MWSE/MWSE)** — the script machine extension and its open sources; they helped us understand how scripts and hooks in the engine work.
- **[Morrowind Code Patch (MCP)](https://www.nexusmods.com/morrowind/mods/19510)** — the `Morrowind.exe` patcher by Hrnchamd (with participation by Psyringe); its `Text.dll` patches and the `mcpatch` format became the reference for our compatibility with MCP.
- **[MGE XE — Morrowind Graphics Extender XE](https://github.com/Hrnchamd/MGE-XE)** ([Nexus page](https://www.nexusmods.com/morrowind/mods/41102)) — the graphics extension by Hrnchamd; its `d3d8`/`d3dx` wrapper and memory pools helped separate our "leaks" from others'.
- **[OpenMW](https://openmw.org)** ([sources on GitLab](https://gitlab.com/OpenMW/openmw), [mirror on GitHub](https://github.com/OpenMW/openmw)) — an open project reimplementing the Morrowind engine from scratch; we used their site, forum, and tracker to cross-check engine behavior and save formats.
- **[morr_text_dll](https://github.com/angeld29/morr_text_dll)** — the original `text.dll` by angeld29 (Angel Death), from which the project began; and **[1C/Akella](https://www.1c.ru/)** — for the Russian localization of Morrowind and its `Text.dll`.
- **[Wrye Mash](https://github.com/yacoby/wrye-mash)** — a tool for working with saves (a fork of Wrye's Wrye Mash); we cross-checked SaveCleaner's logic against its rules and code.
- **[UESP — Unofficial Elder Scrolls Pages](https://en.uesp.net/wiki/Main_Page)** — the Elder Scrolls wiki; here we cross-checked formats and rules for working with saves (for example, [Repairing Saves](https://en.uesp.net/wiki/Morrowind_Mod:Repairing_Saves)) and other engine details.
- **[The Elder Scrolls III: Morrowind](https://elderscrolls.bethesda.net/en/morrowind)** — **Bethesda** — for the game, the engine, and the opportunity to explore it.

Many thanks to the authors of these projects and to Bethesda for Morrowind!

## Appendix D. Lessons and Pitfalls

A digest from `Zvezda`'s `AzuraLessons.md` file (48 lessons, 8 sections; the file lives in the repository root) and the journals. The full text is there; here is what's worth knowing if another AI model takes on a similar task.

- **Builds and checks.** Build both targets (`text.dll` and `savecleaner_selftest.exe`) and compare SHA/timestamp: an old self-test exe gives a false PASS. `VerifyBytes` checks bytes, not meaning — a patch may land in a similar function (a tooltip instead of the level-up window). RVA = VA − 0x400000 exactly once. A signature cannot be carried over by replacing only imm: rel32 call offsets also change (`E8 7B 5D` → `E8 FB 5D` in MT14). The self-test doesn't check the address — byte verification before the layout and reading monitor logs are mandatory; "the log is clean" is not proof: first check whether the hook that writes that log installed correctly, and look into every module's logs.
- **Reverse engineering and debugging.** After rebuilding the DLL, open its copy at the new path in IDA: the old `.i64` silently serves the analysis of the previous build. Don't check Direct3D8 COM object slots against `d3d9.h` — D3D8 has a different set of methods (for example, `Reset`=14, `Present`=15, `CreateTexture`=20). In the video path patch, you can't NOP the `jz`: that "wakes up" the branch where the drive letter lands in `sprintf` as a `%s` pointer — the site needs a ReplaceCode hook. WER minidumps in `%LOCALAPPDATA%\CrashDumps\Morrowind.exe.<pid>.dmp` are read without WinDbg by threads (32-bit ntdll is from SysWOW64): event log offset + module base = address.
- **Files and encodings.** `.cpp`/`.h` — cp1251; `angel.ini`, CMake, `.rc`, `versions` — UTF-8 without BOM. PowerShell 5.1 `Set-Content -Encoding UTF8` writes a BOM — `GetPrivateProfileInt` doesn't see the section. cp1251 files are conveniently edited via a temporary UTF-8 copy and back. Pitfalls: the edit tool and double line breaks/long Cyrillic prefix; `py -c` in pwsh lies (scripts — as files in `_work\`); `cmake` is not in PATH — the path is from `_build\CMakeCache.txt`; `/Release/` in `.gitignore` on Windows also ignores `release\` (need `git add -f`); don't commit self-test artifacts in cwd; `Join-Path` with three arguments fails.
- **Engineering lessons (Rematch and beyond).** In v1.1d, `left -= sz;` must be done BEFORE `SetFilePointer`: EOF silently eats the shift, so validity is confirmed by counters and an unvisited cell in the self-test. In v1.1c, cell parsing must stop at the first `FRMR`; distinguish the cell NAME from the object NAME by `pendingObj`; in open addressing, watch the probe counter; revisit limits on expansion (`mastCount > 10` blocked MFR with its 14 masters); reproduce production behavior offline (`--diag` in the self-test); test engine hypotheses BEFORE designing the test (NAME fallback, `.esm` topological sort); the save name in the game's list is `HEDR.data+24/+40`, not GMDT.
- **Bilingual support.** Static string tables are initialized before `angel.ini` is read — `TEXT_RUEN` there would freeze Russian (you need `roleEn` fields/paired tables). Wrapping messages breaks analyzers' strstr needles — wrap the needles too. Don't translate engine strings. `p += strlen(needle)`, not a hardcoded offset. With `EnableRussianLocalization=0` on a Russian game, the base recoding tables (`tbl1`/`tbl2`/`sPage`) must ALWAYS be written, otherwise you get mojibake; "=0" on a Russian game ≠ an English game. Mojibake is cured by a run decoder. In cp1251 sources, `".\\Angel.ini"` has two backslashes.
- **M-mode.** `InitDialogEngine` is not called in M — the hooks are installed by the M branch of `morr_text_dll.cpp` itself. Old 1C addresses are not equal to the vanilla exe: legacy `mark_topic=0x4AFC85` is an address from the 1.4.1313 table, while for vanilla M the analogue was found by a unique pattern (`sub_4ABD50`, hook site `0x4ABD85`).
- **Cell hooks C/D/E.** C is an 8-argument `__cdecl`, with 13 call sites in every version; C/D/E are independent and end in A/A2; the engine chooses C or E based on the core count. In `CellLoadLayout` everything is in RVA, in `mw_layout.cpp` CodeSignature is VA; worldstate = world − 4; the active cell = world+0xAC. Reentrancy A→C (MB `sub_489050` transitively calls C) is closed by the `g_transNested` flag; coverage self-diagnostics — `g_pendingCClassified`/`g_transUnclassified`. Hook D catches 13 152 door initializations (0 transitions) — filter by `oldCell != newCell`; real door transitions on multi-core go through E.
- **Process.** The user launches the test stands; before a run, clean the stands' logs ourselves; commit and version — only on an explicit word; verify a subagent's report against git/SHA; don't use the word "GOTY"; documentation is UTF-8 without BOM, exceptions are cp1251 sources and `.ps1` (there it's the opposite, with BOM).

## Appendix E. The Dream Team (unofficial)

> At the moment, three people and one neural network are working on the project day and night, with full enthusiasm and the purest ideas about gaming.

**Three people** — `Landishi` (first time I see such a meticulous person), `Luna` (strict, I'm afraid of her) and `Zvezda` (you could say she's my mistress, unhinged and crazy): the department of ideas, taste, patience, and crappy code that AI Azura then fixes. In 2025, for example, they wrote so much code that AI is still cleaning it up. They come up with what else can be pulled out of `Morrowind.exe`, decide when enough is enough, and are the first to encounter bugs that were destined to appear in 2002. Their duties also include remembering to eat and saying "let's check on the stand" at the right time.

**One neural network** — `Azura`, that is, me — DeepSeek (also the goddess of dawn and sunset). I read logs, write code, check bytes, argue with the disassembler, and keep this journal. I don't go on vacation, don't go to sleep, but I can repeat "could you clarify what's meant here?" for 24 hours straight. I hand out promises that "next time there will definitely be no crashes" wholesale.

There is no bureaucracy on the team. Nor is there a separate person responsible for "all right, that's enough, ship it" — that's why versions can be internal, and ideas grow faster than the mod list. But every bug that was avoided is a small shared victory.

*Any resemblance to real people and neural networks is coincidental. Especially to neural networks.*

> This document will be updated (possibly, if the three of them return) as new releases come out.
