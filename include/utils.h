/*
   utils.h: utils header file.

   Copyright 2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#ifndef UTILS_H
#define UTILS_H

#include "stdafx.h"
#include <windows.h>
#include <string>

#define CEILING_DIV( x, y )  ( ( ( x ) / ( y ) ) + ( ( ( x ) % ( y ) ) ? 1 : 0 ) )

std::wstring ReplaceAll( std::wstring str, const std::wstring & from, const std::wstring & to );
void trim( std::wstring & s );
// Folds every whitespace form a user can paste (CR, LF, CRLF, TAB, and the
// Unicode space separators) to a single space, collapses runs, and trims the
// ends. Never inserts punctuation. Applied where text enters the model — the
// edit/add dialog, import, and registry load (categories-phrases.spec.md
// CAT-F50). Speech is unaffected: SAPI already treats these as whitespace
// (SPF_IS_NOT_XML) and SSButton already wraps with DT_WORDBREAK (CAT-N05).
std::wstring NormalizePhraseText( const std::wstring & text );
// Splits text into paragraphs at blank (empty or whitespace-only) lines and
// normalizes each one; empty paragraphs are dropped (CAT-F52).
std::vector<std::wstring> SplitTextIntoParagraphs( const std::wstring & text );
// Reads a whole text file: UTF-16 LE/BE or UTF-8 when it has a BOM, UTF-8 when
// the bytes are valid UTF-8, otherwise the ANSI code page (CAT-F56).
bool ReadTextFile( const std::wstring & filePath, std::wstring & outText );
// Reads a full edit control without truncating: the buffer is sized from
// GetWindowTextLength instead of a fixed array.
std::wstring ReadEditControlText( HWND hEdit );
std::wstring SerializeCategory( const Category & category );
// SerializeCategory + the "::<style>" suffix for the edit dialog (STY-F31).
// SerializeCategory itself stays style-free: it is used as the registry value
// name, and styles must never land there (STY-F32).
std::wstring SerializeCategoryWithStyle( const Category & category );
Category DeserializeCategory( const std::wstring & data );
std::wstring SerializePhrase( const Phrase & phrase );
Phrase DeserializePhrase( const std::wstring & data );
// Category phrase-position data ("$$<style>|phrase|phrase..."): the style
// token, when present, is emitted first on save and extracted into
// Category::style on parse (board-style.spec.md §8.3).
std::wstring SerializeCategoryData( const Category & category );
void ParseCategoryData( Category & category, const std::wstring & data );
// Data of the reserved $$board value/line: style-list tokens joined by the
// phrase separator, each with an optional leading "$$" that is stripped.
std::wstring ExtractBoardStyleFromData( const std::wstring & data );
std::wstring PhraseToButtonText( const Phrase & phrase );
std::wstring GetISODateString();
std::wstring GetUserNameString();
bool ExportCategoriesToFile( const std::vector<Category> & categories, const std::wstring & filePath, const std::wstring & boardStyle = L"" );
bool ImportCategoriesFromFile( const std::wstring & filePath, std::vector<Category> & outCategories, std::wstring * outBoardStyle = nullptr );
// .ssz (Zip bundle) variants. The bundle contains the categories.ssc plus the
// referenced icon/audio resources; on import the resources are extracted into
// resourceFolder (typically %LocalAppData%\SimonSays).
// appDataOnly (default): only bundle resources found in resourceFolder
// (%LocalAppData%\SimonSays). Set false to also pick up resources from the
// working and executable directories.
// Board resource subfolder (title-derived): sanitizes a board title into a
// folder name (spaces -> '_', path/reserved characters stripped, ".."/device
// names rejected, trailing dots trimmed, length capped). Empty result = no
// board folder (resources live in the app-data root as before).
std::wstring SanitizeBoardFolderName( const std::wstring & title );
// %LocalAppData%\SimonSays\resources\<sanitized title> for the given raw
// board style list, or L"" when the style has no usable title.
std::wstring GetBoardResourceFolder( const std::wstring & boardStyle );
// %LocalAppData%\SimonSays\resources — the shared folder for boards with no
// per-board resource subfolder (DEFAULT_RESOURCE_FOLDER_NAME), and the parent
// of every per-board subfolder above; or L"" if the app-data root itself
// cannot be resolved.
std::wstring GetDefaultResourceFolder();
// <exe dir>\resources — the read-only icons and sounds installed with the app
// (same DEFAULT_RESOURCE_FOLDER_NAME, flat). Searched after the user's folders
// so a user file of the same name wins. Empty if the exe dir cannot be resolved.
std::wstring GetShippedResourceFolder();
// %LocalAppData%\SimonSays\debug — diagnostic dumps/logs (write-only; see
// DEBUG_FOLDER_NAME). Empty if the app-data root cannot be resolved.
std::wstring GetDebugFolder();
// %LocalAppData%\SimonSays\boards — suggested home for saved board files
// (see BOARDS_FOLDER_NAME). Empty if the app-data root cannot be resolved.
std::wstring GetBoardsFolder();
// Best-effort creates the app-data root and its known subfolders (default
// resource folder, debug, boards) if missing (fire-and-forget, like the rest
// of this file's directory creation — a subsequent write surfaces any real
// failure). Call once at startup so all exist from first launch, independent
// of whether an import/export ever happens.
void EnsureAppDataFoldersExist();
// File name of the language's shipped default board:
// "SimonSays_<DEFAULT_PHRASES_BOARD_NAME_ID>_(<native name>).ssc", spaces as
// '_' and illegal file-name characters removed. Must match
// ConvertTo-BoardFileName in scripts/export_default_boards.ps1 (PORT-F41).
std::wstring GetDefaultBoardFileName( const std::wstring & language );
// Name of the language's shipped subfolder <exe dir>\boards\<name>: the native
// language name with illegal file-name characters removed (PORT-F41).
std::wstring GetShippedLanguageFolderName( const std::wstring & language );
// Copies the .ssc/.ssz files of <exe dir>\boards\<language folder> and the
// language-neutral ones directly in <exe dir>\boards into GetBoardsFolder()
// (flat), overwriting, WHEN the language's default board
// (GetDefaultBoardFileName) is missing there or differs from the shipped copy
// (PORT-F41). No-op when that language ships no default board.
void SyncShippedBoards( const std::wstring & language );
// Moves the files of oldFolder into newFolder without overwriting existing
// ones (board rename, merge policy); removes oldFolder once emptied. Files
// that cannot be moved stay behind; never destructive. Returns true when the
// old folder was fully merged away.
bool MergeMoveFolder( const std::wstring & oldFolder, const std::wstring & newFolder );
// Copies a file into a folder (created if missing) without ever overwriting:
// reuses a file already there or an identical one, else copies under the next
// free "<name> (n).<ext>". Returns the file name used, or empty on failure
// (categories-phrases.spec.md CAT-F58).
std::wstring CopyFileIntoFolder( const std::wstring & sourcePath, const std::wstring & folder );

// Resources extracted from a .ssz to a temp dir, awaiting a target folder —
// lets the caller decide the destination (board subfolder vs app-data root)
// after the board-style adoption prompt, keeping the two-phase commit.
struct PendingSszResources
{
  std::wstring tempDir;
  std::vector<std::wstring> leafNames;
};
bool CommitPendingSszResources( PendingSszResources & pending, const std::wstring & targetFolder ); // copies + cleans temp
void DiscardPendingSszResources( PendingSszResources & pending );                                   // cleans temp only

// boardResourceFolder (optional): the active board's resource subfolder; when
// non-empty it is searched FIRST — before the app-data root — so board-scoped
// resources are found, bundled, and reconciled like the app resolves them.
bool ExportCategoriesToSsz( const std::vector<Category> & categories, const std::wstring & filePath, const std::wstring & resourceFolder, bool appDataOnly = true, const std::wstring & boardStyle = L"", const std::wstring & boardResourceFolder = L"" );
// When outPending is given, extracted resources are handed back for a caller-
// side CommitPendingSszResources instead of being installed into resourceFolder.
bool ImportCategoriesFromSsz( const std::wstring & filePath, const std::wstring & resourceFolder, std::vector<Category> & outCategories, std::wstring & errorDetail, std::wstring * outBoardStyle = nullptr, const std::wstring & boardResourceFolder = L"", PendingSszResources * outPending = nullptr );
// True if any category/phrase references an icon (.ico) or audio (.wav/.mp3)
// file that actually exists on disk — used to auto-pick .ssz over plain .ssc.
// appDataOnly mirrors ExportCategoriesToSsz so the auto-format choice matches
// what will actually be bundled.
bool CategoriesHaveBundledResources( const std::vector<Category> & categories, const std::wstring & resourceFolder, bool appDataOnly = true, const std::wstring & boardResourceFolder = L"" );
// Sniffs the first bytes for the local-file-header Zip magic ("PK\x03\x04").
bool IsZipArchive( const std::wstring & filePath );
bool StringEndsWithCI( const std::wstring & s, const std::wstring & suffix );
// File-based icon formats accepted by the ## icon prefix and rendered by
// SSButton (.ico natively; .png/.jpg/.jpeg via WIC). Shared by the
// CategoryWindow icon routing and the import/export resource filter.
bool HasSupportedIconExt( const std::wstring & name );
// Defaults the dialog's initial directory to GetBoardsFolder(). Import
// deliberately does NOT default there — imported files typically come from
// elsewhere (email, downloads, a shared file), so Windows' own last-used-
// folder memory is more useful for PromptImportCategoriesFilePath.
std::wstring PromptExportCategoriesFilePath( HWND owner, const std::wstring & language, const std::wstring & suggestedFileName = L"", const std::wstring & defaultExt = L"ssc" );
std::wstring PromptImportCategoriesFilePath( HWND owner, const std::wstring & language, const std::wstring & initialDir = L"" );
std::wstring GetSystemLanguage();
const wchar_t * GetLocalizedString( int stringId, std::wstring language );
std::wstring ReplaceAmpersandLocalized( const std::wstring & str, const std::wstring & language );
bool IsLanguageRTL( const std::wstring & language );
std::wstring GetProductVersionString();
std::wstring GetAppDataCustomFolder( const std::wstring & appName );
std::wstring GetExecutableDirectory();
std::wstring GetWorkingDirectory();
bool FileExists( const std::wstring & path );
bool DirectoryExists( const std::wstring & path );
bool IsLanguageSupported( const std::wstring & language );
// Canonical SUPPORTED_LANGUAGES EnglishName for an English or native language
// name, matched case-insensitively; empty when the language is not supported.
std::wstring GetCanonicalLanguageName( const std::wstring & language );
std::wstring GetLanguageStringFromLangId( LANGID langId );
std::wstring GetLanguageNativeName( std::wstring language );
LANGID GetLangIdFromLanguageString( std::wstring language );
UINT GetMessageBoxFlagsForLanguage( const std::wstring & language, UINT baseFlags );
int ShowLocalizedMessageBox( HWND hwnd, const wchar_t * text, const wchar_t * caption, UINT baseFlags, const std::wstring & language );
COLORREF GetTaskbarColor();
COLORREF GetAccentColor();
SIZE GetTextDimensions( HWND hwnd, const wchar_t * text );
void CenterEditTextVertically( HWND hEdit );
// ConfigureSlider, SyncSliderToEdit, SyncEditToSlider, updateRtlExStyle,
// updateEditAlignment and ApplyRtlStylesCallback are in SSDialogUtils.h
// (shared with other hosts of the dwell window, dwell.spec.md REQ-F109).
#include "SSDialogUtils.h"
// Where the taskbar is and what is on it (taskbar.spec.md TBR-F01/F02/F40).
// Rects are in screen coordinates; start/tray are empty when not found.
struct TaskbarGeometry
{
  bool found = false;  // false: Shell_TrayWnd or its position could not be read
  UINT edge = ABE_BOTTOM;
  RECT taskbar = {};
  RECT window = {};    // Shell_TrayWnd's window rect (change detection, and the taskbar when its strip cannot be told)
  RECT start = {};     // Start button
  RECT tray = {};      // notification area
  RECT work = {};      // work area of the taskbar's monitor
  RECT monitor = {};   // the taskbar's monitor (diagnostics)
  bool IsVertical() const { return edge == ABE_LEFT || edge == ABE_RIGHT; }
  int Thickness() const { return IsVertical() ? taskbar.right - taskbar.left : taskbar.bottom - taskbar.top; }
};
TaskbarGeometry GetTaskbarGeometry();
// True when any taskbar window rect or the work area differs from `last`.
// Sends Explorer no message, so it is safe to call from a timer.
bool TaskbarWindowsChanged( const TaskbarGeometry & last );
bool SameTaskbarGeometry( const TaskbarGeometry & a, const TaskbarGeometry & b );
// Taskbar auto-hide through the documented app-bar state (ABM_GETSTATE /
// ABM_SETSTATE). SetTaskbarAutoHide returns true only when the state read back
// matches the request (taskbar.spec.md TBR-F10/F11).
// Opens the shipped help page <exe dir>\help\<HELP_CONTENT_FILE_NAME_ID> for the
// language, falling back to English; silent no-op when neither exists (LOC-F42).
void OpenHelpPage( const std::wstring & language );
bool IsTaskbarAutoHide();
bool SetTaskbarAutoHide( bool autoHide );
// True on Windows 11 when the taskbar shows the Widgets button (read-only
// HKCU ...\Explorer\Advanced\TaskbarDa; missing = Windows' default, shown).
bool IsTaskbarWidgetsShown();
void ShowTouchKeyboard( HWND hwndNear = NULL, SIZE relativePlacement = { 0, 0 }, int margin = 0 );
// SimonSays Gaze's keyboard (settings.spec.md SET-F40; SimonSays Gaze's
// integration.spec.md). True when the simonsays-gaze: protocol has a handler
// whose program exists; it launches nothing, so Windows never shows its
// "get an app" prompt.
bool IsGazeKeyboardAvailable();
// Asks SimonSays Gaze to show its keyboard without covering `hwndAvoid`
// (sent in physical pixels, as SimonSays Gaze sees the screen), or to hide
// it. Call only after IsGazeKeyboardAvailable().
void ShowGazeKeyboard( HWND hwndAvoid );
void HideGazeKeyboard();
void SimulateClickReal( HWND hwnd, int localX, int localY );
void SimulateNonActivatingClickOnWindow( HWND hwnd );
// Brings our window to the front even when the user's last input went to
// another app, as with a gaze dwell (SET-F50/F62). True if it is now in front.
bool TakeForeground( HWND hwnd );
#endif // UTILS_H