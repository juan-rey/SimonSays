# SimonSays — Localization / Multi-Language Support — Specification

| | |
|---|---|
| **Spec ID** | LOC-SPEC |
| **Status** | Active — reverse-engineered from shipping source (2026-07-10); Portuguese split into European + Brazilian (2026-09-11) |
| **Version** | 1.1 (2026-09-11) |
| **REQ prefix** | `LOC-F##` (functional), `LOC-N##` (non-functional) |
| **Applies to** | SimonSays – Simply Speak (Win32 C++ desktop AAC app) |
| **Source of truth (code)** | [`src/utils.cpp`](../../src/utils.cpp) (`GetLocalizedString`, language helpers), `SUPPORTED_LANGUAGES` + string IDs in [`include/stdafx.h`](../../include/stdafx.h), [`include/localized_strings.h`](../../include/localized_strings.h) |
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
conventions. This file is the **cross-cutting** source of truth for **UI string
localization**: the string table + lookup with English fallback, the supported
language set, RTL handling, and the localized help. Reference format:
[`docs/specs/dwell.spec.md`](dwell.spec.md).

This spec was written **from the existing code**. Correct a fact here that no
longer matches [`src/utils.cpp`](../../src/utils.cpp); where a
requirement and the code differ, follow [`AGENTS.md`](../../AGENTS.md) §4.

> Scope reminder: the `GetLocalizedString` mechanism, `SUPPORTED_LANGUAGES`,
> English fallback, RTL message-box/window handling, and the localized help
> generation. **Per-language default phrase sets** are stored/installed per
> [`persistence.spec.md`](persistence.spec.md) (model in
> [`categories-phrases.spec.md`](categories-phrases.spec.md)); **RTL mirroring**
> of controls is applied by the hosts ([`ssbutton.spec.md`](ssbutton.spec.md)
> BTN-F72, [`categories-phrases.spec.md`](categories-phrases.spec.md)); the
> **language-selection UI** is in [`settings.spec.md`](settings.spec.md); the
> **help-edit workflow** is in [`AGENTS.md`](../../AGENTS.md) §7 + `HELP.md`.

---

## 1. Overview

Every user-visible string is looked up by a numeric **string ID** through
`GetLocalizedString(id, language)`, which reads a compiled per-language table.
The app supports **18 languages** (`SUPPORTED_LANGUAGES`); **English** is the
base and the guaranteed fallback for any missing language or string. RTL
languages (Arabic, Hebrew) get right-to-left message boxes and mirrored windows.
The in-app **Help** is localized too, generated from the Markdown help files.

## 2. Background & context

- Strings are compiled in (per-language `std::vector<std::pair<int, const
  wchar_t*>>` tables in [`localized_strings.h`](../../include/localized_strings.h))
  rather than loaded from resource DLLs, keeping the app a single self-contained
  executable.
- The chosen UI language is a `Settings` value; storing `""` means "follow the
  system language" (see [`settings.spec.md`](settings.spec.md) /
  [`persistence.spec.md`](persistence.spec.md)).
- Help is large, so it is authored as Markdown and **generated** into the string
  table by a script rather than hand-typed into `localized_strings.h`.

## 3. Goals & non-goals

**Goals**
- One lookup API for all UI strings, with a guaranteed English fallback.
- A clear supported-language set with native names and RTL flags.
- Correct RTL rendering for message boxes and windows.
- Localized help kept in sync with the Markdown sources.

**Non-goals**
- **Storing** the language choice or default phrase sets (→
  [`persistence.spec.md`](persistence.spec.md)).
- **RTL mirroring** of individual controls (→ [`ssbutton.spec.md`](ssbutton.spec.md)).
- Runtime translation; strings are compiled in.

## 4. Glossary

| Term | Meaning |
|---|---|
| **String ID** | A numeric `#define` (e.g. `PLAY_BUTTON_TEXT_ID`) identifying a UI string. |
| **Language name** | The `EnglishName` of a supported language (the table key, e.g. `"Spanish"`). |
| **`LOCALIZED_STRINGS`** | The map of language name → its `{id, string}` table. |
| **Fallback** | English — used when a language or string is missing. |
| **`HELP_CONTENT_FILE_NAME_ID`** | The string ID whose value is the file name of a language's HTML help page. |

## 5. Personas & scenarios

- **Switch UI language:** pick a language in Settings → all labels, menus, and
  dialogs re-render in that language (English for any gap).
- **RTL user:** choosing Arabic/Hebrew right-aligns message boxes and mirrors
  windows.
- **First run:** the app starts in the system language if supported, else English.
- **Read help:** F1 shows the help in the current language (English if that
  language's help hasn't been translated yet).

## 6. Requirements (EARS)

Status tags per [`docs/spec.md`](../spec.md) §2.3. All requirements below are
implemented in the current source and tagged **[Done]** accordingly.

### 6.1 String lookup & fallback

- **LOC-F01 [Done]** `GetLocalizedString(id, language)` SHALL return the string for
  `id` from the `language` table; WHEN `language` is empty it SHALL use
  `GetSystemLanguage()`.
- **LOC-F02 [Done]** IF the language is not in the table, or the id is not in that
  language's table, THEN THE SYSTEM SHALL fall back to **English**; IF English also
  lacks the id THEN it SHALL return an empty string.

### 6.2 Supported languages

- **LOC-F10 [Done]** `SUPPORTED_LANGUAGES` SHALL define the supported set (18
  languages), each with `EnglishName`, `NativeName`, `IsRTL`, `LanguageId`
  (`LANGID`), and a `VoiceTestSampleText`; **English** SHALL be the base and
  fallback language. Portuguese comes in two variants: `Portuguese` is
  **European** (PT-PT, `SUBLANG_PORTUGUESE`) and `Portuguese (Brazil)` is
  **Brazilian** (PT-BR, `SUBLANG_PORTUGUESE_BRAZILIAN`), each with its own UI
  strings, help and default phrases.

### 6.3 Language resolution

- **LOC-F20 [Done]** `GetSystemLanguage()` SHALL map the OS locale (normalized
  lower-case, prefix-matched) to a supported language, defaulting to English.
  WHEN the locale is `ca-es-valencia` it SHALL resolve to `Valencian`, and WHEN
  it is `pt-br` it SHALL resolve to `Portuguese (Brazil)`; every other `ca` / `pt`
  locale SHALL resolve to `Catalan` / `Portuguese` — for Portuguese that includes
  a bare `pt` and the African and Asian locales, which follow the European norm.
- **LOC-F21 [Done]** A UI language equal to the system language SHALL be stored as
  `""` (so it tracks the OS); helpers `GetLanguageNativeName`,
  `GetLangIdFromLanguageString`, and `GetLanguageStringFromLangId` SHALL convert
  between the name, native name, and `LANGID`.

### 6.4 RTL support

- **LOC-F30 [Done]** `IsLanguageRTL(language)` SHALL report the language's `IsRTL`
  flag (empty → the system language).
- **LOC-F31 [Done]** `ShowLocalizedMessageBox` SHALL present through the
  SimonSays message dialog (`ShowMessageDialog`, LOC-F32), keeping its
  signature and `MessageBox` return values so callers do not change. For a
  button set the dialog does not offer, and if its template fails to load, it
  SHALL fall back to `MessageBoxEx` with the language's `LANGID`, where
  `GetMessageBoxFlagsForLanguage` adds `MB_RTLREADING | MB_RIGHT` for RTL
  languages. Control/window mirroring is applied by the hosts (→
  [`ssbutton.spec.md`](ssbutton.spec.md) BTN-F72). *(Amended 2026-10-31: was
  `MessageBoxEx` only.)*
- **LOC-F32 [Done]** THE message dialog (`src/MessageDialog.cpp`,
  `IDD_MESSAGE_DIALOG`) SHALL:
  - use 10 pt Segoe UI, like Settings and the dwell window
    ([`settings.spec.md`](settings.spec.md) SET-N05,
    [`dwell.spec.md`](dwell.spec.md) REQ-N09);
  - show the system icon for `MB_ICONERROR` / `WARNING` / `INFORMATION` /
    `QUESTION` and play the matching `MessageBeep`;
  - wrap the text at 300 DLU and size itself to it (minimum 150 DLU wide),
    centered on the work area of the owner's monitor (the cursor's monitor
    without an owner); a text taller than the work area is clipped;
  - offer `MB_OK`, `MB_OKCANCEL`, `MB_YESNO` and `MB_YESNOCANCEL` as
    bottom-right `SSButton`s with the default square border (22 DLU tall, at least 64 DLU wide, all as wide as
    the widest label) labelled in the dialog's language (LOC-F33), focus the
    `MB_DEFBUTTON1`–`3` button, and return `IDOK` / `IDCANCEL` / `IDYES` /
    `IDNO`;
  - treat Esc and the close button as Cancel when there is one, as OK when OK
    is the only button, and ignore both (close button greyed) for Yes/No, as
    `MessageBox` does;
  - honour `MB_SETFOREGROUND`, and mirror the whole dialog for RTL languages;
  - let dwell-click answer it: its buttons dwell like any `SSButton`, but only
    after the box has been open `MESSAGE_DIALOG_DWELL_ARM_MS` (750 ms), so a box
    opening under the user's gaze cannot answer itself (for example *Yes* on a
    delete confirmation).
  *(Added 2026-10-31.)*
- **LOC-F33 [Done]** The Yes / No labels SHALL be `MSGBOX_YES_BUTTON_ID` /
  `MSGBOX_NO_BUTTON_ID`, present in all 18 tables; OK / Cancel reuse
  `SETTINGS_OK_BUTTON_ID` / `SETTINGS_CANCEL_BUTTON_ID`. Before LOC-F32,
  Windows drew these labels in the Windows display language, not SimonSays'.
  *(Added 2026-10-31.)*

### 6.5 Per-language content

- **LOC-F40 [Done]** THE SYSTEM SHALL provide per-language **default phrase sets**
  (`default_phrases.h`) installed on first run; their storage is owned by
  [`persistence.spec.md`](persistence.spec.md) and the model by
  [`categories-phrases.spec.md`](categories-phrases.spec.md).
- **LOC-F41 [Done]** THE SYSTEM SHALL localize the **Help** (`F1`) by opening
  the HTML page for the current language from `<exe dir>\help\`, shell-executed
  into the default browser. `HELP_CONTENT_FILE_NAME_ID` carries that page's file
  name per language, **generated** — together with the pages themselves, from
  `HELP.md` and `docs/help/HELP_<xx>.md` — by `scripts/build_help_html.ps1`, so
  the name the app requests cannot drift from the file the script wrote. The
  generated value SHALL NOT be hand-edited.
- **LOC-F42 [Done]** IF the current language's help page is missing THEN THE
  SYSTEM SHALL open the English page instead; IF that is missing too THEN `F1`
  SHALL do nothing (no error dialog, no new localized string).
- **LOC-F43 [Done]** WHEN the help is built, a screenshot written in the
  Markdown as `![alt](img/<name>.png)` SHALL be embedded in each page as a data
  URI from `docs/help/img/<lang>/<name>.png` (lang = the page's BCP 47 tag), or
  from `docs/help/img/en/<name>.png` IF that language has none; IF neither
  exists THEN the build SHALL stop. Pages stay single files, so the installer
  lists no images. The images are produced by
  `scripts/capture_help_screenshots.ps1`, which runs `Release\SimonSays.exe` on
  a fresh profile per language, opens each window by posting the app's own
  commands, and restores the user's `HKCU\SOFTWARE\SimonSays` key and
  `%LocalAppData%\SimonSays` files afterwards. Five shots per language: the bar,
  the Categories window, the right-click menu, Settings and Gaze / Dwell-click.
- **LOC-F44 [Done]** WHEN the help is built, THE build SHALL stop IF a link to
  `#anchor` matches no heading of the same file, and SHALL warn IF a translated
  file's heading sequence differs from `HELP.md` or a label in backticks is still
  the English UI text while that language's string table has its own.

  > *Retired (2026-09-20):* `HELP_CONTENT_ID` previously carried the whole help
  > document per language as raw string literals, rendered by an in-app
  > `HelpWindow`. Those 18 entries were ~63% of `localized_strings.h` and ~394 KB
  > of the Release binary. `scripts/sync_help_content.ps1` that generated them is
  > retired in place (it throws if run). The `HELP_CONTENT_ID` `#define` survives
  > only because `HelpWindow.cpp` still compiles against it; no table carries the
  > string, so a lookup returns `""`.

### 6.6 Text helpers

- **LOC-F50 [Done]** `ReplaceAmpersandLocalized` SHALL replace `&` with the
  language's `AMPERSAND_REPLACEMENT_ID` string (used to make export filenames
  safe / avoid mnemonic clashes).

### 6.7 Non-functional

- **LOC-N01 [Done]** All user-visible strings SHALL be obtained via
  `GetLocalizedString`; identifiers and comments SHALL be in English.
- **LOC-N02 [Done]** English SHALL always be complete so the fallback never yields
  an empty user-facing string in practice.

## 7. Architecture & components

### 7.1 Files

| File | Responsibility |
|---|---|
| [`src/utils.cpp`](../../src/utils.cpp) | `GetLocalizedString`, `GetSystemLanguage`, `IsLanguageRTL`, message-box/ampersand/language helpers. |
| [`src/MessageDialog.cpp`](../../src/MessageDialog.cpp) | The SimonSays message dialog behind `ShowLocalizedMessageBox` (LOC-F32). |
| [`include/stdafx.h`](../../include/stdafx.h) | `SUPPORTED_LANGUAGES`; the string-ID `#define`s; `LanguageInfo`. |
| [`include/localized_strings.h`](../../include/localized_strings.h) | Per-language `{id, string}` tables + `LOCALIZED_STRINGS` map; generated `HELP_CONTENT_FILE_NAME_ID`. |
| [`include/default_phrases.h`](../../include/default_phrases.h) | Per-language first-run phrase sets. |
| `HELP.md`, `docs/help/HELP_<xx>.md`, `scripts/build_help_html.ps1` | Help sources + page/file-name generator. |
| `scripts/find_pending_translations.ps1`, `scripts/apply_translations.ps1` | UI-string translation tooling: report / emit pending strings per language, and apply a filled TSV into the tables (preserving BOM+CRLF, leaving `HELP_CONTENT_FILE_NAME_ID` untouched). The workflow is documented in a header comment at the top of `localized_strings.h`. |

### 7.2 Structure

- **Lookup** is a linear scan: find the language's table in `LOCALIZED_STRINGS`,
  then the id within it; miss → recurse to English.
- **Language metadata** (`SUPPORTED_LANGUAGES`) drives the Settings language list,
  RTL decisions, `LANGID`s, and voice-test samples.
- **Help** is HTML pages built from Markdown by `build_help_html.ps1`; only each
  page's file name lives in the tables (`HELP_CONTENT_FILE_NAME_ID`).

### 7.3 Layering

`utils` provides the localization API used everywhere; no module hard-codes UI
strings. `RegistryManager` uses `GetSystemLanguage` / language names for the
phrase-store keys; hosts apply RTL ex-styles.

## 8. Detailed design

### 8.1 Lookup with fallback

```
GetLocalizedString(id, lang):
  if lang == "" : lang = GetSystemLanguage()
  table = LOCALIZED_STRINGS[lang]?          # linear find by EnglishName
  if table and id in table : return value
  if lang != "English" : return GetLocalizedString(id, "English")
  return ""
```

### 8.2 System-language mapping

`GetSystemLanguage` reads the OS default locale, lower-cases it, and prefix-
matches it against the supported set (so e.g. `ca-ES-valencia` resolves to
Valencian and `pt-BR` to Portuguese (Brazil), while `pt-PT`, `pt-AO`, `pt-MZ`…
resolve to Portuguese), defaulting to English when unmatched.

### 8.3 Help generation

`scripts/build_help_html.ps1` converts each help Markdown file into
`SimonSays_<Help>_(<native name>).html` and writes that file name into the
matching language table as `HELP_CONTENT_FILE_NAME_ID`. The pages ship in
`<exe dir>\help\`; `F1` shell-opens one. Editing help = edit the `.md`, run
the script, rebuild, ship the pages (see [`AGENTS.md`](../../AGENTS.md) §7).

While building, the script embeds screenshots (LOC-F43) and checks every page
(LOC-F44): in-page anchors must resolve, since translated headings get their own
ids, and translated files are compared with `HELP.md` for section structure and
leftover English labels. Translated files keep each label exactly as that
language's string table writes it.

### 8.4 Completing pending UI translations

Because a missing/English id falls back to English (§8.1), each language may lag
English. The workflow (documented in a header comment in `localized_strings.h`):

1. `scripts/find_pending_translations.ps1` — reports, per language, the ids that
   are **missing** or still **English-valued** (with the English source), and
   can write a fill-in TSV template (`-OutTemplate`).
2. Translate the template's value column (keeping `\n`/`\0` literal, UTF-8).
3. `scripts/apply_translations.ps1 -Tsv <file>` — inserts/replaces entries in the
   right tables, preserving the UTF-8 BOM and CRLF and leaving
   `HELP_CONTENT_FILE_NAME_ID` untouched. Then rebuild.

Conventions: `Portuguese` is European (PT-PT) and `Portuguese (Brazil)` is
Brazilian (PT-BR) — they are translated separately, never mirrored. Valencian
is likewise translated on its own, not copied from Catalan (`este`, `ací`,
`hui`, `-ix` verbs, `-e` subjunctives); `apply_translations.ps1` copies
Catalan rows to Valencian only when asked (`-MirrorValencianFromCatalan`), to
draft rows that are then adapted. *(Changed 2026-11-07: Valencian mirrored
Catalan by default, and 151 of its 166 strings were Catalan.)* Leave
language-neutral values in English (`OK`, `Web`, `>`,
`'?`, and words already correct in the target); in file-dialog filter strings
translate only the labels, not the `\0`-delimited pattern segments.

## 9. Data model & persistence

No storage of its own. The chosen UI **language** is a `Settings` value
(→ [`persistence.spec.md`](persistence.spec.md) §9.1); default **phrase sets** are
installed to `\Phrases\<Language>` on first run (LOC-F40). Language table keys are
the `EnglishName`s.

## 10. Key interfaces

```cpp
const wchar_t * GetLocalizedString( int stringId, std::wstring language );  // English fallback
std::wstring GetSystemLanguage();                        // OS locale → supported language
bool         IsLanguageRTL( const std::wstring & language );
UINT         GetMessageBoxFlagsForLanguage( const std::wstring & language, UINT baseFlags );
int          ShowLocalizedMessageBox( HWND, const wchar_t * text, const wchar_t * caption,
                                      UINT baseFlags, const std::wstring & language );
std::wstring GetLanguageNativeName( std::wstring language );
LANGID       GetLangIdFromLanguageString( std::wstring language );
std::wstring GetLanguageStringFromLangId( LANGID );
std::wstring ReplaceAmpersandLocalized( const std::wstring & str, const std::wstring & language );
```

## 11. UI specification

N/A — no window of its own. The language **list** is presented by the Settings
dialog (native names); RTL languages right-align message boxes and mirror
windows; Help opens the localized HTML page in the browser (LOC-F41).

## 12. Configuration & tuning constants (single source of each)

| Constant | Value | Where |
|---|---|---|
| Supported languages | 18 (Arabic, Basque, Catalan, Chinese (Simplified), English, French, Galician, German, Hebrew, Hindi, Italian, Japanese, Korean, Portuguese, Portuguese (Brazil), Russian, Spanish, Valencian) | `stdafx.h` `SUPPORTED_LANGUAGES` |
| Fallback language | English | `utils.cpp` `GetLocalizedString` |
| String IDs | `#define … _ID` | `stdafx.h` |
| Per-language tables + map | `*_LOCALIZED_UI_STRINGS`, `LOCALIZED_STRINGS` | `localized_strings.h` |
| Help page file name | `HELP_CONTENT_FILE_NAME_ID` (generated) | `localized_strings.h` / `build_help_html.ps1` |

## 13. Diagnostics

N/A — no diagnostics; a missing string degrades to English then empty.

## 14. Edge cases & error handling

- **Unsupported system locale** → English.
- **Missing string in a language** → English; missing in English → `""`.
- **RTL language** → RTL message boxes + mirrored windows.
- **Untranslated help** → that language's page is built from a still-English
  `docs/help/HELP_<xx>.md`, so it opens in English.
- **Missing help page** → the English page; if that is missing, `F1` is a no-op
  (LOC-F42).
- **`&` in export filenames** → replaced via `ReplaceAmpersandLocalized`.

## 15. Acceptance criteria (testable)

Reverse-engineered from shipping behavior; **[Pass]** reflects the code path.

- **AC-1 (LOC-F01/F02) [Pass]** A known id returns the language string; an id absent
  in a language returns the English string; absent everywhere → `""`.
- **AC-2 (LOC-F10/F20/F21) [Pass]** The supported languages (§12) are selectable;
  the system language is auto-detected; a system-equal choice stores `""`. *The
  Portuguese split is covered separately by AC-6.*
- **AC-3 (LOC-F30/F31) [Pass]** Arabic/Hebrew produce RTL message boxes; LTR
  languages do not.
- **AC-4 (LOC-F41/F42) [Pass]** `F1` opens the current language's HTML page in
  the browser; editing a help `.md` and re-running `build_help_html.ps1` updates
  both the page and its `HELP_CONTENT_FILE_NAME_ID`; a missing page falls back to
  English. *(File names cross-checked against the generated pages for all 18
  languages, and manually verified on `Release\SimonSays.exe`, 2026-09-20.
  All 17 translations brought level with `HELP.md` 2026-11-07; the file names
  did not change.)*
- **AC-5 (LOC-F50) [Pass]** `&` in a suggested export filename is replaced with the
  localized token.
- **AC-6 (LOC-F10/F20/F40/F41) [Pass — locale resolution by code review]** Both Portuguese variants are
  selectable: `Português` shows European UI wording (`Definições`, `Eliminar`,
  `ficheiro`), European help and the European phrase set (`Ligue para o 112`);
  `Português (Brasil)` shows Brazilian wording (`Configurações`, `Excluir`,
  `arquivo`), Brazilian help and phrases (`Ligue para 192` — on a profile with no
  `\Phrases\Portuguese` key; otherwise REG-F13 copies that board across, see
  persistence.spec.md §17). A `pt-BR` locale
  resolves to Portuguese (Brazil) and `pt-PT` to Portuguese — *checked by code
  review only; not yet exercised on a real Portuguese locale.* *(2026-11-02,
  scripted on `Release\SimonSays.exe`: Settings is titled `Definições` /
  `Configurações`; the European board has `Ligue para o 112` and the
  Brazilian one, with no `\Phrases\Portuguese` key, `Ligue para 192`. The two
  help pages map to separate files whose text uses `ficheiro` / `Definições`
  and `arquivo` / `Configurações` respectively. `Eliminar` / `Excluir` were
  not shown on screen.)*
- **AC-7 (LOC-F31/F32) [Pass]** Each button set shows and returns the right
  value: *About* → OK; *board style changed* → OK/Cancel (OK applies, Cancel
  does not); *delete phrase* → Yes/No (Yes deletes, No keeps); exit
  confirmation → Yes/No with **No** focused and the box in front. Esc gives
  OK on an OK box and Cancel on OK/Cancel; Esc and the close button do
  nothing on Yes/No. *(Scripted on `Release\SimonSays.exe`, Spanish UI,
  2026-11-02.)*
- **AC-8 (LOC-F32/F33) [Pass]** In Spanish, Russian and Arabic the box and
  its labels follow the UI language (Arabic mirrored: icon and text on the
  right, buttons on the left); the *About* text is not clipped; icons and
  sounds match the type. *(Screen captures of the About, delete phrase,
  board style and exit boxes, 2026-11-02; the board style box uses the
  information icon its caller asks for. Sounds confirmed by the developer
  2026-11-04.)*
- **AC-9 (LOC-F32) [Pass]** With mouse dwell, resting the cursor on a button
  answers the box, but not during its first 750 ms; a delete confirmation
  that opens under a resting cursor does not answer itself. Gaze dwell on the
  tracker answers it the same way. *(2026-11-02: cursor on OK from the
  moment the box opens answers it after ~1.8 s = 750 ms guard + lock-on +
  dwell time. The resting-cursor case first failed (the box answered itself
  after 3–4 s) and was fixed by BTN-F75's resting-cursor guard, ssbutton.spec.md
  AC-20. Gaze leg confirmed by the developer at the tracker, 2026-11-04.)*

- **AC-10 (LOC-F43) [Pass]** Each page shows its own language's screenshots,
  and the English one where a language has none. *(2026-11-07: fallback
  verified on a throwaway copy with test images — the Spanish page carried the
  Spanish image, the French page the English one; then 90 screenshots (5 × 18
  languages) captured from `Release\SimonSays.exe` at 100 % scaling and checked
  in the Spanish, Arabic, Hebrew, Hindi, Chinese, Japanese and Korean pages.
  Right-to-left dialogs, which `PrintWindow` returns mirrored, are flipped back
  by the script. The registry key and app-data files were restored after
  each run.)*
- **AC-11 (LOC-F44) [Pass]** A link to a missing anchor stops the build with file
  and line; translated files whose sections differ from `HELP.md`, or that keep
  an English label the string table translates, produce warnings. *(2026-11-07:
  `#atajoz` in a copy of `HELP_es.md` stopped the build at line 23; the 0.6
  translations produced 173 warnings, the new ones none.)*

Build gate: Debug **and** Release Win32 compile clean (no code change in this
authoring pass).

## 16. Implementation status matrix

| Area | Status | Notes |
|---|---|---|
| String lookup + English fallback | ✅ Done | `GetLocalizedString` |
| Supported language set | ✅ Done | 18 in `SUPPORTED_LANGUAGES` (Portuguese split into European + Brazilian 2026-09-11; AC-6 Pass by code review, a run on a Portuguese Windows locale still to do) |
| System-language detection | ✅ Done | normalized prefix match |
| RTL message boxes | ✅ Done | mirrored message dialog; `MB_RTLREADING\|MB_RIGHT` + `LANGID` on the `MessageBoxEx` fallback |
| SimonSays message dialog (10 pt, dwell buttons) | ✅ Done | LOC-F31–F33, 2026-10-31; AC-7, AC-8 and AC-9 (mouse) Pass 2026-11-02; AC-9 gaze leg Pass 2026-11-04 |
| Per-language default phrases | ✅ Done | `default_phrases.h` (→ persistence) |
| Localized help generation | ✅ Done | `build_help_html.ps1`; pages shipped in `<exe dir>\help\`; all 18 languages level with `HELP.md` 2026-11-07 |
| Help build checks (anchors, sections, labels) | ✅ Done | LOC-F44; AC-11 Pass 2026-11-07 |
| Help screenshots | ✅ Done | LOC-F43; 5 per language via `capture_help_screenshots.ps1`, embedded as data URIs; AC-10 Pass 2026-11-07 |

## 17. Known limitations

- Strings are **compiled in** — adding/translating requires a rebuild.
- Lookup is a linear scan per call (fine at the current string count).
- The **help translations** of 2026-11-07 are not yet reviewed by native
  speakers, and the Windows menu paths they quote (Settings → Sound…) use
  Windows' localized names as best known (see `TODO`). The Valencian UI
  strings, help and phrases moved to Valencian forms on 2026-11-07 are not
  reviewed by a native speaker either.
- Some **UI strings** may lag English per language: LOC-N02 guarantees only that
  *English* is complete, and any untranslated id falls back to English (LOC-F02).
  As of 0.7 every table is complete (the Gaze/Dwell-click block and the last
  dialogs were translated into the remaining 7 languages); new ids may lag again
  until translated — `scripts/find_pending_translations.ps1` reports them.
- Newly added machine-detected phrase languages (registry subkeys not in
  `SUPPORTED_LANGUAGES`) appear with neutral metadata (no RTL / native name).
- The **European Portuguese UI strings**, the **Brazilian help**
  (`HELP_pt_BR.md`) and **both Portuguese phrase sets** are an initial
  adaptation, not yet reviewed by native speakers (see `TODO`).
- Users who chose Portuguese **explicitly** (stored `Portuguese` rather than
  `""`) stay on `Portuguese`, which is now European; they switch to Brazilian by
  picking `Português (Brasil)`.

## 18. Future work

- Re-run `scripts/capture_help_screenshots.ps1` whenever a captured window
  changes (LOC-F43).
- Have the translations (UI strings and help) reviewed by native speakers (see
  `TODO`).
- Consider a hashed lookup if the string count grows materially.

## 19. Open questions

1. Should untranslated per-language help fall back to English at runtime (it
   currently shows whatever the file holds, which may already be English)?

## 20. Build & run

See [`docs/spec.md`](../spec.md) §2.7 / [`AGENTS.md`](../../AGENTS.md) §5.

---

*End of LOC-SPEC v1.0.*
