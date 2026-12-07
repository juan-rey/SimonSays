/*
   stdafx.h: stdafx header file.

   Copyright 2025-2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#ifndef stdafx_h
#define stdafx_h

#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <sstream>
#include <algorithm>
#include <random>
#include <chrono>
#include <thread>
#include <mmsystem.h>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "winmm.lib")

#define APP_NAME L"SimonSays"
//Δ˄˅↑↓▲▼
#define UP_ARROW L"▲"
#define DOWN_ARROW L"▼"
#define LEFT_ARROW L"◀"
#define RIGHT_ARROW L"▶"
#define SOUND_NOTE_DELIMITER L"♫" // Note: SOUND_NOTE_DELIMITER should be a single character for easier parsing, but it can be changed if needed.
#define CATEGORY_PHRASE_SEPARATOR L"|" // Note: CATEGORY_PHRASE_SEPARATOR should be a single character for easier parsing, but it can be changed if needed.
#define AUDIO_FILE_SEPARATOR L"::"
#define AUDIO_FILE_SEPARATOR_LENGTH 2
#define ICON_SEPARATOR L"##"
#define ICON_SEPARATOR_LENGTH 2

// Board & category styles (see docs/specs/board-style.spec.md).
// BOARD_STYLE_CATEGORY_NAME is the reserved category name holding the board
// (global) style layer; STYLE_TOKEN_PREFIX marks style tokens stored in
// phrase-position data. User category names starting with the prefix are
// rejected. The category style suffix in the edit dialog reuses
// AUDIO_FILE_SEPARATOR ("::").
#define BOARD_STYLE_CATEGORY_NAME L"$$board"
#define STYLE_TOKEN_PREFIX L"$$"
#define STYLE_TOKEN_PREFIX_LENGTH 2

// .ssz bundle: a Zip archive holding exactly one categories.ssc at the root plus
// the referenced resources (icons / audio) under a "resources/" prefix. Entry
// names are raw bytes in Zip, so these are narrow (UTF-8) strings.
#define SSZ_SSC_ENTRY_NAME          "categories.ssc"
#define SSZ_RESOURCE_PREFIX         "resources/"
// Import hardening limits (defend against zip-bombs / malformed archives).
#define SSZ_MAX_ENTRIES             5000
#define SSZ_MAX_TOTAL_UNCOMPRESSED  ( 256ull * 1024 * 1024 )  // 256 MB across all entries
#define SSZ_MAX_ENTRY_UNCOMPRESSED  ( 64ull * 1024 * 1024 )   // 64 MB per single entry
#define SSZ_MAX_COMPRESSION_RATIO   100                       // per-entry uncompressed:compressed

// Board resource subfolder: a board style "title" is sanitized into a folder
// name under %LocalAppData%\SimonSays\ that is searched first for that board's
// icons/audio (board-style.spec.md / import-export.spec.md).
#define BOARD_RESOURCE_FOLDER_MAX_NAME 64

// Default resource folder: the shared container for board resources.
// Untitled boards' icons/audio live directly here; titled boards nest one
// level deeper as DEFAULT_RESOURCE_FOLDER_NAME\<sanitized name> (see
// BOARD_RESOURCE_FOLDER_MAX_NAME / board-style.spec.md STY-F58). Replaces
// loose storage directly in %LocalAppData%\SimonSays\, which remains a
// permanent read fallback for resources placed there by earlier versions
// (sound.spec.md SND-F10 / import-export.spec.md PORT-F31-F33).
#define DEFAULT_RESOURCE_FOLDER_NAME L"resources"

// Diagnostic dumps/logs (e.g. the gaze/HID dump — dwell.spec.md REQ-F80) go
// under this subfolder of %LocalAppData%\SimonSays\, keeping the root clean.
// Write-only: nothing reads these back, so no search order is needed and
// existing root-level dumps from earlier versions are left in place.
#define DEBUG_FOLDER_NAME L"debug"

// Suggested home for saved board files (.ssc/.ssz) under
// %LocalAppData%\SimonSays\. Currently just a folder that is guaranteed to
// exist (see EnsureAppDataFoldersExist) and the export dialog's initial
// directory. The same name next to the exe holds the shipped boards that
// SyncShippedBoards copies into it at startup (PORT-F41).
#define BOARDS_FOLDER_NAME L"boards"

#define DEFAULT_BACKUP_FILE L"backup.ssz" // default export file name for backup

#define WM_TRAYICON (WM_USER + 1)
#define WM_SHOW_CATEGORY_WINDOW (WM_USER + 2)
#define WM_PLAYBACK_STARTED (WM_USER + 3)
#define WM_PLAYBACK_FINISHED (WM_USER + 4)
#define WM_EDIT_CONTROL_ENTER_PRESSED (WM_USER + 5)
#define WM_EDIT_CONTROL_ESCAPE_PRESSED (WM_USER + 6)
#define WM_PLAYBACK_OUTPUT_DEVICE_MISSING (WM_USER + 7) // posted by PlaybackEngine when the chosen output device is absent (sound.spec.md SND-F72)
#define WM_INPUT_FLYOUT_HIDDEN (WM_USER + 8) // posted by InputFlyout to its owner when it hides (settings.spec.md SET-F40)
#define WM_EDIT_CONTROL_BACKSPACE_PRESSED (WM_USER + 9) // sent by the input box before a Backspace is applied (settings.spec.md SET-F66)
#define WM_EDIT_CONTROL_STOP_PRESSED (WM_USER + 10) // sent by the input box when Ctrl is pressed and released alone (settings.spec.md SET-F67)
#define SIMONSAYS_COPYDATA_IMPORT_SSC 0x53534331 // "SSC1" in hex, used as an identifier for importing .ssc files via WM_COPYDATA

struct Phrase
{
  std::wstring text;
  std::wstring icon;
  std::wstring audioFile;
};

struct Category
{
  std::wstring name;
  std::wstring icon;
  std::wstring style; // raw "property:value;" list (board-style.spec.md); round-trips verbatim
  std::vector<Phrase> phrases;
};

#define SIMONSAYS_SETTINGS_MIN_VOICE_VOLUME 10
#define SIMONSAYS_SETTINGS_MAX_VOICE_VOLUME 100
#define SIMONSAYS_SETTINGS_MIN_VOICE_RATE -10
#define SIMONSAYS_SETTINGS_MAX_VOICE_RATE 10

#define SIMONSAYS_SETTINGS_DEFAULT_LANGUAGE_VALUE GetSystemLanguage()
#define SIMONSAYS_SETTINGS_DEFAULT_USE_DEFAULT_TEXT_BOOLEAN false
#define SIMONSAYS_SETTINGS_DEFAULT_TEXT_VALUE L""
#define SIMONSAYS_SETTINGS_DEFAULT_SHOW_QUICK_BUTTONS_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_SELECTED_VOICE_VALUE L""
#define SIMONSAYS_SETTINGS_DEFAULT_VOICE_VOLUME_VALUE SIMONSAYS_SETTINGS_MAX_VOICE_VOLUME
#define SIMONSAYS_SETTINGS_DEFAULT_VOICE_RATE_VALUE 0
#define SIMONSAYS_SETTINGS_DEFAULT_SPEAK_DIRECTLY_WHEN_CLICKING_PHRASE_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_REMEMBER_CATEGORY_WINDOW_SIZE_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_AUTORESIZE_CATEGORY_WINDOW_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_AUTO_MINIMIZE_CATEGORY_WINDOW_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_INCREASE_VOLUME_WHEN_PLAYING_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_REDUCE_OTHER_AUDIO_WHEN_PLAYING_BOOLEAN true
#define SIMONSAYS_SETTINGS_DEFAULT_STOP_PREVIOUS_PLAYBACK_BOOLEAN false
#define SIMONSAYS_SETTINGS_DEFAULT_SHOW_TOUCH_KEYBOARD_BOOLEAN false
#define SIMONSAYS_SETTINGS_DEFAULT_OUTPUT_DEVICE_ID_VALUE L""   // empty = Windows default device
#define SIMONSAYS_SETTINGS_DEFAULT_OUTPUT_DEVICE_NAME_VALUE L""

// Settings "Sound output" list (settings.spec.md SET-F15). By default it lists
// Windows default, then virtual audio cables, then every other active output
// device. Define this to list only Windows default, the current choice and the
// virtual cables.
//#define SETTINGS_OUTPUT_DEVICE_SHORT_LIST

// Gaze dwell-click first-run defaults. Single source shared by the registry
// load path (RegistryManager) and the dwell window's Reset button. The default
// progress color is dynamic (the Windows accent color via GetAccentColor()),
// so it has no constant here.
#define DWELL_DEFAULT_MODE_SELECTION 0 // Auto
#define DWELL_DEFAULT_TIME_MS 500 // was 800 until 2026-10-24 (with the 250 ms lock-on, ~750 ms to fire)
#define DWELL_DEFAULT_TOLERANCE_PX 35 // dwell.spec.md REQ-F95 move-away distance (25 from 2026-11-25 to 2026-11-27, never released, while it was also the margin)
#define DWELL_DEFAULT_COOLDOWN_MS 300
#define DWELL_DEFAULT_PROGRESS_COLOR ( (DWORD) GetAccentColor() )
#define DWELL_DEFAULT_DETECTED_MODE 0  // Off
#define DWELL_DEFAULT_REARM_ON_LEAVE true // dwell.spec.md REQ-F95
#define DWELL_DEFAULT_LOCKON_MS 250 // dwell.spec.md REQ-F104: rest before the progress starts (150 until 2026-11-07)
#define DWELL_DEFAULT_LEAVE_GRACE_MS 150 // dwell.spec.md REQ-F15: time off a button a dwell survives (2026-11-24)
#define DWELL_LEAVE_GRACE_MAX_MS 500
#define DWELL_DEFAULT_MARGIN_PX 10 // dwell.spec.md REQ-F15: around a button, counts as on it while dwelling (its own value since 2026-11-27; 10 after gaze trials)
#define DWELL_MARGIN_MAX_PX 80

struct Settings
{
  std::wstring language = L"";
  bool useDefaultText = SIMONSAYS_SETTINGS_DEFAULT_USE_DEFAULT_TEXT_BOOLEAN;
  std::wstring defaultText = SIMONSAYS_SETTINGS_DEFAULT_TEXT_VALUE;
  bool showTouchKeyboard = SIMONSAYS_SETTINGS_DEFAULT_SHOW_TOUCH_KEYBOARD_BOOLEAN;
  bool showQuickButtons = SIMONSAYS_SETTINGS_DEFAULT_SHOW_QUICK_BUTTONS_BOOLEAN;
  std::wstring voice;
  int volume = SIMONSAYS_SETTINGS_DEFAULT_VOICE_VOLUME_VALUE;
  int rate = SIMONSAYS_SETTINGS_DEFAULT_VOICE_RATE_VALUE;
  bool minimizeCategoryWindowAutomatically = SIMONSAYS_SETTINGS_DEFAULT_AUTO_MINIMIZE_CATEGORY_WINDOW_BOOLEAN;
  bool rememberCategoryWindowSize = SIMONSAYS_SETTINGS_DEFAULT_REMEMBER_CATEGORY_WINDOW_SIZE_BOOLEAN;
  bool autoresizeCategoryWindow = SIMONSAYS_SETTINGS_DEFAULT_AUTORESIZE_CATEGORY_WINDOW_BOOLEAN;
  bool speakDirectlyWhenClickingPhrase = SIMONSAYS_SETTINGS_DEFAULT_SPEAK_DIRECTLY_WHEN_CLICKING_PHRASE_BOOLEAN;
  bool stopPreviousPlayback = SIMONSAYS_SETTINGS_DEFAULT_STOP_PREVIOUS_PLAYBACK_BOOLEAN;
  bool increaseVolumeWhenPlaying = SIMONSAYS_SETTINGS_DEFAULT_INCREASE_VOLUME_WHEN_PLAYING_BOOLEAN;
  bool reduceOtherAudioWhenPlaying = SIMONSAYS_SETTINGS_DEFAULT_REDUCE_OTHER_AUDIO_WHEN_PLAYING_BOOLEAN;
  std::wstring outputDeviceId = SIMONSAYS_SETTINGS_DEFAULT_OUTPUT_DEVICE_ID_VALUE;     // Core Audio endpoint ID; empty = Windows default
  std::wstring outputDeviceName = SIMONSAYS_SETTINGS_DEFAULT_OUTPUT_DEVICE_NAME_VALUE; // display name, kept for when the device is disconnected

  // Gaze dwell-click (see SSDwellConfig). Stored as ints to keep this struct
  // free of the SSButton enums; values mirror SSDwellModeSelection / SSDwellMode.
  int      dwellModeSelection = DWELL_DEFAULT_MODE_SELECTION; // 0 Auto, 1 Off, 2 Mouse, 3 HID
  int      dwellTimeMs = DWELL_DEFAULT_TIME_MS;               // fixation time before firing (ms)
  int      dwellToleranceRadius = DWELL_DEFAULT_TOLERANCE_PX; // move away this far after a dwell activation before dwell can fire again (px)
  int      dwellCooldownMs = DWELL_DEFAULT_COOLDOWN_MS;       // post-activation dead time (ms)
  COLORREF dwellProgressColor; // = GetAccentColor();             // progress-indicator fill color
  int      dwellDetectedMode = DWELL_DEFAULT_DETECTED_MODE;   // last detected mode for Auto: 0 Off, 1 Mouse, 2 HID, 3 ExternalClick
  bool     dwellRearmOnLeave = DWELL_DEFAULT_REARM_ON_LEAVE;  // after a dwell activation, move away before dwell can fire again
  int      dwellLockOnMs = DWELL_DEFAULT_LOCKON_MS;           // rest on a button before the dwell progress starts (ms)
  int      dwellLeaveGraceMs = DWELL_DEFAULT_LEAVE_GRACE_MS;  // time off a button a dwell survives (ms); registry only for now
  int      dwellMarginPx = DWELL_DEFAULT_MARGIN_PX;           // around a button, counts as on it while dwelling (px); registry only for now
};

struct VoiceInfo
{
  std::wstring name;
  std::wstring key;
  std::wstring language;
};

struct LanguageInfo
{
  std::wstring EnglishName;
  std::wstring NativeName;
  bool IsRTL;
  LANGID LanguageId;
  std::wstring VoiceTestSampleText;
};

static const wchar_t * CLASS_NAME = L"SimonSaysMainWindow";
static const wchar_t * CATEGORY_WINDOW_CLASS = L"SimonSaysCategoryWindow";

static const std::vector<LanguageInfo> SUPPORTED_LANGUAGES = {
  { L"Arabic",                L"العربية",   true,  MAKELANGID( LANG_ARABIC, SUBLANG_DEFAULT ),                  L"هذا نص تجريبي باللغة العربية مع إعدادات الصوت المحددة" },
  { L"Basque",                L"Euskara",   false, MAKELANGID( LANG_BASQUE, SUBLANG_DEFAULT ),                  L"Hau da euskarazko adibide-testua hautatutako ahots-ezarpenekin" },
  { L"Catalan",               L"Català",    false, MAKELANGID( LANG_CATALAN, SUBLANG_DEFAULT ),                 L"Aquest és un text d'exemple en català amb la configuració de veu seleccionada" },
  { L"Chinese (Simplified)",  L"简体中文",   false, MAKELANGID( LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED ),      L"这是一个使用所选语音设置的中文示例文本" },
  { L"English",               L"English",   false, MAKELANGID( LANG_ENGLISH, SUBLANG_ENGLISH_US ),              L"This is an example text in English with the selected voice settings" },
  { L"French",                L"Français",  false, MAKELANGID( LANG_FRENCH, SUBLANG_FRENCH ),                   L"Ceci est un texte d'exemple en français avec les paramètres vocaux sélectionnés" },
  { L"Galician",              L"Galego",    false, MAKELANGID( LANG_GALICIAN, SUBLANG_DEFAULT ),                L"Este é um texto de exemplo en galego coa configuração de voz seleccionada" },
  { L"German",                L"Deutsch",   false, MAKELANGID( LANG_GERMAN, SUBLANG_GERMAN ),                   L"Dies ist ein Beispieltext auf Deutsch mit den ausgewählten Stimmeinstellungen" },
  { L"Hebrew",                L"עברית",     true,  MAKELANGID( LANG_HEBREW, SUBLANG_HEBREW_ISRAEL ),            L"זהו טקסט לדוגמה בעברית עם הגדרות הקול שנבחרו" },
  { L"Hindi",                 L"हिन्दी",       false, MAKELANGID( LANG_HINDI, SUBLANG_HINDI_INDIA ),               L"यह चयनित वॉइस सेटिंग्स के साथ हिंदी में एक उदाहरण पाठ है" },
  { L"Italian",               L"Italiano",  false, MAKELANGID( LANG_ITALIAN, SUBLANG_ITALIAN ),                 L"Questo è un texto di esempio in italiano con le impostazioni vocalи selezionate" },
  { L"Japanese",              L"日本語",     false, MAKELANGID( LANG_JAPANESE, SUBLANG_JAPANESE_JAPAN ),         L"これは選択された音声設定を使用した日本語のサンプルテキストです"},
  { L"Korean",                L"한국어",     false, MAKELANGID( LANG_KOREAN, SUBLANG_KOREAN ),                   L"이것은 선택된 음성 설정을 사용한 한국어 예제 텍스트입니다" },
  { L"Portuguese",            L"Português", false, MAKELANGID( LANG_PORTUGUESE, SUBLANG_PORTUGUESE ),           L"Este é um texto de exemplo em português com as definições de voz selecionadas" },
  { L"Portuguese (Brazil)",   L"Português (Brasil)", false, MAKELANGID( LANG_PORTUGUESE, SUBLANG_PORTUGUESE_BRAZILIAN ), L"Este é um texto de exemplo em português com as configurações de voz selecionadas" },
  { L"Russian",               L"Русский",   false, MAKELANGID( LANG_RUSSIAN, SUBLANG_RUSSIAN_RUSSIA ),          L"Это пример текста на русском языке с выбранными настройками голоса" },
  { L"Spanish",               L"Español",   false, MAKELANGID( LANG_SPANISH, SUBLANG_SPANISH ),                 L"Este es un texto de ejemplo en español con la configuración de voz seleccionada" },
  { L"Valencian",             L"Valencià",  false, MAKELANGID( LANG_CATALAN, SUBLANG_VALENCIAN_VALENCIA ),      L"Este és un text d'exemple en valencià amb la configuració de veu seleccionada" }
};

// ---------------------------------------------------------------------------
// Localized UI string IDs
//
// Keys into the per-language tables in localized_strings.h, resolved by
// GetLocalizedString (a by-value lookup: no ordering, range or arithmetic
// assumption anywhere). Nothing persists these numbers — the registry, the
// .ssc/.ssz formats and the translation scripts all work by NAME — so a block
// can be renumbered whenever it needs to be.
//
// One block of 100 per UI area, with free numbers inside each block so a new
// string can join its neighbours instead of being appended at the end of the
// file:
//
//   100-199  Main window & category window
//   200-299  Settings dialog
//   300-399  Tray icon & menu
//   400-499  About & errors
//   500-599  Categories & phrases (add / edit / delete)
//   600-699  Import & export
//   700-799  Gaze / Dwell-click
//   800-899  Board & category styles
//   900-999  Help & shared text
// ---------------------------------------------------------------------------

// --- 100-199  Main window & category window --------------------------------
#define PLAY_BUTTON_TEXT_ID                           100
#define PLAY_BUTTON_TEXT_PLAYING_ID                   101
#define CATEGORIES_BUTTON_TEXT_ID                     102

#define CATEGORY_SHORTCUTS_TEXT_ID                    150  // strip between categories and phrases

// Category window right-click menu (160-169, categories-phrases.spec.md CAT-F59).
// Help / Settings / Gaze / Hide reuse SETTINGS_HELP_BUTTON_ID and the TRAYICON_* ids.
#define CONTEXT_MENU_PASTE_ID                         160
#define CONTEXT_MENU_ZOOM_IN_ID                       161
#define CONTEXT_MENU_ZOOM_OUT_ID                      162
#define CONTEXT_MENU_ZOOM_RESET_ID                    163
// Per-button entries (CAT-F59); Add / Delete reuse ADD_DIALOG_*_TITLE_ID and
// DELETE_*_CONFIRMATION_TITLE_ID, each with "..." appended like Edit / Export
#define CONTEXT_MENU_EDIT_ID                          164
#define CONTEXT_MENU_MOVE_LEFT_ID                     165
#define CONTEXT_MENU_MOVE_RIGHT_ID                    166
#define CONTEXT_MENU_EXPORT_CATEGORY_ID               167

// Board information box (170-179, CAT-F60); the language line reuses SETTINGS_LANGUAGE_LABEL_ID
#define BOARD_INFO_TITLE_ID                           170
#define BOARD_INFO_UNTITLED_ID                        171
#define BOARD_INFO_CREDITS_LABEL_ID                   172
#define BOARD_INFO_CATEGORIES_LABEL_ID                173
#define BOARD_INFO_PHRASES_LABEL_ID                   174

// --- 200-299  Settings dialog ----------------------------------------------
// Listed in dialog order, top to bottom (resources/SimonSays.rc,
// IDD_SETTINGS_DIALOG), so this block reads like the window itself.

#define SETTINGS_DIALOG_TITLE_TEXT_ID                 200

// Default text and the toggles under it (210-219)
#define SETTINGS_DEFAULT_TEXT_LABEL_ID                210
#define SETTINGS_USE_DEFAULT_TEXT_ID                  211
#define SETTINGS_SHOW_TOUCH_KEYBOARD_ID               212
#define SETTINGS_SHOW_QUICK_BUTTONS_ID                213

// Language, voice and voice test (220-229)
#define SETTINGS_LANGUAGE_LABEL_ID                    220
#define SETTINGS_VOICE_LABEL_ID                       221
#define SETTINGS_TEST_VOICE_BUTTON_ID                 222

// Volume and rate sliders (230-239)
#define SETTINGS_VOLUME_LABEL_ID                      230
#define SETTINGS_RATE_LABEL_ID                        231

// Category window and phrase selection (240-249)
#define SETTINGS_MINIMIZE_CATEGORY_WINDOW_ID          240
#define SETTINGS_REMEMBER_CATEGORY_WINDOW_ID          241
#define SETTINGS_AUTORESIZE_CATEGORY_WINDOW_ID        242
#define SETTINGS_SPEAK_ON_CLICK_ID                    243

// Playback behavior (250-259)
#define SETTINGS_STOP_PREVIOUS_PLAYBACK_ID            250
#define SETTINGS_INCREASE_VOLUME_WHEN_PLAYING_ID      251
#define SETTINGS_REDUCE_OTHER_AUDIO_WHEN_PLAYING_ID   252
#define SETTINGS_OUTPUT_DEVICE_LABEL_ID               253
#define SETTINGS_OUTPUT_DEVICE_DEFAULT_ID             254
#define SETTINGS_OUTPUT_DEVICE_NOT_CONNECTED_ID       255  // appended to the saved device's name
#define SETTINGS_LISTEN_SETTINGS_BUTTON_ID            256
#define SETTINGS_LISTEN_SETTINGS_TOOLTIP_ID           257

// Dialog buttons (260-269)
#define SETTINGS_OK_BUTTON_ID                         260
#define SETTINGS_CANCEL_BUTTON_ID                     261
#define SETTINGS_HELP_BUTTON_ID                       262

// --- 300-399  Tray icon & menu ---------------------------------------------
#define TRAYICON_TOOLTIP_ID                           300

// Menu entries, in menu order (310-329) — settings.spec.md SET-F31
#define TRAYICON_SHOW_ID                              310
#define TRAYICON_HIDE_ID                              311
#define TRAYICON_SETTINGS_ID                          312
#define TRAYICON_DWELL_ID                             313
#define TRAYICON_WEB_ID                               314
#define TRAYICON_ABOUT_ID                             315
#define TRAYICON_FEEDBACK_ID                          316
#define TRAYICON_EXIT_ID                              317

// Exit confirmation, asked by the tray menu and the category window menu (SET-F33)
#define EXIT_CONFIRM_TITLE_ID                         330  // also the category window menu entry (+ "...")
#define EXIT_CONFIRM_MESSAGE_ID                       331

// --- 400-499  About & errors -----------------------------------------------
#define ABOUT_TITLE_ID                               400
#define ABOUT_1_ID                                    401
#define ABOUT_2_ID                                    402

#define ERROR_TITLE_ID                               450
#define ERROR_SAVE_FAILED_MESSAGE_ID                  452  // title reuses ERROR_TITLE_ID
#define OUTPUT_DEVICE_MISSING_MESSAGE1_ID             453  // + device name + MESSAGE2; title reuses ERROR_TITLE_ID
#define OUTPUT_DEVICE_MISSING_MESSAGE2_ID             454

#define TASKBAR_WIDGETS_HINT_TITLE_ID                 460  // show-once Widgets hint (taskbar.spec.md TBR-F13)
#define TASKBAR_WIDGETS_HINT_MESSAGE_ID               461

// --- 500-599  Categories & phrases -----------------------------------------
// Add dialog (500-509)
#define ADD_DIALOG_CATEGORY_TITLE_ID                  500
#define ADD_DIALOG_PHRASE_TITLE_ID                    501
#define ADD_DIALOG_CATEGORY_TEXT_LABEL_ID             502
#define ADD_DIALOG_PHRASE_TEXT_LABEL_ID               503
#define ADD_DIALOG_OK_BUTTON_ID                       504
#define ADD_DIALOG_CANCEL_BUTTON_ID                   505
#define NEW_PHRASE_DEFAULT_TEXT_ID                    506

// Edit dialog (510-519)
#define EDIT_DIALOG_CATEGORY_TITLE_ID                 510
#define EDIT_DIALOG_PHRASE_TITLE_ID                   511
#define EDIT_DIALOG_TEXT_LABEL_ID                     512
#define EDIT_DIALOG_OK_BUTTON_ID                      513
#define EDIT_DIALOG_CANCEL_BUTTON_ID                  514

// Name conflict (520-529)
#define CATEGORY_NAME_CONFLICT_TITLE_ID               520
#define CATEGORY_NAME_CONFLICT_MESSAGE_ID             521

// Deletion confirmations (530-549) — title first, then message parts
#define DELETE_CATEGORY_CONFIRMATION_TITLE_ID         530
#define DELETE_CATEGORY_CONFIRMATION_MESSAGE1_ID      531
#define DELETE_CATEGORY_CONFIRMATION_MESSAGE2_ID      532
#define DELETE_PHRASE_CONFIRMATION_TITLE_ID           535
#define DELETE_PHRASE_CONFIRMATION_MESSAGE1_ID        536
#define DELETE_PHRASE_CONFIRMATION_MESSAGE2_ID        537
#define DELETE_ALL_CATEGORIES_CONFIRMATION_TITLE_ID   540
#define DELETE_ALL_CATEGORIES_CONFIRMATION_MESSAGE1_ID 541
#define DELETE_ALL_CATEGORIES_CONFIRMATION_MESSAGE2_ID 542

// Bulk entry from pasted text / dropped .txt files (550-559, CAT-F52..F56)
#define TEXT_PREVIEW_TITLE_ID                         550  // count is appended as " (n)"
#define TEXT_PREVIEW_ADD_MESSAGE1_ID                  551  // + category name + MESSAGE2
#define TEXT_PREVIEW_ADD_MESSAGE2_ID                  552
#define TEXT_PREVIEW_NEW_CATEGORY_MESSAGE1_ID         553  // + category name + MESSAGE2
#define TEXT_PREVIEW_NEW_CATEGORY_MESSAGE2_ID         554
#define TEXT_PREVIEW_NO_TEXT_MESSAGE_ID               555  // title reuses TEXT_PREVIEW_TITLE_ID
#define SOUND_DROP_COPY_FAILED_MESSAGE1_ID            556  // + file name + MESSAGE2; title reuses ERROR_TITLE_ID (CAT-F58)
#define SOUND_DROP_COPY_FAILED_MESSAGE2_ID            557

// --- 600-699  Import & export ----------------------------------------------
// Import (600-649)
#define IMPORT_CATEGORIES_DIALOG_TITLE_ID             600
#define IMPORT_CATEGORIES_DIALOG_FILTER_ID            601
#define IMPORT_CATEGORY_OVERWRITE_TITLE_ID            605
#define IMPORT_CATEGORY_OVERWRITE_MESSAGE1_ID         606
#define IMPORT_CATEGORY_OVERWRITE_MESSAGE2_ID         607
#define IMPORT_SUCCESS_TITLE_ID                       610
#define IMPORT_SUCCESS_MESSAGE_ID                     611
#define IMPORT_FAILURE_TITLE_ID                       612
#define IMPORT_FAILURE_MESSAGE_ID                     613
#define IMPORT_LANGUAGE_MISMATCH_TITLE_ID             615
#define IMPORT_LANGUAGE_MISMATCH_MESSAGE1_ID          616
#define IMPORT_LANGUAGE_MISMATCH_MESSAGE2_ID          617
#define IMPORT_LANGUAGE_UNSUPPORTED_TITLE_ID          620
#define IMPORT_LANGUAGE_UNSUPPORTED_MESSAGE1_ID       621
#define IMPORT_LANGUAGE_UNSUPPORTED_MESSAGE2_ID       622
#define DEFAULT_PHRASES_BOARD_NAME_ID                 625 // "default phrases" in shipped board file names/titles (PORT-F41)
#define IMPORT_FILE_CONFIRM_TITLE_ID                  630 // a dropped or opened board file asks before importing (PORT-F13/F15)
#define IMPORT_FILE_CONFIRM_MESSAGE1_ID               631 // + file name + MESSAGE2
#define IMPORT_FILE_CONFIRM_MESSAGE2_ID               632

// Export (650-699)
#define EXPORT_CATEGORIES_DIALOG_TITLE_ID             650
#define EXPORT_CATEGORIES_DIALOG_FILTER_ID            651
#define EXPORT_CATEGORY_CONFIRMATION_TITLE_ID         655
#define EXPORT_CATEGORY_CONFIRMATION_MESSAGE1_ID      656
#define EXPORT_CATEGORY_CONFIRMATION_MESSAGE2_ID      657
#define EXPORT_SUCCESS_TITLE_ID                       660
#define EXPORT_SUCCESS_MESSAGE_ID                     661
#define EXPORT_FAILURE_TITLE_ID                       662
#define EXPORT_FAILURE_MESSAGE_ID                     663

// --- 700-799  Gaze / Dwell-click (dwell.spec.md) ---------------------------
#define DWELL_DIALOG_TITLE_ID                         700
#define DWELL_INTRO_ID                                701

// Activation mode (710-719)
#define DWELL_MODE_GROUP_ID                           710
#define DWELL_MODE_AUTO_ID                            711
#define DWELL_MODE_MOUSE_ID                           712
#define DWELL_MODE_HID_ID                             713
#define DWELL_MODE_OFF_ID                             714

// Tuning (720-729)
#define DWELL_TIME_LABEL_ID                           720
#define DWELL_TOLERANCE_LABEL_ID                      721
#define DWELL_COOLDOWN_LABEL_ID                       722
#define DWELL_COLOR_BUTTON_ID                         723
#define DWELL_REARM_CHECK_ID                          724
#define DWELL_LOCKON_LABEL_ID                         725

// Detection probe & status (730-749)
#define DWELL_DETECT_GROUP_ID                         730
#define DWELL_PROBE_LOOK_ID                           731
#define DWELL_PROBE_MOUSE_ID                          732
#define DWELL_STATUS_INITIAL_ID                       735
#define DWELL_STATUS_GAZE_ID                          736
#define DWELL_STATUS_MOUSE_ID                         737
#define DWELL_STATUS_LOOK_HINT_ID                     738
#define DWELL_HID_UNAVAILABLE_ID                      739
#define DWELL_STATUS_DUMP_RUNNING_ID                  740
#define DWELL_STATUS_DUMP_SAVED_ID                    741
#define DWELL_STATUS_DUMP_FAILED_ID                   742

// Passive detection signals (750-769)
#define DWELL_SIGNALS_GROUP_ID                        750
#define DWELL_SIGNAL_HID_LABEL_ID                     751
#define DWELL_SIGNAL_TOOL_LABEL_ID                    752
#define DWELL_SIGNAL_WEC_LABEL_ID                     753
#define DWELL_SIGNAL_YES_ID                           755
#define DWELL_SIGNAL_NO_ID                            756
#define DWELL_SIGNAL_NONE_ID                          757
#define DWELL_SIGNAL_HID_LIVE_ID                      758
#define DWELL_SIGNAL_HID_IDLE_ID                      759
#define DWELL_SIGNAL_HID_OFF_ID                       760

// Buttons (770-779)
#define DWELL_APPLY_BUTTON_ID                         770
#define DWELL_RESET_BUTTON_ID                         771
#define DWELL_DUMP_BUTTON_ID                          772
#define DWELL_CHECK_BUTTON_ID                         773  // dwell.spec.md REQ-F113

// Gaze check (780-789, dwell.spec.md REQ-F113)
#define DWELL_CHECK_INTRO_ID                          780
#define DWELL_CHECK_NO_GAZE_ID                        781
#define DWELL_CHECK_SECONDS_LEFT_ID                   782  // followed by the number
#define DWELL_CHECK_CLOSE_ID                          783

// --- 800-899  Board & category styles (board-style.spec.md STY-F53) --------
#define IMPORT_BOARD_STYLE_REPLACE_TITLE_ID           800
#define IMPORT_BOARD_STYLE_REPLACE_MESSAGE_ID         801
#define BOARD_STYLE_CHANGED_TITLE_ID                  810
#define BOARD_STYLE_CHANGED_MESSAGE_ID                811
#define MSGBOX_YES_BUTTON_ID                          820  // message dialog buttons (LOC-F33);
#define MSGBOX_NO_BUTTON_ID                           821  // OK/Cancel reuse SETTINGS_OK/CANCEL_BUTTON_ID

// --- 900-999  Help & shared text -------------------------------------------
// HELP_CONTENT_ID is retired: the in-app help window was replaced by the
// generated HTML pages shipped in <exe dir>\help\ (F1 opens one in the
// browser). The #define stays only because HelpWindow.cpp still compiles
// against it; no language table carries the string any more, so a lookup
// returns "".
#define HELP_CONTENT_ID                               900  // retired, see above
#define HELP_CONTENT_FILE_NAME_ID                     901  // written by scripts/build_help_html.ps1
#define AMPERSAND_REPLACEMENT_ID                      950  // export filenames (localization.spec.md)

#endif // stdafx_h