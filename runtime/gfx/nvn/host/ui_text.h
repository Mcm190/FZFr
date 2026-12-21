// Text the host shows the player (runtime/ui_text.c): one catalog, keyed by stable ids. The software keyboard reads it
// in the game's language (ui_text); the menu and the performance overlay read it in the menu language (menu_text).
#pragma once

typedef enum {
    // Software keyboard
    UI_SWKBD_DEFAULT_NAME,   // text the entry starts with when the game gives none, so a controller can confirm it
    // The on-screen number pad of a digits-only request (ui/menu/text_entry.cpp), in the menu language
    UI_KEYPAD_OK, UI_KEYPAD_CANCEL, UI_KEYPAD_DELETE,

    // Menu: window, tabs, bottom row. UI_MENU_FIRST..UI_MENU_LAST_ID carry English and Russian texts.
    UI_MENU_FIRST,
    UI_MENU_TITLE = UI_MENU_FIRST,
    UI_MENU_TAB_SCREEN, UI_MENU_TAB_SOUND, UI_MENU_TAB_CONTROLS, UI_MENU_TAB_GENERAL,
    UI_MENU_TAB_GRAPHICS,
    UI_MENU_CONTINUE, UI_MENU_QUIT,
    UI_MENU_RESTART,          // Restart game: the game ends as with Quit game and starts again (both menus)
    UI_MENU_ON, UI_MENU_OFF, UI_MENU_DEFAULT_MARK,   // "default" beside the default value
    UI_MENU_AFTER_RESTART,    // note on a setting that is read at start
    UI_MENU_SET_BY_ENV,       // note on a setting an environment variable fixes
    UI_MENU_SAVE_FAILED,
    UI_MENU_VERSION,          // "FZFr %s, game %s": the port version and the game update, beside the title

    // Screen
    UI_MENU_FULLSCREEN, UI_MENU_FULLSCREEN_DESC,
    UI_MENU_WINDOW_SIZE, UI_MENU_WINDOW_SIZE_DESC,
    UI_MENU_RESOLUTION, UI_MENU_RESOLUTION_DESC,
    UI_MENU_ASPECT, UI_MENU_ASPECT_DESC, UI_MENU_ASPECT_WINDOW,
    UI_MENU_QUALITY, UI_MENU_QUALITY_DESC,
    UI_MENU_PRESENT, UI_MENU_PRESENT_DESC, UI_MENU_PRESENT_MAILBOX, UI_MENU_PRESENT_VSYNC, UI_MENU_PRESENT_IMMEDIATE,
    UI_MENU_PRESENT_IN_USE,   // "in use: %s" under the value when the swapchain got another mode than the setting
    UI_MENU_GPU, UI_MENU_GPU_DESC, UI_MENU_GPU_AUTO,
    UI_MENU_PERF_OVERLAY, UI_MENU_PERF_OVERLAY_DESC, UI_MENU_PERF_OFF, UI_MENU_PERF_FPS, UI_MENU_PERF_FULL,
    UI_PERF_LINE_FPS,
    UI_PERF_LINE_FPS_FG,   // the same with frame generation on: game frames / frames shown
    UI_MENU_FPS, UI_MENU_FPS_DESC, UI_MENU_FPS_AUTO,
    UI_MENU_LOGIC_HZ,   // values: 60 Hz..240 Hz
    UI_MENU_FRAMEGEN, UI_MENU_FRAMEGEN_DESC,   // values: UI_MENU_PERF_OFF, UI_MENU_FPS_AUTO, 2x..4x
    UI_MENU_FRAMEGEN_UNEVEN,
    UI_MENU_TEMPORAL, UI_MENU_TEMPORAL_DESC,     // values: off (the game's own), DLSS, FSR 3.1, FSR 4
    UI_MENU_NOT_AVAILABLE,                       // note under the upscaler, frame generation engine, Reflex and Anti-Lag rows
    UI_MENU_VRAM_FULL,                           // note under the internal resolution: the GPU's memory is full
    UI_MENU_LIB_FETCHING,                        // the same rows while their library downloads: %s name, %d percent
    UI_MENU_LIB_FAILED,                          // the download failed: %s name, %s libs.py's message
    UI_MENU_LIB_READY,                           // downloaded by this run: %s name
    UI_MENU_FSR4_LINUX_LIBRARY,                  // note under the upscaler, Linux: FSR 4 picked, its library not found
    UI_MENU_TEMPORAL_QUALITY, UI_MENU_TEMPORAL_QUALITY_DESC,
    UI_MENU_TQ_NATIVE, UI_MENU_TQ_QUALITY, UI_MENU_TQ_BALANCED, UI_MENU_TQ_PERFORMANCE, UI_MENU_TQ_ULTRA,
    UI_MENU_TQ_NATIVE_AA,                        // the 100 % entry with FSR 3.1 or FSR 4 picked: AMD's name for it
    UI_MENU_DLSS_PRESET, UI_MENU_DLSS_PRESET_DESC, UI_MENU_DLSS_PRESET_DEFAULT,
    UI_MENU_CAS, UI_MENU_CAS_DESC,               // values: off, on
    UI_MENU_CAS_SHARPNESS, UI_MENU_CAS_SHARPNESS_DESC,
    UI_MENU_UPSCALER, UI_MENU_UPSCALER_DESC, UI_MENU_UPSCALER_FSR, UI_MENU_UPSCALER_BILINEAR,
    UI_MENU_PICTURE_FIT, UI_MENU_PICTURE_FIT_DESC, UI_MENU_PICTURE_FIT_KEEP, UI_MENU_PICTURE_FIT_STRETCH,
    UI_MENU_HDR, UI_MENU_HDR_DESC,               // values: UI_MENU_FPS_AUTO, UI_MENU_PERF_OFF (FZFR_HDR auto|off)
    UI_MENU_HDR_ACTIVE, UI_MENU_HDR_INACTIVE,    // the note under Auto: the window is HDR10 now, or SDR
    UI_MENU_SHARPNESS, UI_MENU_SHARPNESS_DESC,
    UI_MENU_GROUP_RESOLUTION, UI_MENU_GROUP_PERFORMANCE,   // the Graphics tab's group headings

    // Graphics
    UI_MENU_ANISO, UI_MENU_ANISO_DESC, UI_MENU_ANISO_GAME,
    UI_MENU_DETAIL_LOW, UI_MENU_DETAIL_MEDIUM,
    UI_MENU_DETAIL_HIGH, UI_MENU_DETAIL_ULTRA,

    // Hacks

    // Game

    // Sound
    UI_MENU_VOLUME, UI_MENU_VOLUME_DESC,
    UI_MENU_BACKGROUND_MUTE, UI_MENU_BACKGROUND_MUTE_DESC, UI_MENU_MUTE, UI_MENU_MUTE_DESC,

    // Controls
    UI_MENU_PAD_LAYOUT, UI_MENU_PAD_LAYOUT_DESC, UI_MENU_PAD_LAYOUT_AUTO, UI_MENU_PAD_LAYOUT_NINTENDO,
    UI_MENU_PAD_LAYOUT_XBOX, UI_MENU_PAD_LAYOUT_IN_USE,
    UI_MENU_STICK_DEADZONE, UI_MENU_STICK_DEADZONE_DESC,
    UI_MENU_MENU_SHORTCUT, UI_MENU_MENU_SHORTCUT_DESC, UI_MENU_SHORTCUT_STICKS, UI_MENU_SHORTCUT_MINUS_PLUS, UI_MENU_SHORTCUT_GUIDE,
    UI_MENU_SHORTCUT_STEAM_NOTE, UI_MENU_MENU_TOUCHPAD, UI_MENU_MENU_TOUCHPAD_DESC,
    // Controls tab: the remapping rows (ui/menu/binds_page.cpp)
    UI_BINDS_HELP, UI_BINDS_COL_KEY1, UI_BINDS_COL_KEY2, UI_BINDS_COL_PAD,
    UI_BINDS_GROUP_BUTTONS, UI_BINDS_GROUP_MOVE,
    UI_BINDS_PRESS_KEY,       // "Press a key or mouse button for %s"
    UI_BINDS_PRESS_PAD,       // "Press a controller button for %s"
    UI_BINDS_CANCEL_HINT,     // "Esc cancels, or wait %d s"
    UI_BINDS_TAKEN,           // "%s was taken from %s": the key, the action that lost it
    UI_BINDS_SWAPPED,         // "%s swapped with %s": the two actions
    UI_NOTICE_PADS_MISSING,   // "%d players need a controller each: %d connected" (ov_input.c, controller applet)
    // Controller batteries (input/input_power.c): the Controls tab's rows, the start screen and the low battery notice
    UI_MENU_PADS,             // group heading over the players' rows
    UI_MENU_PAD_PLAYER,       // "Player %d: %s": the player and the controller's name
    UI_MENU_PAD_BATTERY_DESC, UI_MENU_PADS_NONE,
    UI_MENU_PAD_MOVE_DESC,    // a controller's row that can trade places with the player before
    UI_POWER_LOW, UI_POWER_MEDIUM, UI_POWER_HIGH,   // a coarse band: a Switch 2 controller's voltage over Bluetooth, an Xbox pad's sysfs level on xone
    UI_POWER_CHARGING, UI_POWER_CHARGED, UI_POWER_WIRED, UI_POWER_UNKNOWN,
    UI_NOTICE_BATTERY_LOW,    // "Player %d's controller is running out of battery (%s)"
    UI_BINDS_RESET, UI_BINDS_RESET_DESC,
    // the actions, in action order (input_map.h B_A .. B_SR_DOWN)
    UI_BIND_A, UI_BIND_B, UI_BIND_X, UI_BIND_Y, UI_BIND_LCLICK, UI_BIND_RCLICK, UI_BIND_L, UI_BIND_R, UI_BIND_ZL,
    UI_BIND_ZR, UI_BIND_PLUS, UI_BIND_MINUS, UI_BIND_LEFT, UI_BIND_UP, UI_BIND_RIGHT, UI_BIND_DOWN,
    UI_BIND_LSTICK_LEFT, UI_BIND_LSTICK_UP, UI_BIND_LSTICK_RIGHT, UI_BIND_LSTICK_DOWN,
    UI_BIND_RSTICK_LEFT, UI_BIND_RSTICK_UP, UI_BIND_RSTICK_RIGHT, UI_BIND_RSTICK_DOWN, UI_BIND_MUTE,
    UI_BIND_SHAKE,
    // what an action does in the world, in action order up to Minus
    UI_BIND_DESC_A, UI_BIND_DESC_B, UI_BIND_DESC_X, UI_BIND_DESC_Y, UI_BIND_DESC_LCLICK, UI_BIND_DESC_RCLICK,
    UI_BIND_DESC_L, UI_BIND_DESC_R, UI_BIND_DESC_ZL, UI_BIND_DESC_ZR, UI_BIND_DESC_PLUS, UI_BIND_DESC_MINUS,
    UI_BIND_DESC_DPAD, UI_BIND_DESC_MOVE, UI_BIND_DESC_CAMERA, UI_BIND_DESC_MUTE,
    UI_BIND_DESC_SHAKE,
    // key names, in key id order KEY_SPACE .. KEY_PAGEDOWN (letters, digits, F keys and punctuation show as themselves)
    UI_KEY_SPACE, UI_KEY_TAB, UI_KEY_LSHIFT, UI_KEY_LCTRL, UI_KEY_UP, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT,
    UI_KEY_MOUSE_L, UI_KEY_MOUSE_R, UI_KEY_MOUSE_M, UI_KEY_MOUSE_X1, UI_KEY_MOUSE_X2,
    UI_KEY_ENTER, UI_KEY_BACKSPACE, UI_KEY_RSHIFT, UI_KEY_RCTRL, UI_KEY_LALT, UI_KEY_CAPSLOCK, UI_KEY_INSERT,
    UI_KEY_DELETE, UI_KEY_HOME, UI_KEY_END, UI_KEY_PAGEUP, UI_KEY_PAGEDOWN,
    UI_KEY_NUM_FMT,           // "Num %s": a numpad key
    // gamepad buttons, in pad id order PAD_SOUTH .. PAD_ZR, then the PlayStation face labels
    UI_PAD_SOUTH, UI_PAD_EAST, UI_PAD_WEST, UI_PAD_NORTH, UI_PAD_LSTICK, UI_PAD_RSTICK, UI_PAD_L, UI_PAD_R,
    UI_PAD_START, UI_PAD_BACK, UI_PAD_DPAD_LEFT, UI_PAD_DPAD_UP, UI_PAD_DPAD_RIGHT, UI_PAD_DPAD_DOWN, UI_PAD_ZL,
    UI_PAD_ZR,
    UI_PAD_CROSS, UI_PAD_CIRCLE, UI_PAD_SQUARE, UI_PAD_TRIANGLE,

    // Menu tab
    UI_MENU_MENU_LANG, UI_MENU_MENU_LANG_DESC, UI_MENU_MENU_LANG_AUTO,

    // Language names, each in its own language and the same in every row (game language and menu language lists)
    UI_MENU_LANGNAME_EN, UI_MENU_LANGNAME_JA, UI_MENU_LANGNAME_FR, UI_MENU_LANGNAME_DE, UI_MENU_LANGNAME_IT,
    UI_MENU_LANGNAME_ES, UI_MENU_LANGNAME_NL, UI_MENU_LANGNAME_PT, UI_MENU_LANGNAME_PT_BR, UI_MENU_LANGNAME_RU,
    UI_MENU_LANGNAME_ZH_HANS, UI_MENU_LANGNAME_ZH_HANT, UI_MENU_LANGNAME_KO,
    // menu languages the game does not ship (its texts then in es for ca, gl, eu; rebuilt in tr; in English for pl, uk)
    UI_MENU_LANGNAME_ES_419, UI_MENU_LANGNAME_CA, UI_MENU_LANGNAME_GL, UI_MENU_LANGNAME_EU, UI_MENU_LANGNAME_PL,
    UI_MENU_LANGNAME_TR, UI_MENU_LANGNAME_UK,
    // game language added by update 1.7.0 (Polish came in 1.5.0): offered when the RomFS ships its Mals folder
    UI_MENU_LANGNAME_TH,
    // menu languages the game does not ship (its texts rebuilt over the English)
    UI_MENU_LANGNAME_VI, UI_MENU_LANGNAME_ID, UI_MENU_LANGNAME_AR, UI_MENU_LANGNAME_HI,
    UI_MENU_LANGNAME_LAST = UI_MENU_LANGNAME_HI,

    // Advanced
    UI_MENU_OPEN_LOG, UI_MENU_OPEN_LOG_DESC,
    UI_MENU_COPY_INFO, UI_MENU_COPY_INFO_DESC, UI_MENU_COPY_INFO_DONE,
    UI_MENU_ACTION_FAILED,    // beside a button whose action did not work (no clipboard, no folder)
    UI_MENU_RESET, UI_MENU_RESET_DESC, UI_MENU_RESET_CONFIRM, UI_MENU_RESET_YES, UI_MENU_RESET_NO,

    // Performance overlay
    UI_MENU_OV_FPS, UI_MENU_OV_FRAME_MS, UI_MENU_OV_GAME_PCT, UI_MENU_OV_MAX_MS,
    UI_MENU_OV_GPU, UI_MENU_OV_CPU, UI_MENU_OV_RAM, UI_MENU_OV_VRAM, UI_MENU_OV_NONE,
    UI_MENU_OV_REPLAY, UI_MENU_OV_GPU_TIME, UI_MENU_OV_PIPE_WAIT, UI_MENU_OV_TEX_UPLOADS,
    UI_MENU_OV_MAIN_CPU, UI_MENU_OV_RENDER_CPU, UI_MENU_OV_SLOW, UI_MENU_OV_PER_MIN,
    // number formats of the overlay's cells (printf, one number each)
    UI_MENU_OV_FMT_PCT, UI_MENU_OV_FMT_TEMP, UI_MENU_OV_FMT_POWER, UI_MENU_OV_FMT_MHZ, UI_MENU_OV_FMT_GB,
    UI_MENU_OV_FMT_GB_OF, UI_MENU_OV_GAME_GB, UI_MENU_OV_FMT_MS, UI_MENU_OV_PER_FRAME,
    // the picture lines: window and game image sizes, the scaling to the window and presentation
    UI_MENU_OV_WINDOW, UI_MENU_OV_OUTPUT, UI_MENU_OV_INTERNAL, UI_MENU_OV_SCALING, UI_MENU_OV_PRESENT,
    UI_MENU_OV_FMT_SIZE,      // "%ux%u"
    UI_MENU_OV_FMT_FSR,       // "AMD FSR 1, sharpness %d%%"
    UI_MENU_OV_SCALE_NONE, UI_MENU_OV_SCALE_BILINEAR,
    UI_MENU_OV_UPSCALER,      // the overlay's row of the AI upscaler (DLSS, FSR 3.1)
    UI_MENU_OV_FMT_UPSCALE,   // "%s %ux%u -> %ux%u": engine, the 3D size it took, its picture
    UI_MENU_OV_FMT_3D_PCT,    // "3D %.0f%%": over the graph of the 3D height as a share of the picture's
    UI_MENU_OV_DEFAULT,       // "default": after the DLSS model NVIDIA's default picks
    UI_MENU_OV_REQUESTED,     // "requested": after the DLSS model the game asks for (a driver override may differ)

    // Start screen (ui/launcher/launcher.cpp)
    UI_LAUNCH_SUBTITLE, UI_LAUNCH_PLAY,
    UI_LAUNCH_NO_TOOLS, UI_LAUNCH_SOURCE, UI_LAUNCH_PICK,
    UI_LAUNCH_CANCEL,
    UI_LAUNCH_SETUP_FAILED,   // "Set up failed: %s"
    // why it failed, by prepare.py's "error <code> <detail>" code (launcher_setup.cpp): "%s" is the detail (a folder,
    // a build id, a file count or the failing tool's English message); STOPPED, CANCELLED and NO_SETUP have none
    UI_SETUP_ERR_SOURCE, UI_SETUP_ERR_NOGAME, UI_SETUP_ERR_ENCRYPTED, UI_SETUP_ERR_VERSION, UI_SETUP_ERR_ROMFS,
    UI_SETUP_ERR_FAILED, UI_SETUP_ERR_IO, UI_SETUP_ERR_STOPPED, UI_SETUP_ERR_CANCELLED, UI_SETUP_ERR_NO_SETUP,
    UI_SETUP_ERR_MOVED,   // "... %s": the last setup's game files folder, no longer there (#188)
    UI_SETUP_ERR_MISMATCH,   // "... %s": which version the RomFS and exefs/main are (#315)
    // the setup's steps (tools/prepare/prepare.py STEPS), and the mark of one an earlier setup already did
    UI_LAUNCH_STEP_CHECK, UI_LAUNCH_STEP_EXEFS, UI_LAUNCH_STEP_ROMFS, UI_LAUNCH_STEP_GENERATE, UI_LAUNCH_STEP_COMPILE,
    UI_LAUNCH_STEP_SHADERS, UI_LAUNCH_STEP_WARM,
    UI_LAUNCH_SHORTCUT, UI_LAUNCH_SHORTCUT_DONE, UI_LAUNCH_SHORTCUT_FAILED,   // DONE: "... %s" (the shortcut's path)
    // the Mods page (ui/launcher/mods.cpp): CONFIRM and CODE_BUILD take %s (the mod's name, the build id)
    // the GameBanana tab (ui/launcher/mods_browse.cpp): BY "%s" (author), LICENSE "%s", INSTALL "%s" (file name),
    // CONFIRM "%s ... %s" (file, author), PAGE "%d ... %d", ERROR "%s" (what failed), RATED "%s" (content ratings)
    // the update (ui/launcher/launcher_update.cpp): UPDATE "... %s ... %d MB" (tag, size), FETCHING "... %s" (tag),
    // FAILED "... %s" (why), UPDATED "... %s" (tag); the Menu tab's switch
    // the update card (TITLE: the release; DETAIL: the version in use and the download's MB) and the main page's rows
    // the update set up beside the version played: PREPARING "... %s ..." (tag), PREPARED "%s ..." (tag), RESTART the
    // button, PREPARE_FAILED "... %s ..." (why; the new version's start sets it up instead)
    // the Game files page: the setup's steps (INSTALLS_TO: "... %s", the game folder) and what a setup installed
    UI_LAUNCH_NO_SOURCE,
    UI_LAUNCH_OPEN_FOLDER,
    // the Tools page (BACKUP_NOTE, IMPORT_NOTE: the player's name; BACKUP_DONE, IMPORT_DONE: the zip; IMPORT_NOSAVE: the
    // folder; VERSION, UNDO_ROW, UNDO_ASK: a version; FAILED: why)
    UI_LAUNCH_NO_GAME_DATA,   // the start screen's lower right: the player brings the game, the port ships none
    // the last run's end (ui/launcher/launcher_lastrun.cpp): KNOWN "... #%d ..." (issue), FIXED "... %s ..." (tag),
    // OPEN "... #%d" (issue): the buttons open the issue or the bug form
    // the Profiles page (ui/launcher/launcher_players.cpp): PLAYER "...: %s" (the main page's row, the name),
    // CONFIRM "... %s ..." (the name)
    UI_SETUP_ERR_SPACE,   // "... %s ...": what the setup needs and what is free, where (tools/prepare/gamecopy.py)
    // General tab: the start screen at start (launcher.cpp console_start), its choices after Automatic
    // the game files the setup left are not where it left them (launcher.cpp files_gone): the state line, and under it
    // HELP "... %s ..." (where they were)
    // the setup's copies found in the usual places (launcher.cpp found_copies): the list's title, the line while it
    // looks, and the kind of a loose copy
    UI_LAUNCH_FOUND_SEARCHING,
    // no GPU here can run the game (launcher.cpp gpu_bad, vk_gpu_check.h): the warning, then one line per GPU: OLD "%s:
    // ... %s ..." (name, what its driver offers), EXT "%s ... %s ... %s" (name, what it offers, the missing extension),
    // QUEUE and SKIPPED "%s" (name), SOFTWARE "... %s ..." (the CPU renderer's name); NO_DRIVER with no Vulkan at all;
    // HELP what to install (HELP_WIN on Windows, where Mesa and the Linux releases mean nothing)
    UI_LAUNCH_GPU_NONE,
    UI_LAUNCH_GPU_HELP, UI_LAUNCH_GPU_HELP_WIN,
    // the start screen's own file browser (launcher_browse.cpp): pick the folder shown, a folder with nothing to show,
    // one that cannot be listed
    UI_BROWSE_USE, UI_BROWSE_EMPTY, UI_BROWSE_UNREADABLE,
    // the native start screen's smaller pages (ui/pages: setup, update, profiles, whats_new, about, tools): their
    // header titles, the welcome of a first run, Rename, and the About and What's new pages' own lines (What's new: the
    // link to every release, a release card's marks, the line while the releases are asked for and when none is known);
    // CREDIT_* name who made what
    // the native start screen's home (ui/pages/home/home.cpp): the Get Mods tile, a tile's Ready and Needs attention marks,
    // the update tile's New, the dock's Window (out of fullscreen); and the shell's toast when a mod's pages faulted
    // the native Mods page (ui/pages/mods/mods_view.cpp): its filters, a line's Update button and Code mark, its
    // hints, and a mod's details
    // the native Get Mods page (ui/pages/get_mods/get_mods_view.cpp): a mod's sections, the pager's buttons, the blurred
    // pictures' note, the order's label, and the install's card and result (the rest are the older tab's UI_GB_*)
    // the category of GameBanana's sounds (listed with its mods) and a sound's audio preview: the X hint, a card's pill
    // and the line of its page
    // the native in-game overlay (ui/overlay/overlay_view.cpp): its Game tab, the tile that goes back to the game and
    // the tile's mark, the line under the question before Quit game, and the note over the Mods tab's list
    // the two answers of that question when a start screen started the game: the game alone ends and the start
    // screen comes back, or everything ends
    // the line under the question before Restart game
    // an address a mod asked to open in the browser and the system could not (ui/shell/view/shell_feed.cpp): the card's
    // title over the address, and its button that puts the address on the clipboard
    // the native UI's file explorer (ui/pages/explorer/explorer.cpp): the path row, the columns, the footer's button that opens
    // the folder in the system's file manager, why a list is empty, the places, the hints, and what each pick asks for
    // a mod's details (ui/pages/mods/mods_view.cpp) from what GameBanana said of it when it was installed
    // which start screen and menu (settings_tabs.cpp tab_general, fzfr.ini [ui] shell: the classic one or the new one),
    // the new one's theme and contrast, and the classic start screen's card that offers the new one (launcher.cpp)
    UI_SETUP_HEADING, UI_SETUP_INTRO, UI_SETUP_CHOOSE_GAME, UI_SETUP_FOLDER, UI_SETUP_LOOSE, UI_SETUP_BUILD,
    UI_SETUP_UPDATE, UI_SETUP_TIME, UI_SETUP_BUILDING, UI_SETUP_READY, UI_SETUP_WHERE, UI_SETUP_READY_HELP, UI_LAUNCH_STEP_INSTALL,
    // the setup window's optional FSR 4 card (Linux, setup_window.cpp): its title, its line when none is chosen or one is
    // in the game folder already, its button that takes the choice back, MISSING "... %s" (the folder picked), and the
    // setup's error when the library is not one (ERR_FSR4 "... %s": the path; tools/prepare/prepare.py find_fsr4)
    UI_SETUP_FSR4, UI_SETUP_FSR4_NONE, UI_SETUP_FSR4_KEPT, UI_SETUP_FSR4_CLEAR, UI_SETUP_FSR4_MISSING, UI_SETUP_ERR_FSR4,
    // the Graphics tab's rows for the game's post effects (settings_tabs.cpp tab_graphics, core/boot/patches.c)
    UI_MENU_MOTION_BLUR, UI_MENU_MOTION_BLUR_DESC, UI_MENU_VIGNETTE, UI_MENU_VIGNETTE_DESC, UI_MENU_CHROMATIC,
    UI_MENU_CHROMATIC_DESC,
    // the Graphics tab's Draw distance row (settings_tabs.cpp tab_graphics, core/boot/patches.c draw_distance, #10) and
    // the name of its 100 %
    UI_MENU_DRAW_DISTANCE, UI_MENU_DRAW_DISTANCE_DESC, UI_MENU_DRAW_DISTANCE_CONSOLE,
    // the Graphics tab's Shadow resolution row (settings_tabs.cpp tab_graphics, core/boot/game_video.c kShadowHalf, #12)
    UI_MENU_SHADOW_SIZE, UI_MENU_SHADOW_SIZE_DESC, UI_MENU_SHADOW_SIZE_CONSOLE, UI_MENU_SHADOW_SIZE_HALF,
    UI_MENU_SHADOW_SIZE_DOUBLE, UI_MENU_FOG, UI_MENU_FOG_DESC,
    UI_MENU_LAST_ID = UI_MENU_FOG_DESC,
    UI_TEXT_COUNT
} UiTextId;

// UTF-8 text for id in the language of ov_language(); English when the catalog has no row for that language.
const char *ui_text(UiTextId id);
// The same for an explicit catalog language ("en", "ja", "fr", "de", "it", "es", "nl", "pt", "pt-BR", "ru",
// "zh-Hans", "zh-Hant", "ko", "es-419", "ca", "gl", "eu", "pl", "tr", "uk", "th", "vi", "id", "ar",
// "hi"); an empty entry gives the English text.
const char *ui_text_in(const char *lang, UiTextId id);
// 1 when the row of lang has its own text for id (no fallback to English), for the probe.
int ui_text_defined(const char *lang, UiTextId id);
// The catalog language for a Switch language code ("en-GB" -> "en", "zh-CN" -> "zh-Hans", ...).
const char *ui_text_lang(const char *switch_code);

// Menu text: ui_text_in(menu_lang(), id). The menu language is FZFR_MENU_LANG (a catalog language); unset, the system
// UI language when the catalog has it, else English. Follows a live change of the setting.
const char *menu_text(UiTextId id);
const char *menu_lang(void);
