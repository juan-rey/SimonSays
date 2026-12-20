# SimonSays — Import / Export (Bundles) — Specification

| | |
|---|---|
| **Spec ID** | PORT-SPEC |
| **Status** | Active — reverse-engineered from shipping source (2026-07-10); PNG/JPG icons bundled since 2026-07-11; board resource subfolder since 2026-07-12; companion reference guide + PORT-N04 added 2026-07-12; default resource folder added 2026-07-28; board subfolders nested + boards/debug folders (PORT-F40) added 2026-07-29; PORT-F40 amended for the quick access board button 2026-09-20; board-language check (PORT-F14) added 2026-09-28; shipped-board sync (PORT-F41) added 2026-10-06; import by drag-and-drop (PORT-F15) added 2026-10-10; opened files confirmed too (PORT-F13/F15) 2026-10-10; only a board style with visual properties makes a whole board (PORT-F11, board-style.spec.md STY-F60) 2026-10-16; shipped resource folder `<exe dir>\resources` in the lookup chain (PORT-F31/F32) 2026-10-21; the right-click "Export category…" asks the same question about the category clicked (§11) 2026-11-01 |
| **Version** | 1.12 (2026-11-01) |
| **REQ prefix** | `PORT-F##` (functional), `PORT-N##` (non-functional) |
| **Applies to** | SimonSays – Simply Speak (Win32 C++ desktop AAC app) |
| **Source of truth (code)** | [`src/utils.cpp`](../../src/utils.cpp) (`.ssc`/`.ssz`), [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp) (flows), [`src/main.cpp`](../../src/main.cpp) (file association), `SSZ_*` in [`include/stdafx.h`](../../include/stdafx.h) |
| **Master spec** | [`docs/spec.md`](../spec.md) |

---

## Contents
- [0. How to use this spec](#0-how-to-use-this-spec)
- [1. Overview](#1-overview)
- [2. Background & context](#2-background--context)
- [3. Goals & non-goals](#3-goals--non-goals)
- [4. Glossary](#4-glossary)
- [5. Personas & scenarios](#5-personas--scenarios)
- [6. Requirements (EARS)](#6-requirements-ears)
- [7. Architecture & components](#7-architecture--components)
- [8. Detailed design](#8-detailed-design)
- [9. Data model & persistence](#9-data-model--persistence)
- [10. Key interfaces](#10-key-interfaces)
- [11. UI specification](#11-ui-specification)
- [12. Configuration & tuning constants](#12-configuration--tuning-constants-single-source-of-each)
- [13. Diagnostics](#13-diagnostics)
- [14. Edge cases & error handling](#14-edge-cases--error-handling)
- [15. Acceptance criteria](#15-acceptance-criteria-testable)
- [16. Implementation status matrix](#16-implementation-status-matrix)
- [17. Known limitations](#17-known-limitations)
- [18. Future work](#18-future-work)
- [19. Open questions](#19-open-questions)
- [20. Build & run](#20-build--run)

---

## 0. How to use this spec

See [`AGENTS.md`](../../AGENTS.md) and [`docs/spec.md`](../spec.md) §2 for shared
conventions. This file is the source of truth for **importing and exporting
categories/phrases**, the `.ssc` (plain) and `.ssz` (bundle) file formats, and
the file-association import path. Reference format: [`docs/specs/dwell.spec.md`](dwell.spec.md).

This spec was written **from the existing code**. Correct a fact here that no
longer matches [`src/utils.cpp`](../../src/utils.cpp); where a
requirement and the code differ, follow [`AGENTS.md`](../../AGENTS.md) §4.

> **Companion reference guide (must stay in sync).** An integrator-facing
> reference for the on-disk formats lives at
> [`docs/guides/ssc-ssz-format-reference.md`](../guides/ssc-ssz-format-reference.md).
> It documents the `.ssc` byte layout, line/marker grammar, `.ssz` Zip layout,
> reconciliation, and the security limits in practical form. Per **PORT-N04** it
> is **mandatory** to update that guide in the *same change* as any change to
> the `.ssc`/`.ssz` format, bundling rules, or reconciliation. The spec and code
> remain authoritative; the guide is a derived convenience.

> Scope reminder: the export/import flows (F9/F10 and file association), the
> `.ssc`/`.ssz` on-disk formats, overwrite/adoption prompts, all-vs-selected
> export, asset bundling, and per-language result messages. The category/phrase
> **model** and the `##`/`::` marker grammar are in
> [`categories-phrases.spec.md`](categories-phrases.spec.md); registry **storage**
> is in [`persistence.spec.md`](persistence.spec.md); audio/icon **lookup &
> playback** are in [`sound.spec.md`](sound.spec.md); the `$$board` / `$$` style
> tokens, the export **scope** rule, and the board-style import prompt are in
> [`board-style.spec.md`](board-style.spec.md).

---

## 1. Overview

Users can **export** their categories & phrases to a file and **import** them
back — to move a board between machines or share one. Two formats:

- **`.ssc`** — a plain UTF-8 text file: a header line plus one line per category.
- **`.ssz`** — a Zip **bundle** (via miniz) wrapping a `categories.ssc` plus the
  referenced icon/audio resource files, so a styled board with its assets travels
  as a single file.

Export offers all categories or just the selected one and auto-picks the format
(`.ssz` when there are resources to carry, else `.ssc`). Import accepts either
format — from the F9 picker or by opening a `.ssc`/`.ssz` file (file
association) — prompting before overwriting an existing category.

## 2. Background & context

- The formats reuse the same category/phrase serialization as the registry
  (shared helpers in [`utils.cpp`](../../src/utils.cpp)), so the marker grammar
  (`##`, `::`, `|`, `$$`) is single-sourced.
- Bundling exists so icons (`.ico`/`.png`/`.jpg`) and audio (`.wav`/`.mp3`)
  don't have to be copied manually; on import they are extracted into the user's
  app-data folder where the app looks them up (see [`sound.spec.md`](sound.spec.md)).
- `.ssz` import is hardened against malformed/hostile archives (zip-bomb limits,
  entry-name validation, two-phase commit) because a bundle may come from an
  untrusted sender.

## 3. Goals & non-goals

**Goals**
- Round-trip categories/phrases (and their style) losslessly through `.ssc`/`.ssz`.
- Carry referenced icon/audio assets in `.ssz` so a board is self-contained.
- Safe import of untrusted bundles (size/ratio limits, atomic asset install).
- Localized, non-destructive UX (overwrite prompt; benign on error).

**Non-goals**
- The category/phrase **model** and marker grammar (→
  [`categories-phrases.spec.md`](categories-phrases.spec.md)).
- Registry **storage** of imported data (→ [`persistence.spec.md`](persistence.spec.md)).
- Asset **lookup/playback** (→ [`sound.spec.md`](sound.spec.md)).
- Board-style token semantics, export scope, and the replace prompt (→
  [`board-style.spec.md`](board-style.spec.md)).

## 4. Glossary

| Term | Meaning |
|---|---|
| **`.ssc`** | "SimonSays Categories" — a plain UTF-8 text export (header + category lines). |
| **`.ssz`** | A Zip bundle: one `categories.ssc` at the root + `resources/<file>` assets. |
| **Bundle** | The `.ssz` archive and its contents. |
| **Export scope** | All categories vs the single selected category. |
| **Resource** | A bundled asset — only the supported icon formats (`.ico`/`.png`/`.jpg`/`.jpeg`) plus `.wav`, `.mp3` are carried. |
| **Reconciliation** | On import, deciding per asset reference: keep (bundled), keep (resolvable locally), or strip (dangling). |
| **Default resource folder** | `%LocalAppData%\SimonSays\resources` — the shared install target for boards with no per-board resource subfolder (STY-F58); the app-data root remains a permanent read fallback (see [`sound.spec.md`](sound.spec.md) SND-F10). |

## 5. Personas & scenarios

- **Therapist shares a styled board:** exports all → a `.ssz` with the six 
  Fitzgerald Key categories, their colors, and any icons/sounds; the user imports 
  it and gets the whole board.
- **Move to a new PC:** export all → `.ssc`/`.ssz`, copy the file, import on the
  new machine.
- **Open a received file:** double-click a `.ssc`/`.ssz` → it imports into the
  running SimonSays (or a fresh instance).
- **Merge one category:** export the selected category only; on import, if it
  already exists, choose whether to overwrite.

## 6. Requirements (EARS)

Status tags per [`docs/spec.md`](../spec.md) §2.3. All requirements below are
implemented in the current source and tagged **[Done]** accordingly.

### 6.1 Export

- **PORT-F01 [Done]** WHEN `F10` is pressed THE SYSTEM SHALL offer to export **all**
  categories or only the **selected** one (a Yes/No prompt when a category is
  selected; all otherwise).
- **PORT-F02 [Done]** THE SYSTEM SHALL auto-pick the format — `.ssz` WHEN any
  exported category/phrase references an icon/audio file that exists on disk,
  otherwise `.ssc` — while honoring an extension the user types explicitly in the
  save dialog.
- **PORT-F03 [Done]** WHEN exporting **all** THE SYSTEM SHALL include the board
  style (`$$board`); WHEN exporting a **selected** category it SHALL include only
  that category's own style and not `$$board` (owned by
  [`board-style.spec.md`](board-style.spec.md) STY-F52).
- **PORT-F04 [Done]** THE SYSTEM SHALL suggest a filename from the date + user
  (or category) name + native language name, with `&` and spaces sanitized, and
  report success/failure in a localized message.

### 6.2 Import

- **PORT-F10 [Done]** WHEN `F9` is pressed THE SYSTEM SHALL prompt for a file and
  accept `.ssc` or `.ssz`, choosing the reader by sniffing the Zip local-header
  magic (`PK\x03\x04`) or the `.ssz` extension, else the plain `.ssc` reader.
- **PORT-F11 [Done]** WHEN an imported file carries **more than one category or a
  board style** (a whole board) THE SYSTEM SHALL first export the current
  language's board to `%LocalAppData%\SimonSays\boards\backup.ssz`
  (`DEFAULT_BACKUP_FILE`; skipped when the file being imported *is* that
  backup, so restoring it never overwrites it) and then **replace all existing
  categories** with the imported ones, without per-category prompts. OTHERWISE
  (a single category and no board style), FOR the category whose name already
  exists THE SYSTEM SHALL prompt (localized Yes/No) before overwriting. In both
  cases it SHALL count imported categories and, on success, save to the
  registry (→ [`persistence.spec.md`](persistence.spec.md)) and show a localized
  success message; on parse failure it SHALL show a localized failure message.
  *(Amended 2026-09-15 to match `CategoryWindow::ImportCategories`: the spec
  previously described only the per-category overwrite prompt; the whole-board
  replace and the automatic `backup.ssz` were already implemented.)*
  *(Amended 2026-10-16: "a board style" here means one that sets at least one
  **visual** property ([`board-style.spec.md`](board-style.spec.md) STY-F60).
  A single category whose `$$board` carries only metadata — `language`,
  `title`, `credits`, `resource-folder` — is **added** like any single
  category, still language-checked (PORT-F14) and still crediting its title in
  the success message (STY-F57); this is what lets a ready-made category ship
  with a `language`.)*
  *(Amended 2026-10-16: restoring the backup — importing the file at
  `boards\backup.ssz`, compared case-insensitively — always counts as a whole
  board, even for a single category, and replaces the board style with the
  backup's without the STY-F53 question, clearing it when the backup has none,
  so a restore returns exactly the previous board. The backup is not
  re-exported while it is being restored.)*
- **PORT-F12 [Done]** IF the imported file carries a board style THEN THE SYSTEM
  SHALL apply/prompt per [`board-style.spec.md`](board-style.spec.md) STY-F53,
  after the language check of PORT-F14.
- **PORT-F13 [Done]** WHEN a `.ssc`/`.ssz` path is passed on the command line THE
  SYSTEM SHALL import it — forwarding the path to an already-running instance via
  `WM_COPYDATA` (`SIMONSAYS_COPYDATA_IMPORT_SSC`) and exiting, or importing it in
  the newly started instance after the window is up. Both cases arrive at the
  same `WM_COPYDATA` handler, which SHALL hand the path to
  `CategoryWindow::ProcessSSFile`, so the import is confirmed first (PORT-F15).
  *(Amended 2026-10-10: the handler called `ImportCategories` directly.)*
- **PORT-F14 [Done]** IF an imported file's board style carries a `language`
  ([`board-style.spec.md`](board-style.spec.md) STY-F21) that, matched
  case-insensitively against the English or native names in
  `SUPPORTED_LANGUAGES` (`GetCanonicalLanguageName`), is not the current
  language THEN THE SYSTEM SHALL import nothing — no categories, no board
  style, no bundled resources (the pending `.ssz` temp folder is discarded) and
  no `backup.ssz` — and SHALL show a localized warning: *Language Not
  Supported* (`IMPORT_LANGUAGE_UNSUPPORTED_*`) naming the value as written
  WHEN it matches no supported language, otherwise *Language Mismatch*
  (`IMPORT_LANGUAGE_MISMATCH_*`) naming the file's language (native name, plus
  the English name in parentheses unless it is English) and pointing to
  Settings (`F2`). A quiet import SHALL abort without a message, logging via
  `OutputDebugString`. A file with no board style, or a board style with no
  `language`, is imported as before. *(Added 2026-09-28.)*
- **PORT-F15 [Done]** WHEN a board file arrives from outside the app — a
  `.ssc`/`.ssz` (or any file that sniffs as a Zip, as PORT-F10 decides) dropped
  on the Categories window
  ([`categories-phrases.spec.md`](categories-phrases.spec.md) CAT-F54), or a
  `.ssc`/`.ssz` opened from Explorer / the command line (PORT-F13) — THE
  SYSTEM SHALL first bring the window forward and ask a localized Yes/No that
  names the file and warns that a whole board replaces the current categories
  and phrases, with a copy saved first as `backup.ssz`
  (`IMPORT_DROP_CONFIRM_*`, No as the default button, minimize-on-focus-loss
  suspended while it is open). On Yes it SHALL call `ImportCategories( path )`
  — the unchanged `F9` path (PORT-F10–F14: language check, board-style
  question, per-category overwrite questions, `backup.ssz`, success/failure
  messages); on No nothing happens. One question per board file, in drop
  order. The question and the call live in one public method,
  `CategoryWindow::ProcessSSFile( path )`, used by both entry points. `F9` and
  the boards button pick the file in a dialog and call `ImportCategories`
  directly, unconfirmed. *(Amended 2026-10-10: opened files are confirmed
  too.)*

  > *Why ask on drop (2026-10-10).* `F9` and the boards button go through a
  > file dialog, and double-click opening names a file deliberately; a drop is
  > the one path that can happen by accident — releasing a drag over the wrong
  > window — and an import can replace the whole board. The question is asked
  > in the drop handler, before anything is read, so `ImportCategories` stays
  > the single, unchanged import path. *(A first version asked only before a
  > whole-board replace, from inside `ImportCategories`; replaced the same day
  > so every dropped board is confirmed and the import code is untouched.)*

### 6.3 `.ssc` format

- **PORT-F20 [Done]** THE `.ssc` file SHALL be UTF-8 with a BOM, a first line
  `SIMONSAYS_CATEGORIES_V1`, then one line per category
  `<icon>##<name>=<style-token?|phrase|phrase…>` plus an optional `$$board=…`
  line; parsing SHALL skip blank lines and lines without `=`, and reject a file
  whose header does not match.

### 6.4 `.ssz` bundle

- **PORT-F30 [Done]** THE `.ssz` SHALL be a Zip archive containing exactly one
  `categories.ssc` at the root and referenced resources under `resources/`; only
  the supported icon formats (`.ico`/`.png`/`.jpg`/`.jpeg`, shared predicate
  `HasSupportedIconExt`) plus `.wav` and `.mp3` SHALL be bundled. *(Amended
  2026-07-11: icon formats broadened from `.ico`-only in step with
  [`categories-phrases.spec.md`](categories-phrases.spec.md) CAT-F31; rendering
  of imported images is hardened per [`ssbutton.spec.md`](ssbutton.spec.md)
  BTN-F13/F14 — decode cap + no-crash on corrupt files.)*
- **PORT-F31 [Done]** ON export THE SYSTEM SHALL collect existing referenced
  resources — searching the active board's resource subfolder first (when one
  is defined; [`board-style.spec.md`](board-style.spec.md) STY-F58), then the
  default resource folder, then the app-data root (permanent legacy fallback);
  optionally the working folder, the shipped resource folder
  `<exe dir>\resources` and the exe folder — and rewrite each icon/audio
  reference to its bare basename so it resolves after import. *(Amended
  2026-07-28: default resource folder inserted — see PORT-F33. Amended
  2026-10-21: shipped resource folder inserted before the exe folder, see
  [`sound.spec.md`](sound.spec.md) SND-F10.)*
- **PORT-F32 [Done]** ON import THE SYSTEM SHALL reconcile each asset reference:
  **bundled** → keep (extracted basename); **not bundled but resolvable locally**
  (board subfolder → default resource folder → app-data root → working →
  shipped resource folder `<exe dir>\resources` → exe) → keep; **neither** →
  strip the reference. *(Amended 2026-10-21: shipped resource folder added.)*
- **PORT-F33 [Done]** THE SYSTEM SHALL install bundled resources with a
  **two-phase commit** — extract to a unique temp directory, then copy into the
  target folder only after every entry has been written successfully. THE
  target SHALL be chosen **after** the board-style adoption decision
  (STY-F53): the subfolder of the board style active after that decision, else
  the **default resource folder** `%LocalAppData%\SimonSays\resources`
  (`GetDefaultResourceFolder`) — pending-handoff API: `PendingSszResources` +
  `CommitPendingSszResources`. WHEN the adopted style changes the sanitized
  title, the previous subfolder is merged into the new one per
  [`board-style.spec.md`](board-style.spec.md) STY-F59 (bundled files win —
  the merge never overwrites what the commit just installed). *(Amended
  2026-07-28: the no-subfolder target changed from the app-data root to the
  default resource folder; the root remains a permanent read fallback per
  SND-F10/PORT-F31/F32 so pre-upgrade installs keep working. Amended
  2026-07-29: board resource subfolders now nest **under** the default
  resource folder — `resources\<sanitized name>` — rather than sitting beside
  it as a root sibling (see [`board-style.spec.md`](board-style.spec.md)
  STY-F58); `MergeMoveFolder` and the two-phase commit are unaffected since
  both already treat the target as an opaque path. At startup,
  `EnsureAppDataFoldersExist` best-effort creates the app-data root and its
  known subfolders — default resource folder, debug, boards (§6.6) — so they
  all exist from first launch.)*
- **PORT-F34 [Done]** THE `.ssz` reader SHALL enforce zip-bomb limits (≤
  `SSZ_MAX_ENTRIES` entries, ≤ `SSZ_MAX_ENTRY_UNCOMPRESSED` per entry, ≤
  `SSZ_MAX_TOTAL_UNCOMPRESSED` total, ≤ `SSZ_MAX_COMPRESSION_RATIO` per-entry
  ratio) and reject unexpected/duplicate entries, returning a diagnostic
  `errorDetail`.

### 6.5 Non-functional

- **PORT-N01 [Done]** Zip handling SHALL use the bundled single-file **miniz**
  (`src/miniz.c`); no external tools or admin rights are required.
- **PORT-N02 [Done]** All user-facing prompts/messages SHALL be localized.
- **PORT-N03 [Done]** Import failures SHALL be non-destructive and surface a
  detail string via `OutputDebugString` (`[SSZ import] …`).
- **PORT-N04 [Done]** WHEN the `.ssc`/`.ssz` format, bundling rules, or resource
  reconciliation change THE format reference guide
  [`docs/guides/ssc-ssz-format-reference.md`](../guides/ssc-ssz-format-reference.md)
  SHALL be updated in the **same change** (AGENTS.md rule 2), AND the vendored
  copies in the downstream consumers listed in the guide's header (e.g. the
  `simonsays-web` repository) SHALL be refreshed or the change flagged to them.
  The guide is integrator-facing and licensed CC BY 4.0 so consumers may carry
  it; this spec and the code remain authoritative on conflict.

### 6.6 App-data folders

- **PORT-F40 [Done]** THE SYSTEM SHALL maintain a **boards folder**
  `%LocalAppData%\SimonSays\boards` as the suggested home for saved board
  files, created by `EnsureAppDataFoldersExist` at startup alongside the
  default resource folder (PORT-F33) and the diagnostic **debug folder**
  `%LocalAppData%\SimonSays\debug` (owned by
  [`dwell.spec.md`](dwell.spec.md) REQ-F80). THE export dialog
  (`PromptExportCategoriesFilePath`) SHALL default its initial directory to
  the boards folder (Windows' own last-used-folder memory takes over on
  subsequent saves once one exists). THE import dialog
  (`PromptImportCategoriesFilePath`) SHALL NOT default there **when reached by
  `F9` or the file association**, since files imported that way typically
  originate elsewhere (email, downloads, a shared file); WHEN reached from the
  main window's 📂 quick access button (→ [`settings.spec.md`](settings.spec.md)
  SET-F50) THE SYSTEM SHALL pass the boards folder as the initial directory,
  because that button exists precisely to reach saved and downloaded boards in
  one click. Beyond folder existence, these two dialog defaults and the
  shipped-board sync of PORT-F41, THE SYSTEM DOES NOT browse, list, or
  otherwise manage files inside the boards folder in this version.
  *(Amended 2026-10-06 for PORT-F41.)*

  > *Resolution (2026-09-20, [`AGENTS.md`](../../AGENTS.md) §4):* the quick access
  > button shipped passing `GetBoardsFolder()` into `ImportCategories`, which the
  > previous unqualified "SHALL NOT default there" forbade. The code is
  > authoritative for what the app does; the requirement is narrowed to the entry
  > point it was actually written about (`F9` / file association) rather than the
  > button being changed.
- **PORT-F41 [Done]** WHEN the main window is created, or the language is
  changed in Settings, THE SYSTEM SHALL look in the current language's
  **shipped language folder** `<exe dir>\boards\<native language name>\`
  (`BOARDS_FOLDER_NAME` + `GetShippedLanguageFolderName`: the native name with
  `\ / : * ? " < > |` and control characters removed) for its default board,
  named
  `SimonSays_<DEFAULT_PHRASES_BOARD_NAME_ID>_(<native name>).ssc` — spaces as
  `_`, `\ / : * ? " < > |` and control characters removed, **no version**
  (`GetDefaultBoardFileName`; the same rule as `ConvertTo-BoardFileName` in
  `scripts/export_default_boards.ps1`, which reads the wording from the same
  string id). IF that file is missing from the user's boards folder (PORT-F40)
  or its bytes differ from the shipped copy THEN THE SYSTEM SHALL copy every
  `.ssc`/`.ssz` of that language folder **and** every `.ssc`/`.ssz` directly in
  `<exe dir>\boards` (the language-neutral boards) into the user's boards
  folder, **overwriting** files of the same name. The user's boards folder stays
  **flat** — no language subfolders there; files left by earlier versions are
  never deleted. A new release is picked up because
  the board's `title` carries the version, so its bytes differ while its name
  stays the same. WHEN no board of that name is shipped, or the boards are
  already up to date, THE SYSTEM SHALL copy nothing; there is no fallback
  search by content, so a renamed shipped board is not found. A failed copy
  SHALL be logged via `OutputDebugString` and SHALL NOT block startup.
  Implemented by `SyncShippedBoards` (`src/utils.cpp`), called at the end of
  `MainWindow::Create` and after a language change is applied in
  `MainWindow::ShowSettingsDialog`. *(Added 2026-10-06; amended the same day:
  name-based lookup, versionless file names. Amended 2026-10-16: shipped boards
  in per-language subfolders, copied flat; also runs on a language change.)*

  > *Shipped extra boards (2026-10-16).* Besides the default phrase boards, the
  > shipped boards folder holds ready-made **single categories** generated by
  > `scripts/build_extra_boards.ps1` from `scripts/extra_boards/*.json`: Yes / No
  > and Pain & body (18 languages each), Spelling (17 — not Chinese), and three
  > language-neutral files — the NATO alphabet (`.ssc`), Alert tones and Morse
  > code (`.ssz`, with sounds synthesized by the script and encoded to MP3 —
  > 44.1 kHz mono, 64 kbps — by Windows' Media Foundation encoder). NATO keys
  > show the letter as the icon and speak its word (`A##Alfa`). Each holds one category
  > and a metadata-only `$$board` (`language` for the per-language ones, a
  > `title`, `credits:SimonSays (CC0)`), so importing it **adds** the category
  > (PORT-F11, [`board-style.spec.md`](board-style.spec.md) STY-F60) and the
  > per-language ones are still refused in another language (PORT-F14). The
  > per-language files sit in their language folder and are named like the
  > default boards, from the localized title and native language name
  > (`Español\SimonSays_Dolor_y_cuerpo_(Español).ssc`); the neutral files stay
  > directly in `boards\` with English names. Morse and Spelling keys use the
  > letter itself as the icon, in the default left position (Morse: the letter
  > beside its code; Spelling: the letter beside its letter). They
  > travel with PORT-F41's copy; none of them is a language's default board, so
  > they never trigger it. Content is CC0 (`boards/README.md`). The installer
  > packages every language folder, non-Latin names included (MSI build
  > confirmed by the developer 2026-10-17).
  >
  > *Fitzgerald Key example (2026-10-16).* The hand-made Spanish whole board
  > `Español\Ejemplo_de_tablero_Fitzgerald_Key_(Español).ssz` (6 Fitzgerald
  > Key categories, 41 ARASAAC pictograms) is translated by the same script
  > (`translatedBundle` kind, `scripts/extra_boards/fitzgerald_key.json`) into
  > English, Catalan, Valencian, Basque, Galician, French, German, Italian,
  > Portuguese, Brazilian Portuguese and Russian: style, colors and pictures
  > copied byte for byte; texts, title/caption, credits and `language`
  > replaced; the stray `future-prop` dropped; the source never modified. It
  > stays a whole board (visual style), so importing replaces the current
  > board after `backup.ssz`. License: **CC BY-NC-SA** (ARASAAC pictograms),
  > not CC0 — attribution in each board's credits, no commercial use.

## 7. Architecture & components

### 7.1 Files

| File | Responsibility |
|---|---|
| [`src/utils.cpp`](../../src/utils.cpp) | `.ssc` serialize/parse; `.ssz` export/import; resource collection/reconciliation; file-picker prompts; `IsZipArchive`. |
| [`include/utils.h`](../../include/utils.h) | Import/export API declarations. |
| [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp) | `ImportCategories` / `ExportCategories` flows (prompts, format auto-pick, board-style scope). |
| [`src/main.cpp`](../../src/main.cpp) | Command-line `.ssc`/`.ssz` handling; `WM_COPYDATA` forwarding to a running instance. |
| [`src/miniz.c`](../../src/miniz.c) / [`include/miniz.h`](../../include/miniz.h) | Zip reader/writer. |
| [`include/stdafx.h`](../../include/stdafx.h) | `SSZ_*` constants; `SIMONSAYS_COPYDATA_IMPORT_SSC`. |

### 7.2 Layering

`utils` owns the formats and depends on `miniz` + the shared serialization;
`CategoryWindow` drives the UX and delegates storage to `RegistryManager`;
`main.cpp` bridges the shell/command line to the running window. Imported data
lands in the registry-backed model (→ [`persistence.spec.md`](persistence.spec.md)).

## 8. Detailed design

### 8.1 `.ssc` byte layout

```
EF BB BF                      (UTF-8 BOM)
SIMONSAYS_CATEGORIES_V1\n
$$board=$$<style>\n           (optional; board style)
<icon>##<name>=<$$style?|phrase|phrase…>\n
…
```

Written by `SerializeCategoriesToUtf8`, read by `ParseCategoriesFromUtf8`
(splits each line at the first `=`; reserved `$$…` names are handled per
[`board-style.spec.md`](board-style.spec.md)). Marker grammar is owned by
[`categories-phrases.spec.md`](categories-phrases.spec.md) §8.

### 8.2 `.ssz` layout

```
categories.ssc               (root; the .ssc byte stream above)
resources/<basename>         (each bundled .ico/.png/.jpg/.wav/.mp3)
```

Export: `CollectResources` finds existing referenced assets, refs are rewritten
to basenames, the `.ssc` is generated, then entries are added and the heap
archive is written to disk (removed on write failure). Import:
`ImportCategoriesFromSsz` reads the whole archive (bounded), validates entries,
extracts and parses `categories.ssc`, reconciles asset refs (§6.4), and installs
resources via two-phase commit.

### 8.3 File-association / single-instance

`main.cpp` parses the command line (`CommandLineToArgvW`); on a `.ssc`/`.ssz`
argument it finds an existing window (`FindWindow(CLASS_NAME)`) and sends the
path via `WM_COPYDATA` with `dwData == SIMONSAYS_COPYDATA_IMPORT_SSC` (then
exits), or lets the newly started instance import it once its window exists. The
`WM_COPYDATA` handler calls `CategoryWindow::ImportCategories(filePath)`.

## 9. Data model & persistence

Import/export operates on `std::vector<Category>` (+ a board-style string) and,
on successful import, persists via `RegistryManager::SaveCategoriesToRegistry`
(→ [`persistence.spec.md`](persistence.spec.md)). The formats mirror the registry
serialization; this spec owns the **file** carriers only.

## 10. Key interfaces

```cpp
// utils.h
bool ExportCategoriesToFile( const std::vector<Category> &, const std::wstring & filePath,
                             const std::wstring & boardStyle = L"" );
bool ImportCategoriesFromFile( const std::wstring & filePath, std::vector<Category> & out,
                               std::wstring * outBoardStyle = nullptr );
bool ExportCategoriesToSsz( const std::vector<Category> &, const std::wstring & filePath,
                            const std::wstring & resourceFolder, bool appDataOnly = true,
                            const std::wstring & boardStyle = L"",
                            const std::wstring & boardResourceFolder = L"" );
struct PendingSszResources { std::wstring tempDir; std::vector<std::wstring> leafNames; };
// outPending: hand extracted resources back for a caller-side commit after the
// board-style adoption decision (PORT-F33); nullptr = install into resourceFolder.
bool ImportCategoriesFromSsz( const std::wstring & filePath, const std::wstring & resourceFolder,
                              std::vector<Category> & out, std::wstring & errorDetail,
                              std::wstring * outBoardStyle = nullptr,
                              const std::wstring & boardResourceFolder = L"",
                              PendingSszResources * outPending = nullptr );
bool CommitPendingSszResources( PendingSszResources &, const std::wstring & targetFolder );
void DiscardPendingSszResources( PendingSszResources & );
bool CategoriesHaveBundledResources( const std::vector<Category> &, const std::wstring & resourceFolder,
                                     bool appDataOnly = true,
                                     const std::wstring & boardResourceFolder = L"" ); // auto-format choice
// Board resource subfolder derivation & rename (board-style.spec.md STY-F58/F59)
std::wstring SanitizeBoardFolderName( const std::wstring & title );
std::wstring GetBoardResourceFolder( const std::wstring & boardStyle ); // "" = none
bool MergeMoveFolder( const std::wstring & oldFolder, const std::wstring & newFolder );
bool IsZipArchive( const std::wstring & filePath );              // sniffs "PK\x03\x04"
std::wstring PromptExportCategoriesFilePath( HWND, const std::wstring & lang,
                                             const std::wstring & suggested = L"",
                                             const std::wstring & defaultExt = L"ssc" );
std::wstring PromptImportCategoriesFilePath( HWND, const std::wstring & lang );
```

## 11. UI specification

- **Export (`F10`):** optional "export only the selected category?" Yes/No
  (Yes exports that category, No the whole board); a caller that names a
  category (`ExportCategories( L"", false, i )`, the Categories window's
  right-click "Export category…",
  [`categories-phrases.spec.md`](categories-phrases.spec.md) CAT-F62) gets
  the same question about that category. Then a save-file dialog (default extension per the auto-pick; initial directory
  defaults to the boards folder — PORT-F40); a localized success/failure
  message.
- **Import (`F9`, file association, or the main window's 📂 quick access
  button):** an open-file dialog (`.ssc;*.ssz` filter) for the manual path —
  starting in the boards folder for the 📂 button only (PORT-F40); a
  language mismatch / not-supported warning that ends the import (PORT-F14);
  a per-existing-category overwrite Yes/No prompt; a
  board-style replace prompt when applicable (→ board-style STY-F53); a localized
  success/failure message. No window of its own.

## 12. Configuration & tuning constants (single source of each)

| Constant | Value | Where |
|---|---|---|
| `.ssc` entry name in bundle | `categories.ssc` | `stdafx.h` `SSZ_SSC_ENTRY_NAME` |
| Resource prefix in bundle | `resources/` | `stdafx.h` `SSZ_RESOURCE_PREFIX` |
| Max entries | 5000 | `stdafx.h` `SSZ_MAX_ENTRIES` |
| Max total uncompressed | 256 MB | `stdafx.h` `SSZ_MAX_TOTAL_UNCOMPRESSED` |
| Max per-entry uncompressed | 64 MB | `stdafx.h` `SSZ_MAX_ENTRY_UNCOMPRESSED` |
| Max per-entry compression ratio | 100 | `stdafx.h` `SSZ_MAX_COMPRESSION_RATIO` |
| Bundled resource extensions | `.ico`, `.png`, `.jpg`, `.jpeg`, `.wav`, `.mp3` | `utils.cpp` `HasAllowedResourceExt` (icons via `HasSupportedIconExt`) |
| `.ssc` header | `SIMONSAYS_CATEGORIES_V1` | `utils.cpp` |
| File extensions | `.ssc`, `.ssz` | `utils.cpp` |
| COPYDATA import id | `0x53534331` ("SSC1") | `stdafx.h` `SIMONSAYS_COPYDATA_IMPORT_SSC` |
| Board resource folder name cap | 64 | `stdafx.h` `BOARD_RESOURCE_FOLDER_MAX_NAME` |
| Default resource folder name | `resources` | `stdafx.h` `DEFAULT_RESOURCE_FOLDER_NAME`; path via `utils.cpp` `GetDefaultResourceFolder` |
| Shipped resource folder (icons/sounds installed with the app; read-only lookup) | `<exe dir>\resources` | same `DEFAULT_RESOURCE_FOLDER_NAME`; path via `utils.cpp` `GetShippedResourceFolder` |
| Boards folder name | `boards` | `stdafx.h` `BOARDS_FOLDER_NAME`; path via `utils.cpp` `GetBoardsFolder` |
| Debug folder name (dumps/logs; owned by [`dwell.spec.md`](dwell.spec.md) REQ-F80) | `debug` | `stdafx.h` `DEBUG_FOLDER_NAME`; path via `utils.cpp` `GetDebugFolder` |
| App-data folder bootstrap | creates root + `resources`/`debug`/`boards` | `utils.cpp` `EnsureAppDataFoldersExist`, called once at startup (`MainWindow::Create`) |

## 13. Diagnostics

`.ssz` import failures set an `errorDetail` string, logged by the caller as
`[SSZ import] <detail>` via `OutputDebugString`; there is no user-facing
diagnostic beyond the localized success/failure message.

## 14. Edge cases & error handling

- **Wrong/short header** → `.ssc` parse returns false → localized failure.
- **Unreadable / oversized archive** (> total limit) → import fails with detail.
- **Zip-bomb / bad entry** (too many entries, oversized, bad ratio, unexpected
  name) → rejected with detail; nothing is installed.
- **Dangling asset reference** (neither bundled nor locally resolvable) → the
  reference is stripped, the phrase/category still imports.
- **Overwrite declined** (single-category import) → that category is skipped;
  the import continues. A whole-board import never prompts per category — it
  replaces the board after writing `backup.ssz` (PORT-F11).
- **Metadata-only `$$board`** (no visual property) → it never makes the file a
  whole board and never prompts about the style: one category is added and the
  style left alone; a whole board replaces the categories and the style, without
  the style question (board-style.spec.md STY-F53/F60).
- **Resource write failure** during the temp-dir phase → the two-phase commit
  aborts before copying into the resource folder (no partial install).
- **Commit failure** (caller-side `CommitPendingSszResources`) → the import is
  reported as failed and **nothing** is applied: no categories merged, no board
  style adopted, no folder renamed.
- **Hostile board title** in an imported bundle (`title:..\..\x;`, device
  names, path characters) → sanitized per STY-F58; resources always land inside
  `%LocalAppData%\SimonSays\`.
- **Pre-upgrade resources loose in the app-data root** (from a version before
  the default resource folder existed) → still resolve at lookup and still get
  collected on export; only *new* installs (untitled boards) go to the default
  resource folder. There is deliberately **no automatic migration** of existing
  loose files — safely identifying which loose files in that root are ours to
  move (versus something else, e.g. `hid_dump.txt`) is not reliable enough to
  risk (§17).
- **Board-title folders from before the 2026-07-29 nesting change** (a board
  resource folder created as a root sibling, not yet under `resources\`) →
  not searched at the old location and not migrated; such a folder becomes
  orphaned (harmless — its files simply stop resolving until the board is
  re-imported or the icons/sounds re-added). No installed release ever shipped
  the old, unnested shape, so this affects pre-release testing only (§17).
- **Board made for another language** (`language` in the imported board
  style differs from the current language) → nothing is imported, the `.ssz`
  temp folder is discarded, and a localized mismatch / not-supported warning
  is shown (PORT-F14). Only files carrying a `$$board` with `language` are
  checked: `F10` does not write `language` yet, and a single-category export
  has no `$$board` (§17).
- **Export write failure** → the partially written file is deleted.

## 15. Acceptance criteria (testable)

Reverse-engineered from shipping behavior; **[Pass]** reflects the code path.

- **AC-1 (PORT-F01/F02/F04) [Pass]** F10 offers all-vs-selected, auto-picks
  `.ssz` when assets exist else `.ssc`, suggests a sanitized filename, and reports
  a localized result.
- **AC-2 (PORT-F03) [Pass]** Export-all carries `$$board`; export-selected carries
  only that category's style.
- **AC-3 (PORT-F10/F11) [Pass]** F9 imports `.ssc`/`.ssz`; a whole board (more
  than one category, or a board style) replaces the current board after writing
  `boards\backup.ssz`, and importing `backup.ssz` restores it without
  overwriting the backup; a single-category file prompts before overwriting an
  existing category; a localized success/failure message follows.
- **AC-4 (PORT-F13) [Pass]** Opening a `.ssc`/`.ssz` file imports it into a running
  instance (or a fresh one) via `WM_COPYDATA`.
- **AC-5 (PORT-F20/F30) [Pass]** A `.ssc` round-trips (BOM + header + lines); a
  `.ssz` round-trips with `categories.ssc` + `resources/` assets.
- **AC-6 (PORT-F31/F32/F33) [Pass]** Referenced `.ico`/`.png`/`.jpg`/`.wav`/`.mp3`
  assets are bundled on export and installed (two-phase) on import; dangling refs
  are stripped. An untitled board's import installs new resources into the
  default resource folder (`…\SimonSays\resources`), not loose in the app-data
  root; a resource placed only in the legacy root (simulating a pre-upgrade
  install) still resolves for lookup and still gets bundled on export. A
  titled board's resources nest under it (`…\SimonSays\resources\<title>`);
  a resource present only in the shared pool or only in the legacy root still
  resolves even with a board folder active (fallback chain); renaming between
  two nested board folders (title change) still merges without overwrite.
  *(Verified 2026-07-28, re-verified 2026-07-29 after the nesting change, via
  a standalone harness against the real `utils.cpp`; the in-app import/export
  flows are compile-verified.)*
- **AC-8 (PORT-F30) [Pass]** Exporting a category whose icon is a `.png`
  produces a `.ssz` containing it under `resources/`; importing on a clean setup
  restores the icon on the button. *(Verified manually on `x64\Release`,
  2026-07-11.)*
- **AC-7 (PORT-F34) [Pass]** A malformed/oversized/zip-bomb archive is rejected
  with a detail string and installs nothing.
- **AC-9 (PORT-F40) [Pass]** After first launch, `%LocalAppData%\SimonSays\`
  contains `resources`, `debug`, and `boards` subfolders even with zero
  imports/exports performed; the export dialog's initial directory is the
  boards folder, and the import dialog's is the boards folder when opened from
  the 📂 quick access button but not when opened with `F9` or the file
  association. *(Verified 2026-07-29 via a standalone harness for folder
  existence; the 📂 button's boards-folder default manually verified
  2026-09-20; the export dialog's default manually verified 2026-11-04: the
  save dialog opened in the boards folder both with Windows' remembered
  save folder for SimonSays.exe in place and with it removed.)*

- **AC-10 (PORT-F14) [Pass]** With English as the current language:
  importing a board whose `$$board` carries `language:Spanish` (also
  `language:spanish` or `language:Español`) shows *Language Mismatch* naming
  "Español (Spanish)", leaves the board unchanged and writes no `backup.ssz`;
  a `.ssz` so rejected leaves no temp folder behind; `language:Klingon` shows
  *Language Not Supported*; a board with no `language` imports as before; the
  same file imports normally once the language is switched to Spanish.
  *(Verified manually on `Release\SimonSays.exe`, 2026-09-28.)*
- **AC-11 (PORT-F41) [Pass]** *(Amended 2026-10-16 for the subfolder
  layout: with `Release\boards` holding the per-language folders and the
  neutral files, a fresh profile's boards folder gets the current language's
  files plus the three neutral ones, flat; no other language's files; switching
  the language in Settings copies the new language's files at once without a
  restart. The checks below still apply.)* With the boards from
  `scripts/export_default_boards.ps1 -OutDir Release\boards` (an emptied
  `Release\boards`, so no versioned names from before linger) next to
  `Release\SimonSays.exe`, all named `SimonSays_<wording>_(<native name>).ssc`
  with no version: a first launch copies all of them into
  `%LocalAppData%\SimonSays\boards`; a second launch copies nothing; editing or
  deleting the current language's board there makes the next launch copy all
  shipped boards again (overwriting); editing another language's board does
  not trigger a copy; without `Release\boards` startup is unaffected.
  *(Content-based lookup verified manually on `Release\SimonSays.exe` with
  `Release\boards`, 2026-10-06; the name-based lookup that replaced it
  re-verified manually the same day; the subfolder layout and the copy on a
  language change confirmed by the developer 2026-10-16.)*

- **AC-13 (PORT-F13/F15) [Pass]** Opening a board file from outside the app
  asks first, for a running instance and for a fresh start. *(Driven on
  `Release\SimonSays.exe` 2026-10-10: with the app running, launching a second
  `SimonSays.exe "…\Uno.ssc"` raised "Import 'Uno.ssc'?" in the running
  instance — No imported nothing, Yes ran the normal import (category added) —
  and the second instance exited once the question closed; a fresh start
  with `"…\Tablero.ssz"` (a whole board) asked the same, and No left the board
  and `backup.ssz` unchanged. A drop re-check still raised the question.
  Registry and `backup.ssz` restored afterwards.)*
- **AC-12 (PORT-F15) [Pass]** Every board file dropped on the Categories window
  is confirmed first: No changes nothing (board, `backup.ssz`, resource
  folders); Yes imports exactly as `F9` would. *(Driven 2026-10-10 — details in
  [`categories-phrases.spec.md`](categories-phrases.spec.md) AC-19. All 18
  languages carry the three `IMPORT_DROP_CONFIRM_*` strings, added in one
  scripted pass and checked by count.)*

- **AC-14 (PORT-F41 extra boards) [Pass]** All 56 generated files read back
  through the app's own readers (`ImportCategoriesFromFile` /
  `ImportCategoriesFromSsz` in `utils.cpp`): exactly one category each, a
  non-visual `$$board` with a title (and the right `language` per file), and
  for the two `.ssz` every phrase's audio bundled and handed to the pending
  install (6 tones, 41 Morse). *(Verified 2026-10-16 with a standalone harness
  linked against the real `utils.cpp`/`BoardStyle.cpp`/`miniz.c`.)*
- **AC-15 (PORT-F41 extra boards) [Pass]** In the app: importing
  `SimonSays_Pain_and_body_(English).ssc` adds the category to an English
  board without replacing it; the Spanish file is refused while in English;
  Yes / No shows large keys with the icon on top; Alert tones shows emoji-only
  keys that play their tone; a Morse key plays its code. *(Confirmed by the
  developer 2026-10-16, before the localized names and letter icons.)*
- **AC-16 (PORT-F41 extra boards) [Pass]** After the 2026-10-16 relayout:
  the per-language files carry localized names; a Morse key shows its letter as
  the icon to the left of its `·−` code; a Spelling key shows its letter as the
  icon to the left of it; a NATO key shows its letter as the icon and speaks only the
  word; the tones and Morse, now MP3, still play from the `.ssz`. *(All 56
  files re-read through the app's readers 2026-10-16 — every ready-made file
  passes the AC-14 checks; the 18 default boards are whole boards by design.
  All 47 bundled MP3s parse as MPEG-1 Layer III, 44.1 kHz mono, 64 kbps, with
  the expected lengths. Confirmed in-app by the developer 2026-10-16, with the
  final layout: every icon in the default left position — Yes / No, Spelling
  and Morse included — and the Morse prosigns AR, SK, BT and Error shown as
  🔚 👋 ⏸️ ❌ with their name in the label.)*
- **AC-17 (PORT-F41 Fitzgerald Key translations) [Pass]** In the app:
  importing a translation (e.g. English) in its language replaces the board
  (after `backup.ssz`) with the six colored Fitzgerald Key categories, their
  pictograms and the translated words, and the import message shows the
  translated title and the ARASAAC credits; in another language it is
  refused. *(All 11 translations compared with the Spanish source 2026-10-16:
  same 41 pictures byte for byte, same icons, colors and style, translated
  texts, no `future-prop`; and read through the app's `.ssz` reader like the
  source — 6 categories, 41 pictures accepted, visual style, the right
  `language`.)*
  *(Confirmed in-app by the developer 2026-10-17.)*
- **AC-18 (PORT-F41 extra boards, second batch) [Pass]** In the app: Games,
  Questions and Daily care each add one category in their language; the
  Hearing check adds its category with the spoken warning first, every tone
  plays, the left-ear keys sound only in the left headphone and the right-ear
  keys only in the right, and none is loud at a moderate system volume.
  *(Generated files checked 2026-10-17: all read through the app's readers as
  single categories with a metadata-only `$$board` and the right `language`;
  the 39 hearing tones of every language measure at their nominal frequency
  (17.5 kHz → 17,499 Hz), peak −30.0 dBFS, mono for both ears, and stereo with
  the other channel exactly silent for one ear. Confirmed in-app by the
  developer 2026-10-17.)*
- **AC-19 (PORT-F41 Meeting template) [Pending]** In the app: the Meeting
  template adds one category of 21 phrases in its language, named in that
  language, and the installer puts it in each language's boards folder.
  *(Generated 2026-11-05 from `scripts/extra_boards/meeting.json`: 18 files,
  one per language.)*

Build gate: Debug **and** Release Win32 compile clean (verified 2026-09-28 for
PORT-F14, 2026-10-10 for PORT-F13/F15; `x64` Release also compiles).

## 16. Implementation status matrix

| Area | Status | Notes |
|---|---|---|
| Export (all / selected) | ✅ Done | prompt + auto-format |
| Board-style export scope | ✅ Done | all→`$$board`, selected→own style |
| Import (+ overwrite prompt) | ✅ Done | whole board replaces after `backup.ssz`; single category prompts; localized messages |
| File-association import | ✅ Done | `WM_COPYDATA` forward / fresh instance; confirmed first via `ProcessSSFile` (AC-13) |
| Drag-and-drop import | ✅ Done | PORT-F15; every dropped board is confirmed first (`ProcessSSFile`), then the unchanged `F9` import; AC-12 driven 2026-10-10 |
| Metadata-only `$$board` adds a single category | ✅ Done | PORT-F11 amended 2026-10-16 (STY-F60); in-app check board-style.spec.md AC-13 verified 2026-10-16 |
| Board-language check on import | ✅ Done | PORT-F14; 6 strings in 18 languages; AC-10 verified manually 2026-09-28 |
| `.ssc` format | ✅ Done | BOM + header + lines |
| `.ssz` bundle + assets | ✅ Done | miniz; `.ico`/`.png`/`.jpg`/`.wav`/`.mp3` |
| Resource reconciliation | ✅ Done | bundled / local / strip; board subfolder searched first |
| Two-phase asset install | ✅ Done | temp dir → pending handoff → commit into post-decision folder |
| Board resource subfolder (collect/install/rename) | ✅ Done | STY-F58/F59; nested under `resources\` since 2026-07-29; harness-verified |
| Default resource folder (collect/install/lookup/back-compat) | ✅ Done | PORT-F31-F33/SND-F10; `GetDefaultResourceFolder`; harness-verified 2026-07-28/29 |
| Boards folder + debug folder (existence, export dialog default) | ✅ Done | PORT-F40; `GetBoardsFolder`/`GetDebugFolder`/`EnsureAppDataFoldersExist`; harness-verified 2026-07-29; 📂 quick access button imports from it since 2026-09-20; export dialog default checked in the app 2026-11-04 (AC-9) |
| Shipped-board sync into the boards folder | ✅ Done | PORT-F41; `SyncShippedBoards` + `GetDefaultBoardFileName` (name-based since 2026-10-06); AC-11 verified manually 2026-10-06; the installer does not ship `boards\` yet (§17) |
| Shipped extra boards (ready-made categories) | ✅ Done | 56 files from `scripts/build_extra_boards.ps1` in per-language folders; parser-verified (AC-14), in-app AC-15 Pass, relayout AC-16 Pass; CC0 |
| Extra boards, second batch (Games, Questions, Daily care, Hearing check) | ✅ Done | 72 files (18 languages × 4); `hearingTest` kind (WAV tones); parser- and tone-verified, in-app AC-18 Pass; CC0 |
| Extra boards: Meeting template | ✅ Done | 18 files (one per language), in the installer; in-app AC-19 pending; CC0 |
| Zip-bomb hardening | ✅ Done | entries/size/ratio limits |
| Reference guide kept in sync | ✅ Done | PORT-N04; [`docs/guides/ssc-ssz-format-reference.md`](../guides/ssc-ssz-format-reference.md) |

## 17. Known limitations

- **Bundled asset types are `.ico`/`.png`/`.jpg`/`.wav`/`.mp3` only.** Playable
  audio also includes `.mid`/`.midi` (see [`sound.spec.md`](sound.spec.md)), but
  those are **not** carried in a `.ssz` — a phrase referencing a `.mid` file
  imports with a dangling/local-only reference.
- A `.ssz` holds exactly one `categories.ssc` (no multi-document bundles).
- Import is per-file; there is no batch/folder import.
- The board-language check (PORT-F14) only sees files whose `$$board` carries
  `language`, which today means boards written by hand or by external tools:
  `F10` does not stamp `language` on exports, and a single-category export
  carries no `$$board`. A mismatching board is refused; there is no offer to
  switch language instead.
- Assets are installed into the active board's resource subfolder when its
  style defines one (`resource-folder` override, else `title` —
  [`board-style.spec.md`](board-style.spec.md) STY-F58), else the shared
  **default resource folder** (`%LocalAppData%\SimonSays\resources`) — never
  per-language. The bundle layout itself is unchanged (`resources/` stays flat
  in the archive; the local folder choice is an install-time concern only).
- Resources from before the default resource folder existed remain loose in
  the app-data root; there is no automatic migration into the default resource
  folder (see §14).
- The **boards folder** is used as an initial directory only (export dialog,
  and the import dialog when opened from the 📂 quick access button); apart
  from the startup shipped-board sync (PORT-F41) the app does not browse,
  list, rename, or delete files inside it, and `F9` / the file association
  still do not default there (PORT-F40).
- The shipped-board sync (PORT-F41) **overwrites** a user's edited copy of any
  shipped board once the current language's board is missing or differs — save
  edited boards under another name. It runs at startup and after a language
  change in Settings. `SimonSaysInstaller.vdproj` lists every shipped board
  file one by one under its language folder, so a new board must also be added
  there. The MSI's code page 1252 setting does not stop it from carrying the
  non-Latin folder and file names (build confirmed by the developer
  2026-10-17).

## 18. Future work

- Widen `.ssz` bundling to `.mid`/`.midi` to match the playable set.
- Optional merge (vs overwrite) strategies for colliding categories.
- Stamp `language:<current language>` into `$$board` on `F10` export, and
  offer to switch to the file's language instead of only refusing (PORT-F14).

## 19. Open questions

1. Should a dangling asset reference warn the user, or stay silent (current)?
2. Should bundling and the playable-audio set be unified (see §17)?

## 20. Build & run

See [`docs/spec.md`](../spec.md) §2.7 / [`AGENTS.md`](../../AGENTS.md) §5.

---

*End of PORT-SPEC v1.11.*
