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
