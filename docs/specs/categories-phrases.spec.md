# SimonSays — Categories & Phrases Management — Specification

| | |
|---|---|
| **Spec ID** | CAT-SPEC |
| **Status** | Active — reverse-engineered from shipping source (2026-07-10); PNG/JPG file icons added 2026-07-11; auto-fit window sizing added 2026-08-20; default phrase-set ordering criteria documented 2026-09-12; text normalization on entry (CAT-F50/F51, CAT-N05/N06) added 2026-09-24; bulk entry from pasted text / dropped `.txt` files (CAT-F52–F56, CAT-N09) added 2026-10-09; minimized-window restore and normal-size persistence (CAT-F41/F42) amended 2026-10-10; board files accepted on drop (CAT-F54, import-export.spec.md PORT-F15) 2026-10-10; auto-fit anchored to the taskbar's edge, capped by the work area (CAT-F43) 2026-10-11; phrase ceiling raised from 22 to 24 (§8.4) 2026-10-19; sound files accepted on drop (CAT-F57/F58) 2026-10-30; right-click menu and board information (CAT-F59/F60) 2026-10-30; right-click entries for the button clicked (CAT-F62) 2026-11-01, verified in the app (AC-22) 2026-11-02; the remembered size is the size the window was given, not one it was made smaller to for a smaller work area (CAT-F41 amended) 2026-12-16 |
| **Version** | 1.11 (2026-12-16) |
| **REQ prefix** | `CAT-F##` (functional), `CAT-N##` (non-functional) |
| **Applies to** | SimonSays – Simply Speak (Win32 C++ desktop AAC app) |
| **Source of truth (code)** | [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp), [`include/CategoryWindow.h`](../../include/CategoryWindow.h), [`src/utils.cpp`](../../src/utils.cpp) (serialization), [`include/stdafx.h`](../../include/stdafx.h) (model), [`include/default_phrases.h`](../../include/default_phrases.h) (default sets) |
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
conventions. This file is the source of truth for the **Categories window and
category/phrase management**, including the `##` icon prefix and `::` inline-audio
suffix authoring conventions. Reference format: [`docs/specs/dwell.spec.md`](dwell.spec.md).

This spec was written **from the existing code**. Correct a fact here that no
longer matches [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp); where a
requirement and the code differ, follow [`AGENTS.md`](../../AGENTS.md) §4.

> Scope reminder: browsing, creating, editing, deleting, and ordering categories
> and phrases; icon specification (`##`); audio-file suffix (`::`); the
> immediate-speak-on-select option; the Categories window shell (zoom, resize,
> hide); and the ordering criteria for the built-in default phrase sets (§8.4).
> Locating/playing the resulting audio and icon files is in
> [`sound.spec.md`](sound.spec.md). Import/export of categories is in
> [`import-export.spec.md`](import-export.spec.md). Registry storage of phrases
> is in [`persistence.spec.md`](persistence.spec.md). The Settings toggles that
> affect behavior are in [`settings.spec.md`](settings.spec.md). Styling of the
> window and its buttons — including the reserved `$$board` category name and
> the `::` **style** suffix on category names — is in
> [`board-style.spec.md`](board-style.spec.md). The button control is
> [`ssbutton.spec.md`](ssbutton.spec.md); text-to-speech is [`tts.spec.md`](tts.spec.md).

---

## 1. Overview

The **Categories window** is a floating grid, opened from the main window's
`Categories` button, that gives a couple-of-clicks path to frequently used
phrases. It shows two grids of [`SSButton`](ssbutton.spec.md)s: **categories**
across the top and, below a labelled separator strip, the **phrases** of the
currently selected category. Selecting a category swaps the phrase grid;
selecting a phrase loads its text into the main input box (and optionally speaks
it immediately). Categories and phrases are user-editable in place (add / edit /
move / delete) via F-key shortcuts, and each may carry an icon (emoji or an
image file — `.ico`/`.png`/`.jpg`); phrases may additionally carry an inline
audio file.

## 2. Background & context

- The window is a frameless popup that lives above the taskbar and is dismissed
  as soon as focus leaves it (optional), so a caregiver/user can pick a phrase
  and return to their task without app-switching.
- Categories and phrases are held in memory as `std::vector<Category>` (each
  `Category` owning a `std::vector<Phrase>`) and serialized to the per-language
  registry after every edit; the on-disk/registry formats are shared with the
  `.ssc`/`.ssz` import-export carriers.
- Authoring conventions are terse text markers so the whole category/phrase —
  icon, text, and audio — can be typed in a single edit field: `##` separates an
  icon from the name/text, `::` appends an audio file to a phrase, and (per
  [`board-style.spec.md`](board-style.spec.md)) `::` appends a **style** to a
  category. Supported file-based icon formats: `.ico`, `.png`, `.jpg`/`.jpeg`
  (rendering owned by [`ssbutton.spec.md`](ssbutton.spec.md)).

## 3. Goals & non-goals

**Goals**
- Fast browse-and-speak: category → phrase in two activations, keyboard- and
  dwell-navigable.
- In-place CRUD and reordering of categories and phrases with immediate
  persistence.
- Single-field authoring of icon + text + audio via `##` / `::` markers.
- A window shell that reflows to width, zooms, remembers its size, and hides on
  focus loss.

**Non-goals**
- Icon/emoji **rendering** and audio **playback/lookup** (owned by
  [`ssbutton.spec.md`](ssbutton.spec.md) and [`sound.spec.md`](sound.spec.md)).
- Registry storage mechanism (owned by [`persistence.spec.md`](persistence.spec.md)).
- Import/export and bundling (owned by [`import-export.spec.md`](import-export.spec.md)).
- Board/category **styling** and the `$$board` / category `::`-style conventions
  (owned by [`board-style.spec.md`](board-style.spec.md)).

## 4. Glossary

| Term | Meaning |
|---|---|
| **Category** | A named group of phrases with an optional icon (`Category{ name, icon, style, phrases }`). |
| **Phrase** | A saved unit `Phrase{ text, icon, audioFile }` the user can speak, optionally with an icon and inline audio. |
| **`##` icon prefix** | `<icon>##<name-or-text>` — separates an icon (emoji or an `.ico`/`.png`/`.jpg` path) from the following name/text. |
| **`::` audio suffix** | On a **phrase**, `<text>::<audio file>` — appends an inline audio file (see [`sound.spec.md`](sound.spec.md)). On a **category** the same `::` appends a style (see [`board-style.spec.md`](board-style.spec.md)). |
| **Sound marker** | The `♫` (`SOUND_NOTE_DELIMITER`) wrapper shown on a phrase button / loaded into the input box for an audio phrase. |
| **Selected category / phrase** | The category whose phrases are shown (`m_selectedCategoryIndex`) and the last phrase acted on (`m_selectedPhraseIndex`); `m_categorySelectedLast` records which of the two was touched last. |

## 5. Personas & scenarios

- **Browse & speak:** open Categories, click a category, click a phrase → the
  phrase text loads in the input box and (if the immediate-speak setting is on)
  is spoken at once.
- **Add a phrase with a sound:** select a phrase, press `F7`, type
  `👍##Well done!::applause.wav` → a new phrase with a thumbs-up icon that shows
  `♫Well done!♫` and plays `applause.wav`.
- **Rename & re-icon a category:** select a category, press `F4`, edit to
  `🍎##Food` → the button relabels and shows the apple emoji.
- **Reorder:** press `F5`/`F6` to move the selected category or phrase earlier/
  later; the change is saved immediately.
- **Bulk entry:** a therapist copies a list of phrases separated by blank lines,
  selects a phrase and presses `Ctrl+V` → a preview lists them, `OK` inserts them
  after the selected phrase. Dragging `Doctor visit.txt` onto the window instead
  creates a "Doctor visit" category holding the file's paragraphs.

## 6. Requirements (EARS)

Status tags per [`docs/spec.md`](../spec.md) §2.3. All requirements below are
implemented in the current source and tagged **[Done]** accordingly.

### 6.1 Browsing & selection

- **CAT-F01 [Done]** THE SYSTEM SHALL render categories as a top grid and, below
  a labelled separator strip, the phrases of the selected category as a bottom
  grid, both reflowing to the window width (columns computed from button width +
  margin) and mirrored when the UI language is RTL.
- **CAT-F02 [Done]** WHEN a category button is activated THE SYSTEM SHALL make it
  the selected category, rebuild the phrase grid from its phrases, mark it
  selected (bold font + `BS_FLAT`), and move focus to it.
- **CAT-F03 [Done]** WHEN a phrase button is activated THE SYSTEM SHALL load the
  phrase into the main input box — the plain `text` for a text phrase, or the
  `♫<audioFile>♫` marker for an audio phrase — and, IF the immediate-speak
  setting (`speakDirectlyWhenClickingPhrase`) is enabled, THEN speak it at once
  (see [`settings.spec.md`](settings.spec.md) / [`tts.spec.md`](tts.spec.md) /
  [`sound.spec.md`](sound.spec.md)).
- **CAT-F04 [Done]** THE SYSTEM SHALL restore the previously selected category on
  open and persist the selected-category index on close (via `RegistryManager`;
  see [`persistence.spec.md`](persistence.spec.md)); an out-of-range saved index
  falls back to the first category.

### 6.2 Category management

- **CAT-F10 [Done]** WHEN `F7` is pressed with a category context THE SYSTEM SHALL
  open the Add dialog and insert the new category **after** the selection (or at
  the end), seeded with one default phrase (`NEW_PHRASE_DEFAULT_TEXT_ID`), then
  select it.
- **CAT-F11 [Done]** WHEN `F4` is pressed with a category context THE SYSTEM SHALL
  open the Edit dialog pre-filled with `<icon>##<name>::<style>` and, on OK,
  apply the parsed name/icon/style to the category and its button.
- **CAT-F12 [Done]** WHEN `F8` is pressed with a category context THE SYSTEM SHALL
  prompt for confirmation and, on Yes, delete the category **and all its
  phrases**, then select the first remaining category (if any).
- **CAT-F13 [Done]** WHEN `F5` / `F6` is pressed with a category context THE
  SYSTEM SHALL move the selected category to the previous / next position
  (swapping neighbours; direction mirrored under RTL), keeping it selected.
- **CAT-F14 [Done]** IF an add/edit would create a **duplicate** category name,
  or a name beginning with the reserved `$$` prefix (see
  [`board-style.spec.md`](board-style.spec.md)), THEN THE SYSTEM SHALL reject it
  with a localized name-conflict message and leave the model unchanged.

### 6.3 Phrase management

- **CAT-F20 [Done]** WHEN `F7` is pressed with a phrase context THE SYSTEM SHALL
  open the Add dialog and insert the new phrase **after** the selected phrase (or
  at the end of the category), then select it.
- **CAT-F21 [Done]** WHEN `F4` is pressed with a phrase context THE SYSTEM SHALL
  open the Edit dialog pre-filled with `<icon>##<text>::<audio file>` and, on OK,
  apply the parsed icon/text/audio to the phrase and its button.
- **CAT-F22 [Done]** WHEN `F8` is pressed with a phrase context THE SYSTEM SHALL
  prompt for confirmation and, on Yes, delete the selected phrase.
- **CAT-F23 [Done]** WHEN `F5` / `F6` is pressed with a phrase context THE SYSTEM
  SHALL move the selected phrase to the previous / next position within its
  category (direction mirrored under RTL).
- **CAT-F24 [Done]** WHICH of category vs phrase the F-keys act on is decided by
  the last-touched selection (`m_categorySelectedLast`): selecting a category
  targets category ops; selecting/adding a phrase targets phrase ops.

### 6.3.1 Text normalization on entry

- **CAT-F50 [Done]** WHERE text enters the model, THE SYSTEM SHALL normalize it:
  CR, LF, CRLF, TAB and the Unicode space separators (U+00A0, U+2000–U+200B,
  U+2028/2029, U+202F, U+205F, U+3000, U+FEFF) fold to a single space, runs of
  whitespace collapse to one, and leading/trailing whitespace is trimmed. THE
  SYSTEM SHALL NOT insert punctuation. The entry points are `ShowEditDialog`
  (the single funnel for every category/phrase add and edit),
  `ParseCategoryData` (both the registry load and `.ssc`/`.ssz` import) and
  `DeserializeCategory` (the category name). `NormalizePhraseText` in
  [`src/utils.cpp`](../../src/utils.cpp) is the single implementation.
- **CAT-F51 [Done]** THE normalization SHALL apply to spoken text and to
  category names only. Icon references, audio file names and board/category
  style strings SHALL pass through untouched — they are names and
  `property:value;` lists, not speech.

  > *Why folding rather than escaping (2026-09-24).* A pasted paragraph carries
  > hard-wrap line breaks the user does not see. They are already inaudible —
  > playback calls `Speak(..., SPF_IS_NOT_XML)` and SAPI treats them as
  > whitespace — and already invisible, because `SSButton` wraps with
  > `DT_WORDBREAK` ([`ssbutton.spec.md`](ssbutton.spec.md)). But they break the
  > line-based `.ssc` record format, where the continuation line has no `=` and
  > is silently dropped on import. Escaping them instead would have required a
  > `.ssc` format version bump, taking `docs/guides/ssc-ssz-format-reference.md`
  > (PORT-N04) and the two external `.ssc` parsers in the `simonsays-web` repo
  > with it — to preserve a character with no observable effect. Substituting a
  > period was rejected separately: a hard wrap falls mid-sentence, so a period
  > fabricates a sentence boundary and SAPI renders it with falling intonation
  > and a pause the user never asked for, in words they never typed.

### 6.3.2 Bulk entry from text

- **CAT-F52 [Done]** WHEN `Ctrl+V` or `Shift+Insert` is pressed in the
  Categories window AND the clipboard holds Unicode text, THE SYSTEM SHALL split
  it into paragraphs at one or more blank lines (empty or whitespace-only; CRLF,
  LF and lone CR all end a line), normalize each paragraph (CAT-F50, so hard
  wraps inside a paragraph become spaces), parse each one with the same
  `<icon>##<text>::<audio>` grammar as the Add dialog (CAT-F30/F32), drop those
  left with neither text nor audio, and offer the rest as new phrases of the
  selected category. `SplitTextIntoParagraphs` in
  [`src/utils.cpp`](../../src/utils.cpp) is the single splitter. With no
  phrases left, a localized "no phrases found" message is shown instead. There
  is no cap on the count; the preview shows it (CAT-F55).
- **CAT-F53 [Done]** THE pasted phrases SHALL be inserted, in order, after the
  selected phrase, or at the end of the selected category when no phrase is
  selected (selecting a category clears the phrase selection). The last
  inserted phrase becomes the selection **without** being loaded into the input
  box, so a bulk paste never speaks on its own (unlike `F7`, CAT-F20).
- **CAT-F54 [Done]** WHEN files are dropped on the Categories window (anywhere,
  buttons included — `DragAcceptFiles` on the window, `WM_DROPFILES`), THE
  SYSTEM SHALL take the files in drop order and dispatch each by type:
  - a `.txt` file → a new category named after the file without its
    extension (normalized and parsed like a typed name, so
    `🙂##Greetings.txt` gives an icon), holding the file's paragraphs split as
    in CAT-F52, after its own preview; an accepted category is inserted after
    the selected category (as `F7` does, CAT-F10) and selected;
  - a board file — `.ssc`, `.ssz`, or any file that sniffs as a Zip, the same
    test `F9` uses — → a Yes/No naming the file, then on Yes the `F9` import,
    as specified in [`import-export.spec.md`](import-export.spec.md) PORT-F15;
  - a `.wav` / `.mp3` file → a sound phrase (CAT-F57); all the sound files of
    one drop are handled together, where the first of them appears in drop
    order;
  - anything else → ignored (`.mid`/`.midi` included: they play, but `.ssz`
    export never bundles them, PORT-F30, so a dropped MIDI would not travel
    with the board).

  *(Amended 2026-10-10: board files were ignored; only `.txt` was accepted.
  Amended 2026-10-30: sound files added.)*
- **CAT-F55 [Done]** BEFORE any change, THE SYSTEM SHALL show a preview dialog
  (`IDD_TEXT_PREVIEW_DIALOG`): the title with the phrase count, a localized line
  naming the target category, and a numbered list of the parsed phrases (icon,
  `♫` label for audio phrases plus the audio file name; rows longer than 300
  characters are shortened **in the list only**). The model changes only on
  `OK`; `Cancel` leaves everything as it was. Minimize-on-focus-loss is
  suspended while the dialog is open, and the window is brought forward first
  so a preview raised by a drop from Explorer does not open behind it.
- **CAT-F56 [Done]** A dropped text file SHALL be decoded as UTF-16 LE/BE or
  UTF-8 when it starts with the matching BOM, as UTF-8 when its bytes are valid
  UTF-8, and otherwise in the system ANSI code page (`ReadTextFile` in
  [`src/utils.cpp`](../../src/utils.cpp)). IF the file name is empty, `$$`-
  prefixed or duplicates an existing category THEN it is rejected with the
  CAT-F14 name-conflict message; IF the file cannot be read or yields no
  phrases THEN the "no phrases found" message is shown. Either way nothing
  changes.
- **CAT-F57 [Done]** WHEN `.wav`/`.mp3` files are dropped on the Categories
  window AND a category is selected, THE SYSTEM SHALL offer one phrase per file
  in **one** preview per drop (CAT-F55, with the "Add these phrases to
  '<category>'?" line): `Phrase{ text = the file name without its extension,
  normalized (CAT-F50); audioFile = the file name }`, so each row reads
  `♫<label>♫ (<file>)`. On `OK` THE SYSTEM SHALL copy each file into the
  board's resource folder — the active board's subfolder when its style
  defines one (`m_boardResourceFolder`,
  [`board-style.spec.md`](board-style.spec.md) STY-F58), else the default
  resource folder `%LocalAppData%\SimonSays\resources` — the same target a
  `.ssz` import uses (PORT-F33) and the first folders the sound lookup searches
  ([`sound.spec.md`](sound.spec.md) SND-F10); the folder is created when
  missing. The phrases are then inserted after the selected phrase or at the
  end of the category (as CAT-F53); the last one becomes the selection
  without being loaded or played, and the board is saved once (CAT-N09).
  `Cancel` copies and changes nothing. With no category selected the drop's
  sounds are ignored. `AddSoundPhrasesFromFiles` in
  [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp).
- **CAT-F58 [Done]** THE copy SHALL never overwrite (`CopyFileIntoFolder` in
  [`src/utils.cpp`](../../src/utils.cpp)): a file dropped from the target
  folder itself is used as is; an identical file (same size and bytes) with
  the same name is reused; a **different** file with the same name is copied
  as `<name> (2).<ext>` (next free number) and the phrase points at that
  name, so phrases already using the original keep their sound. IF a copy
  fails THEN that file's phrase is not added and a localized message names
  the file (`SOUND_DROP_COPY_FAILED_MESSAGE1/2_ID`, titled `ERROR_TITLE_ID`);
  the other files of the drop still go in.

### 6.4 Icon & audio authoring conventions

- **CAT-F30 [Done]** THE `##` prefix SHALL be parsed by first-occurrence split:
  the part before `##` is the icon, the part after is the name/text; with no
  `##`, the whole string is the name/text and there is no icon.
- **CAT-F31 [Done]** WHEN resolving an icon string THE SYSTEM SHALL treat a value
  **containing a `.`** as a file path — rendering it only IF it ends
  (case-insensitive) in a supported icon extension (`.ico`/`.png`/`.jpg`/`.jpeg`,
  shared predicate `HasSupportedIconExt` in `utils`; resolved against the icon
  search folders, see [`sound.spec.md`](sound.spec.md)), otherwise showing **no
  icon** — and a value with **no `.`** as an emoji. *(Amended 2026-07-11: was a
  "contains `.ico`" substring check; now an ends-with check over the supported
  formats — a non-matching dotted value still shows no icon.)*
- **CAT-F32 [Done]** ON a **phrase**, a `::` suffix SHALL set the phrase's
  `audioFile`; the phrase button label SHALL then show `♫<text>♫` and selecting
  it SHALL load `♫<audioFile>♫` into the input box (CAT-F03). The `##` prefix and
  `::` suffix are optional and independent — any combination of icon / text /
  audio is valid.
- **CAT-F33 [Done]** ON a **category**, a `::` suffix SHALL be interpreted as a
  **style** (not audio) and routed to [`board-style.spec.md`](board-style.spec.md);
  category serialization keeps the style out of the stored value **name**.

### 6.5 Display & window behaviour

- **CAT-F40 [Done]** THE SYSTEM SHALL zoom the grids via `Ctrl +`/`Ctrl -`/
  `Ctrl 0` and `F12`/`F11`, clamped to `[MIN_ZOOM_FACTOR, MAX_ZOOM_FACTOR]`; when
  "remember size" is on, the zoom is persisted (clamped to the saved range) and
  restored (see [`persistence.spec.md`](persistence.spec.md) /
  [`settings.spec.md`](settings.spec.md)).
- **CAT-F41 [Done]** THE window SHALL be a resizable frameless popup with a
  minimum size (one category button + margins), draggable from its client area
  (`WM_NCHITTEST` → `HTCAPTION`), reflowing its grids on resize; its size is
  remembered when the setting is on. The remembered size SHALL be the size
  the window was **given** — at start, by the user from its frame, or by
  auto-fit (CAT-F43) — never the rect of a minimized or maximized window, nor
  a size it was made smaller to while the work area was smaller
  ([`taskbar.spec.md`](taskbar.spec.md) TBR-F30) — and on load a saved size
  smaller than the window's minimum at the smallest restorable zoom
  (`MIN_SAVED_ZOOM_FACTOR`) SHALL be ignored in favour of the default size.
  *(Amended 2026-10-10: the size was read with `GetWindowRect`, so exiting
  while the window was minimized from outside the app saved the minimized box,
  e.g. `160x28`, and the window opened that small from then on. The load-side
  check heals boards that already carry such a value. Amended 2026-12-16: it
  read "the window's **normal** (restored) size —
  `GetWindowPlacement().rcNormalPosition`", which, while another program's
  strip made the window shorter, was the shorter size; taskbar.spec.md
  AC-20.)*
- **CAT-F42 [Done]** THE SYSTEM SHALL hide the window (not destroy it) on `Esc`,
  on `WM_CLOSE`, and — WHEN the minimize-on-focus-loss setting is on — when it is
  deactivated to another process's window, notifying the main window each time.
  Showing the window SHALL restore it when it is minimized (`SW_RESTORE`,
  otherwise `SW_SHOW`), and a minimized window SHALL NOT count as visible
  (`IsVisible()`), so one press of the Categories button brings back a window
  minimized from outside the app (Win+M, a tool hiding windows) instead of
  hiding it. *(Amended 2026-10-10.)*
- **CAT-F43 [Done]** ON import, or WHEN the user double-clicks the category
  window's frame (`WM_LBUTTONDBLCLK`/`WM_NCLBUTTONDBLCLK`), THE SYSTEM SHALL
  auto-resize the window to fit the current categories/phrases: it computes the
  width/height needed to show all categories and the most-populated category's
  phrases without scrolling, grows columns before rows when that need exceeds a
  desired fraction of the screen (`DESIRED_WIDTH_RATIO`/`DESIRED_HEIGHT_RATIO`),
  and never exceeds `MAX_DESKTOP_WIDTH_USAGE`/`MAX_DESKTOP_HEIGHT_USAGE` of the
  work area of the window's monitor; the window keeps the edge that faces the
  taskbar in place — bottom edge for a bottom taskbar, top edge for a top or
  side taskbar, right edge for a right taskbar — and is kept inside the work
  area. Where the window first opens is owned by
  [`taskbar.spec.md`](taskbar.spec.md) TBR-F30. *(Amended 2026-10-11: the caps
  used the whole desktop and the window always kept its bottom edge, so on a
  top taskbar it grew up over the taskbar.)*

### 6.5.1 Right-click menu

- **CAT-F59 [Done]** WHEN the user right-clicks the window — a button or the
  background — or presses `Shift+F10` / the Menu key, AND
  `Show quick access buttons and menu` is on ([`settings.spec.md`](settings.spec.md)
  SET-F51), THE SYSTEM SHALL show a localized popup menu, in this order:
  the board title (CAT-F60) · *separator* · the entries for the button
  clicked, or for the background (CAT-F62) · *separator* · Paste `Ctrl+V` · *separator* ·
  Zoom out `F11` · Zoom in `F12` · Reset zoom `Ctrl+0` · *separator* · Help `F1` ·
  Settings `F2` · Gaze / Dwell-click `F3` · *separator* · Hide `Esc` ·
  Exit SimonSays…. Each entry SHALL do exactly what its shortcut does (Help,
  Settings, Gaze and Exit are posted to the main window as `ID_HELP_OPEN` /
  `ID_SETTINGS_OPEN` / `ID_DWELL_OPEN` / `ID_TRAY_EXIT`, so Exit asks first,
  SET-F33). Paste SHALL be greyed when no category is selected or the
  clipboard holds no text; each zoom entry SHALL be greyed when it would do
  nothing (at a zoom limit, or Reset at 100 %). The shortcut hints SHALL name
  the modifier as the keyboard does (`GetKeyNameText`, which reports `CTRL`,
  written `Ctrl` / `Strg`…), and
  an RTL language SHALL get a right-to-left menu (`TPM_LAYOUTRTL`). Opened
  from the keyboard, the menu SHALL appear at the focused button (else the
  window's corner). WHEN the setting is off, a right-click SHALL do what it
  did before (nothing).

  > *Two hooks.* Buttons and the keyboard produce `WM_CONTEXTMENU`, which a
  > button passes up to the window. The background does not: the client
  > area answers `WM_NCHITTEST` with `HTCAPTION` (CAT-F41), so a right-click
  > there is a caption click, and in testing it produced no
  > `WM_CONTEXTMENU` at all. The window therefore also opens the menu on
  > `WM_NCRBUTTONUP` over `HTCAPTION` (and swallows the matching
  > `WM_NCRBUTTONDOWN`). The menu uses
  > `TPM_RETURNCMD`, so its ids never pass through `WM_COMMAND` and cannot
  > collide with the button ids (CAT-N01). The menu is not reachable by gaze
  > (dwell only produces left-clicks), which is acceptable because every
  > entry has another path.
- **CAT-F62 [Done]** *(numbered out of range, after CAT-F61.)* WHEN the
  menu is opened on a category or phrase button THE SYSTEM SHALL add, for
  *that* button, in `F4`–`F8` order: Edit… `F4` · Move left `F5` · Move right
  `F6` · Add new category… / Add new phrase… `F7` · Export category… (category
  buttons only) · *separator* · Delete category… / Delete phrase… `F8`. Each
  SHALL call the index-based operation for the button (`EditCategory` /
  `EditPhrase`, `MoveCategoryOnePosition` / `MovePhraseOnePosition`,
  `AddAfterCategory` / `AddAfterPhrase`, `ExportCategories( L"", false, i )`,
  `DeleteCategory` / `DeletePhrase`), with the window kept visible while its
  dialog or prompt is open.
  - These calls can act on a button that is not the selection. The
    selection (highlight, shown phrases, `F4`–`F8` target) SHALL stay on its
    own category and phrase when items move, are added or are deleted around
    it; cancelling a dialog SHALL leave it unchanged. The Add/Edit dialog's
    title and label SHALL name the kind of item being edited, not the kind
    last selected (`ShowEditDialog( text, isCategory, add )`).
  - The button is found by its control id: `1000 + i` for category `i`,
    `2000 + i` for phrase `i` of the shown category. Opened from the
    keyboard, the target is the focused button, which is normally the
    selected category.
  - *Left* and *right* are on screen: under an RTL language Move left moves
    to the next position, as `F5` / `F6` do (CAT-F13/F23). Each SHALL be
    greyed when the button is already at that end.
  - The `F4`–`F8` hints SHALL be shown only when the button is the one those
    keys act on now (the last selection, CAT-F24); otherwise the entries show
    no key, so a hint never names a key that acts on something else.
  - Export category… SHALL ask the same "only this category?" question as
    `F10`, about the category clicked: Yes exports just that category, No the
    whole board.
  - Delete goes last, on its own, because it destroys data; it still asks
    first (CAT-F12/F22).
  - Labels: Edit, Move left / right and Export category are
    `CONTEXT_MENU_EDIT_ID` … `CONTEXT_MENU_EXPORT_CATEGORY_ID` (164–167);
    Add and Delete reuse the dialog titles `ADD_DIALOG_*_TITLE_ID` and
    `DELETE_*_CONFIRMATION_TITLE_ID`, each with `...` appended.
  WHEN the menu is opened on the background THE SYSTEM SHALL add only Add new
  category… (no hint: `F7` adds after the selection), which appends a category
  at the end. On an empty board it is the menu's only route to a first
  category.
- **CAT-F60 [Done]** THE menu's first entry SHALL show the board's `title`
  ([`board-style.spec.md`](board-style.spec.md) STY-F57), or
  `BOARD_INFO_UNTITLED_ID` ("Untitled board") when it has none, with `&`
  doubled, followed by the `...` of an entry that opens a box. THE entry
  SHALL never be wider than the widest other label, measured in the system
  menu font (a menu's label column is shared by every entry, and the
  shortcut column is added beside it, so this keeps the menu's width); a
  longer title is cut and ends in `…`
  before the `...`, with no emoji split and no trailing space, joiner or
  emoji selector. Choosing it SHALL
  show a message box (`BOARD_INFO_TITLE_ID`) with the full title, the
  credits (only when set), the language (native name), and the number of
  categories and phrases. The window SHALL stay visible while the box is
  open.
- **CAT-F61 [Done]** *(numbered out of range; Add/Edit and text preview
  dialogs.)* THE OK and Cancel buttons of `IDD_EDIT_DIALOG` and
  `IDD_TEXT_PREVIEW_DIALOG` SHALL be dwell-able `SSButton`s via
  `SSButton::ConvertDialogPushButtons` ([`ssbutton.spec.md`](ssbutton.spec.md)
  BTN-F75); OK stays the default button for Enter. Verified by BTN
  AC-18/AC-19. *(Added 2026-10-31.)*

### 6.6 Non-functional

- **CAT-N01 [Done]** Every clickable surface SHALL be an
  [`SSButton`](ssbutton.spec.md); category buttons carry command ids `1000+i`,
  phrase buttons `2000+i`, routed in `WM_COMMAND`.
- **CAT-N02 [Done]** All user-visible strings SHALL be localized via
  `GetLocalizedString` and F-keys SHALL reach the window even when a button has
  focus (SSButton forwards `VK_F1..VK_F24` to the parent — [`ssbutton.spec.md`](ssbutton.spec.md) BTN-F71).
- **CAT-N03 [Done]** Every model edit SHALL be persisted immediately via
  `RegistryManager::SaveCategoriesToRegistry(..., clearExisting=true, boardStyle)`
  (mechanism owned by [`persistence.spec.md`](persistence.spec.md)), **through
  the single `CategoryWindow::SaveCategories()` helper**, and its result SHALL
  be checked. IF the save fails THEN THE SYSTEM SHALL tell the user the change
  may be lost and how to keep a copy (`ERROR_SAVE_FAILED_MESSAGE_ID`, titled
  with `ERROR_TITLE_ID`).
- **CAT-N08 [Done]** THE save-failure warning SHALL appear at most once per run
  of consecutive failures, re-armed by the next successful save. A modal on
  every edit would be worse than useless for someone driving the board by gaze,
  while silence loses the user's words without telling them.

  > *Why this exists (2026-09-25).* All 11 call sites discarded the `bool`, so a
  > failed save was indistinguishable from a successful one. It was not the
  > cause of the long-phrase report that prompted the audit — that turned out to
  > be `CreateWindowEx` (BTN-F46) — but for four days a storage failure could
  > not have been told apart from a display failure, which is what made that
  > report so hard to place. The commented-out call in the `Ctrl + F8` path is
  > deliberately left as it is: that is a separate known defect with its own
  > `TODO` entry, not something to fold in here.
- **CAT-N04 [Done]** THE built-in default phrase sets
  ([`include/default_phrases.h`](../../include/default_phrases.h)) SHALL be
  authored in the order the user is meant to see them, following the ordering
  criteria in §8.4, and no category SHALL exceed the documented phrase ceiling
  (§8.4, criterion 5).
- **CAT-N05 [Done]** CAT-F50 SHALL be lossless with respect to what the user
  perceives: spoken output is unchanged (SAPI folds the same characters) and
  button layout is unchanged (`DT_WORDBREAK` already wraps). Normalizing on
  load therefore also migrates boards that already hold embedded newlines —
  the registry preserved them, which is how they survived long enough to break
  an export.
- **CAT-N07 [Done]** THE phrase model SHALL stay unbounded: storage, export and
  speech carry the full text. Only the *button label* is clamped
  ([`ssbutton.spec.md`](ssbutton.spec.md) BTN-F46), and `OnPhraseSelected`
  speaks from `m_categories[...].phrases[i].text`, never from the label, so the
  clamp cannot shorten what is spoken. THE window SHALL check
  `SSButton::Create`'s result: a phrase whose button fails to create is
  invisible and unselectable, and must not fail silently.
- **CAT-N09 [Done]** Bulk entry (CAT-F52/F54/F57) SHALL save through
  `SaveCategories()` (CAT-N03) **once** per accepted paste or file, never once
  per phrase, and rebuild the affected grid once.
- **CAT-N06 [Done]** An edit control SHALL neither cap what can be entered nor
  truncate what is read back. Each edit control the user types or pastes into
  (the main window's input box, the edit/add dialog, and the Settings default
  text) SHALL be sent `EM_SETLIMITTEXT(0)` after creation, and its contents
  SHALL be read with `ReadEditControlText`, sized from the control.

  > *Two separate caps, found a day apart (2026-09-24).* Reading used a fixed
  > `wchar_t[1024]`, cutting a pasted paragraph at 1023 characters. Lifting that
  > exposed the second: an edit control's own default limit, measured at exactly
  > **30,000 characters** — pasting a 90,447-character clipboard left the first
  > 30,000 and dropped the rest, before any of our code ran, so neither
  > `ReadEditControlText` nor CAT-F50 ever saw the missing text. The limit is
  > lifted rather than reported because it can only be lifted safely now:
  > before [`persistence.spec.md`](persistence.spec.md) REG-F41, a phrase that
  > long would have made its whole category vanish on the next load.

## 7. Architecture & components

### 7.1 Files

| File | Responsibility |
|---|---|
| [`include/CategoryWindow.h`](../../include/CategoryWindow.h) | `CategoryWindow` class, layout metrics, member state. |
| [`src/CategoryWindow.cpp`](../../src/CategoryWindow.cpp) | Window proc, grid build/layout, selection, CRUD + reorder, edit dialog, zoom, icon application, import/export entry points. |
| [`src/utils.cpp`](../../src/utils.cpp) | `Serialize`/`Deserialize` of categories & phrases, `PhraseToButtonText`, `SerializeCategoryWithStyle` / `ParseCategoryData`. |
| [`include/stdafx.h`](../../include/stdafx.h) | `Category` / `Phrase` structs and the separator constants. |
| [`src/MainWindow.cpp`](../../src/MainWindow.cpp) | Hosts the window, receives `SetEditControlText`, auto-speaks on select. |

### 7.2 Structure

- **`CategoryWindow`** owns the popup `HWND`, the two `std::vector<SSButton>`
  grids, the in-memory `std::vector<Category>`, selection indices, per-role fonts,
  and the zoom factor. It is created by and calls back into `MainWindow`.
- **Layout** is centralized in `LayoutCalcs()` (columns, margins, separator/strip
  geometry) and applied by `RefreshLayout()` / `CreateCategoryButtons()` /
  `CreatePhraseButtons()`.
- **Serialization helpers** in `utils.cpp` are shared with the registry and the
  `.ssc`/`.ssz` carriers, keeping the marker grammar in one place.

### 7.3 Dependency / layering

- Depends on `SSButton`, `RegistryManager`, `utils`, `BoardStyle`, and localization.
- Delegates: playback/lookup → `sound`; storage → `persistence`; bundling →
  `import-export`; styling → `board-style`.

## 8. Detailed design

### 8.1 Marker grammar (single source in `stdafx.h`)

| Marker | Const | Meaning |
|---|---|---|
| `##` | `ICON_SEPARATOR` | icon ⇢ name/text separator (first occurrence) |
| `::` | `AUDIO_FILE_SEPARATOR` | phrase → audio suffix; category → style suffix |
| `\|` | `CATEGORY_PHRASE_SEPARATOR` | joins phrases within a category's stored data |
| `♫` | `SOUND_NOTE_DELIMITER` | wraps an audio reference on a button / in the input box |

`DeserializePhrase` splits `<icon>##<text>::<audio>`: `##` first (icon vs rest),
then `::` (text vs audioFile). `SerializePhrase` reverses it. `PhraseToButtonText`
returns `text` for a text phrase and `♫<text>♫` for an audio phrase.
`DeserializeCategory` splits `<icon>##<name>::<style>`; `SerializeCategory` (the
value **name**) omits the style, while `SerializeCategoryWithStyle` (the edit
field) includes it.

### 8.2 Selection & F-key routing

`m_categorySelectedLast` records whether a category or a phrase was last touched;
the F-key handlers branch on it so the same F4/F5/F6/F7/F8 serve both contexts.
Edit/Add/Move/Delete each re-serialize and call `SaveCategoriesToRegistry`, and
temporarily disable minimize-on-focus-loss while a modal dialog/prompt is open.

### 8.3 Icon application

`SetSSButtonIcon` (file-scope helper) applies an icon string to a button: a `.`
means a file (rendered only for a supported extension — `HasSupportedIconExt`:
`.ico`/`.png`/`.jpg`/`.jpeg` — resolved against the icon folders; else
`NoIcon()`); no `.` means an emoji. Icons are applied **after** button creation
(`UpdateButtonIcons` / `UpdatePhraseButtonIcons`) to avoid a paint delay while
the grid is being built.

### 8.4 Default phrase-set ordering criteria

[`persistence.spec.md`](persistence.spec.md) (REG-F20 / REG-F32) owns *when*
and *how* the built-in sets are seeded and the fact that they never overwrite
existing phrases. This section owns *how they are ordered*, because a button's
position in the grid is a categories/phrases design concern, not a storage one.

**Position is access cost.** The window has no scrolling (CAT-F01/F43), so
every default phrase sits at a fixed distance from the user's starting point.
Under keyboard navigation that distance is keystrokes; under dwell / gaze
([`dwell.spec.md`](dwell.spec.md)) it is dwell time plus the physical effort of
moving and holding a gaze point. Ordering the defaults is therefore a
usability decision with a measurable cost, and it is made against these
criteria:

1. **Frequency × criticality first.** Within every category, phrases are
   grouped into blocks ordered by how often they are said *and* how badly a
   late arrival hurts. Frequency normally wins (an everyday care request
   outranks a rare formality); criticality overrides it where a delay is
   dangerous (Emergency precedes Care & Comfort despite being far rarer, and
   inside Emergency the airway block precedes the calls to make).
2. **Named blocks, not flat lists.** Each category's block structure is
   explicit, so a later edit can place a new phrase by rule instead of
   appending it. The block names and their order are listed in the table
   below.
3. **Parallel across languages.** Every language carries the same categories
   in the same order and the same blocks in the same order. Phrase *counts*
   may differ by one or two where a language genuinely merges or splits a
   concept — e.g. languages whose evening and night greetings coincide, or
   Spanish keeping both `Perdón` (apology) and `Lo siento` (sympathy) — but
   the block structure never differs.
4. **Stability after a release.** Users build motor memory for button
   positions, so the order is kept stable once a version ships. Reordering is
   acceptable only as part of a deliberate content revision, and is harmless
   to existing users in practice because edits here reach new installs only
   (REG-F20).
5. **A phrase ceiling of 24.** The window reserves room for the
   most-populated category and never scrolls (CAT-F43), so growing any
   category past the current largest one enlarges the window for *every*
   category. What costs a row is the row count, not the phrase count: at
   three or more columns 22, 23 and 24 phrases fill the same number of rows
   (8 at three columns, 6 at four, 5 at five, 4 at six), so the ceiling is
   24; only a two-column window would gain a row. No category may exceed 24
   without a deliberate decision to enlarge the window.
6. **No duplicates in the conversational categories.** A phrase may not
   appear twice across Frequent Greetings, Conversation Phrases, Care &
   Comfort, Social Phrases and Business Phrases — under dwell a duplicate is
   a button paid for twice. Emergency, Health, Family & Home, Time & Date and
   Travel are exempt: they are opened *for* a situation and stay
   self-contained, so they may repeat a general phrase (Emergency's "Help",
   Travel's "I don't understand") rather than send the user to another
   category mid-situation.

**Category order** (identical in every language), and the blocks within each:

| # | Category | Blocks, in order |
|---|---|---|
| 1 | Frequent Greetings | first contact (led by the partner-instruction phrase) · time of day · second-turn greetings · closings |
| 2 | Conversation Phrases | core responses (yes/no/OK/maybe) · urgent need · pace, repair & comprehension · reactions · politeness · prompting the partner |
| 3 | Emergency Phrases | summon · airway & breathing · direct a bystander to call · injury · scene hazards · orientation |
| 4 | Care & Comfort | body needs · comfort & position · face & small assists · temperature · rest · environment |
| 5 | Health Phrases | requests that start care · pain · symptoms by urgency · standing facts for a clinician · partner instruction · resolution & orientation |
| 6 | Family & Home | people (vocatives) · bonds · presence requests · coming & going · household questions · home environment · closing |
| 7 | Social Phrases | answering "how are you?" · stance · reactions · bonds · opting out · occasions |
| 8 | Time & Date | questions · relative answers · parts of today · calendar |
| 9 | Business Phrases | is the audio working · claiming the floor · moving the meeting · courtesy & follow-through |
| 10 | Travel Phrases | opening with a stranger · bathroom · access · assistance & device power · getting around · transactions |
| 11 | Sounds | attention · conversational reactions · effects |

Rationale for the category order itself: the social core comes first because
it is used in every interaction; Emergency sits immediately after it so it is
reachable in the fewest selections; Care & Comfort follows Emergency because
it is the highest-frequency content on the board for a user dependent on a
caregiver, and it sits beside Health so a user in distress finds both
together; the situational categories trail; Sounds is a fixed endpoint.
Politeness has no category of its own — it lives in Conversation Phrases.

Two conventions constrain the phrase *text* rather than its position, and are
recorded here so they survive translation work:

- **Form of address.** In languages distinguishing familiar from formal, the
  addressee decides: Frequent Greetings, Conversation Phrases, Care & Comfort,
  Family & Home and Social Phrases address family and carers and use the
  familiar form; Emergency, Health, Business and Travel address strangers and
  professionals and use the formal one. The partner-instruction phrase in
  Frequent Greetings is the documented exception — said to a stranger, so
  formal inside an otherwise familiar category.
- **Gendered forms** follow each language's own existing convention in the
  data file rather than a project-wide rule.

The block structure above is restated, at phrase-level detail, in the header
comment of [`include/default_phrases.h`](../../include/default_phrases.h) for
whoever edits the data. If the two ever diverge, this section is the intent
and the header comment is the copy to correct.

> Authoring note: `default_phrases.h` (like `localized_strings.h`) carries a
> UTF-8 BOM, and the project passes no `/utf-8` compiler flag — the BOM is
> what makes MSVC read its non-ASCII literals correctly. A whole-file rewrite
> that drops it still compiles and silently corrupts every non-ASCII phrase.

## 9. Data model & persistence

- `Phrase{ std::wstring text, icon, audioFile }` and
  `Category{ std::wstring name, icon, style; std::vector<Phrase> phrases }`
  ([`stdafx.h`](../../include/stdafx.h)). `Category::style` is owned by
  [`board-style.spec.md`](board-style.spec.md).
- Categories/phrases persist per language in the registry; the storage rules,
  value layout, first-run defaults, and the non-overwrite policy are owned by
  [`persistence.spec.md`](persistence.spec.md). This module edits the in-memory
  model and requests a save after each change; it does not own the storage.

## 10. Key interfaces

```cpp
// CategoryWindow (host-facing subset)
void UpdateCategories( const std::vector<Category> & categories,
                       std::wstring language, int selectedCategory = -1,
                       const std::wstring & boardStyle = L"" );
void Show(); void Hide(); bool IsVisible();
void EditLastSelection(); void AddAfterSelection();
void MoveSelection( int delta );        // -1 previous / +1 next
void DeleteLastSelection();
// Index-based: the item at the index given (the *Selection calls pass the selection's)
void EditCategory( int c );              void EditPhrase( int c, int p );
void AddAfterCategory( int c );          void AddAfterPhrase( int c, int p ); // -1 = at the end
void MoveCategoryOnePosition( int c, int delta );
void MovePhraseOnePosition( int c, int p, int delta );
void DeleteCategory( int c );            void DeletePhrase( int c, int p );
void ImportCategories( std::wstring filePath = L"" );   // → import-export
void ExportCategories( std::wstring filePath = L"", bool quiet = false,
                       int categoryIndex = -1 );        // → import-export
void ZoomIn(); void ZoomOut(); void ResetZoom();

// utils.cpp — marker (de)serialization
std::wstring SerializeCategory( const Category & );            // "<icon>##<name>" (value name)
std::wstring SerializeCategoryWithStyle( const Category & );   // + "::<style>" (edit field)
Category     DeserializeCategory( const std::wstring & );
std::wstring SerializePhrase( const Phrase & );               // "<icon>##<text>::<audio>"
Phrase       DeserializePhrase( const std::wstring & );
std::wstring PhraseToButtonText( const Phrase & );            // text or ♫text♫
```

## 11. UI specification

A frameless, layered, top-most popup (`WS_POPUP | WS_THICKFRAME`,
`WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW`), DWM-rounded, tinted to the
taskbar/board background, positioned above the main window. Top→bottom: the
**category grid**, a **separator strip** with a centered hint/caption
(shortcuts hint by default; a board `caption` overrides it — see
[`board-style.spec.md`](board-style.spec.md)), then the **phrase grid** of the
selected category. Add/Edit share one dialog (`IDD_EDIT_DIALOG`) whose title/
labels switch between category and phrase; bulk entry uses a separate
read-only preview (`IDD_TEXT_PREVIEW_DIALOG`, CAT-F55); Delete/overwrite use localized
Yes/No message boxes. The window is shown only after the grid is populated (to
avoid an empty-window flash).

### 11.1 Accelerators (handled in `CategoryWindow::WindowProc`)

| Key | Action |
|---|---|
| `F4` | Edit selection (CAT-F11 / F21) |
| `F5` / `F6` | Move selection previous / next (CAT-F13 / F23) |
| `F7` | Add after selection (CAT-F10 / F20) |
| `F8` | Delete selection (CAT-F12 / F22) |
| `F9` / `F10` | Import / Export → [`import-export.spec.md`](import-export.spec.md) |
| `F11` / `F12` | Zoom out / in |
| `Ctrl +` / `Ctrl -` / `Ctrl 0` | Zoom in / out / reset |
| `Ctrl F4` | Edit the board style (`EditBoardStyle`): the style is shown one `property:value;` per line in the edit dialog, applied on OK, then a "Board Style Changed" OK/Cancel box offers to revert (OK reverts) → [`board-style.spec.md`](board-style.spec.md) |
| `Ctrl F8` | Delete all categories (`DeleteAllCategories`) after two confirmations |
| `Ctrl V` / `Shift Insert` | Add the clipboard's paragraphs as phrases after a preview (CAT-F52/F53) |
| *(drop files)* | `.txt` → a new category after a preview; `.wav`/`.mp3` → sound phrases after a preview, files copied to the board's resource folder (CAT-F57/F58); `.ssc`/`.ssz` → asks, then imports as `F9` (CAT-F54, PORT-F15) |
| `Esc` | Hide the window |
| *(right-click)* / `Shift F10` / Menu key | The right-click menu, when `Show quick access buttons and menu` is on (CAT-F59/F60) |

(The main window owns `F1`/`F2`/`F3` via `IDR_MAINACCEL`; F-keys and the paste
chords reach this window from focused buttons through SSButton's forwarding,
BTN-F71.)

## 12. Configuration & tuning constants (single source of each)

| Constant | Value | Where |
|---|---|---|
| Category/phrase button width · height · margin | 120 · 40 · 10 px | [`CategoryWindow.h`](../../include/CategoryWindow.h) |
| Default window height | 494 px | `CategoryWindow.h` `m_default_window_height` |
| Zoom min · max · step | 0.5 · 2.0 · 0.1 | `CategoryWindow.cpp` |
| Saved-zoom clamp | 0.8 – 1.5 | `CategoryWindow.cpp` |
| Auto-resize max desktop usage (width · height) | 0.6 · 0.8 | `CategoryWindow.cpp` `MAX_DESKTOP_WIDTH_USAGE`/`MAX_DESKTOP_HEIGHT_USAGE` |
| Auto-resize desired-fit ratio (width · height) | 0.6 · 0.8 | `CategoryWindow.cpp` `DESIRED_WIDTH_RATIO`/`DESIRED_HEIGHT_RATIO` |
| Layered-window alpha | 239 | `CategoryWindow.cpp` `SetLayeredWindowAttributes` |
| Command id ranges | categories `1000+i`, phrases `2000+i` | `CategoryWindow.cpp` |
| Edit dialog text read | sized from the control (`ReadEditControlText`, CAT-N06) | `CategoryWindow.cpp` `EditDialogProc` |
| Preview row length (display only) | 300 chars + `…` | `CategoryWindow.cpp` `TEXT_PREVIEW_MAX_ROW_LENGTH` |
| Icon search folders | board resource subfolder, `%LocalAppData%\SimonSays\resources`, `%LocalAppData%\SimonSays`, working dir, `<exe dir>\resources`, exe dir — same order as sounds | `CategoryWindow.cpp` `RebuildResourceSearchFolders` (→ [`sound.spec.md`](sound.spec.md) SND-F10) |
| Markers | `##` `::` `\|` `♫` | [`stdafx.h`](../../include/stdafx.h) |

## 13. Diagnostics

N/A — no diagnostic dump of its own (SSZ import notes go to `OutputDebugString`;
see [`import-export.spec.md`](import-export.spec.md)).

## 14. Edge cases & error handling

- Empty selection / out-of-range indices: ops guard on `m_selectedCategoryIndex`
  / `m_selectedPhraseIndex` and no-op when invalid.
- Duplicate or `$$`-prefixed category name on add/edit → rejected (CAT-F14).
- Deleting the last category leaves the phrase grid empty until a category is
  re-selected.
- Icon file that is missing or not a supported format (`.ico`/`.png`/`.jpg`) →
  no icon shown (CAT-F31); a corrupt image file also degrades to no icon
  ([`ssbutton.spec.md`](ssbutton.spec.md) BTN-F14).
- Category name containing `::` is split at the first `::` as a style suffix — a
  pre-existing ambiguity noted in [`board-style.spec.md`](board-style.spec.md) §14.
- Zoom is reset to 1.0 on `UpdateCategories` when categories are (re)loaded and
  the prior zoom ≠ 1.0, to avoid an unpleasant scale after a data change.
- Very large phrase sets are bounded by the registry value buffer — see the
  limitation in [`persistence.spec.md`](persistence.spec.md).

## 15. Acceptance criteria (testable)

Reverse-engineered from shipping behavior; **[Pass]** reflects the code path.

- **AC-1 (CAT-F01/F02) [Pass]** Categories render on top, phrases below; clicking
  a category swaps the phrase grid and marks the category selected.
- **AC-2 (CAT-F03) [Pass]** Clicking a text phrase loads its text into the input
  box; an audio phrase loads `♫<file>♫`; with immediate-speak on, it speaks at once.
- **AC-3 (CAT-F10/F12/F14) [Pass]** F7 adds a category (seeded with a default
  phrase) after the selection; F8 deletes it with its phrases after confirmation;
  a duplicate / `$$` name is rejected.
- **AC-4 (CAT-F20/F21/F22) [Pass]** F7/F4/F8 add/edit/delete a phrase in the
  selected category, with the edit field showing `<icon>##<text>::<audio>`.
- **AC-5 (CAT-F13/F23) [Pass]** F5/F6 reorder the selected category or phrase and
  the change persists; direction mirrors under RTL.
- **AC-6 (CAT-F30–F32) [Pass]** `👍##Hi::a.wav` yields icon 👍, button label
  `♫Hi♫`, audio `a.wav`; an unsupported dotted icon (e.g. `.gif`) shows nothing;
  an emoji icon (no dot) renders.
- **AC-9 (CAT-F31) [Pass]** `smile.png##Greetings` on a category (and a
  `.png`/`.jpg` icon on a phrase) renders the image on the button, resolved via
  the icon search folders — same lookup as `.ico`. *(Verified manually on
  `x64\Release`, 2026-07-11.)*
- **AC-7 (CAT-F33) [Pass]** `X##Name::background:#FFD966;` on a category sets its
  **style** (not audio) and the stored value name stays style-free.
- **AC-8 (CAT-F40/F41/F42) [Pass]** Ctrl +/–/0 and F11/F12 zoom within clamps;
  the window reflows on resize, drags from its body, and hides on Esc / focus loss.
- **AC-10 (CAT-F43) [Pass]** Double-clicking the category window's frame
  resizes it to fit the current categories/phrases; the result never exceeds
  the desktop-usage caps, and additional columns are used before additional
  rows when the desired fit doesn't leave enough vertical room. *(Verified
  manually on `x64\Release`, 2026-08-20.)*
- **AC-11 (CAT-N04) [Pass]** Every language in
  `DEFAULT_FREQUENT_PHRASES_CATEGORIES_ALL_LANGUAGES` carries the same 11
  categories in the §8.4 positional order, no category exceeds 24 phrases, and
  no phrase is repeated across the five non-exempt categories. *(Machine-checked
  by parsing the header, 2026-09-12: 18 languages × 11 categories, max 22,
  zero duplicates, plus token-grammar checks — no empty tokens, no stray `##`,
  no `::` outside Sounds, all 14 `.wav` names present per language. Seeding
  verified by clearing `HKCU\SOFTWARE\SimonSays\Phrases\<Language>` for English
  and Spanish and relaunching `Release\SimonSays.exe`, 2026-09-12.)*
  Block order **within** each category is a review criterion, not a mechanically
  checkable one — it is verified by reading the data against §8.4.
- **AC-12 (CAT-F50/F51, CAT-N05/N06) [Pass]** Pasting a
  hard-wrapped paragraph into the edit/add dialog yields one single-line phrase,
  visible as such in the dialog and the phrase list before saving, and it
  survives save → restart → `F10` export → `F9` import unchanged; `|`, `##`,
  `::` and `♫` in the text are left alone; no punctuation appears that the user
  did not type. *(The fold itself is harness-verified 2026-09-24 — 18 cases over
  the shipping `NormalizePhraseText` body: LF/CR/CRLF/TAB, leading/trailing
  trims, run collapsing, the Unicode space separators, delimiters and sound
  markers untouched, no punctuation invented. The end-to-end path was then
  exercised on a real board 2026-09-25: a 90,297-character paste stored with
  zero CR/LF remaining, survived a restart, and exported through `F10` intact —
  the registry value and the exported `.ssc` agree character for character
  (272,609 + the `Reunión=` prefix = 272,617). The `F9` re-import leg was not
  separately observed.)*
- **AC-13 (CAT-N07, BTN-F46) [Pass]** A phrase far longer
  than a button can show still gets a button, with a clamped label; selecting it
  speaks the **full** text and `F10` exports all of it. *(Verified 2026-09-25
  that the shipping `ClampButtonText` turns 90,297- and 272,609-character labels
  into 1024 characters plus an ellipsis and that `CreateWindowEx` then succeeds,
  where the unclamped strings returned NULL. Confirmed on the real 20-phrase
  `Reunión` board 2026-09-25: before the clamp three of its phrases had no
  button at all despite round-tripping through registry and `.ssc` intact;
  after it they appear and behave.)*
- **AC-14 (CAT-N03/N08) [Pass]** WITH saving forced to fail, the first edit
  raises one localized warning naming `F10` as the way to keep a copy, further
  edits stay silent, and a later successful save re-arms the warning. All 18
  languages carry `ERROR_SAVE_FAILED_MESSAGE_ID`. AND normal editing SHALL
  raise no warning at all. *(Two of the three legs are verified 2026-09-25:
  string coverage — `find_pending_translations` reports 0 missing across all 18
  tables — and no false positives, confirmed by editing a real board through the
  normal paths with no message shown. The forced-failure leg passed on
  2026-11-02 with the phrases key denied write: warn-once and re-arm were both
  observed.)*
  *(Forced-failure leg Pass 2026-11-02, scripted on `Release\SimonSays.exe`:
  with SetValue / CreateSubKey / Delete denied on `\Phrases\Spanish`, the
  first phrase move showed the Spanish warning naming `F10`, the next two
  moves stayed silent; after removing the deny a move saved silently, and
  with the deny back the next move warned again. The deny was removed and
  the board restored afterwards.)*

- **AC-15 (CAT-F52/F53/F55, CAT-N09) [Pass]** Selecting a phrase and
  pressing `Ctrl+V` with three blank-line-separated paragraphs on the clipboard
  (one of them hard-wrapped) shows a preview titled with `(3)` listing three
  single-line phrases; `OK` inserts them after the selected phrase, in order,
  and saves; `Cancel` changes nothing. With only a category selected they go
  to the end. *(The splitter is harness-verified 2026-10-09 over the shipping
  `SplitTextIntoParagraphs` / `NormalizePhraseText` bodies — 11 cases: empty,
  blank-only, LF/CRLF/lone CR, blank runs, whitespace-only separator lines,
  leading/trailing blanks, markers kept, no punctuation invented. Then driven
  on `Release\SimonSays.exe` (Spanish board) 2026-10-10: with `¡Hola!`
  selected, a three-paragraph paste (one hard-wrapped, one `👍##`) previewed as
  `(3)` against `'Saludos Frecuentes'`; `Cancel` left the grid unchanged; `OK`
  inserted the three right after `¡Hola!`, in order, with the 👍 icon, focused
  the last one, left the input box untouched, and the registry value matched.
  With only `Sonidos` selected, two phrases were appended at its end. A
  blank-only paste raised the "no phrases found" message and changed nothing.)*
- **AC-16 (CAT-F54/F56) [Pass]** Dropping `Shopping.txt` (UTF-8 without
  BOM, accented text) creates a "Shopping" category after the selected one, with
  accents intact; UTF-16 and ANSI files behave the same; a non-`.txt` file is
  ignored; dropping two files shows two previews. *(Decoding is harness-verified
  2026-10-09 over the shipping `ReadTextFile` — 6 cases: UTF-8 with/without
  BOM, UTF-16 LE/BE BOM, ANSI 1252, empty file. The in-app drops were driven
  2026-10-10 by a genuine OLE `DoDragDrop` of a file list released over a
  *phrase button*, so the shell's walk up to the window's
  `WS_EX_ACCEPTFILES` is covered too: `Compra.txt` (UTF-8, no BOM) became a
  `Compra` category after `Sonidos` with accents intact; a three-file drop of
  `Ansi1252.txt`, `Ignorado.md` and `Unicode16.txt` raised exactly two
  previews in order — the `.md` was ignored — and cancelling the first while
  accepting the second created only `Unicode16`, with `—` and `ñ` intact. An
  unreadable path raised the "no phrases found" message. A drag from Explorer
  itself was not performed — the test tooling cannot drag from the shell — but
  it reaches the window through the same OLE path.)*
- **AC-17 (CAT-F56) [Pass]** Dropping a file whose name matches an existing
  category, or `$$x.txt`, shows the name-conflict message and changes nothing;
  a `.txt` with only blank lines shows the "no phrases found" message. All 18
  languages carry the six `TEXT_PREVIEW_*` strings. *(Driven 2026-10-10:
  re-dropping `Compra.txt` raised the localized name-conflict message, and
  `Vacio.txt` — blank lines only — the "no phrases found" message, both in one
  drop; nothing changed. String coverage: the six ids were added to all 18
  tables in one scripted pass, checked by count.)*

- **AC-18 (CAT-F41/F42) [Pass]** A category window minimized from outside the
  app comes back at its normal size with **one** click on the Categories
  button, and a second click still hides it; exiting while it is minimized
  saves its normal size, not the minimized box; a hand-set `160x28` in
  `LastRun\Category Window Size` opens at the default size. *(Driven on
  `Release\SimonSays.exe` 2026-10-10 with `Autoresize Category Window` off so
  the default size was observable: `160x28` → opened at 414×494; minimized
  via `ShowWindow(SW_MINIMIZE)` and exited → `414x494` saved; one click
  restored it, the next hid it. Registry restored from backup afterwards.)*

- **AC-19 (CAT-F54, PORT-F15) [Pass]** Dropping board files on the window asks
  about each one, in drop order alongside any `.txt`, and imports on Yes
  exactly as `F9` would. *(Driven on `Release\SimonSays.exe` 2026-10-10 with
  the OLE drag helper, Spanish board: `Uno.ssc` → "Import 'Uno.ssc'?" — No
  left the board unchanged, Yes ran the normal import and added the category;
  the whole-board `Tablero.ssz` → No left the board, `backup.ssz` and the
  resource folders byte-for-byte unchanged, Yes went on to the board-style
  question, replaced the board, rewrote `backup.ssz` and showed the success
  message with the board title; an English board → Yes, then refused by the
  PORT-F14 language check; a mixed drop of `Nota.txt` + `Dos.ssc` showed the
  `.txt` preview first, then the import question, then the overwrite question
  for the existing `Cat A`, and saved both. Registry and `backup.ssz` restored
  afterwards.)*
- **AC-20 (CAT-F57/F58) [Pass]** Dropping sound files adds sound phrases after
  one preview and copies the files into the board's resource folder without
  overwriting anything. *(Driven on `Release\SimonSays.exe` 2026-10-30 with
  the OLE drag helper, Spanish default board (titled, so its folder is
  `resources\SimonSays_0.7_frases_predeterminadas_(Español)`): a drop of
  `Timbre prueba.wav` + `Nota.mid` + `Pitido.mp3` showed one preview `(2)` —
  `♫Timbre prueba♫ (Timbre prueba.wav)`, `♫Pitido♫ (Pitido.mp3)`, the `.mid`
  ignored; `Cancel` copied and added nothing; `OK` copied both byte-identical
  into the board folder and appended the two phrases (no phrase selected);
  activating `♫Timbre prueba♫` read the copied `.wav` (last-access time).
  Re-dropping the same `Timbre prueba.wav` together with a *different* file of
  that name reused the first and copied the second as
  `Timbre prueba (2).wav`, leaving the original untouched, both phrases
  inserted after the activated phrase. On a style-less board the copy went to
  `resources\`. A copy forced to fail (a folder named `Fallo.wav` in the
  target) showed the localized message naming the file while the other file
  was still added. Registry, `backup.ssz` and the resources folder restored
  afterwards.)*

- **AC-21 (CAT-F59/F60, SET-F33) [Pass]** With the setting on, a
  right-click on a phrase button, a category button and the background each
  opens the menu in the documented order; every entry does what its
  shortcut does; Paste is greyed with an empty clipboard; Zoom in is greyed
  at 200 % and Reset at 100 %; the first entry reads the board title, or
  "Untitled board", and opens the information box; `Shift+F10` opens it at
  the focused button; Arabic shows it right-to-left; Exit asks, No keeps
  running, Yes exits; with the setting off, a right-click shows nothing.
  *(Driven on `Release\SimonSays.exe` 2026-10-30, Spanish default board:
  phrase and category buttons opened the menu at once; the **background did
  not** on the first build — fixed with the `WM_NCRBUTTONUP` hook above and
  re-verified. The same pass changed the hint from the keyboard's `CTRL` to
  `Ctrl` and dropped a doubled `……` on the cut title. Board entry → box
  "SimonSays 0.7 frases predeterminadas (Español) / Créditos: SimonSays /
  Idioma: Español / Categorías: 11 / Frases: 197". Empty clipboard → Paste
  grey; 12× `F12` → Zoom in grey, Reset enabled; Reset from the menu → back
  to 100 %, Reset grey. `Shift+F10` opened the menu (no export) at the window
  corner, and at the `Salud` button once it had focus — `Tab` does not move
  focus between buttons in this window, so the corner is the usual keyboard
  case. Paste → the preview `(2)` (cancelled, nothing added); Settings,
  Gaze / Dwell-click and Hide each did their job; Help shares the
  Settings/Gaze path and was not opened. Setting off → no menu from a
  button, the background or `Shift+F10`, and no 📂/⚙️ in the bar; the
  renamed checkbox fits the dialog. Arabic: menu mirrored (labels right,
  shortcuts left), untitled board → "لوحة بلا عنوان..." → an RTL box with no
  credits line, `العربية`, 11 / 206. Registry restored from a backup
  afterwards.)*
  A long title (Latin 120 characters, emoji, CJK) is cut with `…` and the
  menu is no wider than with "Untitled board"; a short title shows in full;
  Arabic is still right-to-left. *(Driven 2026-10-31 on `Release\SimonSays.exe`,
  menu window rect read from outside: Spanish untitled / "Mi tablero" /
  120-character Latin / emoji with ZWJ families / CJK → all 289 px, entries
  "Tablero de comunicaci…...", "👋🏻🗣️🚨🤲🏥🏠👥…...", "老人院沟通板第二层…...";
  Arabic untitled and a long Arabic title → both 266 px, "لوحة التواصل لدار
  رع…...". A first build that budgeted label + shortcut per row was 10–15 px
  wider: a menu's label column is shared, so only labels count. Registry
  restored to the backup, no differences.)*

- **AC-22 (CAT-F62) [Pass]** With a category and one of its phrases
  selected:
  - Right-click a *different* category, then a *different* phrase, and run
    each entry: Edit, Move left / right, Add new, Export category (category
    only) and Delete act on the button clicked. The selection stays on its
    own category and phrase (highlight, phrases shown, main window text), and
    nothing crashes.
  - Repeat on the selected category and on the selected phrase: the same
    entries now show `F4`–`F8`, and they did not on the other buttons.
  - Move left is greyed on the first button and Move right on the last; in
    Arabic both are mirrored and still move the way their label says on screen.
  - Export category asks about the category clicked, not the selected one;
    Yes writes only that category.
  - The background shows only Add new category…, which appends one at the
    end, including on an empty board.
  - Cancelling any dialog changes nothing; `F4`–`F8` behave as before.

  *(Verified 2026-11-02, Release Win32, Spanish board, menus opened with
  `WM_CONTEXTMENU` on each button and read back through `MN_GETHMENU`;
  selection read from the flat category button, the phrase order and the main
  window's text. With Emergencia selected: Move right on the category before
  it kept the highlight on Emergencia and `F6` then moved Emergencia; Add new
  category… on the background appended at the end; Add after the first
  category (starting a new row) and Delete of it both kept the highlight on
  Emergencia. With `¡Buenas!` selected: Move right on an earlier phrase,
  Edit on `¡Hola!` (main window kept `¡Buenas!`), Add after `¡Hola!` (new
  phrase selected), then Delete of it with `¡Buenas!` re-selected: `F6`
  still moved `¡Buenas!` each time, and the phrase icons stayed. Hints:
  `F5`–`F8` shown on the selected phrase, none on other buttons; Move left
  greyed on the first category. Export category… on Emergencia with Saludos
  selected asked about "Frases de Emergencia". Cancelling Add / Edit on a
  phrase with a category selected, and on a category with a phrase selected,
  changed nothing and `F6` still moved the selection. This run found the
  dialogs titled by the last selection ("Agregar nueva categoría" for a
  phrase); fixed by passing the kind to `ShowEditDialog`, after which all
  four titles were right. Arabic: on the first category Move left was enabled
  and Move right greyed; Move left moved it from x=287 to x=152 and the
  highlight followed its category. Empty board (new empty French key): the
  background menu offered Add new category… with Paste greyed, and the first
  category was created selected with its default phrase. Registry restored
  to the backup, no differences.)*

Build gate: Debug **and** Release Win32 compile clean.

## 16. Implementation status matrix

| Area | Status | Notes |
|---|---|---|
| Browse categories/phrases | ✅ Done | Two grids, width-reflow, RTL mirror |
| Category CRUD + reorder | ✅ Done | F7/F4/F8/F5/F6; dup + `$$` rejection |
| Phrase CRUD + reorder | ✅ Done | F7/F4/F8/F5/F6 || Text normalization on entry | ✅ Done | CAT-F50/F51; `NormalizePhraseText`; harness-verified 2026-09-24, confirmed on a real board 2026-09-25 (AC-12) |
| Save-failure reporting | ✅ Done | CAT-N03/N08; all 10 active edit paths route through `SaveCategories()`; no false positives in normal use 2026-09-25; warn-once and re-arm observed with the key denied write 2026-11-02 (AC-14 Pass) |
| `##` icon parsing | ✅ Done | emoji vs file (`.ico`/`.png`/`.jpg`); folder lookup |
| `::` inline-audio parsing | ✅ Done | phrase audio; `♫text♫` label |
| Category `::` style suffix | ✅ Done | routed to board-style |
| Immediate-speak-on-select | ✅ Done | via `SetEditControlText` |
| Zoom / resize / hide shell | ✅ Done | clamps, remember-size (normal size only), focus-loss hide, restore when minimized (AC-18) |
| Auto-fit window sizing | ✅ Done | on import + double-click frame; work-area caps; anchored edge follows the taskbar (verified on every edge 2026-10-11, taskbar.spec.md AC-12) |
| Sound files on drop (`.wav`/`.mp3`) | ✅ Done | CAT-F57/F58; one preview per drop, never-overwrite copy into the board's resource folder; AC-20 driven 2026-10-30 |
| Board files on drop (`.ssc`/`.ssz`) | ✅ Done | CAT-F54 / PORT-F15; each dropped board is confirmed, then imported as `F9`; AC-19 driven 2026-10-10 |
| Bulk entry from text (paste / drop) | ✅ Done | CAT-F52–F56, CAT-N09; splitter + decoder harness-verified 2026-10-09; paste and drop driven in-app 2026-10-10 (AC-15–17) |
| Right-click menu + board information | ✅ Done | CAT-F59/F60; follows `Show quick access buttons and menu`; AC-21 driven in-app 2026-10-30 (background right-click fixed during the run) |
| Right-click entries for the button clicked | ✅ Done | CAT-F62; Edit / Move / Add / Export / Delete through the index-based calls; AC-22 Pass (2026-11-02) |
| Default-set ordering criteria | ✅ Done | §8.4; 11 categories, 24-phrase ceiling, parallel across 18 languages |

## 17. Known limitations

- File-based icons are limited to `.ico`/`.png`/`.jpg`/`.jpeg`; other dotted
  values show no icon (`.svg` is not supported — [`ssbutton.spec.md`](ssbutton.spec.md) §17/§18).
- Category names starting with `$$`, or containing `::`, are reserved/ambiguous
  (see [`board-style.spec.md`](board-style.spec.md)).
- Per-category serialized data is bounded by the registry value buffer
  ([`persistence.spec.md`](persistence.spec.md)).
- Add/Edit use a single-line text field (no dedicated icon/audio pickers).

## 18. Future work

- A richer Add/Edit dialog with separate icon/audio pickers.
- Drag-and-drop reordering as an alternative to F5/F6.
- Board-style authoring UI (tracked in [`board-style.spec.md`](board-style.spec.md) §18).

## 19. Open questions

1. Should deleting the last category auto-create a placeholder, or is the empty
   phrase grid acceptable (current behavior)?
2. Should the category-name `::` ambiguity be disambiguated (e.g. an escape) or
   left documented?

## 20. Build & run

See [`docs/spec.md`](../spec.md) §2.7 / [`AGENTS.md`](../../AGENTS.md) §5.

---

*End of CAT-SPEC v1.8.*
