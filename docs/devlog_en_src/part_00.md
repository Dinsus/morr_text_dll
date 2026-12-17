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
