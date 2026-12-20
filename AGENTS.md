# Working instructions for agents in the SimonSays repository

> For any coding agent, whatever the tool, and for human contributors.

SimonSays is a Win32 C++ application that sits on the Windows taskbar and says
aloud what its user types or picks. It is made for people who cannot speak, and
some of them use it with only their eyes: **a change that can leave its user
without a voice is a critical defect**.

**Always**
- Post a plan and wait for the developer's OK before the first edit, small
  fixes apart (§2 step 2).
- Change code and spec together (§2 step 5).
- Say what looks wrong, ambiguous or unverified before building on it
  (rules 10 and 11).

**Ask first**
- Before running the app or a check that opens windows: it speaks aloud, takes
  over the screen, and works on the phrases and settings of whoever is using
  the computer (§5).
- Before adding a module, a dependency or a thread.

**Never**
- Commit or push, install a package, or answer an administrator prompt (§5,
  §6).
- Close a running SimonSays or SimonSays Gaze: it may be how the person at the
  computer speaks or types. Ask for it to be closed.
- Edit a generated file by hand (§7).
- Make a check pass by changing what it asks (§5).

The developer can set any of this aside by saying so.

## 1. Where things are

- [`docs/spec.md`](docs/spec.md): the product, the spec conventions (IDs,
  status tags, sections), the cross-module rules and the list of modules.
- [`docs/specs/`](docs/specs/): one spec per module, what it must do and what
  is built. The specs come first, and every change traces to a requirement ID
  such as `TTS-F01`; those of the dwell spec are plain `REQ-`.
- [`docs/guides/`](docs/guides/): the style and file format references for
  other programs. Each changes with its area, and so do its copies in the
  `simonsays-web` repository (STY-N02, PORT-N04).
- [`HELP.md`](HELP.md), [`docs/help/`](docs/help/) and [`boards/`](boards/):
  the help and the boards that ship with the app, partly generated (§7).

## 2. How to work

1. **Read** the module's requirements, acceptance criteria and open questions,
   and the code you are about to change. Where no spec covers the area,
   `README.md` and `HELP.md` say how it behaves.

2. **Plan, then stop.** Post this, and wait for the developer's OK:

   ```
   Validation plan
   - Requirements: TTS-Fxx (amend: <what>), TTS-Fyy (new: <one-line EARS intent>)
   - Questions: <numbered: the words in doubt, the readings, your recommended answer; or "none">
   - Objections: <what looks wrong, risky or needless, and what you would do instead; or "none">
   - Acceptance: AC-n (amend/new), expected Pass/Pending state
   - Verify: <build gate and checks of §5>; <steps only the developer can do, left Pending>
   - Impact: <on the qualities listed in §3 and on SimonSays Gaze (§8), or "none">
   - ChangeLog/TODO: <the entry, or "none">
   - Out of scope found while reading: <each, with a fix-now / report-only proposal>
   ```

   Keep it as short as the change allows, and answerable in a word or two.
   **Small fixes need no plan:** a typo, a broken link, or a fact in a
   document that the code or a dated decision already settles. Changing what a
   requirement demands is never a small fix (§4).

3. **Plan again when the scope grows,** before editing for the new work.

4. **Implement and check.** Run the build gate and the checks (§5), and read
   your own diff as a reviewer would.

5. **Update in the same change** the requirements and status matrix, the
   spec's Contents, `ChangeLog` and `TODO`, and whatever is generated from the
   files you changed (§7).

6. **Keep IDs stable.** Never renumber or reuse one; add new ones at the end
   of their range.

7. **Hand off** (§6).

## 3. Rules

Other documents cite these by number, and [SimonSays Gaze's guide][SSG-AGENTS]
uses the same numbers: never renumber them.

0. **Assume nothing; ask.** If a requirement, path, registry key, format,
   value or behavior is not settled by a spec or the code, ask. Never invent a
   number.
1. **Plan before any change** (§2 step 2).
2. **The requirement is the contract.** Behavior, requirement and status
   matrix change together.
3. **Don't regress to unblock.** No **[Done]** requirement, here or in
   SimonSays Gaze, gets worse so that another one can work.
4. **Verify before claiming done** (§5).
5. **Respect the layers:** the architecture in the module's spec and the
   cross-module rules in [`docs/spec.md`](docs/spec.md) §3.
6. **Match the code around you,** with its registry and dialog conventions.
   User-visible strings are localized, never hardcoded.
7. **The code says what the app does; the spec, what it should do.** When they
   differ, follow §4.
8. **Leave no stale spec behind.** Fix what is out of date in the sections
   your change touches; report the rest.
9. **English everywhere** in the repository, whatever the language of the
   conversation, except in translations: the help in other languages, the
   string tables, the default phrases and the boards.
10. **Be critical, not complacent.** Judge the request, the specs and your own
    work before agreeing with them. When something looks wrong, risky or more
    complex than it needs to be, say so before building it: the problem, the
    evidence (a requirement, a line of code, a measurement), at least one
    alternative, and the one you recommend. Don't object for the sake of it.
    The developer decides; reopen a decision only with new evidence.
11. **Pinpoint ambiguous requirements.** One is ambiguous if two people could
    build or test it differently: a word without a measure ("clearly",
    "smoothly"), a missing trigger, limit or unit, two requirements that pull
    apart, a criterion that cannot fail. Quote its ID and the words, give the
    readings and what each would change, and propose a wording. What stays
    unanswered goes into the spec's §19 as an open question, never into the
    code as a guess.

**Qualities.** When these pull apart, the earlier one wins:

1. The user can speak: no crash, no hang, no lost phrase or setting; bad input
   does no harm.
2. Responsiveness: never block or stutter the UI.
3. Memory, and processor use at rest: the app runs all day.
4. Less code, fewer dependencies and a small program: extend a helper that is
   already there before writing another.

## 4. When spec and code differ

Don't quietly change either. Show the requirement and the line of code, and
say which you think is wrong and why. If the code is wrong, plan the fix. If
the requirement is out of date, propose its new wording and let the developer
decide: rewriting it to match the code can turn a bug into a feature. Note the
outcome at the requirement, with its date. Confirm facts about a device or
about Windows on the real thing before writing them into a spec.

## 5. Build, run and test

Win32 (32-bit) is what ships: it works with 32-bit voices and with the 32-bit
libraries of the eye trackers. x64 has to keep compiling, because SimonSays
Gaze builds the shared code as x64 (§8). C++14, the compiler's default and
what both apps use: do not raise it. In PowerShell, from the repository root:

```powershell
$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe'
& $msbuild SimonSays.vcxproj /p:Configuration=Debug /p:Platform=Win32
& $msbuild SimonSays.vcxproj /p:Configuration=Release /p:Platform=Win32
& $msbuild SimonSays.vcxproj /p:Configuration=Release /p:Platform=x64
```

> **Build gate:** all three build with no error and no new warning (known
> today: five C4244, and nine C4267 more in x64), and new files are registered
> in `SimonSays.vcxproj` and `SimonSays.vcxproj.filters`. A change to
> documents alone needs no build: check its links and Contents.

- Check the app with `Release\SimonSays.exe`, not the installed copy. Only one
  SimonSays runs at a time, and a second one just brings the first to the
  front: if one is already running, ask for it to be closed, or you will be
  testing the wrong one.
- It works on the real phrases, settings and boards of whoever is using the
  computer (`HKCU\SOFTWARE\SimonSays`, `%LocalAppData%\SimonSays`). Save both
  before a check, put them back afterwards, and keep the copy until the two
  match.
- **Installer** ([`dwell.spec.md`](docs/specs/dwell.spec.md) §20): Visual
  Studio builds it; MSBuild cannot. Installing it is the developer's.

**Testing.** The acceptance criteria in each spec's §15 are the tests. Check
those that cover your change, and ask before each run that opens windows.

- Keep a script that checks the built app in `scripts/checks/`, so that the
  next change can run it again. It says at its top what it covers and needs,
  closes no program it did not start, and puts back what it changed.
- A bug fix brings the check that would have caught it, or says why there is
  none.
- Mark a criterion **[Pass]** only when it has been seen to pass, and write
  beside it the date, the build, the conditions, and whether it was a script
  or the developer. Until then it is **[Pending]**.
- Rewording a criterion, loosening a limit or leaving out a check is the
  developer's decision.
- Report a failure with its output, and an unsteady check with its count
  ("7 of 10").

## 6. Hand-off and commits

The developer reviews every diff and makes every commit. When a change is
ready, say in plain English which files changed and why, which checks ran and
their results, and what is still unchecked.

Once the developer reports that the checks passed, suggest a commit message
without being asked, in a fenced block: a short subject of the form
`Area: what changes`, as in `git log`; a blank line; `- ` bullets with what
changed and why, the specs last. No co-author or other attribution lines.

## 7. ChangeLog, TODO, help and boards

- `ChangeLog` is the release history for users. Add an entry for what they
  would notice: a feature, a fix, a change in behavior, in the help or in the
  installer. Put it under the topmost unreleased version (if there is none,
  ask which), in the present tense and in the user's words. What only programs
  built on this code would notice opens with "For developers and other
  programs", as the entries there do.
- `TODO` holds deferred work that has no home in a spec, under `Before 1.0:`
  or `Possible Long Term Goals:`; a module's own limits and open questions go
  in its §17 to §19. Remove an item in the change that completes it.

**Generated files.** Change the source and run the script; the top of each
script says how it works.

| When you change | Run | It writes |
|---|---|---|
| `HELP.md` or `docs/help/HELP_<lang>.md` | `scripts/build_help_html.ps1` | the help pages, and their names in `include/localized_strings.h`: build again |
| a window that the help shows | `scripts/capture_help_screenshots.ps1`, then the one above | the pictures in `docs/help/img/`. It runs the app: ask first (§5) |
| `include/default_phrases.h` | `scripts/export_default_boards.ps1` | the default board of each language, in `boards/` |
| `scripts/extra_boards/*.json` | `scripts/build_extra_boards.ps1` | the ready-made boards, in `boards/` |

- The help in every language keeps the sections of `HELP.md`, in the same
  order, and writes each label exactly as that language's string table does.
  Clear the script's warnings before shipping (LOC-F44).
- [`localization.spec.md`](docs/specs/localization.spec.md) §8.4 says how to
  complete the other languages when a string is added or changed.
- The app finds the default boards by the folder and file names that the
  scripts give them (PORT-F41): change the app and both scripts together.
- [`boards/README.md`](boards/README.md) has the contents and license of each
  board, and names the one that is made by hand.
- A new help page or board is also added to
  `SimonSaysInstaller/SimonSaysInstaller.vdproj`, which lists them one by one.

## 8. Code shared with SimonSays Gaze

[SimonSays Gaze][SSG], the companion app for typing and moving the mouse by
gaze, is built from this repository's gaze code and buttons: the gaze
providers, readers and detection, `SSButton`, `SSCheckbox`, `SSRadioButton`,
`SSDialogUtils`, the dwell window and the gaze helper. It takes them as a git
submodule and builds them with its own strings and settings.

- A change to them reaches both apps. Say in the plan what it does to SimonSays
  Gaze.
- Don't make them depend on more of SimonSays than they do today (REQ-F109).
  What only one of the two apps needs is an option that the other leaves off,
  as in REQ-F112.
- SimonSays opens the keyboard of SimonSays Gaze by a contract between the two
  (SET-F40): changing it takes a change in both repositories.

## 9. Audits and improvement

**Audit** when the developer asks, and propose one before each release. An
audit edits nothing: it is a list of findings, worst first, each with its
evidence and a proposed fix, and the fixes are planned as changes of their
own. Look for:

- what could leave the user without a voice: a crash, a hang, a lost phrase or
  setting, a failure nobody reports;
- gaze data stored or sent anywhere (REQ-N08);
- **[Done]** requirements that the code no longer supports, **[Pass]** criteria
  without a date or a build, and **[Pending]** ones that could now be checked;
- ambiguous, untestable or clashing requirements (rule 11);
- duplicated or dead code, and test aids that reach a Release build;
- anything in this guide, the specs or `TODO` that is no longer true.

**Improve in the open.** Tidy the code you are changing when it fits the plan,
and list anything larger as out of scope. When the same kind of mistake
happens twice, propose what would have caught it: a check, a compile-time
assertion or a line here. When a line here no longer prevents anything,
propose removing it.

[SSG]: https://github.com/juan-rey/SimonSays-Gaze
[SSG-AGENTS]: https://github.com/juan-rey/SimonSays-Gaze/blob/main/AGENTS.md
