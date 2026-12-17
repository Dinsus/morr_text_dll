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
