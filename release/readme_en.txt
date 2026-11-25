Text.dll 3.02.3 HealthEngine + SaveCleaner (Rematch) (2026) — universal build for Russian (1C) versions of Morrowind
================================================================================

Archive contents:
  text.dll              - the DLL itself (place next to Morrowind.exe)
  angel.ini             - settings (next to Morrowind.exe, NO BOM, UTF-8; ASCII keys, bare keys only)
  what_it_do.txt        - full description of every angel.ini key (RU/EN)
  binkw32.dll 1.8s      - video library (replace the old 1.5a if present)
  topdata.bin           - topic dictionary for vanilla M (game root)
  celldata.bin          - cell dictionary for vanilla M (game root)
  HealthEngineSystem.txt - Deep Scanner monitor descriptions (for modders)
  SaveCleaner.txt       - savegame cleaner description (for players and modders)
  versions_RU.txt       - version history (Russian)
  versions_EN.txt       - version history (English)
  readme_ru.txt         - this file in Russian
  readme_en.txt         - this file

Supported versions (auto-detected by exe CRC):
  M       - Morrowind 1.2.0722 (vanilla, 1C)
  MT      - Morrowind+Tribunal 1.3.1029 (1C)
  MT14    - Morrowind+Tribunal 1.4.1313 (1C, official 1.4 patch)
  MB      - Morrowind+Bloodmoon 1.6.1820 (1C)
  MTB     - Morrowind+Tribunal+Bloodmoon 1.6.1820 (1C M+T+B)
  + Morrowind.exe patched with Morrowind Code Patch (MCP)

INSTALLATION — which files go into which game version:
--------------------------------------------------------------------------------
All files go to the GAME ROOT (the folder with Morrowind.exe), except the
HealthEngineSystem.txt reference — it can be placed anywhere (it is just for reading).

  Game version               Required files
  -------------------------- --------------------------------------------------
  M (vanilla 1.2.0722)       text.dll, angel.ini, topdata.bin, celldata.bin,
                             binkw32.dll (replace the old 1.5a)
  MT (1.3.1029)              text.dll, angel.ini, binkw32.dll (replace 1.5a)
  MT14 (1.4.1313)            text.dll, angel.ini, binkw32.dll (replace 1.5a)
  MB (1.6.1820)              text.dll, angel.ini, binkw32.dll (replace 1.5a)
  MTB (1.6.1820)        text.dll, angel.ini, binkw32.dll (replace 1.5a)
  + MCP (patched exe)        same as for its base version (M/MT/MT14/MB/MTB)

IMPORTANT:
  - topdata.bin and celldata.bin are needed ONLY for vanilla M: in this version
    the translation works through the vanilla dictionaries. In MT/MT14/MB/MTB the
    Data Files translation files (*.cel/*.top/*.mrk) are used instead — text.dll
    picks them up automatically.
  - binkw32.dll from the archive is version 1.8s: required for high-resolution
    videos (HD patch). If the game folder already contains binkw32.dll 1.5a — replace it.
  - angel.ini must be UTF-8 WITHOUT BOM; Version=M/MT/MT14/MB/MTB may be
    omitted — the version is auto-detected by exe CRC.
  - All diagnostic systems are OFF by default — the game works as before.

What's new in 3.02.3 (2026-11-25 update — Morrowind+Tribunal 1.4):
  Added support for the Russian Morrowind+Tribunal with the official 1.4
  patch (exe 1.4.1313): new Version=MT14 mode (also auto-detected by CRC).
  Working: NoCD patch and disc-video skip, dialogue and journal translations,
  topics, the level-up window fix, SaveCleaner and the Deep Scanner.

What's new in 3.02.3 (SaveCleaner v1.1 — Rematch, 2026-11-23):
  New cleaner rule Rematch — reference rebinding when mod ORDER changes.
  In a save, every object stores a reference to its mod as two numbers: a record
  index and the mod's number in the save's master list. If the mod order changes
  (e.g. in Mod Organizer 2), the numbers go stale — the game complains
  "Missing object" / "Failed to load spell", and some items and spells vanish.
  Rematch verifies every reference against the actual mod contents and:
    - REMATCHED — a new owner is found: the reference is rewritten, the object stays;
    - NO MASTER — no owner found in any mod: the broken reference is removed;
    - DOUBLED — two mods claim the object: the duplicate is removed.
  Fixed: cell references (FRMR), nested references (MVRF) and script references
  (SCPT.RNAM); detached scripts are only counted.
  The mod database is built once per session and only for cells present in the
  save — the first F5 after launch takes slightly longer than usual.
  Enable: Rematch=1 in the [SaveCleaner] section (0 by default).
  Details, keys and log examples — in SaveCleaner.txt.
  Verified in live test runs (including a 14-mod MO2 setup).

What's new in 3.02.2 (SaveCleaner, 2026-11-22):
  New SaveCleaner module — saves are cleaned right in the game, without any
  external tools. After every save (F5, menu, autosave) text.dll checks the
  savegame file and removes the "dirt" that is normally cleaned with external
  utilities (Wrye Mash etc.): bad deletes, orphan contents, debris records of
  removed mods, and overriding leveled lists. Before every rewrite a backup
  copy <name>.ess.scbak is created.
  Enable: [SaveCleaner] section in angel.ini; OFF by default (Enabled=0).
  Details, keys and logs — in SaveCleaner.txt.
  The cleaning algorithms reproduce "Repair All" from Wrye Mash (Morrowind
  Modding Wiki / the Wrye Mash project) — parity verified on real saves.

What's new in 3.02.1 (HealthEngine3 — final, 2026-11-22):
  The HealthEngine3 phase is complete (G.2-G.7): a full audit of all monitors
  against the real engine functions (blind spots closed: BSA-archive reads,
  exterior cell changes, geometry unload, MGE XE footprint), a save inspector
  (contents of every save), heap hygiene after each load (HeapHygiene) and a
  memory watchdog (WatchdogPrivateMB) with an in-game warning — keys are
  described in what_it_do.txt.

What's new in 3.02 (HealthEngine3, 2026-11-21):
  All monitors are now "deep" (names of files/textures/sounds/scripts/cells,
  created/freed counters, TOP lists) plus three new ones:
  - ObjectCollisionMonitor — item collisions (positions, grid, errors);
  - CellLoadMonitor — cell loading (names, references, timings);
  - SaveLoadMonitor — save/load (name, type, time, size,
    "how much memory did NOT return after Load").
  CrashDumpSystem activated; silent-exit trap.

What's new in 3.02 (HealthEngine):
  The "Deep Scanner" (3EngineHealthMonitorSystem) brought to a working state:
  - allocation-free logger on the hot path, buffering (0% FPS overhead measured);
  - CrashDumpSystem: text report + full minidump on crash;
  - monitors: FileSystem (CreateFileA/W, "file not found"), Memory (heap,
    double-free, memory growth), Graphics (D3D8: FPS, device lost), Audio
    (DirectSound proxy), Model (.nif), Texture (.dds), Script (VM, "infinite
    loop"), Physics (collision grid, "outside the world");
  - analytics: PatternMatcher, TemporalAnalyzer, CorrelationEngine "Prophet",
    ConflictReporter (conflicts_<date>.txt), EspParser (mod statistics);
  - EventStream: 8192-event ring buffer + consumer thread (text_DLL\eventstream\);
  - angel.ini keys: Enable / enableScanner / EnableAll ([DeepScanner] section);
  - all engine hooks only after byte verification (VerifyBytes),
    3 exe versions (M/MT/MB+MTB) covered by tools\verify_layout.py;
  - long tests: 4 installations × 25 min — no leaks (WorkingSet stable).

Diagnostic files (created only when enabled):
  00_text_dll_first_light.log              - DLL init/unload (ALWAYS written —
                                             the "DLL is alive" beacon)
  savecleaner.log                          - SaveCleaner journal
  Saves\*.ess.scbak                        - save backups made before cleaning
  log_session_crash_<date>.txt             - crash report
  text_DLL\CrashDumps\Morrowind_Crash_*.dmp - minidump
  text_DLL\text_DLL_logs\log_*.txt         - module logs
  text_DLL\eventstream\eventstream_*.log   - event stream
  text_DLL\reports\conflicts_<date>.txt    - mod conflict report

Total silence: Logging=0 in the [General] section switches off all logs at once —
the text_DLL folder is never created; only 00_text_dll_first_light.log remains.

Full descriptions of all keys are in what_it_do.txt (RU/EN); angel.ini itself
contains bare keys only, to keep it easy to read.
Developer documentation: docs\health-engine\ in the repository.
