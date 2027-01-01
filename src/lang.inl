// ClientManager 模組：多語系字串表 (繁中 / 簡中 / 英 / 日 / 韓)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  多語系：繁體中文 / 簡體中文 / 英文 / 日文 / 韓文
// ---------------------------------------------------------------------------
enum UiLang { UL_AUTO = 0, UL_ZHTW = 1, UL_ZHCN = 2, UL_EN = 3, UL_JA = 4, UL_KO = 5 };
static const int kLangCount = 5;   // 可選的語言數 (不含自動)

enum StrId {
    S_NO_GAME,
    S_NO_GAME_PATH,
    S_NO_LAUNCHER,
    S_RESTART_FAIL,
    S_NEED_ONE_CORE,
    S_ALREADY_RUNNING,
    S_AFF_RESET,
    S_TIP_LIMITING,
    S_TIP_NOGAME,
    S_TIP_HEADER,
    S_TIP_CPU,
    S_TIP_GPU,
    S_TIP_IO,
    S_TIP_CORES,
    S_PRIO_1,
    S_PRIO_2,
    S_PRIO_3,
    S_PRIO_4,
    S_PRIO_5,
    S_PRIO_6,
    S_IO_1,
    S_IO_2,
    S_IO_3,
    S_IO_4,
    S_M_TOGGLE,
    S_M_LOCK,
    S_M_RESET,
    S_M_GAMEPRIO,
    S_M_CPUPRIO,
    S_M_CPUAFF,
    S_M_GPUPRIO,
    S_M_TIPSHOW,
    S_M_IOPRIO,
    S_AFF_ALL,
    S_AFF_P,
    S_AFF_PNOHT,
    S_AFF_NOHT,
    S_AFF_E,
    S_CORE_ITEM,
    S_CORE_P,
    S_CORE_P_HT,
    S_CORE_E,
    S_CORE_E_HT,
    S_CORE_PHYS,
    S_CORE_HT,
    S_SMT_INTEL,
    S_SMT_OTHER,
    S_M_LIMIT,
    S_M_ENABLE,
    S_M_ECO,
    S_M_COND,
    S_C_ALWAYS,
    S_C_MIN,
    S_C_BG,
    S_M_RATIO,
    S_M_RESTARTMENU,
    S_M_RESTART_CLIENT,
    S_M_RESTART_LAUNCHER,
    S_M_TERM,
    S_M_LANG,
    S_L_AUTO,
    S_OV_LIMITING,
    S_M_MON,
    S_MON_ENABLE,
    S_MON_ITEMS,
    S_MON_PCT,
    S_MON_ACTUAL_GHZ,
    S_MON_ACTUAL_MB,
    S_MON_LAYOUT,
    S_MON_VERT,
    S_MON_HORZ,
    S_MON_LOCK,
    S_MON_INTERVAL,
    S_MON_LIMITSTYLE,
    S_MON_LS_TEXT,
    S_MON_LS_SOLID,
    S_MON_LS_HOLLOW,
    S_MON_STYLE,
    S_MON_FONTSIZE,
    S_MON_OPACITY,
    S_MON_LOCKNOBG,
    S_MON_RESETPOS,
    S_DLG_COLOR_BAD,
    S_DLG_OK,
    S_DLG_CANCEL,
    S_SET_TITLE,
    S_DLG_APPLY,
    S_LBL_TEXTCOLOR,
    S_LBL_OUTLINECOLOR,
    S_LBL_BGCOLOR,
    S_MON_FGONLY_DLG,
    S_MON_EVERY_05,
    S_MON_EVERY_1,
    S_MON_EVERY_2,
    S_M_DBLCLICK,
    S_AUTOSTART,
    S_AUTOSTART_FAIL,
    S_DBL_CPU,
    S_DBL_MON,
    S_DLG_RESTART_CLIENT,
    S_DLG_RESTART_LAUNCHER,
    S_DLG_CLOSE,
    S_MON_DISPLAY,
    S_MON_SEPARATOR,
    S_MON_ORDER,
    S_MON_METHOD,
    S_METHOD_CYC,
    S_METHOD_TIME,
    S_MON_DEBUG,
    S_DLG_COPY,
    S_MON_LATMETHOD,
    S_LAT_SAMPLE,
    S_LAT_SMOOTH,
    S_METHOD_EST,
    S_M_SETTINGS,
    S_ABOUT_TITLE,
    S_ABOUT_GROUP,
    S_ABOUT_TEXT,
    S_DLG_STOP_UPDATE,
    S_DLG_AUTO_UPDATE,
    S_M_HIDE_TASKBAR,
    S_M_MOUSE_CLIP,
    S_TIP_WINDOWED,
    S_TIP_FULLSCREEN,
    S_CAT_WINDOW,
    S_CAT_PRIO,
    S_CAT_CPU,
    S_CAT_OTHER,
    S_BORDERLESS,
    S_TOAST_ON,
    S_TOAST_OFF,
    S_DBL_SETTINGS,
    S_DBL_TASKBAR,
    S_G_WINDOW,
    S_G_MOUSE,
    S_G_PRIO,
    S_LOCKSTYLE,
    S_LOCKSTYLE_0,
    S_LOCKSTYLE_1,
    S_NOTE_WINDOWED,
    S_CLIP_MARGIN,
    S_CLIP_RANGE,
    S_CLIP_BL,
    S_PRIO_UNSET,
    S_M_EXIT,
    S_M_IMG,
    S_IMG_MASTER,
    S_IMG_GROUP,
    S_IMG_SETTINGS,
    S_IMG_GROUPBOX,
    S_IMG_SEL,
    S_IMG_GROUPN,
    S_IMG_ENABLE,
    S_IMG_LOCK,
    S_IMG_NAME,
    S_IMG_SRC,
    S_IMG_SRC_W,
    S_IMG_SRC_B,
    S_IMG_SRC_C,
    S_IMG_SRC_F,
    S_IMG_PATH,
    S_IMG_BROWSE,
    S_IMG_OPACITY,
    S_IMG_SCALE,
    S_IMG_W,
    S_IMG_H,
    S_IMG_FLIP,
    S_IMG_ROT,
    S_IMG_Z,
    S_IMG_GIFPAUSE,
    S_IMG_GIFSPEED,
    S_IMG_RESETSIZE,
    S_IMG_NOTE,
    S_IMG_MISSING,
    S_IMG_MISSING2,
    S_IMG_NOTSET,
    S_IMG_LOADFAIL,
    S_IMG_FILTER,
    S_IMG_SRC_N,
    S_NOTE_TITLE,
    S_NOTE_TIP_EDIT,
    S_NOTE_TIP_SAVE,
    S_NOTE_TIP_CANCEL,
    S_NOTE_EMPTY,
    S_NOTE_MISSING,
    S_NOTE_TOOBIG,
    S_NOTE_FILTER,
    S_NOTE_SAVE_TITLE,
    S_NOTE_SAVEFAIL,
    S_NOTE_ENCCHG,
    S_NOTE_ASK_SAVE,
    S_NOTE_ASK_DISCARD,
    S_NOTE_PATH,
    S_NOTE_BG,
    S_NOTE_FG,
    S_NOTE_FONT,
    S_NOTE_FSIZE,
    S_NOTE_WRAP,
    S_NOTE_BORDER,
    S_NOTE_BWIDTH,
    S_NOTE_BCOLOR,
    S_NOTE_BAUTO,
    S_NOTE_BS0,
    S_NOTE_BS1,
    S_NOTE_BS2,
    S_NOTE_BS3,
    S_NOTE_BS4,
    S_NOTE_BS5,
    S_NOTE_BS6,
    S_NOTE_BS7,
    S_NOTE_RESETSIZE,
    S_NOTE_RANDOM,
    S_IMG_KEEPRATIO,
    S_IMG_CTX_DISABLE,
    S_IMG_CTX_LOCK,
    S_IMG_CTX_RESET,
    S_IMG_CTX_SETTINGS,
    S_IMG_LARGE_MSG,
    S_IMG_CTX_UNLOCK,
    S_IMG_ZHINT,
    S_NOTE_TIP_OPEN,
    S_NOTE_EXTCHG,
    S_MON_SETTINGS,
    S_M_TMR,
    S_TMR_MASTER,
    S_TMR_SETTINGS,
    S_TMR_RESTORE,
    S_TMR_SEL,
    S_TMR_GROUPN,
    S_TMR_ENABLE,
    S_TMR_LOCK,
    S_TMR_NAME,
    S_TMR_MODE,
    S_TMR_MODE_CD,
    S_TMR_MODE_SW,
    S_TMR_TAG_CD,
    S_TMR_TAG_SW,
    S_TMR_DUR,
    S_TMR_H,
    S_TMR_MIN,
    S_TMR_SEC,
    S_TMR_PRESET,
    S_TMR_RUNMODE,
    S_TMR_RUN_ONCE,
    S_TMR_RUN_LOOP,
    S_TMR_REPEAT,
    S_TMR_NOTIFYEACH,
    S_TMR_PRESEC,
    S_TMR_FONT,
    S_TMR_MINI,
    S_TMR_MININOTE,
    S_TMR_TAB_BASIC,
    S_TMR_TAB_MSG,
    S_TMR_TAB_SND,
    S_TMR_MSG_TEXT,
    S_TMR_MSG_POS,
    S_TMR_POS_FOLLOW,
    S_TMR_POS_CUSTOM,
    S_TMR_POS_RESET,
    S_TMR_M_FACE,
    S_TMR_M_SIZE,
    S_TMR_M_TEXTC,
    S_TMR_M_OUTLINE,
    S_TMR_OL_NONE,
    S_TMR_OL_THIN,
    S_TMR_OL_THICK,
    S_TMR_M_BG,
    S_TMR_M_OPACITY,
    S_TMR_M_DUR,
    S_TMR_M_TEST,
    S_TMR_M_NOTE,
    S_TMR_SND_FILE,
    S_TMR_SND_FILTER,
    S_TMR_SND_TTS,
    S_TMR_VOICE,
    S_TMR_VOICE_DEF,
    S_TMR_RATE,
    S_TMR_VOL,
    S_TMR_LOOP,
    S_TMR_SND_TEST,
    S_TMR_SND_STOP,
    S_TMR_SND_NOTE,
    S_TMR_SND_FALLBACK,
    S_TMR_DEFAULT_MSG,
    S_TMR_LAP,
    S_TMR_TAB_PRE,
    S_TMR_PRE_MSG,
    S_TMR_PRE_NOTE,
    S_TMR_PRE_DEFAULT_MSG,
    S_TMR_TTS_TEXT,
    S_TMR_TEST_MSG,
    S_TMR_LAP_FINAL,
    S_TMR_LAP_COPIED,
    S_TMR_LAP_COPY,
    S_TMR_RATE_N2,
    S_TMR_RATE_N1,
    S_TMR_RATE_0,
    S_TMR_RATE_1,
    S_TMR_RATE_2,
    S_TMR_RATE_3,
    S_TMR_RATE_4,
    S_TMR_RATE_5,
    S_TMR_LAP_SHORT,
    S_TMR_LAP_LONG,
    S_TMR_PREFLASH,
    S_GRP_ADD,
    S_GRP_DEL,
    S_GRP_DEL_CONFIRM,
    S_TMR_MODE_AL,
    S_TMR_TAG_AL,
    S_TMR_ALARM_LEFT,
    S_TMR_ALARM_TIME,
    S_TMR_ALARM_REP,
    S_TMR_ALARM_ONCE,
    S_TMR_ALARM_WEEK,
    S_TMR_DAY0,
    S_TMR_DAY1,
    S_TMR_DAY2,
    S_TMR_DAY3,
    S_TMR_DAY4,
    S_TMR_DAY5,
    S_TMR_DAY6,
    S_TMR_PREMIN,
    S_TMR_ALARM_24H,
    S_TMR_BGOP,
    S_TMR_POS_RIGHT,
    S_M_MAG,
    S_MAG_MASTER,
    S_MAG_SETTINGS,
    S_MAG_G_MAIN,
    S_MAG_RANGE,
    S_MAG_ZOOM,
    S_MAG_SIZE_FMT,
    S_MAG_ALGO,
    S_MAG_ALGO_NN,
    S_MAG_ALGO_SMOOTH,
    S_MIR_ALGO_DWM,
    S_MAG_GAP,
    S_MAG_FPS,
    S_MAG_G_AID,
    S_MAG_CROSS,
    S_MAG_CROSS_COLOR,
    S_MAG_CROSS_WIDTH,
    S_MAG_INFO,
    S_MAG_NOTE,
    S_MAG_AVOID,
    S_MAG_GAP_ACTUAL,
    S_MAG_RANGE_ACTUAL,
    S_MAG_G_RESULT,
    S_M_MK,
    S_MK_MASTER,
    S_MK_SETTINGS,
    S_MK_G_MAIN,
    S_MK_KEYSET,
    S_MK_SET_ARROWS,
    S_MK_SET_WASD,
    S_MK_SET_NUMPAD,
    S_MK_GAMEONLY,
    S_MK_G_HOLD,
    S_MK_HOLD_MS,
    S_MK_START,
    S_MK_ACCEL,
    S_MK_MAX,
    S_MK_CURVE,
    S_MK_CURVE_LIN,
    S_MK_CURVE_EXP,
    S_MK_G_MOD,
    S_MK_MOD_ENABLE,
    S_MK_SLOW,
    S_MK_FAST,
    S_MK_NOTE,
    S_M_MIR,
    S_MIR_MASTER,
    S_MIR_SETTINGS,
    S_MIR_G_GROUP,
    S_MIR_G_SRC,
    S_MIR_G_DST,
    S_MIR_W,
    S_MIR_H,
    S_MIR_SCALE_MODE,
    S_MIR_SM_FIXED,
    S_MIR_SM_PROP,
    S_MIR_EDIT,
    S_MIR_THROUGH,
    S_MIR_BORDER,
    S_MIR_ONLYCHG,
    S_MIR_INFO_FMT,
    S_MIR_REF_FMT,
    S_MIR_REF_NONE,
    S_MIR_EXCL_STATUS,
    S_MIR_EXCL_TOAST,
    S_MIR_NOTE,
    S_MIR_EDIT_TITLE,
    S_MIR_EDIT_HINT,
    S_MIR_EDIT_SAVE,
    S_MIR_FRAME_SRC,
    S_MIR_FRAME_DST,
    S_MIR_EDIT_PREVIEW,
    S_M_MKX,
    S_MKX_G_INPUT,
    S_MKX_INTERCEPT,
    S_MKX_SIM,
    S_MKX_LOOSE,
    S_MKX_MOVE,
    S_MKX_MOVE_0,
    S_MKX_MOVE_1,
    S_MKX_G_DIAG,
    S_MKX_DEBUG,
    S_MKX_NOTE,
    S_DBL_IMG,
    S_DBL_TMR,
    S_DBL_MAG,
    S_DBL_MK,
    S_DBL_MIR,
    S_MK_ADV,
    S_MKX_BACK,
    S_MAG_PICK,
    S_MAG_PICK_TITLE,
    S_M_DYE,
    S_DBL_DYE,
    S_DYE_TITLE,
    S_DYE_TARGET,
    S_DYE_TYPELBL,
    S_DYE_COLORCODE,
    S_DYE_PICK,
    S_DYE_TYPE5,
    S_DYE_TYPE1,
    S_DYE_MODE0,
    S_DYE_MODE1,
    S_DYE_MODE2,
    S_DYE_SELMODE,
    S_DYE_FAVTITLE,
    S_DYE_HISTTITLE,
    S_DYE_NONE,
    S_DYE_TRASHTIP,
    S_DYE_TIP_SWATCH,
    S_DYE_TIP_MODE0,
    S_DYE_TIP_MODE1,
    S_DYE_TIP_MODE2,
    S_DYE_TIP_ALGO0,
    S_DYE_TIP_ALGO1,
    S_DYE_TIP_ALGO2,
    S_DYE_TIP_NEAR0,
    S_DYE_TIP_NEAR1,
    S_DYE_TIP_NEAR2,
    S_DYE_CURTITLE,
    S_DYE_STATUSBOX,
    S_DYE_NEARSET,
    S_DYE_NORMALSET,
    S_DYE_NEAR0,
    S_DYE_NEAR1,
    S_DYE_NEAR2,
    S_DYE_ALGO0,
    S_DYE_ALGO1,
    S_DYE_ALGO2,
    S_DYE_NEARDIST,
    S_DYE_AUTOSET,
    S_DYE_AUTOCLICK,
    S_DYE_PARTSEL,
    S_DYE_NEED,
    S_DYE_NEEDFMT,
    S_DYE_TRYSEL,
    S_DYE_UNLIM,
    S_DYE_START,
    S_DYE_PREV,
    S_DYE_NEXT,
    S_DYE_STOP,
    S_DYE_G_KEYS, S_DYE_KEYNOTE, S_DYE_KEYRESET, S_DYE_KEYDUP, S_DYE_SETTIP, S_DYE_HIDDEN, S_DYE_HIDDENTIP,
    S_DYE_GEORESET, S_DYE_G_BTNS, S_DYEED_TITLE, S_DYEED_HINT, S_DYEED_FIND, S_DYEED_LBLPAL, S_DYEED_LBLPART, S_DYEED_LBLSEL, S_DYEED_CONFIRM,
    S_DYE_BLOCK, S_DYE_G_MOVE, S_DYE_MOVE, S_DYE_G_PART, S_DYE_G_SEL, S_DYE_PX0, S_DYE_PX1, S_DYE_PY0, S_DYE_PDY,
    S_DYE_READY,
    S_DYE_BUSY,
    S_DYE_E_NOGAME,
    S_DYE_E_MIN,
    S_DYE_E_EXCL,
    S_DYE_E_CAP,
    S_DYE_E_NOWHEEL,
    S_DYE_E_COVER,
    S_DYE_E_NOMARK,
    S_DYE_E_EXPIRED,
    S_DYE_E_FEWMARK,
    S_DYE_E_NOHIT,
    S_DYE_E_NOSTATE,
    S_DYE_E_PART,
    S_DYE_E_TRY,
    S_DYE_FOUND,
    S_DYE_FOUND_DIST,
    S_DYE_VERIFY_OK,
    S_DYE_VERIFY_BAD,
    S_DYE_VERIFY_NA,
    S_DYE_CLICKED,
    S_DYE_AUTO_TRY,
    S_DYE_AUTO_DONE,
    S_DYE_AUTO_FOUND,
    S_DYE_STOPPED,
    S_DYE_STOPPED_N,
    S_NOTE_GROUP,
    S_NOTE_IMMEDIATE,
    S_UPD_GROUP, S_UPD_AUTO, S_UPD_H1, S_UPD_H3, S_UPD_H6, S_UPD_H12, S_UPD_H24, S_UPD_H168, S_UPD_CHECK, S_UPD_MENU, S_UPD_TOAST, S_UPD_TITLE, S_UPD_LINE, S_UPD_NOTE, S_UPD_WARN_TMR, S_UPD_WARN_SET, S_UPD_NOW, S_UPD_NOTES, S_UPD_SKIP, S_UPD_LATER, S_UPD_DOWNLOADING, S_UPD_LATEST, S_UPD_E_NET, S_UPD_E_BAD, S_UPD_E_WRITE, S_UPD_E_NOKEY, S_UPD_E_BUSY, S_UPD_ROLLED,
    S_UPD_READY, S_UPD_RESTART, S_UPD_CANCEL,
    S_TMR_MODE_CLK,
    S_CLK_TIME,
    S_CLK_REAL,
    S_CLK_ERINN,
    S_CLK_ERINN_TAG,
    S_CLK_STYLE,
    S_CLK_DIGITAL,
    S_CLK_ANALOG,
    S_CLK_ADJ,
    S_CLK_ADJ_HINT,
    S_CLK_DEC,
    S_CLK_DEC0,
    S_CLK_DEC1,
    S_CLK_DEC2,
    S_CLK_AM,
    S_CLK_PM,
    S_CLK_TAB,
    S_CLK_PRESET,
    S_CLK_P0,
    S_CLK_P1,
    S_CLK_P2,
    S_CLK_P3,
    S_CLK_P4,
    S_CLK_CUSTOM,
    S_CLK_FRAME,
    S_CLK_FR0,
    S_CLK_FR1,
    S_CLK_FR2,
    S_CLK_FR3,
    S_CLK_TICKS,
    S_CLK_TK0,
    S_CLK_TK1,
    S_CLK_TK2,
    S_CLK_NUMS,
    S_CLK_NM0,
    S_CLK_NM1,
    S_CLK_NM2,
    S_CLK_HANDS,
    S_CLK_HD0,
    S_CLK_HD1,
    S_CLK_HD2,
    S_CLK_HD3,
    S_CLK_COLORS,
    S_CLK_CO0,
    S_CLK_CO1,
    S_CLK_CO2,
    S_CLK_CO3,
    S_CLK_SEC,
    S_CLK_HUB,
    S_CLK_SMOOTH,
    S_CLK_SIZE,
    S_TMR_SIZE_NOTE,
    S_CLK_NOTE,
    S_CLK_DPOS_RIGHT,
    S_CLK_DPOS_BELOW,
    S_SND_SRC_BEEP,
    S_SND_SRC_G1,
    S_SND_SRC_TARA,
    S_SND_SRC_ALARM,
    S_SND_SRC_FILE,
    S_CHM_TAB,
    S_CHM_ON,
    S_CHM_HALF,
    S_CHM_TYPE,
    S_CHM_T_BELL,
    S_CHM_T_SOUND,
    S_CHM_T_TTS,
    S_CHM_RANGE,
    S_CHM_TEST,
    S_CHM_PLAY,
    S_CHM_BELL,
    S_CHM_GAP,
    S_CHM_SECONDS,
    S_CHM_DEFSND,
    S_CHM_RULES,
    S_CHM_UP,
    S_CHM_DOWN,
    S_CHM_RULETIME,
    S_CHM_RULESND,
    S_CHM_TEXT,
    S_CHM_HALFTEXT,
    S_CHM_VARS,
    S_CHM_DEF_TEXT,
    S_CHM_DEF_BTN,
    S_TTS_VARS,
    S_CHM_NOTE,
    S_TMR_GEAR,
    S_TMR_SND_STOPPLAY,
    S_CLK_DAILY,
    S_CHM_TESTHALF,
    S_VARS_ERINN,
    S_ERINN_NOTE,
    S_CLK_TFMT,
    S_CLK_DFMT,
    S_CLK_WFMT,
    S_CLK_DPOS,
    S_CLK_SYS,
    S_CLK_NONE,
    S_CLK_FRAMEC,
    S_CLK_FRAMEW,
    S_CLK_BGTYPE,
    S_CLK_BG1,
    S_CLK_BG2,
    S_CLK_BGC,
    S_CLK_IMG,
    S_CLK_IMG_FILTER,
    S_CLK_TICKC,
    S_CLK_NUMC,
    S_CLK_HANDC,
    S_CLK_SHOWSEC,
    S_CLK_HUBC,
    S__COUNT
};

static const wchar_t* const kStr[S__COUNT][5] = {
    { L"找不到執行中的遊戲 (Client.exe)！\n需先手動執行一次遊戲，才能使用此功能。", L"找不到正在运行的游戏 (Client.exe)！\n需要先手动运行一次游戏，才能使用此功能。", L"No running game (Client.exe) found!\nStart the game manually at least once before using this feature.", L"実行中のゲーム (Client.exe) が見つかりません。\nこの機能を使うには、先に一度ゲームを手動で起動してください。", L"실행 중인 게임 (Client.exe)을 찾을 수 없습니다!\n이 기능을 사용하려면 먼저 게임을 한 번 직접 실행해 주세요." },   // NO_GAME
    { L"找不到執行中的遊戲 (Client.exe)！\n需先手動執行一次遊戲，工具才能記住遊戲路徑。", L"找不到正在运行的游戏 (Client.exe)！\n需要先手动运行一次游戏，工具才能记住游戏路径。", L"No running game (Client.exe) found!\nStart the game manually once so the tool can remember its path.", L"実行中のゲーム (Client.exe) が見つかりません。\n一度ゲームを手動で起動して、パスを記憶させてください。", L"실행 중인 게임 (Client.exe)을 찾을 수 없습니다!\n도구가 게임 경로를 기억할 수 있도록 게임을 한 번 직접 실행해 주세요." },   // NO_GAME_PATH
    { L"找不到同目錄下的遊戲啟動器 (Mabinogi.exe)！\n需先手動執行遊戲一次，或確認遊戲資料夾是否完整。", L"找不到同目录下的游戏启动器 (Mabinogi.exe)！\n需要先手动运行一次游戏，或确认游戏文件夹是否完整。", L"Game launcher (Mabinogi.exe) not found in the same folder!\nStart the game manually once, or check that the game folder is intact.", L"同じフォルダーにゲームランチャー (Mabinogi.exe) が見つかりません。\n一度ゲームを手動で起動するか、ゲームフォルダーを確認してください。", L"같은 폴더에서 게임 런처 (Mabinogi.exe)를 찾을 수 없습니다!\n게임을 한 번 직접 실행하거나 게임 폴더가 온전한지 확인해 주세요." },   // NO_LAUNCHER
    { L"重啟遊戲失敗 (錯誤碼 %lu)", L"重启游戏失败 (错误码 %lu)", L"Failed to restart the game (error code %lu)", L"ゲームの再起動に失敗しました (エラーコード %lu)", L"게임 재시작에 실패했습니다 (오류 코드 %lu)" },   // RESTART_FAIL
    { L"至少需要選擇一個核心！", L"至少需要选择一个核心！", L"At least one core must be selected!", L"少なくとも 1 つのコアを選択してください。", L"코어를 하나 이상 선택해야 합니다!" },   // NEED_ONE_CORE
    { L"Mabinogi Client Manager 已經在背景執行中！", L"Mabinogi Client Manager 已经在后台运行！", L"Mabinogi Client Manager is already running in the background!", L"Mabinogi Client Manager は既にバックグラウンドで実行中です。", L"Mabinogi Client Manager가 이미 백그라운드에서 실행 중입니다!" },   // ALREADY_RUNNING
    { L"偵測到 CPU 核心配置與設定檔記錄的不同 (可能更換了電腦或 CPU)，\n已重設 CPU 親和性，將在遊戲啟動時重新讀取遊戲目前的設定。", L"检测到 CPU 核心配置与配置文件记录的不同 (可能更换了电脑或 CPU)，\n已重置 CPU 亲和性，将在游戏启动时重新读取游戏当前的设置。", L"The CPU core layout differs from the one saved in the settings file (the PC or CPU may have changed).\nCPU affinity has been reset and will be re-read from the game the next time it starts.", L"CPU のコア構成が設定ファイルの記録と異なります (PC または CPU が変更された可能性があります)。\nCPU アフィニティをリセットしました。次回ゲーム起動時に現在の設定を読み込みます。", L"CPU 코어 구성이 설정 파일에 기록된 것과 다릅니다 (PC 또는 CPU가 바뀌었을 수 있습니다).\nCPU 선호도(Affinity)를 초기화했으며, 다음에 게임이 시작될 때 게임의 현재 설정을 다시 읽어 옵니다." },   // AFF_RESET
    { L" (限制中)", L" (限制中)", L" (Limiting)", L" (制限中)", L" (제한 중)" },   // TIP_LIMITING
    { L"遊戲未執行", L"游戏未运行", L"Game not running", L"ゲーム未実行", L"게임 실행 안 됨" },   // TIP_NOGAME
    { L"目前的遊戲優先權 / 親和性", L"当前的游戏优先级 / 亲和性", L"Current game priority / affinity", L"現在のゲームの優先度 / アフィニティ", L"현재 게임 우선순위 / 선호도" },   // TIP_HEADER
    { L"CPU: %s", L"CPU: %s", L"CPU: %s", L"CPU: %s", L"CPU: %s" },   // TIP_CPU
    { L"GPU: %s", L"GPU: %s", L"GPU: %s", L"GPU: %s", L"GPU: %s" },   // TIP_GPU
    { L"I/O: %s", L"I/O: %s", L"I/O: %s", L"I/O: %s", L"I/O: %s" },   // TIP_IO
    { L"核心: %s", L"核心: %s", L"Cores: %s", L"コア: %s", L"코어: %s" },   // TIP_CORES
    { L"低 (Idle)", L"低 (Idle)", L"Idle", L"低 (Idle)", L"낮음 (Idle)" },   // PRIO_1
    { L"低於標準", L"低于标准", L"Below normal", L"通常以下", L"보통 이하" },   // PRIO_2
    { L"標準", L"标准", L"Normal", L"通常", L"보통" },   // PRIO_3
    { L"高於標準", L"高于标准", L"Above normal", L"通常以上", L"보통 이상" },   // PRIO_4
    { L"高", L"高", L"High", L"高", L"높음" },   // PRIO_5
    { L"即時 (Realtime)", L"实时 (Realtime)", L"Realtime", L"リアルタイム (Realtime)", L"실시간 (Realtime)" },   // PRIO_6
    { L"極低", L"极低", L"Very low", L"非常に低い", L"매우 낮음" },   // IO_1
    { L"低", L"低", L"Low", L"低", L"낮음" },   // IO_2
    { L"正常", L"正常", L"Normal", L"通常", L"보통" },   // IO_3
    { L"高", L"高", L"High", L"高", L"높음" },   // IO_4
    { L"切換無邊框 / 還原", L"切换无边框 / 还原", L"Toggle borderless / restore", L"ボーダーレス切替 / 元に戻す", L"테두리 없음 전환 / 복원" },   // M_TOGGLE
    { L"鎖定視窗大小及位置", L"锁定窗口大小及位置", L"Lock window size and position", L"ウィンドウのサイズと位置を固定", L"창 크기 및 위치 고정" },   // M_LOCK
    { L"重置視窗大小和位置", L"重置窗口大小和位置", L"Reset window size and position", L"ウィンドウのサイズと位置をリセット", L"창 크기 및 위치 초기화" },   // M_RESET
    { L"遊戲優先權 / 親和性", L"游戏优先级 / 亲和性", L"Game priority / affinity", L"ゲームの優先度 / アフィニティ", L"게임 우선순위 / 선호도" },   // M_GAMEPRIO
    { L"CPU優先權", L"CPU优先级", L"CPU priority", L"CPU 優先度", L"CPU 우선순위" },   // M_CPUPRIO
    { L"CPU親和性", L"CPU亲和性", L"CPU affinity", L"CPU アフィニティ", L"CPU 선호도" },   // M_CPUAFF
    { L"GPU優先權", L"GPU优先级", L"GPU priority", L"GPU 優先度", L"GPU 우선순위" },   // M_GPUPRIO
    { L"於工具提示顯示目前狀態", L"在工具提示中显示当前状态", L"Show current status in tooltip", L"ツールチップに現在の状態を表示", L"툴팁에 현재 상태 표시" },   // M_TIPSHOW
    { L"I/O優先權", L"I/O优先级", L"I/O priority", L"I/O 優先度", L"I/O 우선순위" },   // M_IOPRIO
    { L"全選", L"全选", L"Select all", L"すべて選択", L"모두 선택" },   // AFF_ALL
    { L"僅大核 (P-core)", L"仅大核 (P-core)", L"P-cores only", L"P コアのみ", L"P 코어만" },   // AFF_P
    { L"僅大核 (P-core) 不含%s", L"仅大核 (P-core) 不含%s", L"P-cores only (no %s)", L"P コアのみ (%s なし)", L"P 코어만 (%s 제외)" },   // AFF_PNOHT
    { L"僅實體核心 (不含%s)", L"仅物理核心 (不含%s)", L"Physical cores only (no %s)", L"物理コアのみ (%s なし)", L"물리 코어만 (%s 제외)" },   // AFF_NOHT
    { L"僅小核 (E-core)", L"仅小核 (E-core)", L"E-cores only", L"E コアのみ", L"E 코어만" },   // AFF_E
    { L"核心 %d %s", L"核心 %d %s", L"Core %d %s", L"コア %d %s", L"코어 %d %s" },   // CORE_ITEM
    { L"(大核 P-core)", L"(大核 P-core)", L"(P-core)", L"(P コア)", L"(P 코어)" },   // CORE_P
    { L"(大核 P-core) %s", L"(大核 P-core) %s", L"(P-core) %s", L"(P コア) %s", L"(P 코어) %s" },   // CORE_P_HT
    { L"(小核 E-core)", L"(小核 E-core)", L"(E-core)", L"(E コア)", L"(E 코어)" },   // CORE_E
    { L"(小核 E-core) %s", L"(小核 E-core) %s", L"(E-core) %s", L"(E コア) %s", L"(E 코어) %s" },   // CORE_E_HT
    { L"(實體核心)", L"(物理核心)", L"(Physical core)", L"(物理コア)", L"(물리 코어)" },   // CORE_PHYS
    { L"(%s)", L"(%s)", L"(%s)", L"(%s)", L"(%s)" },   // CORE_HT
    { L"超執行緒", L"超线程", L"Hyper-Threading", L"ハイパースレッディング", L"하이퍼스레딩" },   // SMT_INTEL
    { L"超執行緒", L"超线程", L"SMT", L"SMT", L"SMT" },   // SMT_OTHER
    { L"限制CPU使用率", L"限制CPU使用率", L"Limit CPU usage", L"CPU 使用率を制限", L"CPU 사용률 제한" },   // M_LIMIT
    { L"啟用CPU限制", L"启用CPU限制", L"Enable CPU limit", L"CPU 制限を有効にする", L"CPU 제한 사용" },   // M_ENABLE
    { L"限制時同時降低優先權 / 節能模式", L"限制时同时降低优先级 / 节能模式", L"Lower priority / efficiency mode while limiting", L"制限中は優先度を下げる / 省電力モード", L"제한 중 우선순위 낮춤 / 효율 모드" },   // M_ECO
    { L"生效條件", L"生效条件", L"When to apply", L"適用条件", L"적용 조건" },   // M_COND
    { L"永遠限制 CPU 使用率", L"始终限制 CPU 使用率", L"Always limit CPU usage", L"常に CPU 使用率を制限", L"항상 CPU 사용률 제한" },   // C_ALWAYS
    { L"僅在遊戲視窗最小化時生效", L"仅在游戏窗口最小化时生效", L"Only when the game window is minimized", L"ゲームウィンドウ最小化時のみ", L"게임 창이 최소화되었을 때만" },   // C_MIN
    { L"僅在遊戲視窗最小化或於背景執行時生效", L"仅在游戏窗口最小化或在后台运行时生效", L"Only when the game is minimized or in the background", L"ゲームの最小化・背景実行時のみ", L"게임 창이 최소화·백그라운드일 때만" },   // C_BG
    { L"限制比例", L"限制比例", L"Limit ratio", L"制限割合", L"제한 비율" },   // M_RATIO
    { L"強制重啟 / 結束遊戲", L"强制重启 / 结束游戏", L"Force restart / quit game", L"ゲームの強制再起動 / 終了", L"게임 강제 재시작 / 종료" },   // M_RESTARTMENU
    { L"重啟遊戲 (Client.exe)", L"重启游戏 (Client.exe)", L"Restart game (Client.exe)", L"ゲームを再起動 (Client.exe)", L"게임 재시작 (Client.exe)" },   // M_RESTART_CLIENT
    { L"重啟遊戲 (Mabinogi.exe)", L"重启游戏 (Mabinogi.exe)", L"Restart game (Mabinogi.exe)", L"ゲームを再起動 (Mabinogi.exe)", L"게임 재시작 (Mabinogi.exe)" },   // M_RESTART_LAUNCHER
    { L"強制結束遊戲", L"强制结束游戏", L"Force quit game", L"ゲームを強制終了", L"게임 강제 종료" },   // M_TERM
    { L"語言", L"语言", L"Language", L"言語", L"언어" },   // M_LANG
    { L"自動選擇", L"自动选择", L"Auto", L"自動選択", L"자동 선택" },   // L_AUTO
    { L"(限制中)", L"(限制中)", L"(Limited)", L"(制限中)", L"(제한됨)" },   // OV_LIMITING
    { L"效能監控", L"性能监控", L"Performance monitor", L"パフォーマンスモニター", L"성능 모니터" },   // M_MON
    { L"啟用監控", L"启用监控", L"Enable monitor", L"モニターを有効にする", L"모니터 사용" },   // MON_ENABLE
    { L"顯示項目", L"显示项目", L"Items", L"表示項目", L"표시 항목" },   // MON_ITEMS
    { L"比例", L"比例", L"Percentage", L"割合", L"비율" },   // MON_PCT
    { L"實際值 (GHz)", L"实际值 (GHz)", L"Actual value (GHz)", L"実測値 (GHz)", L"실제 값 (GHz)" },   // MON_ACTUAL_GHZ
    { L"實際值 (MB)", L"实际值 (MB)", L"Actual value (MB)", L"実測値 (MB)", L"실제 값 (MB)" },   // MON_ACTUAL_MB
    { L"排列方式", L"排列方式", L"Layout", L"レイアウト", L"배치 방식" },   // MON_LAYOUT
    { L"直式 (每行一項)", L"竖式 (每行一项)", L"Vertical (one item per line)", L"縦 (1 行に 1 項目)", L"세로 (한 줄에 한 항목)" },   // MON_VERT
    { L"橫式 (以文字分隔)", L"横式 (以文字分隔)", L"Horizontal (separated by text)", L"横 (文字で区切る)", L"가로 (문자로 구분)" },   // MON_HORZ
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリックを透過)", L"위치 고정 (클릭 통과)" },   // MON_LOCK
    { L"更新頻率", L"更新频率", L"Update interval", L"更新間隔", L"갱신 주기" },   // MON_INTERVAL
    { L"CPU 限制樣式", L"CPU 限制样式", L"CPU limit style", L"CPU 制限の表示", L"CPU 제한 표시" },   // MON_LIMITSTYLE
    { L"以文字顯示", L"以文字显示", L"Text", L"文字で表示", L"텍스트로 표시" },   // MON_LS_TEXT
    { L"實心圖示", L"实心图标", L"Solid icon", L"塗りつぶしアイコン", L"채운 아이콘" },   // MON_LS_SOLID
    { L"空心圖示", L"空心图标", L"Outline icon", L"輪郭アイコン", L"윤곽 아이콘" },   // MON_LS_HOLLOW
    { L"外觀", L"外观", L"Appearance", L"外観", L"모양" },   // MON_STYLE
    { L"文字大小", L"文字大小", L"Font size", L"フォントサイズ", L"글꼴 크기" },   // MON_FONTSIZE
    { L"不透明度", L"不透明度", L"Opacity", L"不透明度", L"불투명도" },   // MON_OPACITY
    { L"鎖定時無背景", L"锁定时无背景", L"No background when locked", L"固定時は背景なし", L"고정 시 배경 없음" },   // MON_LOCKNOBG
    { L"重置位置", L"重置位置", L"Reset position", L"位置をリセット", L"위치 초기화" },   // MON_RESETPOS
    { L"色碼格式不正確，請輸入 6 位數的 HEX (0-9、A-F)。", L"色码格式不正确，请输入 6 位 HEX (0-9、A-F)。", L"Invalid color code. Enter 6 hex digits (0-9, A-F).", L"カラーコードの形式が正しくありません。16 進数 6 桁 (0-9, A-F) で入力してください。", L"색상 코드 형식이 올바르지 않습니다. 6자리 HEX (0-9, A-F)를 입력해 주세요." },   // DLG_COLOR_BAD
    { L"確定", L"确定", L"OK", L"OK", L"확인" },   // DLG_OK
    { L"取消", L"取消", L"Cancel", L"キャンセル", L"취소" },   // DLG_CANCEL
    { L"設定", L"设置", L"Settings", L"設定", L"설정" },   // SET_TITLE
    { L"套用", L"应用", L"Apply", L"適用", L"적용" },   // DLG_APPLY
    { L"文字顏色", L"文字颜色", L"Text color", L"文字の色", L"글꼴 색" },   // LBL_TEXTCOLOR
    { L"文字外框顏色", L"文字外框颜色", L"Text outline color", L"文字の縁取りの色", L"글자 외곽선 색" },   // LBL_OUTLINECOLOR
    { L"背景顏色", L"背景颜色", L"Background color", L"背景色", L"배경색" },   // LBL_BGCOLOR
    { L"僅在遊戲視窗於前景時顯示", L"仅在游戏窗口位于前台时显示", L"Show only when the game window is in the foreground", L"ゲームウィンドウが前面のときのみ表示", L"게임 창이 전면일 때만 표시" },   // MON_FGONLY_DLG
    { L"每 0.5 秒", L"每 0.5 秒", L"Every 0.5 s", L"0.5 秒ごと", L"0.5초마다" },   // MON_EVERY_05
    { L"每 1 秒", L"每 1 秒", L"Every 1 s", L"1 秒ごと", L"1초마다" },   // MON_EVERY_1
    { L"每 2 秒", L"每 2 秒", L"Every 2 s", L"2 秒ごと", L"2초마다" },   // MON_EVERY_2
    { L"連點兩下圖示的動作", L"双击图标的动作", L"Double-click action", L"ダブルクリックの動作", L"아이콘 두 번 클릭 동작" },   // M_DBLCLICK
    { L"登入 Windows 後自動啟動本工具", L"登录 Windows 后自动启动本工具", L"Start this tool automatically after signing in to Windows", L"Windows へのサインイン後に本ツールを自動起動", L"Windows 로그인 후 이 도구를 자동 시작" },   // AUTOSTART
    { L"無法設定自動啟動 (工作排程器沒有接受變更)。", L"无法设置自动启动 (任务计划程序未接受更改)。", L"Could not change auto-start (Task Scheduler rejected the change).", L"自動起動を設定できませんでした (タスク スケジューラが変更を受け付けませんでした)。", L"자동 시작을 설정할 수 없습니다 (작업 스케줄러가 변경을 거부했습니다)." },   // AUTOSTART_FAIL
    { L"啟用 / 關閉CPU限制", L"启用 / 关闭CPU限制", L"Enable / disable CPU limit", L"CPU 制限の有効 / 無効を切り替え", L"CPU 제한 켜기 / 끄기" },   // DBL_CPU
    { L"啟用 / 關閉效能監控", L"启用 / 关闭性能监控", L"Enable / disable performance monitor", L"パフォーマンスモニターの有効 / 無効を切り替え", L"성능 모니터 켜기 / 끄기" },   // DBL_MON
    { L"重啟 Client.exe", L"重启 Client.exe", L"Restart Client.exe", L"Client.exe を再起動", L"Client.exe 재시작" },   // DLG_RESTART_CLIENT
    { L"重啟 Mabinogi.exe", L"重启 Mabinogi.exe", L"Restart Mabinogi.exe", L"Mabinogi.exe を再起動", L"Mabinogi.exe 재시작" },   // DLG_RESTART_LAUNCHER
    { L"關閉", L"关闭", L"Close", L"閉じる", L"닫기" },   // DLG_CLOSE
    { L"顯示設定", L"显示设置", L"Display settings", L"表示設定", L"표시 설정" },   // MON_DISPLAY
    { L"分隔文字", L"分隔文字", L"Separator", L"区切り文字", L"구분 문자" },   // MON_SEPARATOR
    { L"顯示順序 (拖曳排序)", L"显示顺序 (拖动排序)", L"Order (drag to sort)", L"表示順序 (ドラッグ)", L"표시 순서 (끌어서 정렬)" },   // MON_ORDER
    { L"CPU 使用率算法", L"CPU 使用率算法", L"CPU usage method", L"CPU 使用率の算出方法", L"CPU 사용률 계산 방식" },   // MON_METHOD
    { L"週期法 (CPU 週期數)", L"周期法 (CPU 周期数)", L"Cycle count", L"サイクル数", L"주기 방식 (CPU 사이클 수)" },   // METHOD_CYC
    { L"時間法 (行程 CPU 時間)", L"时间法 (进程 CPU 时间)", L"Process CPU time", L"プロセス CPU 時間", L"시간 방식 (프로세스 CPU 시간)" },   // METHOD_TIME
    { L"診斷記錄", L"诊断记录", L"Diagnostic log", L"診断ログ", L"진단 기록" },   // MON_DEBUG
    { L"複製", L"复制", L"Copy", L"コピー", L"복사" },   // DLG_COPY
    { L"Latency 取樣方式", L"Latency 取样方式", L"Latency sampling", L"Latency の取得方法", L"Latency 샘플링 방식" },   // MON_LATMETHOD
    { L"最近一次樣本值 (預設)", L"最近一次样本值 (默认)", L"Latest sample (default)", L"最新のサンプル値 (既定)", L"최근 샘플 값 (기본값)" },   // LAT_SAMPLE
    { L"平滑往返時間", L"平滑往返时间", L"Smoothed round-trip time", L"平滑化した往復時間", L"평활화된 왕복 시간" },   // LAT_SMOOTH
    { L"估算 (行程時間 × 系統 Utility/Time)", L"估算 (进程时间 × 系统 Utility/Time)", L"Estimate (process time x system utility/time)", L"推定 (プロセス時間 × システム Utility/Time)", L"추정 (프로세스 시간 × 시스템 Utility/Time)" },   // METHOD_EST
    { L"設定...", L"设置...", L"Settings...", L"設定...", L"설정..." },   // M_SETTINGS
    { L"關於", L"关于", L"About", L"バージョン情報", L"정보" },   // ABOUT_TITLE
    { L"程式說明", L"程序说明", L"Description", L"プログラムの説明", L"프로그램 설명" },   // ABOUT_GROUP
    { L"瑪奇 (Mabinogi) Client.exe 的常駐管理工具 (顯示於通知區域)\n\n【主要功能說明】\n  ．視窗無邊框 / 鎖定大小位置 / 還原 (類似 Kisara 的偽全屏)\n  ．限制CPU使用率 (類似 BES, Battle Encoder Shirase 的CPU限制軟體)\n  ．優先權與親和性設定 (類似 Process Lasso 的程式優先權及CPU親和性的調整)\n  ．效能監控 (類似 XBOX Gamebar 的效能監控，加上資源監視器的網路TCP連線延遲資訊)\n  ．圖片置頂 (類似 gifcot 的圖片置頂，把圖片固定顯示在畫面最上層，常用來當料理尺)\n  ．計時工具 (倒計時 / 正計時 / 鬧鐘 / 時鐘，有文字 / 聲音 / 語音提醒)\n  ．放大鏡 (即時放大滑鼠指標附近的畫面，可顯示十字準線與座標 / 色碼)\n  ．滑鼠鍵 (用鍵盤的方向鍵 / WASD / 數字鍵控制滑鼠移動，長按時依時間加速)\n  ．畫面鏡像 (擷取遊戲畫面的指定區塊，即時鏡像顯示到螢幕上的另一個位置)\n  ．染色小幫手 (復刻小艾版染色器，自動辨識染色盤並找尋想要的顏色)",
      L"玛奇 (Mabinogi) Client.exe 的常驻管理工具 (显示于通知区域)\n\n【主要功能说明】\n  ．窗口无边框 / 锁定大小位置 / 还原 (类似 Kisara 的伪全屏)\n  ．限制CPU使用率 (类似 BES, Battle Encoder Shirase 的CPU限制软件)\n  ．优先级与亲和性设置 (类似 Process Lasso 的程序优先级及CPU亲和性的调整)\n  ．性能监控 (类似 XBOX Game Bar 的性能监控，加上资源监视器的网络TCP连接延迟信息)\n  ．图片置顶 (类似 gifcot 的图片置顶，把图片固定显示在画面最上层，常用来当料理尺)\n  ．计时工具 (倒计时 / 正计时 / 闹钟 / 时钟，有文字 / 声音 / 语音提醒)\n  ．放大镜 (实时放大鼠标指针附近的画面，可显示十字准线与坐标 / 色码)\n  ．鼠标键 (用键盘的方向键 / WASD / 数字键控制鼠标移动，长按时按时间加速)\n  ．画面镜像 (截取游戏画面的指定区块，实时镜像显示到屏幕上的另一个位置)\n  ．染色小帮手 (复刻小艾版染色器，自动识别染色盘并查找想要的颜色)",
      L"A resident manager for Mabinogi's Client.exe (shown in the notification area)\n\n[Main features]\n  - Borderless window / lock size and position / restore (like Kisara's pseudo fullscreen)\n  - CPU usage limiting (like BES, Battle Encoder Shirase)\n  - Priority and affinity settings (like Process Lasso)\n  - Performance monitor (like the Xbox Game Bar, plus the TCP connection latency from Resource Monitor)\n  - Always-on-top images (like gifcot; pins an image above all windows, often used as a cooking ruler)\n  - Timer tools (countdown / stopwatch / alarm clock / clock, with text / sound / voice reminders)\n  - Magnifier (live zoom around the mouse pointer, with optional crosshair and coordinates / color code)\n  - Mouse keys (move the pointer with the keyboard: arrow keys / WASD / numpad, accelerating while held)\n  - Screen mirror (captures a chosen area of the game screen and mirrors it live to another position on the screen)\n  - Dye helper (a remake of Xiao Ai's dye tool: detects the dye palette automatically and finds the color you want)",
      L"マビノギ (Mabinogi) Client.exe の常駐管理ツール (通知領域に表示)\n\n【主な機能】\n  ・ウィンドウのボーダーレス化 / サイズと位置のロック / 元に戻す (Kisara の疑似フルスクリーンに類似)\n  ・CPU 使用率の制限 (BES, Battle Encoder Shirase に類似)\n  ・優先度とアフィニティの設定 (Process Lasso に類似)\n  ・パフォーマンス モニター (Xbox Game Bar に類似、リソース モニターの TCP 接続遅延情報も追加)\n  ・画像の最前面表示 (gifcot に類似、画像を常に最前面に固定表示。料理ゲージとしてよく使用)\n  ・タイマー ツール (カウントダウン / ストップウォッチ / アラーム / 時計、文字 / 音声 / 読み上げの通知あり)\n  ・拡大鏡 (マウスポインター付近をリアルタイムで拡大、十字線と座標 / 色コードの表示も可能)\n  ・マウスキー (矢印キー / WASD / テンキーでポインターを移動、長押しで加速)\n  ・画面ミラー (ゲーム画面の指定した領域を取得し、画面上の別の位置にリアルタイムでミラー表示)\n  ・染色ヘルパー (小艾版染色ツールの再現。染色パレットを自動認識して目的の色を探す)", L"마비노기 (Mabinogi) Client.exe 상주 관리 도구 (알림 영역에 표시)\n\n[주요 기능]\n  - 창 테두리 없애기 / 크기·위치 고정 / 복원 (Kisara의 의사 전체 화면과 유사)\n  - CPU 사용률 제한 (BES, Battle Encoder Shirase와 유사)\n  - 우선순위 및 선호도 설정 (Process Lasso와 유사)\n  - 성능 모니터 (Xbox Game Bar와 유사하며, 리소스 모니터의 TCP 연결 지연 정보를 추가)\n  - 이미지 항상 위에 표시 (gifcot과 유사, 이미지를 화면 최상단에 고정 표시하며 요리 자로 자주 사용)\n  - 타이머 도구 (카운트다운 / 스톱워치 / 알람 / 시계, 텍스트 / 소리 / 음성 알림 지원)\n  - 돋보기 (마우스 포인터 주변을 실시간으로 확대, 십자선과 좌표 / 색상 코드 표시 가능)\n  - 마우스 키 (방향키 / WASD / 숫자 키패드로 포인터 이동, 길게 누르면 가속)\n  - 화면 미러 (게임 화면의 지정한 영역을 캡처해 화면의 다른 위치에 실시간으로 미러 표시)\n  - 염색 도우미 (샤오아이 버전 염색기를 재현, 염색 팔레트를 자동으로 인식해 원하는 색을 찾음)" },   // ABOUT_TEXT
    { L"停止更新", L"停止更新", L"Stop updating", L"更新を停止", L"갱신 중지" },   // DLG_STOP_UPDATE
    { L"自動更新", L"自动更新", L"Auto update", L"自動更新", L"자동 갱신" },   // DLG_AUTO_UPDATE
    { L"隱藏遊戲工作列", L"隐藏游戏任务栏", L"Hide game taskbar button", L"ゲームのタスクバー ボタンを隠す", L"게임 작업 표시줄 버튼 숨기기" },   // M_HIDE_TASKBAR
    { L"限制滑鼠移動範圍", L"限制鼠标移动范围", L"Restrict mouse movement area", L"マウスの移動範囲を制限", L"마우스 이동 범위 제한" },   // M_MOUSE_CLIP
    { L"這項功能僅在視窗模式下生效", L"该功能仅在窗口模式下生效", L"This feature only works in windowed mode", L"この機能はウィンドウモードでのみ有効です", L"이 기능은 창 모드에서만 작동합니다" },   // TIP_WINDOWED
    { L"這項功能僅在全螢幕模式下生效", L"该功能仅在全屏模式下生效", L"This feature only works in fullscreen mode", L"この機能はフルスクリーンモードでのみ有効です", L"이 기능은 전체 화면 모드에서만 작동합니다" },   // TIP_FULLSCREEN
    { L"遊戲視窗", L"游戏窗口", L"Game window", L"ゲームウィンドウ", L"게임 창" },   // CAT_WINDOW
    { L"優先權 / 親和性", L"优先级 / 亲和性", L"Priority / affinity", L"優先度 / アフィニティ", L"우선순위 / 선호도" },   // CAT_PRIO
    { L"CPU限制", L"CPU限制", L"CPU limit", L"CPU 制限", L"CPU 제한" },   // CAT_CPU
    { L"其他", L"其他", L"Other", L"その他", L"기타" },   // CAT_OTHER
    { L"無邊框", L"无边框", L"Borderless", L"ボーダーレス", L"테두리 없음" },   // BORDERLESS
    { L"%s：已啟用", L"%s：已启用", L"%s: Enabled", L"%s：有効", L"%s: 켜짐" },   // TOAST_ON
    { L"%s：已關閉", L"%s：已关闭", L"%s: Disabled", L"%s：無効", L"%s: 꺼짐" },   // TOAST_OFF
    { L"開啟設定頁面", L"打开设置页面", L"Open settings", L"設定を開く", L"설정 열기" },   // DBL_SETTINGS
    { L"隱藏 / 顯示遊戲工作列", L"隐藏 / 显示游戏任务栏", L"Hide / show game taskbar button", L"ゲームのタスクバー ボタンの非表示 / 表示", L"게임 작업 표시줄 버튼 숨기기 / 표시" },   // DBL_TASKBAR
    { L"視窗", L"窗口", L"Window", L"ウィンドウ", L"창" },   // G_WINDOW
    { L"滑鼠", L"鼠标", L"Mouse", L"マウス", L"마우스" },   // G_MOUSE
    { L"優先權", L"优先级", L"Priority", L"優先度", L"우선순위" },   // G_PRIO
    { L"鎖定方式", L"锁定方式", L"Lock method", L"固定方法", L"잠금 방식" },   // LOCKSTYLE
    { L"不改變視窗樣式 (預設)", L"不改变窗口样式 (默认)", L"Keep the window style (default)", L"ウィンドウのスタイルを変更しない (既定)", L"창 스타일 유지 (기본값)" },   // LOCKSTYLE_0
    { L"移除縮放邊框與最大化按鈕", L"移除缩放边框与最大化按钮", L"Remove the sizing border and maximize button", L"サイズ変更枠と最大化ボタンを削除", L"크기 조절 테두리와 최대화 버튼 제거" },   // LOCKSTYLE_1
    { L"「無邊框」「鎖定」「重置」僅在遊戲顯示器模式為「視窗模式」時生效。", L"「无边框」「锁定」「重置」仅在游戏显示器模式为「窗口模式」时生效。", L"Borderless, lock and reset only work while the game's display mode is windowed mode.", L"「ボーダーレス」「固定」「リセット」は、ゲームの表示モードが「ウィンドウモード」のときのみ有効です。", L"'테두리 없음', '잠금', '초기화'는 게임의 디스플레이 모드가 '창 모드'일 때만 작동합니다." },   // NOTE_WINDOWED
    { L"邊界寬度 (像素)", L"边界宽度 (像素)", L"Margin width (pixels)", L"余白の幅 (ピクセル)", L"경계 너비 (픽셀)" },   // CLIP_MARGIN
    { L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)" },   // CLIP_RANGE
    { L"也套用於「無邊框全視窗模式」", L"也应用于「无边框全窗口模式」", L"Also apply in borderless full-window mode", L"「ボーダーレス全画面ウィンドウモード」にも適用", L"'테두리 없는 전체 창 모드'에도 적용" },   // CLIP_BL
    { L"(尚未設定)", L"(尚未设置)", L"(not set)", L"(未設定)", L"(설정 안 됨)" },   // PRIO_UNSET
    { L"結束程式", L"退出程序", L"Exit", L"終了", L"종료" },   // M_EXIT
    { L"圖片置頂", L"图片置顶", L"Pinned images", L"画像の最前面表示", L"이미지 항상 위에" },   // M_IMG
    { L"啟用圖片置頂", L"启用图片置顶", L"Enable pinned images", L"画像の最前面表示を有効にする", L"이미지 항상 위에 사용" },   // IMG_MASTER
    { L"啟用第%d組", L"启用第%d组", L"Enable group %d", L"グループ %d を有効にする", L"그룹 %d 사용" },   // IMG_GROUP
    { L"圖片置頂設定...", L"图片置顶设置...", L"Pinned image settings...", L"画像の最前面表示の設定...", L"이미지 항상 위에 설정..." },   // IMG_SETTINGS
    { L"圖片組設定", L"图片组设置", L"Image group settings", L"画像グループの設定", L"이미지 그룹 설정" },   // IMG_GROUPBOX
    { L"選擇組別", L"选择组别", L"Group", L"グループ選択", L"그룹 선택" },   // IMG_SEL
    { L"第 %d 組", L"第 %d 组", L"Group %d", L"グループ %d", L"그룹 %d" },   // IMG_GROUPN
    { L"啟用此組", L"启用此组", L"Enable", L"有効", L"사용" },   // IMG_ENABLE
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (클릭 통과)" },   // IMG_LOCK
    { L"名稱", L"名称", L"Name", L"名前", L"이름" },   // IMG_NAME
    { L"圖片來源", L"图片来源", L"Source", L"画像の種類", L"이미지 소스" },   // IMG_SRC
    { L"內建料理尺 (白色)", L"内置料理尺 (白色)", L"Built-in cooking ruler (white)", L"内蔵の料理定規 (白)", L"내장 요리 자 (흰색)" },   // IMG_SRC_W
    { L"內建料理尺 (黑色)", L"内置料理尺 (黑色)", L"Built-in cooking ruler (black)", L"内蔵の料理定規 (黒)", L"내장 요리 자 (검정)" },   // IMG_SRC_B
    { L"內建料理尺 (自訂顏色)", L"内置料理尺 (自定义颜色)", L"Built-in cooking ruler (custom color)", L"内蔵の料理定規 (カスタム色)", L"내장 요리 자 (사용자 색상)" },   // IMG_SRC_C
    { L"自訂圖片 (jpg / png / gif)", L"自定义图片 (jpg / png / gif)", L"Custom image (jpg / png / gif)", L"画像ファイル (jpg / png / gif)", L"사용자 이미지 (jpg / png / gif)" },   // IMG_SRC_F
    { L"圖片路徑", L"图片路径", L"Image path", L"画像のパス", L"이미지 경로" },   // IMG_PATH
    { L"瀏覽...", L"浏览...", L"Browse...", L"参照...", L"찾아보기..." },   // IMG_BROWSE
    { L"不透明度 (%)", L"不透明度 (%)", L"Opacity (%)", L"不透明度 (%)", L"불투명도 (%)" },   // IMG_OPACITY
    { L"縮放比例 (%)", L"缩放比例 (%)", L"Scale (%)", L"拡大率 (%)", L"배율 (%)" },   // IMG_SCALE
    { L"寬", L"宽", L"W", L"幅", L"너비" },   // IMG_W
    { L"高", L"高", L"H", L"高さ", L"높이" },   // IMG_H
    { L"水平翻轉", L"水平翻转", L"Flip horizontally", L"左右反転", L"좌우 반전" },   // IMG_FLIP
    { L"旋轉", L"旋转", L"Rotate", L"回転", L"회전" },   // IMG_ROT
    { L"層級", L"层级", L"Layer", L"重なり順", L"레이어" },   // IMG_Z
    { L"暫停 GIF 動畫", L"暂停 GIF 动画", L"Pause GIF animation", L"GIF アニメを一時停止", L"GIF 애니메이션 일시 정지" },   // IMG_GIFPAUSE
    { L"GIF 播放速度", L"GIF 播放速度", L"GIF speed", L"GIF の再生速度", L"GIF 재생 속도" },   // IMG_GIFSPEED
    { L"重置為原始大小", L"重置为原始大小", L"Reset to original size", L"元のサイズに戻す", L"원래 크기로 초기화" },   // IMG_RESETSIZE
    { L"未鎖定時：拖曳可移動，拖曳邊緣可縮放，點一下後可用方向鍵微調 1 像素 (按住 Shift 為 10 像素)。位置以所在螢幕的左上角起算。\n在圖片 / 便利貼上按右鍵可停用此組、鎖定 / 解除鎖定、重設大小或開啟設定；已鎖定時，按住 Ctrl 再按右鍵。\n此頁的變更會即時預覽，按「套用」或「確定」才儲存。", L"未锁定时：拖动可移动，拖动边缘可缩放，点一下后可用方向键微调 1 像素 (按住 Shift 为 10 像素)。位置以所在屏幕的左上角起算。\n在图片 / 便利贴上按右键可停用此组、锁定 / 解除锁定、重置大小或打开设置；已锁定时，按住 Ctrl 再按右键。\n此页的更改会即时预览，点击「应用」或「确定」后才保存。", L"While unlocked: drag to move, drag an edge to resize, and click then use the arrow keys to nudge 1 px (Shift = 10 px). Positions are measured from the top-left of the screen it is on.\nRight-click an image or note to disable the group, lock / unlock it, reset its size or open the settings; while it is locked, hold Ctrl and right-click.\nChanges on this page are previewed live and saved only when you click Apply or OK.", L"固定していないとき：ドラッグで移動、縁をドラッグでサイズ変更、クリックしてから矢印キーで 1 ピクセル単位で微調整できます (Shift で 10 ピクセル)。位置は表示先モニターの左上が基準です。\n画像 / 付箋を右クリックすると、このグループの無効化、固定 / 固定解除、サイズのリセット、設定を開くことができます。固定中は Ctrl を押しながら右クリックしてください。\nこのページの変更はすぐにプレビューされ、「適用」か「OK」で保存されます。", L"고정하지 않았을 때: 끌어서 이동하고, 가장자리를 끌어 크기를 조절하며, 클릭한 뒤 방향키로 1픽셀씩 미세 조정할 수 있습니다 (Shift = 10픽셀). 위치는 해당 모니터의 왼쪽 위 기준입니다.\n이미지/메모지를 마우스 오른쪽 버튼으로 클릭하면 이 그룹 사용 안 함, 고정/고정 해제, 크기 초기화, 설정 열기를 할 수 있습니다. 고정 중에는 Ctrl을 누른 채 오른쪽 버튼을 클릭하세요.\n이 페이지의 변경 사항은 바로 미리 보기되며 '적용'이나 '확인'을 눌러야 저장됩니다." },   // IMG_NOTE
    { L"圖片遺失：%s", L"图片丢失：%s", L"Image missing: %s", L"画像が見つかりません：%s", L"이미지를 찾을 수 없음: %s" },   // IMG_MISSING
    { L"請在設定中重新指定圖片", L"请在设置中重新指定图片", L"Please choose the image again in Settings", L"設定で画像を指定し直してください", L"설정에서 이미지를 다시 지정하세요" },   // IMG_MISSING2
    { L"尚未選擇圖片", L"尚未选择图片", L"No image selected", L"画像が未選択です", L"이미지가 선택되지 않음" },   // IMG_NOTSET
    { L"第 %d 組的圖片無法載入：\n%s\n請到「設定」的「圖片置頂」頁重新指定圖片。", L"第 %d 组的图片无法加载：\n%s\n请到「设置」的「图片置顶」页重新指定图片。", L"The image of group %d could not be loaded:\n%s\nPlease choose it again on the Pinned images page in Settings.", L"グループ %d の画像を読み込めませんでした：\n%s\n「設定」の「画像の最前面表示」ページで指定し直してください。", L"그룹 %d의 이미지를 불러올 수 없습니다:\n%s\n'설정'의 '이미지 항상 위에' 페이지에서 다시 지정하세요." },   // IMG_LOADFAIL
    { L"圖片檔 (jpg / png / gif)", L"图片文件 (jpg / png / gif)", L"Image files (jpg / png / gif)", L"画像ファイル (jpg / png / gif)", L"이미지 파일 (jpg / png / gif)" },   // IMG_FILTER
    { L"文字便利貼 (txt)", L"文字便利贴 (txt)", L"Text sticky note (txt)", L"テキスト付箋 (txt)", L"텍스트 메모지 (txt)" },   // IMG_SRC_N
    { L"便利貼", L"便利贴", L"Note", L"付箋", L"메모지" },   // NOTE_TITLE
    { L"編輯文字", L"编辑文字", L"Edit text", L"テキストを編集", L"텍스트 편집" },   // NOTE_TIP_EDIT
    { L"儲存並完成 (Ctrl+S)", L"保存并完成 (Ctrl+S)", L"Save and finish (Ctrl+S)", L"保存して完了 (Ctrl+S)", L"저장하고 완료 (Ctrl+S)" },   // NOTE_TIP_SAVE
    { L"取消編輯 (Esc)", L"取消编辑 (Esc)", L"Cancel editing (Esc)", L"編集をキャンセル (Esc)", L"편집 취소 (Esc)" },   // NOTE_TIP_CANCEL
    { L"(尚未選擇文字檔)\n解除鎖定後按編輯圖示即可輸入文字", L"(尚未选择文本文件)\n解除锁定后点击编辑图标即可输入文字", L"(No text file selected)\nUnlock the note and click the edit icon to type", L"(テキストファイル未選択)\n固定を解除して編集アイコンを押すと入力できます", L"(텍스트 파일이 선택되지 않음)\n고정을 해제하고 편집 아이콘을 누르면 입력할 수 있습니다" },   // NOTE_EMPTY
    { L"找不到文字檔：%s", L"找不到文本文件：%s", L"Text file not found: %s", L"テキストファイルが見つかりません：%s", L"텍스트 파일을 찾을 수 없음: %s" },   // NOTE_MISSING
    { L"檔案過大，只顯示前 %d 字 (無法編輯)", L"文件过大，只显示前 %d 字 (无法编辑)", L"File too large: showing only the first %d characters (read-only)", L"ファイルが大きすぎます：先頭の %d 文字のみ表示 (編集不可)", L"파일이 너무 큼: 처음 %d자만 표시 (편집 불가)" },   // NOTE_TOOBIG
    { L"文字檔 (*.txt)", L"文本文件 (*.txt)", L"Text files (*.txt)", L"テキストファイル (*.txt)", L"텍스트 파일 (*.txt)" },   // NOTE_FILTER
    { L"儲存便利貼文字", L"保存便利贴文字", L"Save note text", L"付箋のテキストを保存", L"메모지 텍스트 저장" },   // NOTE_SAVE_TITLE
    { L"無法儲存文字檔：\n%s", L"无法保存文本文件：\n%s", L"Could not save the text file:\n%s", L"テキストファイルを保存できません：\n%s", L"텍스트 파일을 저장할 수 없습니다:\n%s" },   // NOTE_SAVEFAIL
    { L"原檔案的編碼無法表示全部文字，已改存為 UTF-8。", L"原文件的编码无法表示全部文字，已改存为 UTF-8。", L"The file's original encoding cannot represent all of the text, so it was saved as UTF-8.", L"元のエンコードでは一部の文字を表せないため、UTF-8 で保存しました。", L"원래 파일의 인코딩으로 모든 글자를 표현할 수 없어 UTF-8로 저장했습니다." },   // NOTE_ENCCHG
    { L"便利貼「%s」的內容尚未儲存，要儲存嗎？", L"便利贴「%s」的内容尚未保存，要保存吗？", L"The note \"%s\" has unsaved changes. Save them?", L"付箋「%s」の内容が保存されていません。保存しますか？", L"메모지 '%s'의 내용이 저장되지 않았습니다. 저장하시겠습니까?" },   // NOTE_ASK_SAVE
    { L"放棄目前的修改？", L"放弃当前的修改？", L"Discard your changes?", L"変更を破棄しますか？", L"변경 사항을 취소하시겠습니까?" },   // NOTE_ASK_DISCARD
    { L"文字檔路徑", L"文本文件路径", L"Text file", L"テキストファイル", L"텍스트 파일" },   // NOTE_PATH
    { L"背景顏色", L"背景颜色", L"Background", L"背景色", L"배경색" },   // NOTE_BG
    { L"文字顏色", L"文字颜色", L"Text color", L"文字色", L"글자색" },   // NOTE_FG
    { L"字型", L"字体", L"Font", L"フォント", L"글꼴" },   // NOTE_FONT
    { L"文字大小", L"文字大小", L"Font size", L"文字サイズ", L"글꼴 크기" },   // NOTE_FSIZE
    { L"自動換行", L"自动换行", L"Wrap text", L"折り返し", L"자동 줄바꿈" },   // NOTE_WRAP
    { L"邊框", L"边框", L"Border", L"枠", L"테두리" },   // NOTE_BORDER
    { L"粗細", L"粗细", L"Width", L"太さ", L"두께" },   // NOTE_BWIDTH
    { L"邊框顏色", L"边框颜色", L"Border color", L"枠の色", L"테두리색" },   // NOTE_BCOLOR
    { L"(空白 = 自動)", L"(留空 = 自动)", L"(blank = auto)", L"(空白 = 自動)", L"(비워 두면 자동)" },   // NOTE_BAUTO
    { L"無", L"无", L"None", L"なし", L"없음" },   // NOTE_BS0
    { L"細線框", L"细线框", L"Thin line", L"細線", L"가는 선" },   // NOTE_BS1
    { L"圓角卡片", L"圆角卡片", L"Rounded card", L"角丸カード", L"둥근 카드" },   // NOTE_BS2
    { L"便利貼紙", L"便利贴纸", L"Sticky paper", L"付箋紙", L"메모지" },   // NOTE_BS3
    { L"膠帶", L"胶带", L"Tape", L"テープ", L"테이프" },   // NOTE_BS4
    { L"圖釘", L"图钉", L"Pushpin", L"画鋲", L"압정" },   // NOTE_BS5
    { L"縫線", L"缝线", L"Stitched", L"ステッチ", L"스티치" },   // NOTE_BS6
    { L"雙線", L"双线", L"Double line", L"二重線", L"이중선" },   // NOTE_BS7
    { L"重設為預設樣式", L"重置为默认样式", L"Reset to default style", L"既定のスタイルに戻す", L"기본 스타일로 초기화" },   // NOTE_RESETSIZE
    { L"隨機顏色", L"随机颜色", L"Random color", L"ランダムな色", L"무작위 색" },   // NOTE_RANDOM
    { L"等比例", L"等比例", L"Keep ratio", L"縦横比を維持", L"비율 유지" },   // IMG_KEEPRATIO
    { L"停用此組", L"停用此组", L"Disable this group", L"このグループを無効にする", L"이 그룹 사용 안 함" },   // IMG_CTX_DISABLE
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (마우스 통과)" },   // IMG_CTX_LOCK
    { L"重設大小", L"重置大小", L"Reset size", L"サイズをリセット", L"크기 초기화" },   // IMG_CTX_RESET
    { L"開啟設定...", L"打开设置...", L"Open settings...", L"設定を開く...", L"설정 열기..." },   // IMG_CTX_SETTINGS
    { L"所選圖片的大小 (%d × %d) 超過所在螢幕畫面的 1/4。\n\n是：先縮小後套用 (縮小為 %d%%，約佔畫面的 1/4)\n否：以原始大小套用\n取消：不更換圖片", L"所选图片的大小 (%d × %d) 超过所在屏幕画面的 1/4。\n\n是：先缩小后应用 (缩小为 %d%%，约占画面的 1/4)\n否：以原始大小应用\n取消：不更换图片", L"The selected image (%d x %d) is larger than 1/4 of the screen it is on.\n\nYes: shrink it first and apply it (to %d%%, about 1/4 of the screen)\nNo: apply it at its original size\nCancel: keep the current image", L"選択した画像 (%d × %d) が、表示先の画面の 1/4 より大きくなっています。\n\nはい：縮小して適用 (%d%%、画面の約 1/4)\nいいえ：元のサイズで適用\nキャンセル：画像を変更しない", L"선택한 이미지(%d × %d)가 해당 화면의 1/4보다 큽니다.\n\n예: 축소해서 적용 (%d%%, 화면의 약 1/4)\n아니요: 원래 크기로 적용\n취소: 이미지를 변경하지 않음" },   // IMG_LARGE_MSG
    { L"解除鎖定", L"解除锁定", L"Unlock position", L"位置の固定を解除", L"위치 고정 해제" },   // IMG_CTX_UNLOCK
    { L"(數字越大越上層)", L"(数字越大越靠上)", L"(higher = on top)", L"(大きいほど上)", L"(클수록 위)" },   // IMG_ZHINT
    { L"以預設程式開啟文字檔", L"用默认程序打开文本文件", L"Open the text file with the default program", L"既定のプログラムでテキストファイルを開く", L"기본 프로그램으로 텍스트 파일 열기" },   // NOTE_TIP_OPEN
    { L"文字檔在編輯期間已被其他程式修改過。\n\n是：以目前編輯的內容覆寫\n否：先不要儲存，繼續編輯", L"文本文件在编辑期间已被其他程序修改过。\n\n是：以当前编辑的内容覆盖\n否：先不要保存，继续编辑", L"The text file was modified by another program while you were editing.\n\nYes: overwrite it with what you are editing\nNo: do not save yet and keep editing", L"編集中に、テキストファイルが他のプログラムで変更されました。\n\nはい：編集中の内容で上書き\nいいえ：まだ保存せず編集を続ける", L"편집하는 동안 다른 프로그램이 텍스트 파일을 수정했습니다.\n\n예: 편집 중인 내용으로 덮어쓰기\n아니요: 아직 저장하지 않고 계속 편집" },   // NOTE_EXTCHG
    { L"效能監控設定...", L"效能监控设置...", L"Performance monitor settings...", L"パフォーマンスモニターの設定...", L"성능 모니터 설정..." },   // MON_SETTINGS
    { L"計時工具", L"计时工具", L"Timer tools", L"タイマーツール", L"타이머 도구" },   // M_TMR
    { L"啟用計時工具", L"启用计时工具", L"Enable timer tools", L"タイマーツールを有効にする", L"타이머 도구 사용" },   // TMR_MASTER
    { L"計時工具設定...", L"计时工具设置...", L"Timer tools settings...", L"タイマーツールの設定...", L"타이머 도구 설정..." },   // TMR_SETTINGS
    { L"恢復計時器互動 (結束微型化)", L"恢复计时器交互 (结束微型化)", L"Restore timer interaction (leave mini mode)", L"タイマーの操作を戻す (ミニ表示を解除)", L"타이머 조작 복원 (미니 모드 해제)" },   // TMR_RESTORE
    { L"選擇組別", L"选择组别", L"Group", L"グループ選択", L"그룹 선택" },   // TMR_SEL
    { L"第 %d 組", L"第 %d 组", L"Group %d", L"グループ %d", L"그룹 %d" },   // TMR_GROUPN
    { L"啟用此組", L"启用此组", L"Enable", L"有効", L"사용" },   // TMR_ENABLE
    { L"鎖定位置 (點擊穿透)", L"锁定位置 (点击穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (클릭 통과)" },   // TMR_LOCK
    { L"名稱", L"名称", L"Name", L"名前", L"이름" },   // TMR_NAME
    { L"模式", L"模式", L"Mode", L"モード", L"모드" },   // TMR_MODE
    { L"倒計時 (計時器)", L"倒计时 (计时器)", L"Countdown (timer)", L"カウントダウン (タイマー)", L"카운트다운 (타이머)" },   // TMR_MODE_CD
    { L"正計時 (碼錶)", L"正计时 (秒表)", L"Count up (stopwatch)", L"カウントアップ (ストップウォッチ)", L"카운트업 (스톱워치)" },   // TMR_MODE_SW
    { L"[-]", L"[-]", L"[-]", L"[-]", L"[-]" },   // TMR_TAG_CD
    { L"[+]", L"[+]", L"[+]", L"[+]", L"[+]" },   // TMR_TAG_SW
    { L"倒數時間", L"倒数时间", L"Duration", L"時間", L"시간" },   // TMR_DUR
    { L"時", L"时", L"h", L"時間", L"시간" },   // TMR_H
    { L"分", L"分", L"m", L"分", L"분" },   // TMR_MIN
    { L"秒", L"秒", L"s", L"秒", L"초" },   // TMR_SEC
    { L"預設時間", L"预设时间", L"Presets", L"プリセット", L"프리셋" },   // TMR_PRESET
    { L"執行方式", L"运行方式", L"Run mode", L"実行方法", L"실행 방식" },   // TMR_RUNMODE
    { L"一次性", L"一次性", L"Once", L"1 回のみ", L"한 번만" },   // TMR_RUN_ONCE
    { L"週期性 (自動重複)", L"周期性 (自动重复)", L"Periodic (repeat automatically)", L"周期 (自動で繰り返し)", L"주기 (자동 반복)" },   // TMR_RUN_LOOP
    { L"重複次數 (0 = 無限)", L"重复次数 (0 = 无限)", L"Repeat count (0 = infinite)", L"繰り返し回数 (0 = 無制限)", L"반복 횟수 (0 = 무한)" },   // TMR_REPEAT
    { L"每次結束都通知", L"每次结束都通知", L"Notify at the end of every cycle", L"毎回の終了時に通知", L"매 주기 종료 시 알림" },   // TMR_NOTIFYEACH
    { L"預先提醒：剩餘幾秒時提示 (0 = 關閉)", L"预先提醒：剩余几秒时提示 (0 = 关闭)", L"Pre-alert: when this many seconds are left (0 = off)", L"事前通知：残り何秒で通知 (0 = オフ)", L"사전 알림: 남은 초 (0 = 끔)" },   // TMR_PRESEC
    { L"文字大小", L"文字大小", L"Font size", L"文字サイズ", L"글꼴 크기" },   // TMR_FONT
    { L"計時開始後微型化 (只顯示時間) 並滑鼠穿透", L"开始计时后微型化 (只显示时间) 并鼠标穿透", L"Shrink to time only and click-through while running", L"計測開始後は時間のみ表示し、マウスを透過", L"시작 후 시간만 표시하고 마우스 통과" },   // TMR_MINI
    { L"微型化期間，可從選單「恢復計時器互動」，或按住 Ctrl 暫時恢復操作。", L"微型化期间，可从菜单「恢复计时器交互」，或按住 Ctrl 暂时恢复操作。", L"While in mini mode, use the menu item \"Restore timer interaction\", or hold Ctrl to interact temporarily.", L"ミニ表示中は、メニューの「タイマーの操作を戻す」を使うか、Ctrl キーを押している間だけ操作できます。", L"미니 모드 중에는 메뉴의 '타이머 조작 복원'을 사용하거나 Ctrl 키를 누르는 동안 조작할 수 있습니다." },   // TMR_MININOTE
    { L"基本", L"基本", L"Basic", L"基本", L"기본" },   // TMR_TAB_BASIC
    { L"結束通知", L"结束通知", L"Message", L"終了通知", L"종료 알림" },   // TMR_TAB_MSG
    { L"結束音效", L"结束音效", L"End sound", L"終了サウンド", L"종료 소리" },   // TMR_TAB_SND
    { L"提示訊息", L"提示消息", L"Message", L"メッセージ", L"메시지" },   // TMR_MSG_TEXT
    { L"顯示位置", L"显示位置", L"Position", L"表示位置", L"표시 위치" },   // TMR_MSG_POS
    { L"跟隨計時器視窗下方", L"跟随计时器窗口下方", L"Below the timer window", L"タイマーの下に表示", L"타이머 창 아래" },   // TMR_POS_FOLLOW
    { L"自訂螢幕位置", L"自定义屏幕位置", L"Custom screen position", L"画面上の任意の位置", L"화면의 지정 위치" },   // TMR_POS_CUSTOM
    { L"重置位置", L"重置位置", L"Reset position", L"位置をリセット", L"위치 초기화" },   // TMR_POS_RESET
    { L"字型", L"字体", L"Font", L"フォント", L"글꼴" },   // TMR_M_FACE
    { L"文字大小", L"文字大小", L"Font size", L"文字サイズ", L"글꼴 크기" },   // TMR_M_SIZE
    { L"文字顏色", L"文字颜色", L"Text color", L"文字色", L"글자 색" },   // TMR_M_TEXTC
    { L"文字外框", L"文字外框", L"Outline", L"縁取り", L"글자 테두리" },   // TMR_M_OUTLINE
    { L"無", L"无", L"None", L"なし", L"없음" },   // TMR_OL_NONE
    { L"細", L"细", L"Thin", L"細", L"얇게" },   // TMR_OL_THIN
    { L"粗", L"粗", L"Thick", L"太", L"굵게" },   // TMR_OL_THICK
    { L"背景底色", L"背景底色", L"Background", L"背景色", L"배경색" },   // TMR_M_BG
    { L"不透明度", L"不透明度", L"Opacity", L"不透明度", L"불투명도" },   // TMR_M_OPACITY
    { L"顯示時間 (秒，0 = 手動關閉)", L"显示时间 (秒，0 = 手动关闭)", L"Display time (seconds, 0 = until dismissed)", L"表示時間 (秒、0 = 手動で閉じる)", L"표시 시간 (초, 0 = 수동으로 닫기)" },   // TMR_M_DUR
    { L"測試", L"测试", L"Test", L"テスト", L"테스트" },   // TMR_M_TEST
    { L"自訂位置：按「測試」顯示訊息後，直接拖曳訊息視窗即可調整位置。在訊息上按滑鼠右鍵可立即關閉。", L"自定义位置：点「测试」显示消息后，直接拖动消息窗口即可调整位置。在消息上单击鼠标右键可立即关闭。", L"Custom position: click Test, then drag the message window to move it. Right-click the message to dismiss it.", L"任意の位置：「テスト」でメッセージを表示し、ウィンドウをドラッグして移動します。右クリックで閉じます。", L"지정 위치: '테스트'로 메시지를 표시한 뒤 창을 끌어 옮깁니다. 메시지를 오른쪽 클릭하면 닫힙니다." },   // TMR_M_NOTE
    { L"播放音效", L"播放音效", L"Play a sound", L"音声を再生", L"소리 재생" },   // TMR_SND_FILE
    { L"音訊檔 (mp3 / wav / ogg / flac)", L"音频文件 (mp3 / wav / ogg / flac)", L"Audio files (mp3 / wav / ogg / flac)", L"音声ファイル (mp3 / wav / ogg / flac)", L"오디오 파일 (mp3 / wav / ogg / flac)" },   // TMR_SND_FILTER
    { L"朗讀 (SAPI 語音)", L"朗读 (SAPI 语音)", L"Read aloud (SAPI voice)", L"読み上げ (SAPI 音声)", L"읽어 주기 (SAPI 음성)" },   // TMR_SND_TTS
    { L"發音人", L"发音人", L"Voice", L"音声", L"음성" },   // TMR_VOICE
    { L"(系統預設)", L"(系统默认)", L"(system default)", L"(システム既定)", L"(시스템 기본값)" },   // TMR_VOICE_DEF
    { L"語速", L"语速", L"Speed", L"速度", L"속도" },   // TMR_RATE
    { L"音量", L"音量", L"Volume", L"音量", L"음량" },   // TMR_VOL
    { L"循環播放 (直到訊息消失或被關閉)", L"循环播放 (直到消息消失或被关闭)", L"Loop (until the message disappears or is dismissed)", L"繰り返し再生 (メッセージが消えるまで)", L"반복 재생 (메시지가 사라질 때까지)" },   // TMR_LOOP
    { L"測試播放", L"测试播放", L"Test sound", L"テスト再生", L"재생 테스트" },   // TMR_SND_TEST
    { L"停止", L"停止", L"Stop", L"停止", L"정지" },   // TMR_SND_STOP
    { L"音效檔遺失或無法讀取時，會改用系統提示音。ogg / flac 需要系統有對應的解碼器，不一定能播放。", L"音效文件丢失或无法读取时，会改用系统提示音。ogg / flac 需要系统有对应的解码器，不一定能播放。", L"If the sound file is missing or unreadable, the system beep is used instead. ogg / flac need a matching decoder on the system and may not play.", L"ファイルが見つからない・読み込めない場合はシステム音を使用します。ogg / flac はデコーダーが必要で、再生できないことがあります。", L"파일이 없거나 읽을 수 없으면 시스템 알림음을 사용합니다. ogg / flac은 디코더가 필요하여 재생되지 않을 수 있습니다." },   // TMR_SND_NOTE
    { L"音效檔遺失或無法讀取，已改用系統提示音。", L"音效文件丢失或无法读取，已改用系统提示音。", L"The sound file is missing or unreadable; the system beep was used instead.", L"サウンドファイルが見つからない、または読み込めないため、システム音を使用しました。", L"소리 파일이 없거나 읽을 수 없어 시스템 알림음을 사용했습니다." },   // TMR_SND_FALLBACK
    { L"時間到！", L"时间到！", L"Time's up!", L"時間です！", L"시간이 되었습니다!" },   // TMR_DEFAULT_MSG
    { L"分段", L"分段", L"Lap", L"ラップ", L"랩" },   // TMR_LAP
    { L"預先提醒", L"预先提醒", L"Pre-alert", L"事前通知", L"사전 알림" },   // TMR_TAB_PRE
    { L"提醒訊息", L"提醒消息", L"Message", L"メッセージ", L"메시지" },   // TMR_PRE_MSG
    { L"預先提醒的訊息，使用「結束通知」頁設定的字型、顏色、位置與顯示時間。時間文字會變成橘色，並在最後幾秒閃爍。只適用於倒數與鬧鐘模式。", L"预先提醒的消息，使用「结束通知」页设置的字体、颜色、位置与显示时间。时间文字会变成橙色，并在最后几秒闪烁。只适用于倒数与闹钟模式。", L"The pre-alert message uses the font, colors, position and display time set on the Message tab. The time text turns orange and blinks during the last seconds. Countdown and alarm modes only.", L"事前通知のメッセージは「終了通知」タブのフォント・色・位置・表示時間を使います。時間の文字はオレンジになり、最後の数秒は点滅します。カウントダウンとアラームのモード専用です。", L"사전 알림 메시지는 '종료 알림' 탭의 글꼴, 색, 위치, 표시 시간을 사용합니다. 시간 글자는 주황색이 되고 마지막 몇 초 동안 깜박입니다. 카운트다운과 알람 모드 전용입니다." },   // TMR_PRE_NOTE
    { L"即將結束！", L"即将结束！", L"Almost done!", L"まもなく終了です！", L"곧 끝납니다!" },   // TMR_PRE_DEFAULT_MSG
    { L"朗讀內容", L"朗读内容", L"Text to read", L"読み上げる内容", L"읽을 내용" },   // TMR_TTS_TEXT
    { L"測試訊息", L"测试消息", L"Test message", L"メッセージをテスト", L"메시지 테스트" },   // TMR_TEST_MSG
    { L"最終", L"最终", L"Final", L"最終", L"최종" },   // TMR_LAP_FINAL
    { L"已複製", L"已复制", L"Copied", L"コピーしました", L"복사됨" },   // TMR_LAP_COPIED
    { L"複製全部分段記錄", L"复制全部分段记录", L"Copy all laps", L"すべてのラップをコピー", L"모든 랩 복사" },   // TMR_LAP_COPY
    { L"緩慢 (-2)", L"缓慢 (-2)", L"Slow (-2)", L"遅い (-2)", L"느림 (-2)" },   // TMR_RATE_N2
    { L"稍慢 (-1)", L"稍慢 (-1)", L"Slightly slow (-1)", L"やや遅い (-1)", L"약간 느림 (-1)" },   // TMR_RATE_N1
    { L"正常 (0)", L"正常 (0)", L"Normal (0)", L"標準 (0)", L"보통 (0)" },   // TMR_RATE_0
    { L"稍快 (1)", L"稍快 (1)", L"Slightly fast (1)", L"やや速い (1)", L"약간 빠름 (1)" },   // TMR_RATE_1
    { L"流利 (2)", L"流利 (2)", L"Fast (2)", L"速い (2)", L"빠름 (2)" },   // TMR_RATE_2
    { L"急促 (3)", L"急促 (3)", L"Very fast (3)", L"かなり速い (3)", L"매우 빠름 (3)" },   // TMR_RATE_3
    { L"極快 (4)", L"极快 (4)", L"Extremely fast (4)", L"非常に速い (4)", L"아주 빠름 (4)" },   // TMR_RATE_4
    { L"飛快 (5)", L"飞快 (5)", L"Fastest (5)", L"最速 (5)", L"최고 빠름 (5)" },   // TMR_RATE_5
    { L"最短", L"最短", L"Shortest", L"最短", L"최단" },   // TMR_LAP_SHORT
    { L"最長", L"最长", L"Longest", L"最長", L"최장" },   // TMR_LAP_LONG
    { L"最後幾秒閃爍 (0 = 不閃爍)", L"最后几秒闪烁 (0 = 不闪烁)", L"Blink during the last seconds (0 = no blinking)", L"最後の何秒間点滅 (0 = 点滅しない)", L"마지막 몇 초 동안 깜박임 (0 = 안 함)" },   // TMR_PREFLASH
    { L"新增", L"新增", L"Add", L"追加", L"추가" },   // GRP_ADD
    { L"刪除", L"删除", L"Delete", L"削除", L"삭제" },   // GRP_DEL
    { L"確定要刪除「%s」嗎？\n這一組的設定會被移除，後面的組別會往前遞補。", L"确定要删除「%s」吗？\n这一组的设置会被移除，后面的组别会往前递补。", L"Delete \"%s\"?\nThe settings of this group are removed and the groups after it move up.", L"「%s」を削除しますか？\nこのグループの設定は削除され、後ろのグループが繰り上がります。", L"\"%s\"을(를) 삭제할까요?\n이 그룹의 설정이 제거되고 뒤의 그룹이 앞으로 당겨집니다." },   // GRP_DEL_CONFIRM
    { L"鬧鐘", L"闹钟", L"Alarm", L"アラーム", L"알람" },   // TMR_MODE_AL
    { L"[=]", L"[=]", L"[=]", L"[=]", L"[=]" },   // TMR_TAG_AL
    { L"剩", L"剩", L"in", L"あと", L"남음" },   // TMR_ALARM_LEFT
    { L"鬧鐘時間", L"闹钟时间", L"Alarm time", L"アラーム時刻", L"알람 시간" },   // TMR_ALARM_TIME
    { L"重複", L"重复", L"Repeat", L"繰り返し", L"반복" },   // TMR_ALARM_REP
    { L"一次性 (下一次到達的時間)", L"一次性 (下一次到达的时间)", L"Once (next time it is reached)", L"1 回のみ (次にその時刻になったとき)", L"한 번만 (다음에 그 시각이 될 때)" },   // TMR_ALARM_ONCE
    { L"指定星期 (全選代表每天)", L"指定星期 (全选代表每天)", L"Selected days (all = every day)", L"曜日を指定 (すべて選択 = 毎日)", L"요일 지정 (모두 선택 = 매일)" },   // TMR_ALARM_WEEK
    { L"日", L"日", L"Sun", L"日", L"일" },   // TMR_DAY0
    { L"一", L"一", L"Mon", L"月", L"월" },   // TMR_DAY1
    { L"二", L"二", L"Tue", L"火", L"화" },   // TMR_DAY2
    { L"三", L"三", L"Wed", L"水", L"수" },   // TMR_DAY3
    { L"四", L"四", L"Thu", L"木", L"목" },   // TMR_DAY4
    { L"五", L"五", L"Fri", L"金", L"금" },   // TMR_DAY5
    { L"六", L"六", L"Sat", L"土", L"토" },   // TMR_DAY6
    { L"預先提醒：提前幾分鐘 (0 = 關閉)", L"预先提醒：提前几分钟 (0 = 关闭)", L"Pre-alert: minutes before (0 = off)", L"事前通知：何分前 (0 = オフ)", L"사전 알림: 몇 분 전 (0 = 끔)" },   // TMR_PREMIN
    { L"(24小時制)", L"(24小时制)", L"(24-hour clock)", L"(24時間制)", L"(24시간제)" },   // TMR_ALARM_24H
    { L"背景透明度", L"背景透明度", L"Background transparency", L"背景の透明度", L"배경 투명도" },   // TMR_BGOP
    { L"跟隨計時器視窗右方", L"跟随计时器窗口右方", L"Right of the timer window", L"タイマーの右に表示", L"타이머 창 오른쪽" },   // TMR_POS_RIGHT
    { L"放大鏡", L"放大镜", L"Magnifier", L"拡大鏡", L"돋보기" },   // M_MAG
    { L"啟用放大鏡", L"启用放大镜", L"Enable magnifier", L"拡大鏡を有効にする", L"돋보기 사용" },   // MAG_MASTER
    { L"放大鏡設定...", L"放大镜设置...", L"Magnifier settings...", L"拡大鏡の設定...", L"돋보기 설정..." },   // MAG_SETTINGS
    { L"擷取與顯示", L"捕获与显示", L"Capture and display", L"キャプチャと表示", L"캡처 및 표시" },   // MAG_G_MAIN
    { L"擷取範圍 (像素)", L"捕获范围 (像素)", L"Capture area (px)", L"キャプチャ範囲 (ピクセル)", L"캡처 범위 (픽셀)" },   // MAG_RANGE
    { L"放大倍率", L"放大倍率", L"Magnification", L"拡大倍率", L"확대 배율" },   // MAG_ZOOM
    { L"視窗大小 (擷取範圍 × 倍率)：%d × %d 像素 (上限 %d)", L"窗口大小 (捕获范围 × 倍率)：%d × %d 像素 (上限 %d)", L"Window size (area × zoom): %d × %d px (max %d)", L"ウィンドウサイズ (範囲 × 倍率)：%d × %d ピクセル (上限 %d)", L"창 크기 (범위 × 배율): %d × %d 픽셀 (상한 %d)" },   // MAG_SIZE_FMT
    { L"縮放演算法", L"缩放算法", L"Scaling", L"拡大アルゴリズム", L"확대 알고리즘" },   // MAG_ALGO
    { L"最近鄰 (無模糊)", L"最近邻 (无模糊)", L"Nearest neighbor (sharp)", L"最近傍 (ぼかしなし)", L"최근접 이웃 (선명)" },   // MAG_ALGO_NN
    { L"平滑", L"平滑", L"Smooth", L"スムーズ", L"부드럽게" },   // MAG_ALGO_SMOOTH
    { L"DWM (平滑、省資源)", L"DWM (平滑、省资源)", L"DWM (smooth, low usage)", L"DWM (スムーズ・軽量)", L"DWM (부드럽게, 저부하)" },   // MIR_ALGO_DWM
    { L"與滑鼠的距離 (像素)", L"与鼠标的距离 (像素)", L"Distance from pointer (px)", L"ポインターからの距離 (ピクセル)", L"포인터와의 거리 (픽셀)" },   // MAG_GAP
    { L"更新頻率", L"刷新频率", L"Update rate", L"更新頻度", L"업데이트 빈도" },   // MAG_FPS
    { L"輔助顯示", L"辅助显示", L"Overlays", L"補助表示", L"보조 표시" },   // MAG_G_AID
    { L"顯示中心十字準線", L"显示中心十字准线", L"Show center crosshair", L"中心の十字線を表示", L"중앙 십자선 표시" },   // MAG_CROSS
    { L"顏色 (RRGGBB)", L"颜色 (RRGGBB)", L"Color (RRGGBB)", L"色 (RRGGBB)", L"색상 (RRGGBB)" },   // MAG_CROSS_COLOR
    { L"粗細", L"粗细", L"Thickness", L"太さ", L"두께" },   // MAG_CROSS_WIDTH
    { L"顯示指標座標與色碼 (RGB / HEX)", L"显示指针坐标与色码 (RGB / HEX)", L"Show pointer coordinates and color (RGB / HEX)", L"ポインターの座標と色コード (RGB / HEX) を表示", L"포인터 좌표와 색상 코드 (RGB / HEX) 표시" },   // MAG_INFO
    { L"放大鏡出現在滑鼠朝向螢幕中心的那一側，碰到螢幕邊界時自動翻到另一側；多螢幕時以滑鼠所在螢幕的中心為準。與滑鼠的距離小於擷取範圍的一半時，會自動拉開，避免擷取到放大鏡自己。放大鏡不會擋住點擊。座標與色碼顯示在放大鏡視窗外側 (朝向螢幕中心的上方或下方)，寬度自動調整。需要 Windows 10 2004 以上；遊戲使用全螢幕 (獨佔) 模式時，可能擷取不到畫面。", L"放大镜出现在鼠标朝向屏幕中心的那一侧，碰到屏幕边界时自动翻到另一侧；多显示器时以鼠标所在屏幕的中心为准。与鼠标的距离小于捕获范围的一半时，会自动拉开，避免捕获到放大镜自己。放大镜不会挡住点击。坐标与色码显示在放大镜窗口外侧 (朝向屏幕中心的上方或下方)，宽度自动调整。需要 Windows 10 2004 以上；游戏使用全屏 (独占) 模式时，可能捕获不到画面。", L"The magnifier appears on the side of the pointer that faces the screen center and flips to the other side at screen edges; with multiple monitors, the center of the monitor under the pointer is used. If the distance is less than half the capture area, it is increased automatically so the magnifier never captures itself. It never blocks clicks. Coordinates and color are shown outside the magnifier, above or below it on the side facing the screen center, and the box widens to fit the text. Requires Windows 10 2004 or later; the screen may not be capturable while the game runs in exclusive fullscreen mode.", L"拡大鏡は、ポインターから見て画面の中心に向かう側に表示され、画面の端では反対側に切り替わります。複数のモニターでは、ポインターがあるモニターの中心を基準にします。距離がキャプチャ範囲の半分より小さい場合は、拡大鏡自身をキャプチャしないよう自動的に離します。クリックを妨げません。座標と色コードは拡大鏡の外側 (画面の中心に向かう上側または下側) に表示され、幅は文字に合わせて自動調整されます。Windows 10 2004 以降が必要です。ゲームが排他フルスクリーンの場合、画面をキャプチャできないことがあります。", L"돋보기는 포인터에서 화면 중앙을 향하는 쪽에 나타나며, 화면 가장자리에서는 반대쪽으로 바뀝니다. 다중 모니터에서는 포인터가 있는 모니터의 중앙을 기준으로 합니다. 거리가 캡처 범위의 절반보다 작으면 돋보기가 자기 자신을 캡처하지 않도록 자동으로 늘립니다. 클릭을 가리지 않습니다. 좌표와 색상 코드는 돋보기 바깥 (화면 중앙을 향하는 위쪽 또는 아래쪽)에 표시되며 너비는 글자에 맞게 자동 조절됩니다. Windows 10 2004 이상이 필요하며, 게임이 독점 전체 화면일 때는 화면을 캡처하지 못할 수 있습니다." },   // MAG_NOTE
    { L"避免擷取到放大鏡視窗 (距離不足時自動拉開)", L"避免捕获到放大镜窗口 (距离不足时自动拉开)", L"Avoid capturing the magnifier (widen the distance if needed)", L"拡大鏡自身をキャプチャしない (距離が足りない場合は自動で離す)", L"돋보기 자체를 캡처하지 않음 (거리가 부족하면 자동으로 늘림)" },   // MAG_AVOID
    { L"實際與滑鼠距離：%d 像素", L"实际与鼠标距离：%d 像素", L"Actual distance from pointer: %d px", L"実際のポインターとの距離：%d ピクセル", L"실제 포인터와의 거리: %d 픽셀" },   // MAG_GAP_ACTUAL
    { L"擷取範圍：%d × %d 像素", L"捕获范围：%d × %d 像素", L"Capture area: %d × %d px", L"キャプチャ範囲：%d × %d ピクセル", L"캡처 범위: %d × %d 픽셀" },   // MAG_RANGE_ACTUAL
    { L"實際數值", L"实际数值", L"Resulting values", L"実際の値", L"실제 값" },   // MAG_G_RESULT
    { L"滑鼠鍵", L"鼠标键", L"Mouse keys", L"マウスキー", L"마우스 키" },   // M_MK
    { L"啟用滑鼠鍵", L"启用鼠标键", L"Enable mouse keys", L"マウスキーを有効にする", L"마우스 키 사용" },   // MK_MASTER
    { L"滑鼠鍵設定...", L"鼠标键设置...", L"Mouse keys settings...", L"マウスキーの設定...", L"마우스 키 설정..." },   // MK_SETTINGS
    { L"基本", L"基本", L"Basic", L"基本", L"기본" },   // MK_G_MAIN
    { L"控制按鍵", L"控制按键", L"Control keys", L"操作キー", L"조작 키" },   // MK_KEYSET
    { L"上下左右方向鍵", L"上下左右方向键", L"Arrow keys", L"矢印キー", L"방향키" },   // MK_SET_ARROWS
    { L"W A S D", L"W A S D", L"W A S D", L"W A S D", L"W A S D" },   // MK_SET_WASD
    { L"右方數字鍵 8 2 4 6", L"右侧数字键 8 2 4 6", L"Numpad 8 2 4 6", L"テンキー 8 2 4 6", L"숫자 키패드 8 2 4 6" },   // MK_SET_NUMPAD
    { L"僅在遊戲視窗於前景時啟用", L"仅在游戏窗口位于前台时启用", L"Only when the game window is in the foreground", L"ゲームウィンドウが最前面のときだけ有効", L"게임 창이 전면일 때만 사용" },   // MK_GAMEONLY
    { L"長按加速", L"长按加速", L"Hold to accelerate", L"長押し加速", L"길게 눌러 가속" },   // MK_G_HOLD
    { L"長按判定門檻 (毫秒)", L"长按判定门槛 (毫秒)", L"Hold threshold (ms)", L"長押し判定のしきい値 (ミリ秒)", L"길게 누름 판정 시간 (ms)" },   // MK_HOLD_MS
    { L"起始速度 (像素 / 秒)", L"起始速度 (像素 / 秒)", L"Start speed (px/s)", L"開始速度 (ピクセル/秒)", L"시작 속도 (픽셀/초)" },   // MK_START
    { L"加速度 (像素 / 秒²)", L"加速度 (像素 / 秒²)", L"Acceleration (px/s²)", L"加速度 (ピクセル/秒²)", L"가속도 (픽셀/초²)" },   // MK_ACCEL
    { L"最大速度 (像素 / 秒)", L"最大速度 (像素 / 秒)", L"Max speed (px/s)", L"最大速度 (ピクセル/秒)", L"최대 속도 (픽셀/초)" },   // MK_MAX
    { L"加速曲線", L"加速曲线", L"Acceleration curve", L"加速カーブ", L"가속 곡선" },   // MK_CURVE
    { L"線性", L"线性", L"Linear", L"線形", L"선형" },   // MK_CURVE_LIN
    { L"指數", L"指数", L"Exponential", L"指数", L"지수" },   // MK_CURVE_EXP
    { L"修飾鍵", L"修饰键", L"Modifier keys", L"修飾キー", L"보조 키" },   // MK_G_MOD
    { L"啟用修飾鍵 (Shift = 慢速精準移動，Ctrl = 快速移動)", L"启用修饰键 (Shift = 慢速精准移动，Ctrl = 快速移动)", L"Enable modifier keys (Shift = slow, precise; Ctrl = fast)", L"修飾キーを有効にする (Shift = 低速で精密、Ctrl = 高速)", L"보조 키 사용 (Shift = 느리고 정밀, Ctrl = 빠름)" },   // MK_MOD_ENABLE
    { L"慢速倍率 (%，Shift)", L"慢速倍率 (%，Shift)", L"Slow (%, Shift)", L"低速の倍率 (%、Shift)", L"느린 배율 (%, Shift)" },   // MK_SLOW
    { L"快速倍率 (%，Ctrl)", L"快速倍率 (%，Ctrl)", L"Fast (%, Ctrl)", L"高速の倍率 (%、Ctrl)", L"빠른 배율 (%, Ctrl)" },   // MK_FAST
    { L"單擊方向鍵：滑鼠移動 1 像素，用於精準對齊。\n長按方向鍵超過「長按判定門檻」後開始加速：速度從「起始速度」開始，隨按住的時間依「加速度」增加，最高到「最大速度」(線性：每秒增加固定的速度；指數：越按越快)。\n同時按下兩個方向鍵為斜向移動 (斜向速度與單向相同)。修飾鍵的倍率套用在最後的速度上 (Ctrl 不受最大速度限制)。\n啟用後會接管所選的 4 個按鍵 (遊戲與其他程式都收不到)；按住 Alt 或 Windows 鍵時，以及本工具的視窗在前景時，不會接管。",
      L"单击方向键：鼠标移动 1 像素，用于精准对齐。\n长按方向键超过「长按判定门槛」后开始加速：速度从「起始速度」开始，随按住的时间按「加速度」增加，最高到「最大速度」(线性：每秒增加固定的速度；指数：越按越快)。\n同时按下两个方向键为斜向移动 (斜向速度与单向相同)。修饰键的倍率应用在最后的速度上 (Ctrl 不受最大速度限制)。\n启用后会接管所选的 4 个按键 (游戏与其他程序都收不到)；按住 Alt 或 Windows 键时，以及本工具的窗口在前台时，不会接管。",
      L"Tap a direction key to move the pointer 1 px, for precise alignment.\nHold it past the hold threshold to start accelerating: the speed begins at the start speed and grows with the time held according to the acceleration, up to the max speed (linear: a fixed amount per second; exponential: faster and faster).\nPressing two direction keys moves diagonally (at the same speed as a single key). The modifier multipliers are applied to the final speed (Ctrl is not limited by the max speed).\nWhile enabled, the four selected keys are taken over (the game and other programs no longer receive them); they are not taken over while Alt or the Windows key is held, or while this tool's own window is in the foreground.",
      L"方向キーを 1 回押すと、ポインターが 1 ピクセル移動します (正確な位置合わせ用)。\n「長押し判定のしきい値」を超えて押し続けると加速を始めます。速度は「開始速度」から始まり、押している時間に応じて「加速度」で増え、「最大速度」で止まります (線形：毎秒一定量ずつ増加、指数：どんどん速くなる)。\n方向キーを 2 つ同時に押すと斜めに移動します (斜めの速度は 1 方向と同じ)。修飾キーの倍率は最終的な速度に適用されます (Ctrl は最大速度の制限を受けません)。\n有効にすると選択した 4 つのキーを占有します (ゲームや他のプログラムには届きません)。Alt キーまたは Windows キーを押している間と、このツールのウィンドウが最前面にあるときは占有しません。",
      L"방향 키를 한 번 누르면 포인터가 1픽셀 이동합니다 (정밀한 위치 맞춤용).\n'길게 누름 판정 시간'을 넘겨 계속 누르면 가속이 시작됩니다. 속도는 '시작 속도'에서 출발해 누른 시간에 따라 '가속도'만큼 늘어나며 '최대 속도'에서 멈춥니다 (선형: 초당 일정량 증가, 지수: 점점 더 빨라짐).\n방향 키 두 개를 동시에 누르면 대각선으로 이동합니다 (대각선 속도는 한 방향일 때와 같음). 보조 키 배율은 최종 속도에 적용됩니다 (Ctrl은 최대 속도 제한을 받지 않음).\n사용 중에는 선택한 4개 키를 가로챕니다 (게임과 다른 프로그램은 받지 못함). Alt 키나 Windows 키를 누르고 있을 때와 이 도구의 창이 전면에 있을 때는 가로채지 않습니다." },   // MK_NOTE
    { L"畫面鏡像", L"画面镜像", L"Screen mirror", L"画面ミラー", L"화면 미러" },   // M_MIR
    { L"啟用畫面鏡像", L"启用画面镜像", L"Enable screen mirror", L"画面ミラーを有効にする", L"화면 미러 사용" },   // MIR_MASTER
    { L"畫面鏡像設定...", L"画面镜像设置...", L"Screen mirror settings...", L"画面ミラーの設定...", L"화면 미러 설정..." },   // MIR_SETTINGS
    { L"鏡像組別", L"镜像组别", L"Mirror groups", L"ミラーグループ", L"미러 그룹" },   // MIR_G_GROUP
    { L"鏡像來源 (遊戲視窗客戶區，不含標題列與邊框；左上角為原點)", L"镜像来源 (游戏窗口客户区，不含标题栏和边框；左上角为原点)", L"Mirror source (game window client area, without title bar and border; origin = top-left)", L"ミラー取得元 (ゲームウィンドウのクライアント領域。タイトルバーと枠を除く。左上が原点)", L"미러 원본 (게임 창 클라이언트 영역, 제목 표시줄과 테두리 제외. 왼쪽 위가 원점)" },   // MIR_G_SRC
    { L"鏡像目標", L"镜像目标", L"Mirror destination", L"ミラー表示先", L"미러 표시 위치" },   // MIR_G_DST
    { L"寬", L"宽", L"W", L"幅", L"너비" },   // MIR_W
    { L"高", L"高", L"H", L"高さ", L"높이" },   // MIR_H
    { L"視窗縮放時", L"窗口缩放时", L"When resized", L"サイズ変更時", L"창 크기 변경 시" },   // MIR_SCALE_MODE
    { L"固定像素", L"固定像素", L"Fixed pixels", L"固定ピクセル", L"고정 픽셀" },   // MIR_SM_FIXED
    { L"依比例", L"按比例", L"Proportional", L"比率に合わせる", L"비율에 맞춤" },   // MIR_SM_PROP
    { L"在畫面上編輯...", L"在画面上编辑...", L"Edit on screen...", L"画面上で編集...", L"화면에서 편집..." },   // MIR_EDIT
    { L"滑鼠穿透", L"鼠标穿透", L"Click-through", L"クリック透過", L"클릭 통과" },   // MIR_THROUGH
    { L"深色邊框", L"深色边框", L"Dark border", L"濃い枠線", L"어두운 테두리" },   // MIR_BORDER
    { L"僅畫面有變化時才更新 (省資源)", L"仅画面有变化时才刷新 (省资源)", L"Update only when the picture changes (saves resources)", L"画面が変化したときのみ更新 (省リソース)", L"화면이 바뀔 때만 업데이트 (리소스 절약)" },   // MIR_ONLYCHG
    { L"目標實際大小：%d x %d 像素", L"目标实际大小：%d x %d 像素", L"Actual destination size: %d x %d px", L"表示先の実際のサイズ: %d x %d ピクセル", L"실제 표시 크기: %d x %d 픽셀" },   // MIR_INFO_FMT
    { L"比例基準 (編輯時的遊戲客戶區大小)：%d x %d", L"比例基准 (编辑时的游戏客户区大小)：%d x %d", L"Proportional baseline (game client size when edited): %d x %d", L"比率の基準 (編集時のゲームのクライアント領域): %d x %d", L"비율 기준 (편집 시 게임 클라이언트 크기): %d x %d" },   // MIR_REF_FMT
    { L"比例基準尚未記錄：請在遊戲執行時用「在畫面上編輯」儲存一次座標。", L"比例基准尚未记录：请在游戏运行时用“在画面上编辑”保存一次坐标。", L"No proportional baseline yet: run the game and save the coordinates once with \"Edit on screen\".", L"比率の基準が未記録です。ゲーム実行中に「画面上で編集」で座標を一度保存してください。", L"비율 기준이 아직 없습니다. 게임 실행 중에 '화면에서 편집'으로 좌표를 한 번 저장해 주세요." },   // MIR_REF_NONE
    { L"遊戲目前是「全螢幕模式」(獨佔全螢幕)，無法擷取畫面 (會是黑畫面)。請改用「無邊框全視窗模式」或「視窗模式」。", L"游戏当前是“全屏模式”(独占全屏)，无法截取画面 (会是黑屏)。请改用“无边框全窗口模式”或“窗口模式”。", L"The game is in exclusive fullscreen mode, so its picture cannot be captured (black screen). Switch to borderless fullscreen or windowed mode.", L"ゲームは排他的フルスクリーンのため画面を取得できません (黒い画面になります)。ボーダーレス全画面またはウィンドウモードに切り替えてください。", L"게임이 전체 화면(독점) 모드라서 화면을 캡처할 수 없습니다 (검은 화면). 테두리 없는 전체 창 모드 또는 창 모드로 바꿔 주세요." },   // MIR_EXCL_STATUS
    { L"畫面鏡像：遊戲是全螢幕模式，無法擷取", L"画面镜像：游戏是全屏模式，无法截取", L"Screen mirror: the game is in exclusive fullscreen and cannot be captured", L"画面ミラー: ゲームが排他的フルスクリーンのため取得できません", L"화면 미러: 게임이 전체 화면(독점) 모드라 캡처할 수 없습니다" },   // MIR_EXCL_TOAST
    { L"• 變更會即時預覽 (切回遊戲即可看到)，按「套用」或「確定」才儲存。\n• 僅在遊戲視窗於前景時鏡像；遊戲不在前景 (含最小化、關閉) 時暫停並隱藏目標。\n• 最近鄰 / 平滑會拍到蓋在來源上的其他視窗，DWM 只取遊戲畫面。\n• 「在畫面上編輯」：綠框 = 來源、藍框 = 目標位置，拖曳後按「儲存座標」。", L"• 更改会即时预览 (切回游戏即可看到)，按“应用”或“确定”后才保存。\n• 仅在游戏窗口位于前台时镜像；游戏不在前台 (含最小化、关闭) 时暂停并隐藏目标。\n• 最近邻 / 平滑会拍到盖在来源上的其他窗口，DWM 只取游戏画面。\n• “在画面上编辑”：绿框 = 来源、蓝框 = 目标位置，拖动后按“保存坐标”。", L"• Changes are previewed live (switch back to the game to see them) and saved only when you click Apply or OK.\n• Mirroring runs only while the game window is in the foreground; otherwise it pauses and the destination is hidden (also when minimized or closed).\n• Nearest / Smooth also capture windows covering the source; DWM shows the game only.\n• \"Edit on screen\": green box = source, blue box = destination; drag them, then click \"Save position\".", L"• 変更はすぐにプレビューされ (ゲームに戻ると確認できます)、「適用」か「OK」で保存されます。\n• ゲームウィンドウが前面のときのみミラーします。前面でない場合 (最小化・終了を含む) は一時停止して表示先を隠します。\n• 最近傍 / スムーズはソースを覆う他のウィンドウも写ります。DWM はゲーム画面のみです。\n• 「画面上で編集」: 緑枠 = 取得元、青枠 = 表示先。ドラッグして「座標を保存」を押します。", L"• 변경 사항은 바로 미리 보기되며 (게임으로 돌아가면 볼 수 있음) '적용'이나 '확인'을 눌러야 저장됩니다.\n• 게임 창이 전면일 때만 미러합니다. 전면이 아니면 (최소화·종료 포함) 일시 정지하고 표시 창을 숨깁니다.\n• 최근접 / 부드럽게는 원본을 가린 다른 창도 함께 캡처하며, DWM은 게임 화면만 표시합니다.\n• '화면에서 편집': 초록 상자 = 원본, 파란 상자 = 표시 위치. 드래그한 뒤 '좌표 저장'을 누르세요." },   // MIR_NOTE
    { L"正在設定：%s", L"正在设置：%s", L"Editing: %s", L"設定中: %s", L"설정 중: %s" },   // MIR_EDIT_TITLE
    { L"綠框：拖曳覆蓋要鏡像的區塊 (拖邊緣可縮放)\n藍框：拖曳到要顯示鏡像的位置 (大小 = 來源 x 放大比例)\n點選框後框會變成黃色，可用方向鍵微調位置 (按住 Shift = 一次 10 像素)\n按 Esc 取消編輯 (可拖曳此橫幅移開)", L"绿框：拖动覆盖要镜像的区块 (拖边缘可缩放)\n蓝框：拖动到要显示镜像的位置 (大小 = 来源 x 放大比例)\n点选框后框会变成黄色，可用方向键微调位置 (按住 Shift = 一次 10 像素)\n按 Esc 取消编辑 (可拖动此横幅移开)", L"Green: drag over the area to mirror (drag the edges to resize)\nBlue: drag to where the mirror should appear (size = source x zoom)\nClick a box to select it (it turns yellow), then nudge it with the arrow keys (hold Shift = 10 px)\nPress Esc to cancel (drag this banner to move it)", L"緑枠: ミラーする領域に重ねる (端をドラッグでサイズ変更)\n青枠: ミラーを表示する位置へドラッグ (大きさ = 取得元 x 倍率)\n枠をクリックすると黄色になり、矢印キーで位置を微調整できます (Shift 押しながら = 10 ピクセル)\nEsc キーで取り消し (このバナーもドラッグで移動できます)", L"초록 상자: 미러할 영역 위로 드래그 (가장자리로 크기 조절)\n파란 상자: 미러를 표시할 위치로 드래그 (크기 = 원본 x 배율)\n상자를 클릭하면 노란색으로 바뀌며, 방향키로 위치를 미세 조정할 수 있습니다 (Shift 누르면 10픽셀)\nEsc 키로 취소 (이 배너도 드래그로 이동 가능)" },   // MIR_EDIT_HINT
    { L"儲存座標", L"保存坐标", L"Save position", L"座標を保存", L"좌표 저장" },   // MIR_EDIT_SAVE
    { L"鏡像來源 (遊戲視窗:", L"镜像来源 (游戏窗口:", L"Source (game window:", L"取得元 (ゲームウィンドウ:", L"원본 (게임 창:" },   // MIR_FRAME_SRC
    { L"鏡像目標 (螢幕座標:", L"镜像目标 (屏幕坐标:", L"Mirror target (screen:", L"ミラー表示先 (画面座標:", L"미러 대상 (화면 좌표:" },   // MIR_FRAME_DST
    { L"預覽", L"预览", L"Preview", L"プレビュー", L"미리보기" },   // MIR_EDIT_PREVIEW
    { L"滑鼠鍵 (輸入方式)", L"鼠标键 (输入方式)", L"Mouse keys (input)", L"マウスキー (入力方式)", L"마우스 키 (입력 방식)" },   // M_MKX
    { L"輸入方式", L"输入方式", L"Input handling", L"入力方式", L"입력 방식" },   // MKX_G_INPUT
    { L"攔截原本的輸入 (取消勾選 = 旁聽模式：用 Raw Input 接收按鍵，按鍵仍會送給遊戲與其他程式)", L"拦截原本的输入 (取消勾选 = 旁听模式：用 Raw Input 接收按键，按键仍会发送给游戏和其他程序)", L"Block the original key input (unchecked = listen-only mode via Raw Input: keys still reach the game and other programs)", L"元のキー入力をブロックする (チェックなし = 傍受モード: Raw Input で受け取り、キーはゲームなどにも届きます)", L"원래 키 입력 차단 (체크 해제 = 청취 모드: Raw Input으로 받으며 키가 게임과 다른 프로그램에도 전달됨)" },   // MKX_INTERCEPT
    { L"接受遠端控制 / 其他程式模擬的按鍵", L"接受远程控制 / 其他程序模拟的按键", L"Accept keys simulated by remote control / other programs", L"リモート操作 / 他のプログラムが送るキーを受け付ける", L"원격 제어 / 다른 프로그램이 보낸 키 허용" },   // MKX_SIM
    { L"模擬的方向鍵不檢查「擴充」旗標 (部分遠端軟體送出的方向鍵沒有這個旗標)", L"模拟的方向键不检查“扩展”标志 (部分远程软件发送的方向键没有这个标志)", L"Do not require the \"extended\" flag for simulated arrow keys (some remote tools send arrow keys without it)", L"シミュレートされた方向キーは「拡張」フラグを確認しない (一部のリモートツールはこのフラグなしで送ります)", L"시뮬레이션된 방향키는 '확장' 플래그를 확인하지 않음 (일부 원격 도구는 이 플래그 없이 보냄)" },   // MKX_LOOSE
    { L"游標移動方式", L"光标移动方式", L"Cursor movement", L"カーソルの移動方法", L"커서 이동 방식" },   // MKX_MOVE
    { L"直接設定游標位置 (預設)", L"直接设置光标位置 (默认)", L"Set cursor position directly (default)", L"カーソル位置を直接設定 (既定)", L"커서 위치 직접 설정 (기본)" },   // MKX_MOVE_0
    { L"模擬滑鼠輸入 (SendInput)", L"模拟鼠标输入 (SendInput)", L"Simulate mouse input (SendInput)", L"マウス入力をシミュレート (SendInput)", L"마우스 입력 시뮬레이션 (SendInput)" },   // MKX_MOVE_1
    { L"診斷", L"诊断", L"Diagnostics", L"診断", L"진단" },   // MKX_G_DIAG
    { L"記錄按鍵事件 (顯示在「關於」頁的記錄，診斷用)", L"记录按键事件 (显示在“关于”页的记录，诊断用)", L"Log key events (shown in the About page log, for diagnosis)", L"キーイベントを記録 (「バージョン情報」ページの記録に表示。診断用)", L"키 이벤트 기록 (정보 페이지의 기록에 표시, 진단용)" },   // MKX_DEBUG
    { L"• 攔截 (預設)：用全域鍵盤勾點接管所選按鍵，遊戲與其他程式收不到這些按鍵。取消勾選則改用旁聽模式：滑鼠鍵照常運作，但按鍵仍會送給遊戲 (例如用 WASD 時角色也會跟著移動)。\n• 用遠端控制 (Parsec、Chrome 遠端桌面、AnyDesk 等) 操作時，按鍵通常是遠端軟體「模擬」的，請勾選「接受遠端控制 / 其他程式模擬的按鍵」。部分軟體送出的方向鍵沒有「擴充」旗標，這時請一併勾選第三項。\n• 遠端時游標沒有移動的話，可以改試「模擬滑鼠輸入 (SendInput)」。\n• 診斷：勾選後操作一次方向鍵 / WASD，再到「關於」頁查看記錄 (按鍵碼、是否為模擬按鍵、是否被處理)，記錄不會寫入檔案。", L"• 拦截 (默认)：用全局键盘钩子接管所选按键，游戏和其他程序收不到这些按键。取消勾选则改用旁听模式：鼠标键照常运作，但按键仍会发送给游戏 (例如用 WASD 时角色也会跟着移动)。\n• 用远程控制 (Parsec、Chrome 远程桌面、AnyDesk 等) 操作时，按键通常是远程软件“模拟”的，请勾选“接受远程控制 / 其他程序模拟的按键”。部分软件发送的方向键没有“扩展”标志，这时请一并勾选第三项。\n• 远程时光标没有移动的话，可以改试“模拟鼠标输入 (SendInput)”。\n• 诊断：勾选后操作一次方向键 / WASD，再到“关于”页查看记录 (按键码、是否为模拟按键、是否被处理)，记录不会写入文件。", L"• Blocking (default): a global keyboard hook takes over the chosen keys, so the game and other programs do not receive them. Unchecked = listen-only mode: mouse keys still work, but the keys also reach the game (for example your character moves too when you use WASD).\n• When controlled remotely (Parsec, Chrome Remote Desktop, AnyDesk, ...), the keys are usually \"simulated\" by the remote software, so check \"Accept keys simulated by remote control / other programs\". Some tools send arrow keys without the \"extended\" flag; in that case also check the third option.\n• If the cursor does not move while remote, try \"Simulate mouse input (SendInput)\".\n• Diagnostics: after checking it, press an arrow key / WASD once and read the log in the About page (key code, whether simulated, whether handled). The log is not written to a file.", L"• ブロック (既定): グローバルキーボードフックで選んだキーを取り込み、ゲームなどには届きません。チェックを外すと傍受モード: マウスキーは動作しますが、キーはゲームにも届きます (例: WASD を使うとキャラクターも動きます)。\n• リモート操作 (Parsec、Chrome リモートデスクトップ、AnyDesk など) では、キーはリモートソフトが「シミュレート」して送ることが多いため、「リモート操作 / 他のプログラムが送るキーを受け付ける」をオンにしてください。一部のソフトは「拡張」フラグなしで方向キーを送るので、その場合は 3 つ目もオンにします。\n• リモート中にカーソルが動かない場合は「マウス入力をシミュレート (SendInput)」を試してください。\n• 診断: オンにして方向キー / WASD を一度押し、「バージョン情報」ページの記録 (キーコード、シミュレートかどうか、処理されたか) を確認します。記録はファイルに保存されません。", L"• 차단 (기본): 전역 키보드 후크로 선택한 키를 가로채므로 게임과 다른 프로그램은 이 키를 받지 못합니다. 체크 해제 = 청취 모드: 마우스 키는 동작하지만 키가 게임에도 전달됩니다 (예: WASD를 쓰면 캐릭터도 함께 움직임).\n• 원격 제어 (Parsec, Chrome 원격 데스크톱, AnyDesk 등)로 조작할 때는 키를 원격 소프트웨어가 '시뮬레이션'해서 보내는 경우가 많으므로 '원격 제어 / 다른 프로그램이 보낸 키 허용'을 체크하세요. 일부 소프트웨어는 '확장' 플래그 없이 방향키를 보내므로 그때는 세 번째 항목도 체크하세요.\n• 원격에서 커서가 움직이지 않으면 '마우스 입력 시뮬레이션 (SendInput)'을 시도해 보세요.\n• 진단: 체크한 뒤 방향키 / WASD를 한 번 누르고 정보 페이지의 기록 (키 코드, 시뮬레이션 여부, 처리 여부)을 확인하세요. 기록은 파일에 저장되지 않습니다." },   // MKX_NOTE
    { L"啟用 / 關閉圖片置頂", L"启用 / 关闭图片置顶", L"Enable / disable pinned images", L"画像の最前面表示の有効 / 無効を切り替え", L"이미지 항상 위에 켜기 / 끄기" },   // DBL_IMG
    { L"啟用 / 關閉計時工具", L"启用 / 关闭计时工具", L"Enable / disable timer tools", L"タイマーツールの有効 / 無効を切り替え", L"타이머 도구 켜기 / 끄기" },   // DBL_TMR
    { L"啟用 / 關閉放大鏡", L"启用 / 关闭放大镜", L"Enable / disable magnifier", L"拡大鏡の有効 / 無効を切り替え", L"돋보기 켜기 / 끄기" },   // DBL_MAG
    { L"啟用 / 關閉滑鼠鍵", L"启用 / 关闭鼠标键", L"Enable / disable mouse keys", L"マウスキーの有効 / 無効を切り替え", L"마우스 키 켜기 / 끄기" },   // DBL_MK
    { L"啟用 / 關閉畫面鏡像", L"启用 / 关闭画面镜像", L"Enable / disable screen mirror", L"画面ミラーの有効 / 無効を切り替え", L"화면 미러 켜기 / 끄기" },   // DBL_MIR
    { L"輸入方式進階設定...", L"输入方式高级设置...", L"Advanced input options...", L"入力方式の詳細設定...", L"입력 방식 고급 설정..." },   // MK_ADV
    { L"« 返回滑鼠鍵", L"« 返回鼠标键", L"« Back to mouse keys", L"« マウスキーに戻る", L"« 마우스 키로 돌아가기" },   // MKX_BACK
    { L"按滑鼠中鍵進入取色模式 (點擊 RGB / HEX 複製)", L"按鼠标中键进入取色模式 (点击 RGB / HEX 复制)", L"Middle click enters color pick mode (click RGB / HEX to copy)", L"マウスの中ボタンでスポイトモードに入る (RGB / HEX をクリックでコピー)", L"마우스 가운데 버튼으로 색상 추출 모드 진입 (RGB / HEX 클릭 시 복사)" },   // MAG_PICK
    { L"取色模式", L"取色模式", L"Color pick mode", L"スポイトモード", L"색상 추출 모드" },   // MAG_PICK_TITLE
    { L"染色小幫手", L"染色小帮手", L"Dye helper", L"染色ヘルパー", L"염색 도우미" },   // M_DYE
    { L"開啟 / 關閉染色小幫手", L"打开 / 关闭染色小帮手", L"Open / close dye helper", L"染色ヘルパーを開く / 閉じる", L"염색 도우미 열기 / 닫기" },   // DBL_DYE
    { L"染色小幫手", L"染色小帮手", L"Dye helper", L"染色ヘルパー", L"염색 도우미" },   // DYE_TITLE
    { L"目標顏色", L"目标颜色", L"Target color", L"目標の色", L"목표 색상" },   // DYE_TARGET
    { L"染劑類型", L"染剂类型", L"Dye type", L"染料タイプ", L"염색 유형" },   // DYE_TYPELBL
    { L"顏色色碼", L"颜色色码", L"Color code", L"カラーコード", L"색상 코드" },   // DYE_COLORCODE
    { L"隨機", L"随机", L"Random", L"ランダム", L"무작위" },   // DYE_PICK
    { L"五色選色", L"五色选色", L"5 colors", L"5色選択", L"5색 선택" },   // DYE_TYPE5
    { L"單一選色", L"单一选色", L"Single", L"単色選択", L"단일 색상" },   // DYE_TYPE1
    { L"一般模式", L"一般模式", L"Normal mode", L"通常モード", L"일반 모드" },   // DYE_MODE0
    { L"近似模式", L"近似模式", L"Similar mode", L"近似モード", L"유사 모드" },   // DYE_MODE1
    { L"自動挑選", L"自动挑选", L"Auto pick", L"自動選択", L"자동 선택" },   // DYE_MODE2
    { L"選擇模式", L"选择模式", L"Select mode", L"モード選択", L"모드 선택" },   // DYE_SELMODE
    { L"常用顏色 (右鍵 = 存入目標顏色)", L"常用颜色 (右键 = 存入目标颜色)", L"Favorite colors (right click = save target)", L"よく使う色 (右クリック = 目標色を保存)", L"즐겨찾는 색 (우클릭 = 목표 색 저장)" },   // DYE_FAVTITLE
    { L"歷史色彩記錄 (右鍵 = 刪除顏色)", L"历史颜色记录 (右键 = 删除颜色)", L"Color history (right click = delete)", L"色の履歴 (右クリック = 削除)", L"색상 기록 (우클릭 = 삭제)" },   // DYE_HISTTITLE
    { L"無", L"无", L"None", L"なし", L"없음" },   // DYE_NONE
    { L"刪除所有歷史記錄", L"删除所有历史记录", L"Delete all history", L"履歴をすべて削除", L"모든 기록 삭제" },   // DYE_TRASHTIP
    { L"左鍵：選擇目標顏色\n右鍵：把目標顏色加入歷史色彩\n輸入框：可輸入自訂色碼\n隨機按鈕：可產生隨機的目標顏色", L"左键：选择目标颜色\n右键：把目标颜色加入历史颜色记录\n输入框：可输入自定义色码\n随机按钮：可产生随机的目标颜色", L"Left click: pick the target color\nRight click: add the target color to the history\nInput box: type a custom color code\nRandom button: generates a random target color", L"左クリック：目標色を選択\n右クリック：目標色を履歴に追加\n入力欄：カラーコードを直接入力できます\nランダムボタン：ランダムな目標色を作ります", L"좌클릭: 목표 색상 선택\n우클릭: 목표 색상을 기록에 추가\n입력란: 색상 코드를 직접 입력할 수 있습니다\n무작위 버튼: 무작위 목표 색상을 만듭니다" },   // DYE_TIP_SWATCH
    { L"一般模式：找出取樣點的顏色和目標顏色「完全相同」的游標位置，符合的取樣點越多越優先。\n適合目標顏色剛好存在於色盤上的情況。", L"一般模式：找出取样点的颜色和目标颜色“完全相同”的光标位置，符合的取样点越多越优先。\n适合目标颜色正好存在于色盘上的情况。", L"Normal mode: finds cursor positions where the sampled colors are exactly the target color; more matching samples come first.\nUse it when the target color exists on the wheel.", L"通常モード：サンプル点の色が目標色と「完全に一致」するカーソル位置を探します。一致するサンプル点が多いほど優先されます。\n目標色がホイール上にある場合に向いています。", L"일반 모드: 샘플링 지점의 색이 목표 색상과 '완전히 같은' 커서 위치를 찾으며, 일치하는 지점이 많을수록 우선합니다.\n목표 색상이 색상 휠에 있을 때 적합합니다." },   // DYE_TIP_MODE0
    { L"近似模式：找出取樣點的顏色「最接近」目標顏色的游標位置，可選擇排序方式與色差公式。\n適合色盤上沒有完全相同的顏色時。", L"近似模式：找出取样点的颜色“最接近”目标颜色的光标位置，可选择排序方式与色差公式。\n适合色盘上没有完全相同的颜色时。", L"Similar mode: finds cursor positions where the sampled colors are closest to the target color. You can choose the sorting method and the color-difference formula.\nUse it when no exact match exists.", L"近似モード：サンプル点の色が目標色に「最も近い」カーソル位置を探します。並べ替え方法と色差の計算式を選べます。\n完全に一致する色がない場合に向いています。", L"유사 모드: 샘플링 지점의 색이 목표 색상과 '가장 가까운' 커서 위치를 찾습니다. 정렬 방식과 색차 공식을 선택할 수 있습니다.\n완전히 같은 색이 없을 때 적합합니다." },   // DYE_TIP_MODE1
    { L"自動挑選：自動重複「換一張新色盤並搜尋」，直到有足夠多的取樣點與目標顏色完全相同 (或按停止)，找到後可自動選取顏色。\n只有五色選色可用。", L"自动挑选：自动重复“换一张新色盘并搜索”，直到有足够多的取样点与目标颜色完全相同 (或按停止)，找到后可自动选取颜色。\n只有五色选色可用。", L"Auto pick: repeatedly gets a new color wheel and searches until enough samples exactly match the target color (or you press Stop), then can click automatically.\nAvailable for 5-color dye only.", L"自動選択：「新しいホイールに切り替えて検索」を、十分な数のサンプル点が目標色と完全に一致するまで (または停止するまで) 自動で繰り返し、見つかったら自動で選択できます。\n5色選択のみ使用できます。", L"자동 선택: '새 색상 휠로 교체 후 검색'을 충분한 수의 샘플링 지점이 목표 색상과 완전히 같아질 때까지 (또는 중지할 때까지) 자동으로 반복하며, 찾으면 자동으로 선택할 수 있습니다.\n5색 선택에서만 사용할 수 있습니다." },   // DYE_TIP_MODE2
    { L"歐式距離：速度最快，但 RGB 三個通道一視同仁，跟人眼感受常有落差，可能距離小卻看起來差很多。", L"欧氏距离：速度最快，但 RGB 三个通道一视同仁，与人眼感受常有落差，可能距离小却看起来差很多。", L"Euclidean: the fastest, but treats R, G and B equally, so it often disagrees with human perception: a small distance can still look very different.", L"ユークリッド距離：最も高速ですが、RGB の3チャンネルを同等に扱うため人間の感覚とずれることが多く、距離が小さくても見た目が大きく違う場合があります。", L"유클리드 거리: 가장 빠르지만 RGB 세 채널을 똑같이 취급해 사람의 눈과 차이가 나는 경우가 많고, 거리가 작아도 많이 달라 보일 수 있습니다." },   // DYE_TIP_ALGO0
    { L"Redmean：速度幾乎和歐式距離一樣，經過加權後較貼近人眼，是速度與準確度的最佳折衷。\n距離值換算：Redmean 門檻 = 接近距離 × √3", L"Redmean：速度几乎和欧氏距离一样，经过加权后更贴近人眼，是速度与准确度的最佳折衷。\n距离值换算：Redmean 门槛 = 接近距离 × √3", L"Redmean: almost as fast as Euclidean, and its weighting is closer to human vision, the best compromise between speed and accuracy.\nDistance conversion: Redmean threshold = Distance x √3", L"Redmean：ユークリッド距離とほぼ同じ速さで、重み付けにより人間の目に近く、速度と精度の最適な折衷案です。\n距離の換算：Redmean のしきい値 = 距離 × √3", L"Redmean: 유클리드 거리와 거의 같은 속도이면서 가중치 덕분에 사람의 눈에 더 가까워 속도와 정확도의 최선의 절충안입니다.\n거리 환산: Redmean 기준값 = 거리 × √3" },   // DYE_TIP_ALGO1
    { L"Lab ΔE (CIEDE2000)：耗時較長，但最貼近人眼感受，準確度最高。\n距離值換算：Lab ΔE 門檻 = 接近距離 ÷ 4.5", L"Lab ΔE (CIEDE2000)：耗时较长，但最贴近人眼感受，准确度最高。\n距离值换算：Lab ΔE 门槛 = 接近距离 ÷ 4.5", L"Lab ΔE (CIEDE2000): slower, but closest to human perception and the most accurate.\nDistance conversion: Lab ΔE threshold = Distance / 4.5", L"Lab ΔE (CIEDE2000)：時間はかかりますが、人間の感覚に最も近く精度が最も高い方式です。\n距離の換算：Lab ΔE のしきい値 = 距離 ÷ 4.5", L"Lab ΔE (CIEDE2000): 시간이 더 걸리지만 사람의 눈에 가장 가깝고 정확도가 가장 높습니다.\n거리 환산: Lab ΔE 기준값 = 거리 ÷ 4.5" },   // DYE_TIP_ALGO2
    { L"最近似結果：不設距離門檻，直接依取樣點與目標顏色的距離由近到遠排序 (每個位置看取樣點中最接近的那一個)。\n「接近距離」與「最少符合」不會用到。", L"最近似结果：不设距离门槛，直接依取样点与目标颜色的距离由近到远排序 (每个位置看取样点中最接近的那一个)。\n“接近距离”与“最少符合”不会用到。", L"Closest result: no distance threshold; positions are sorted by how close their nearest sampling point is to the target color.\nDistance and Min match are not used.", L"最も近い結果：距離のしきい値を使わず、各位置で最も目標色に近いサンプル点の距離が小さい順に並べます。\n「距離」と「最少一致」は使いません。", L"가장 가까운 결과: 거리 기준 없이, 각 위치에서 목표 색상에 가장 가까운 샘플링 지점의 거리가 작은 순으로 정렬합니다.\n'거리'와 '최소 일치'는 사용하지 않습니다." },   // DYE_TIP_NEAR0
    { L"最多接近色：依「距離在固定值 (歐式 20) 以內的取樣點數量」由多到少排序，數量相同再比最接近的距離。\n「接近距離」與「最少符合」不會用到。", L"最多接近色：依“距离在固定值 (欧氏 20) 以内的取样点数量”由多到少排序，数量相同再比最接近的距离。\n“接近距离”与“最少符合”不会用到。", L"Most close colors: sorted by how many sampling points are within a fixed distance (Euclidean 20), then by the nearest distance.\nDistance and Min match are not used.", L"近い色が最多：距離が固定値 (ユークリッド 20) 以内のサンプル点の数が多い順に並べ、同数なら最も近い距離で比べます。\n「距離」と「最少一致」は使いません。", L"가까운 색 최다: 거리가 고정값 (유클리드 20) 이내인 샘플링 지점이 많은 순으로 정렬하고, 같으면 가장 가까운 거리로 비교합니다.\n'거리'와 '최소 일치'는 사용하지 않습니다." },   // DYE_TIP_NEAR1
    { L"自訂接近色：同「最多接近色」，但距離門檻使用你輸入的「接近距離」，而且至少要有「最少符合」指定數量的取樣點在距離內才會列入。", L"自定义接近色：同“最多接近色”，但距离门槛使用你输入的“接近距离”，而且至少要有“最少符合”指定数量的取样点在距离内才会列入。", L"Custom distance: like Most close colors, but uses the Distance you enter, and only positions with at least Min match sampling points within it are listed.", L"カスタム距離：「近い色が最多」と同じですが、入力した「距離」をしきい値にし、「最少一致」で指定した数以上のサンプル点が距離内にある位置だけを表示します。", L"사용자 지정 거리: '가까운 색 최다'와 같지만 입력한 '거리'를 기준으로 하며, '최소 일치'로 지정한 수 이상의 샘플링 지점이 거리 안에 있는 위치만 표시합니다." },   // DYE_TIP_NEAR2
    { L"目前挑選顏色", L"当前挑选颜色", L"Currently picked colors", L"現在選択中の色", L"현재 선택 색상" },   // DYE_CURTITLE
    { L"狀態", L"状态", L"Status", L"状態", L"상태" },   // DYE_STATUSBOX
    { L"近似模式設定", L"近似模式设置", L"Similar mode settings", L"近似モードの設定", L"유사 모드 설정" },   // DYE_NEARSET
    { L"一般模式設定", L"一般模式设置", L"Normal mode settings", L"通常モードの設定", L"일반 모드 설정" },   // DYE_NORMALSET
    { L"最近似結果", L"最近似结果", L"Closest result", L"最も近い結果", L"가장 가까운 결과" },   // DYE_NEAR0
    { L"最多接近色", L"最多接近色", L"Most close colors", L"近い色が最多", L"가까운 색 최다" },   // DYE_NEAR1
    { L"自訂接近色", L"自定义接近色", L"Custom distance", L"カスタム距離", L"사용자 지정 거리" },   // DYE_NEAR2
    { L"歐式距離", L"欧氏距离", L"Euclidean", L"ユークリッド", L"유클리드" },   // DYE_ALGO0
    { L"Redmean", L"Redmean", L"Redmean", L"Redmean", L"Redmean" },   // DYE_ALGO1
    { L"Lab ΔE", L"Lab ΔE", L"Lab ΔE", L"Lab ΔE", L"Lab ΔE" },   // DYE_ALGO2
    { L"接近距離", L"接近距离", L"Distance", L"距離", L"거리" },   // DYE_NEARDIST
    { L"自動挑選設定", L"自动挑选设置", L"Auto pick settings", L"自動選択の設定", L"자동 선택 설정" },   // DYE_AUTOSET
    { L"符合之後選取顏色", L"符合之后选取颜色", L"Click when matched", L"一致したら色を選択", L"일치하면 색상 선택" },   // DYE_AUTOCLICK
    { L"部位選擇", L"部位选择", L"Part", L"部位", L"부위" },   // DYE_PARTSEL
    { L"最少符合", L"最少符合", L"Min match", L"最少一致", L"최소 일치" },   // DYE_NEED
    { L"%d個", L"%d个", L"%d", L"%d個", L"%d개" },   // DYE_NEEDFMT
    { L"重試次數", L"重试次数", L"Retries", L"再試行", L"재시도" },   // DYE_TRYSEL
    { L"∞", L"∞", L"∞", L"∞", L"∞" },   // DYE_UNLIM
    { L"開始", L"开始", L"Start", L"開始", L"시작" },   // DYE_START
    { L"上一個", L"上一个", L"Previous", L"前へ", L"이전" },   // DYE_PREV
    { L"下一個", L"下一个", L"Next", L"次へ", L"다음" },   // DYE_NEXT
    { L"停止", L"停止", L"Stop", L"停止", L"중지" },   // DYE_STOP
    { L"按鍵設定", L"按键设置", L"Hotkeys", L"キー設定", L"단축키" },   // DYE_G_KEYS
    { L"• 按鍵僅在遊戲或小幫手視窗位於前景時生效，四個按鍵不可重複。\n• 勾選「攔截快捷鍵」後，這些按鍵不會再傳給遊戲；預設不勾選，遊戲仍會收到按鍵，請避開遊戲中已使用的快捷鍵。\n• 游標移動：遊戲通常需要 SendInput，只有遊戲沒反應時才改用 SetCursorPos。\n• 座標是按鈕中心，相對色盤內部左上角；只有「自動挑選」換色盤時會用到。遊戲改版後按鈕位置有變才需要調整，預設值：-95 / -38 / 140 / 40 與 126 / 478。", L"• 按键仅在游戏或小助手窗口位于前台时生效，四个按键不可重复。\n• 勾选“拦截快捷键”后，这些按键不会再传给游戏；默认不勾选，游戏仍会收到按键，请避开游戏中已使用的快捷键。\n• 光标移动：游戏通常需要 SendInput，只有游戏没反应时才改用 SetCursorPos。\n• 坐标是按钮中心，相对色盘内部左上角；只有“自动挑选”换色盘时会用到。游戏改版后按钮位置有变才需要调整，默认值：-95 / -38 / 140 / 40 与 126 / 478。", L"• Hotkeys work only while the game or the helper window is in front. The four keys must be different.\n• With \"Block hotkeys\" checked, these keys are no longer passed to the game. It is off by default: the game still receives the keys, so avoid keys it already uses.\n• Cursor movement: the game usually needs SendInput. Use SetCursorPos only if the game does not react.\n• Coordinates are button centers relative to the top-left of the palette interior. They are only used when \"Auto pick\" changes the palette. Adjust them only if a game update moves the buttons. Defaults: -95 / -38 / 140 / 40 and 126 / 478.", L"• キーはゲームかヘルパーのウィンドウが前面の時だけ有効です。4 つのキーは重複できません。\n• 「ショートカットキーを遮断」を有効にすると、これらのキーはゲームに渡されません。既定はオフで、ゲームにもキーが届くため、ゲームで使用中のキーは避けてください。\n• カーソル移動：ゲームには通常 SendInput が必要です。ゲームが反応しない時だけ SetCursorPos に変えてください。\n• 座標はボタン中心で、パレット内側の左上が基準です。「自動選択」でパレットを換える時だけ使います。ゲームの更新でボタン位置が変わった時だけ調整してください。既定値：-95 / -38 / 140 / 40 と 126 / 478。", L"• 단축키는 게임 또는 도우미 창이 앞에 있을 때만 작동하며, 네 개의 키는 서로 달라야 합니다.\n• \"단축키 차단\"을 켜면 이 키들이 게임에 전달되지 않습니다. 기본값은 꺼짐이며, 게임에도 키가 전달되므로 게임에서 사용 중인 키는 피하세요.\n• 커서 이동: 게임은 보통 SendInput이 필요합니다. 게임이 반응하지 않을 때만 SetCursorPos로 바꾸세요.\n• 좌표는 버튼 중심이며 팔레트 안쪽 왼쪽 위가 기준입니다. \"자동 선택\"으로 팔레트를 바꿀 때만 사용합니다. 게임 업데이트로 버튼 위치가 바뀐 경우에만 조정하세요. 기본값: -95 / -38 / 140 / 40 및 126 / 478." },   // DYE_KEYNOTE
    { L"恢復預設按鍵", L"恢复默认按键", L"Restore default keys", L"既定のキーに戻す", L"기본 키 복원" },   // DYE_KEYRESET
    { L"染色小幫手的按鍵重複了，請讓四個按鍵各不相同。", L"染色小助手的按键重复了，请让四个按键各不相同。", L"The dye helper hotkeys are duplicated. Choose four different keys.", L"染色ヘルパーのキーが重複しています。4 つとも別のキーにしてください。", L"염색 도우미의 단축키가 중복되었습니다. 네 개를 서로 다르게 설정하세요." },   // DYE_KEYDUP
    { L"詳細設定", L"详细设置", L"Settings", L"詳細設定", L"상세 설정" },   // DYE_SETTIP
    { L"* 染色小幫手視窗已暫時隱藏，關閉設定視窗後會自動恢復", L"* 染色小助手窗口已暂时隐藏，关闭设置窗口后会自动恢复", L"* The dye helper is hidden until Settings closes.", L"* 染色ヘルパーは一時的に非表示です。設定を閉じると元に戻ります", L"* 염색 도우미는 임시로 숨겨졌으며 설정 창을 닫으면 다시 표시됩니다" },   // DYE_HIDDEN
    { L"設定視窗開啟中，染色小幫手暫時隱藏", L"设置窗口打开中，染色小助手暂时隐藏", L"Dye helper is hidden while Settings is open", L"設定ウィンドウを開いている間、染色ヘルパーは非表示です", L"설정 창이 열려 있는 동안 염색 도우미는 숨겨집니다" },   // DYE_HIDDENTIP
    { L"恢復預設座標", L"恢复默认坐标", L"Restore default coordinates", L"既定の座標に戻す", L"기본 좌표 복원" },   // DYE_GEORESET
    { L"按鈕座標", L"按钮坐标", L"Button coordinates", L"ボタン座標", L"버튼 좌표" },   // DYE_G_BTNS
    { L"正在設定：染色小幫手", L"正在设置：染色小助手", L"Editing: Dye helper", L"設定中：染色ヘルパー", L"설정 중: 염색 도우미" },   // DYEED_TITLE
    { L"綠框：色盤位置（不儲存，僅作對位用），移動時藍框會跟隨\n藍框：拖曳整框移動；拖曳框內的線只調整該座標\n點選框體或線後會變成黃色，可用方向鍵微調位置（按住 Shift = 一次 10 像素）\n按 Esc 取消編輯（可拖曳此橫幅移動）", L"绿框：色盘位置（不保存，仅作对位用），移动时蓝框会跟随\n蓝框：拖动整框移动；拖动框内的线只调整该坐标\n点选框体或线后会变成黄色，可用方向键微调位置（按住 Shift = 一次 10 像素）\n按 Esc 取消编辑（可拖动此横幅移动）", L"Green box: palette position (not saved, only for alignment). The blue boxes follow it.\nBlue box: drag the box to move it; drag a line inside to change only that coordinate.\nA clicked box or line turns yellow; nudge it with the arrow keys (Shift = 10 pixels at a time).\nPress Esc to cancel (you can drag this banner to move it).", L"緑枠：パレット位置 (保存されません。位置合わせ用)。移動すると青枠も追従します\n青枠：ドラッグで枠ごと移動、枠内の線をドラッグするとその座標だけ変更\n枠や線をクリックすると黄色になり、矢印キーで微調整できます (Shift = 10 ピクセルずつ)\nEsc で編集を取り消します (このバナーはドラッグで移動できます)", L"초록 상자: 팔레트 위치 (저장되지 않음, 위치 맞춤용). 이동하면 파란 상자가 따라갑니다\n파란 상자: 드래그하여 상자째 이동, 상자 안의 선을 드래그하면 해당 좌표만 변경\n상자나 선을 클릭하면 노란색이 되며 방향키로 미세 조정할 수 있습니다 (Shift = 한 번에 10픽셀)\nEsc로 편집을 취소합니다 (이 배너는 드래그로 이동할 수 있습니다)" },   // DYEED_HINT
    { L"尋找色盤", L"查找色盘", L"Find palette", L"パレットを探す", L"팔레트 찾기" },   // DYEED_FIND
    { L"色盤位置 (螢幕位置: %d, %d)", L"色盘位置 (屏幕位置: %d, %d)", L"Palette (screen position: %d, %d)", L"パレット位置 (画面座標: %d, %d)", L"팔레트 위치 (화면 좌표: %d, %d)" },   // DYEED_LBLPAL
    { L"部位按鈕 (相對座標: X0=%d, X1=%d, Y0=%d, DY=%d)", L"部位按钮 (相对坐标: X0=%d, X1=%d, Y0=%d, DY=%d)", L"Part buttons (relative: X0=%d, X1=%d, Y0=%d, DY=%d)", L"パーツボタン (相対座標: X0=%d, X1=%d, Y0=%d, DY=%d)", L"부위 버튼 (상대 좌표: X0=%d, X1=%d, Y0=%d, DY=%d)" },   // DYEED_LBLPART
    { L"選擇顏色按鈕 (相對座標: X=%d, Y=%d)", L"选择颜色按钮 (相对坐标: X=%d, Y=%d)", L"Select color button (relative: X=%d, Y=%d)", L"色を選択ボタン (相対座標: X=%d, Y=%d)", L"색상 선택 버튼 (상대 좌표: X=%d, Y=%d)" },   // DYEED_LBLSEL
    { L"有未儲存的變更，確定放棄？", L"有未保存的更改，确定放弃？", L"You have unsaved changes. Discard them?", L"保存されていない変更があります。破棄しますか？", L"저장하지 않은 변경 사항이 있습니다. 취소하시겠습니까?" },   // DYEED_CONFIRM
    { L"攔截快捷鍵 (不再傳給遊戲)", L"拦截快捷键 (不再传给游戏)", L"Block hotkeys (do not pass them to the game)", L"ショートカットキーを遮断 (ゲームに渡さない)", L"단축키 차단 (게임에 전달하지 않음)" },   // DYE_BLOCK
    { L"游標移動", L"光标移动", L"Cursor movement", L"カーソル移動", L"커서 이동" },   // DYE_G_MOVE
    { L"移動方式", L"移动方式", L"Method", L"移動方式", L"이동 방식" },   // DYE_MOVE
    { L"部位按鈕", L"部位按钮", L"Part buttons", L"パーツボタン", L"부위 버튼" },   // DYE_G_PART
    { L"選擇顏色按鈕", L"选择颜色按钮", L"Select color button", L"色を選択ボタン", L"색상 선택 버튼" },   // DYE_G_SEL
    { L"第一欄 X (A、B、C)", L"第一列 X (A、B、C)", L"Col. 1 X (A, B, C)", L"1 列目 X (A、B、C)", L"첫째 열 X (A, B, C)" },   // DYE_PX0
    { L"第二欄 X (D、E、F)", L"第二列 X (D、E、F)", L"Col. 2 X (D, E, F)", L"2 列目 X (D、E、F)", L"둘째 열 X (D, E, F)" },   // DYE_PX1
    { L"第一列 Y", L"第一行 Y", L"Row 1 Y", L"1 行目 Y", L"첫째 행 Y" },   // DYE_PY0
    { L"列距", L"行距", L"Row spacing", L"行間隔", L"행 간격" },   // DYE_PDY
    { L"請按下遊戲內的「選擇顏色」之後，再按下鍵盤 {start} 鍵開始使用", L"请先点击游戏内的“选择颜色”，再按键盘 {start} 键开始使用", L"Click “Select color” in the game first, then press {start} to start", L"ゲーム内の「色を選ぶ」を押してから、キーボードの {start} キーで開始します", L"게임 내 '색상 선택'을 누른 뒤 키보드 {start} 키로 시작하세요" },   // DYE_READY
    { L"處理中，請稍候... (按 {stop} 可停止)", L"处理中，请稍候... (按 {stop} 可停止)", L"Working... (press {stop} to stop)", L"処理中です... ({stop} キーで停止)", L"처리 중... ({stop} 키로 중지)" },   // DYE_BUSY
    { L"找不到遊戲視窗", L"找不到游戏窗口", L"Game window not found", L"ゲームのウィンドウが見つかりません", L"게임 창을 찾을 수 없습니다" },   // DYE_E_NOGAME
    { L"遊戲視窗已最小化", L"游戏窗口已最小化", L"The game window is minimized", L"ゲームのウィンドウが最小化されています", L"게임 창이 최소화되어 있습니다" },   // DYE_E_MIN
    { L"遊戲是全螢幕模式，無法擷取畫面 (請改用視窗或無邊框全視窗)", L"游戏是全屏模式，无法截取画面 (请改用窗口或无边框全窗口)", L"The game is in exclusive fullscreen and cannot be captured (use windowed or borderless mode)", L"ゲームが排他フルスクリーンのためキャプチャできません (ウィンドウまたはボーダーレスにしてください)", L"게임이 전체 화면 모드라 캡처할 수 없습니다 (창 모드 또는 테두리 없는 전체 창으로 바꾸세요)" },   // DYE_E_EXCL
    { L"擷取遊戲畫面失敗", L"截取游戏画面失败", L"Failed to capture the game screen", L"ゲーム画面のキャプチャに失敗しました", L"게임 화면 캡처에 실패했습니다" },   // DYE_E_CAP
    { L"找不到遊戲的色盤，請確認染色視窗有開啟，並確認色盤沒有被其他視窗擋住", L"找不到游戏的色盘，请确认染色窗口已打开，并确认色盘没有被其他窗口挡住", L"Color wheel not found: make sure the dye window is open and nothing covers the wheel", L"ゲームのカラーホイールが見つかりません。染色画面が開いているか、他のウィンドウで隠れていないか確認してください", L"게임의 색상 휠을 찾을 수 없습니다. 염색 창이 열려 있는지, 다른 창이 색상 휠을 가리지 않는지 확인하세요" },   // DYE_E_NOWHEEL
    { L"小幫手視窗擋住了遊戲的色盤，請把視窗移開", L"小帮手窗口挡住了游戏的色盘，请把窗口移开", L"The helper window covers the color wheel. Move it away", L"ヘルパーのウィンドウがカラーホイールを隠しています。移動してください", L"도우미 창이 색상 휠을 가리고 있습니다. 창을 옮기세요" },   // DYE_E_COVER
    { L"沒有偵測到取樣標記：請先按下遊戲內的「選擇顏色」，並確認色盤沒有被其他視窗擋住", L"没有检测到取样标记：请先点击游戏内的“选择颜色”，并确认色盘没有被其他窗口挡住", L"No sampling markers detected: click “Select color” in the game first and make sure nothing covers the wheel", L"サンプル点が検出されません：先にゲーム内の「色を選ぶ」を押し、ホイールが他のウィンドウで隠れていないか確認してください", L"샘플링 표시를 찾지 못했습니다: 먼저 게임 내 '색상 선택'을 누르고 색상 휠이 가려지지 않았는지 확인하세요" },   // DYE_E_NOMARK
    { L"沒有偵測到取樣標記，可能已超過選擇顏色時間，請重新開始", L"没有检测到取样标记，可能已超过选择颜色时间，请重新开始", L"No sampling markers detected; the color selection time may have expired. Please start again", L"サンプル点が検出されません。色の選択時間を過ぎた可能性があります。最初からやり直してください", L"샘플링 표시를 찾지 못했습니다. 색상 선택 시간이 지났을 수 있습니다. 다시 시작하세요" },   // DYE_E_EXPIRED
    { L"只偵測到 %d / %d 個取樣點：請確認染劑類型 (單一 / 五色) 是否正確", L"只检测到 %d / %d 个取样点：请确认染剂类型 (单一 / 五色) 是否正确", L"Only %d / %d sampling points detected: check the dye type (single / 5 colors)", L"サンプル点が %d / %d 個しか検出されません：染料タイプ (単色 / 5色) を確認してください", L"샘플링 지점이 %d / %d개만 감지되었습니다: 염색 유형 (단일 / 5색)을 확인하세요" },   // DYE_E_FEWMARK
    { L"色盤上找不到符合的位置，可改用近似模式，或按 {start} 重新取得", L"色盘上找不到符合的位置，可改用近似模式，或按 {start} 重新获取", L"No matching position on this wheel. Try similar mode, or press {start} to re-scan", L"このホイールには一致する位置がありません。近似モードを試すか、{start} で再取得してください", L"이 색상 휠에는 일치하는 위치가 없습니다. 유사 모드를 쓰거나 {start} 키로 다시 가져오세요" },   // DYE_E_NOHIT
    { L"尚無搜尋結果，請先按 {start}", L"尚无搜索结果，请先按 {start}", L"No results yet, press {start} first", L"検索結果がありません。先に {start} を押してください", L"검색 결과가 없습니다. 먼저 {start} 키를 누르세요" },   // DYE_E_NOSTATE
    { L"部位 %c 目前不可用", L"部位 %c 当前不可用", L"Part %c is not available", L"部位 %c は現在使用できません", L"부위 %c 은(는) 사용할 수 없습니다" },   // DYE_E_PART
    { L"已達重試上限 (%d 次) 仍未找到，已停止", L"已达重试上限 (%d 次) 仍未找到，已停止", L"Reached the retry limit (%d) without a match, stopped", L"再試行の上限 (%d 回) に達しても見つからず、停止しました", L"재시도 한도(%d회)에 도달했지만 찾지 못해 중지했습니다" },   // DYE_E_TRY
    { L"第 %d / %d 筆：預測符合 %d / %d 個取樣點", L"第 %d / %d 条：预测符合 %d / %d 个取样点", L"Result %d / %d: predicted %d / %d sampling points match", L"%d / %d 件目：予測一致 %d / %d 点", L"%d / %d번째: 예상 일치 %d / %d 지점" },   // DYE_FOUND
    { L"第 %d / %d 筆：最接近的取樣點距離 %d.%02d", L"第 %d / %d 条：最接近的取样点距离 %d.%02d", L"Result %d / %d: nearest sampling point distance %d.%02d", L"%d / %d 件目：最も近いサンプル点の距離 %d.%02d", L"%d / %d번째: 가장 가까운 샘플링 지점 거리 %d.%02d" },   // DYE_FOUND_DIST
    { L"；已驗證 (實際取樣與預測一致)", L"；已验证 (实际取样与预测一致)", L"; verified (actual samples match the prediction)", L"；検証済み (実際のサンプルは予測と一致)", L"; 검증됨 (실제 샘플이 예측과 일치)" },   // DYE_VERIFY_OK
    { L"；驗證失敗：實際取樣與預測不同，請按 {start} 重新取得", L"；验证失败：实际取样与预测不同，请按 {start} 重新获取", L"; verification failed: the actual samples differ from the prediction, press {start} to re-scan", L"；検証失敗：実際のサンプルが予測と異なります。{start} で再取得してください", L"; 검증 실패: 실제 샘플이 예측과 다릅니다. {start} 키로 다시 가져오세요" },   // DYE_VERIFY_BAD
    { L"；無法驗證 (取樣預覽框被遮住或超出畫面)", L"；无法验证 (取样预览框被遮住或超出画面)", L"; cannot verify (the sample preview box is hidden or off-screen)", L"；検証できません (サンプルのプレビューが隠れているか画面外です)", L"; 검증할 수 없음 (샘플 미리보기가 가려졌거나 화면 밖입니다)" },   // DYE_VERIFY_NA
    { L"；已點擊色盤", L"；已点击色盘", L"; wheel clicked", L"；ホイールをクリックしました", L"; 색상 휠을 클릭했습니다" },   // DYE_CLICKED
    { L"已找了 %d 次：最多符合 %d / %d，換一張色盤重試... ({stop} 停止)", L"已找了 %d 次：最多符合 %d / %d，换一张色盘重试... ({stop} 停止)", L"Tried %d times: best match %d / %d, re-rolling the wheel... ({stop} to stop)", L"%d 回試行：最大一致 %d / %d。ホイールを再生成します... ({stop} で停止)", L"%d회 시도: 최대 일치 %d / %d, 색상 휠을 다시 만듭니다... ({stop} 키로 중지)" },   // DYE_AUTO_TRY
    { L"自動挑選完成：共找了 %d 次，已點擊色盤", L"自动挑选完成：共找了 %d 次，已点击色盘", L"Auto pick done after %d tries: the wheel was clicked", L"自動選択完了：%d 回試行し、ホイールをクリックしました", L"자동 선택 완료: %d회 시도 후 색상 휠을 클릭했습니다" },   // DYE_AUTO_DONE
    { L"自動挑選完成：共找了 %d 次，已定位到結果", L"自动挑选完成：共找了 %d 次，已定位到结果", L"Auto pick done after %d tries: moved to the result", L"自動選択完了：%d 回試行し、結果の位置に移動しました", L"자동 선택 완료: %d회 시도 후 결과 위치로 이동했습니다" },   // DYE_AUTO_FOUND
    { L"已停止", L"已停止", L"Stopped", L"停止しました", L"중지됨" },   // DYE_STOPPED
    { L"已停止 (共找了 %d 次)", L"已停止 (共找了 %d 次)", L"Stopped (%d tries)", L"停止しました (%d 回試行)", L"중지됨 (%d회 시도)" },   // DYE_STOPPED_N
    { L"說明", L"说明", L"Notes", L"説明", L"설명" },   // NOTE_GROUP
    { L"本頁的變更會即時預覽，按「套用」或「確定」才儲存。", L"本页的更改会即时预览，按「应用」或「确定」后才保存。", L"Changes on this page are previewed live and saved only when you click Apply or OK.", L"このページの変更はすぐにプレビューされ、「適用」か「OK」で保存されます。", L"이 페이지의 변경 사항은 바로 미리 보기되며 적용 또는 확인을 눌러야 저장됩니다." },   // NOTE_IMMEDIATE
    { L"自動更新", L"自动更新", L"Automatic updates", L"自動更新", L"자동 업데이트" },   // UPD_GROUP
    { L"自動檢查更新", L"自动检查更新", L"Check for updates automatically", L"更新を自動的に確認する", L"업데이트 자동 확인" },   // UPD_AUTO
    { L"每 1 小時", L"每 1 小时", L"Every hour", L"1 時間ごと", L"1시간마다" },   // UPD_H1
    { L"每 3 小時", L"每 3 小时", L"Every 3 hours", L"3 時間ごと", L"3시간마다" },   // UPD_H3
    { L"每 6 小時", L"每 6 小时", L"Every 6 hours", L"6 時間ごと", L"6시간마다" },   // UPD_H6
    { L"每 12 小時", L"每 12 小时", L"Every 12 hours", L"12 時間ごと", L"12시간마다" },   // UPD_H12
    { L"每天", L"每天", L"Daily", L"毎日", L"매일" },   // UPD_H24
    { L"每週", L"每周", L"Weekly", L"毎週", L"매주" },   // UPD_H168
    { L"立即檢查", L"立即检查", L"Check now", L"今すぐ確認", L"지금 확인" },   // UPD_CHECK
    { L"有新版本 v%ls...", L"有新版本 v%ls...", L"Update available: v%ls...", L"新しいバージョン v%ls...", L"새 버전 v%ls..." },   // UPD_MENU
    { L"有新版本 v%ls，請從右鍵選單更新", L"有新版本 v%ls，请从右键菜单更新", L"Version %ls is available (right-click menu)", L"新しいバージョン v%ls (右クリックメニューから更新)", L"새 버전 v%ls (오른쪽 클릭 메뉴에서 업데이트)" },   // UPD_TOAST
    { L"Mabinogi Client Manager 自動更新", L"Mabinogi Client Manager 自动更新", L"Mabinogi Client Manager - Automatic update", L"Mabinogi Client Manager 自動更新", L"Mabinogi Client Manager 자동 업데이트" },   // UPD_TITLE
    { L"目前版本 v%ls，新版本 v%ls", L"当前版本 v%ls，新版本 v%ls", L"Installed: v%ls, new: v%ls", L"現在 v%ls、新バージョン v%ls", L"현재 v%ls, 새 버전 v%ls" },   // UPD_LINE
    { L"是否要進行更新？", L"是否要进行更新？", L"Do you want to update?", L"更新しますか？", L"업데이트하시겠습니까?" },   // UPD_NOTE
    { L"注意：計時中或暫停中的計時器會歸零。", L"注意：计时中或暂停中的计时器会归零。", L"Note: running or paused timers will be reset.", L"注意：計測中・一時停止中のタイマーはリセットされます。", L"주의: 실행 중이거나 일시정지한 타이머는 초기화됩니다." },   // UPD_WARN_TMR
    { L"設定視窗中尚未套用的變更會放棄。", L"设置窗口中尚未应用的更改会放弃。", L"Unapplied changes in Settings will be discarded.", L"設定画面の未適用の変更は破棄されます。", L"설정 창의 적용하지 않은 변경 사항은 취소됩니다." },   // UPD_WARN_SET
    { L"立即更新", L"立即更新", L"Update now", L"今すぐ更新", L"지금 업데이트" },   // UPD_NOW
    { L"查看更新內容", L"查看更新内容", L"Release notes", L"更新内容を見る", L"변경 내용 보기" },   // UPD_NOTES
    { L"略過此版本", L"跳过此版本", L"Skip version", L"この版を飛ばす", L"이 버전 건너뛰기" },   // UPD_SKIP
    { L"稍後", L"稍后", L"Later", L"後で", L"나중에" },   // UPD_LATER
    { L"下載並驗證中...", L"下载并验证中...", L"Downloading and verifying...", L"ダウンロードして検証中...", L"다운로드 및 검증 중..." },   // UPD_DOWNLOADING
    { L"目前已是最新版本 (v%ls)。", L"当前已是最新版本 (v%ls)。", L"You have the latest version (v%ls).", L"最新バージョンです (v%ls)。", L"최신 버전입니다 (v%ls)." },   // UPD_LATEST
    { L"無法取得更新資訊，請檢查網路連線後再試。", L"无法获取更新信息，请检查网络连接后再试。", L"Could not get the update. Check your connection and try again.", L"更新情報を取得できません。ネットワークを確認してください。", L"업데이트 정보를 가져올 수 없습니다. 네트워크를 확인해 주세요." },   // UPD_E_NET
    { L"更新檔驗證失敗，已取消，原版本沒有變更。", L"更新文件验证失败，已取消，原版本没有变更。", L"Update verification failed. Nothing was changed.", L"更新ファイルの検証に失敗しました。変更はありません。", L"업데이트 파일 검증에 실패했습니다. 변경된 것은 없습니다." },   // UPD_E_BAD
    { L"程式所在的資料夾無法寫入，無法更新。", L"程序所在的文件夹无法写入，无法更新。", L"The program folder is not writable; cannot update.", L"プログラムのフォルダーに書き込めないため更新できません。", L"프로그램 폴더에 쓸 수 없어 업데이트할 수 없습니다." },   // UPD_E_WRITE
    { L"這個版本沒有內建更新公鑰，無法使用自動更新。", L"这个版本没有内置更新公钥，无法使用自动更新。", L"This build has no update key; updates are unavailable.", L"このビルドには更新用の公開鍵がないため、更新できません。", L"이 빌드에는 업데이트 공개 키가 없어 업데이트할 수 없습니다." },   // UPD_E_NOKEY
    { L"請先關閉設定視窗上開啟中的對話框，再重新更新。", L"请先关闭设置窗口上打开的对话框，再重新更新。", L"Close the dialog that is open over Settings, then update again.", L"設定画面で開いているダイアログを閉じてから更新してください。", L"설정 창에서 열린 대화 상자를 닫은 뒤 다시 업데이트해 주세요." },   // UPD_E_BUSY
    { L"更新失敗，已還原成原本的版本。", L"更新失败，已还原为原来的版本。", L"The update failed. The previous version has been restored.", L"更新に失敗したため、元のバージョンに戻しました。", L"업데이트에 실패하여 이전 버전으로 되돌렸습니다." },   // UPD_ROLLED
    { L"下載及驗證完成，將在 %d 秒後自動重新啟動本程式。", L"下载及验证完成，将在 %d 秒后自动重新启动本程序。", L"Downloaded and verified. This program will restart in %d s.", L"ダウンロードと検証が完了しました。%d 秒後にこのプログラムを自動的に再起動します。", L"다운로드 및 검증 완료. %d초 후 이 프로그램을 자동으로 다시 시작합니다." },   // UPD_READY
    { L"立即重啟", L"立即重启", L"Restart now", L"今すぐ再起動", L"지금 다시 시작" },   // UPD_RESTART
    { L"取消更新", L"取消更新", L"Cancel update", L"更新を中止", L"업데이트 취소" },   // UPD_CANCEL
    { L"時鐘", L"时钟", L"Clock", L"時計", L"시계" },   // TMR_MODE_CLK
    { L"時間", L"时间", L"Time", L"時間", L"시간" },   // CLK_TIME
    { L"現實時間", L"现实时间", L"Real time", L"現実の時間", L"현실 시간" },   // CLK_REAL
    { L"愛爾琳時間", L"爱尔琳时间", L"Erinn time", L"エリン時間", L"에린 시간" },   // CLK_ERINN
    { L"愛爾琳", L"爱尔琳", L"Erinn", L"エリン", L"에린" },   // CLK_ERINN_TAG
    { L"樣式", L"样式", L"Style", L"表示", L"스타일" },   // CLK_STYLE
    { L"數字時鐘", L"数字时钟", L"Digital", L"デジタル", L"디지털" },   // CLK_DIGITAL
    { L"指針時鐘", L"指针时钟", L"Analog", L"アナログ", L"아날로그" },   // CLK_ANALOG
    { L"校正秒數", L"校正秒数", L"Offset (s)", L"補正秒数", L"보정(초)" },   // CLK_ADJ
    { L"愛爾琳時間用，可為負數，最多一位小數", L"爱尔琳时间用，可为负数，最多一位小数", L"Erinn only; negative OK, 1 decimal", L"エリン時間用。負の値も可、小数 1 桁まで", L"에린 시간용, 음수 가능, 소수 1자리" },   // CLK_ADJ_HINT
    { L"秒數小數", L"秒数小数", L"Decimals", L"秒の小数", L"초 소수" },   // CLK_DEC
    { L"無", L"无", L"None", L"なし", L"없음" },   // CLK_DEC0
    { L"1 位", L"1 位", L"1 digit", L"1 桁", L"1자리" },   // CLK_DEC1
    { L"2 位", L"2 位", L"2 digits", L"2 桁", L"2자리" },   // CLK_DEC2
    { L"上午", L"上午", L"AM", L"午前", L"오전" },   // CLK_AM
    { L"下午", L"下午", L"PM", L"午後", L"오후" },   // CLK_PM
    { L"時鐘外觀", L"时钟外观", L"Appearance", L"時計の外観", L"시계 모양" },   // CLK_TAB
    { L"預設造型", L"预设造型", L"Preset", L"プリセット", L"프리셋" },   // CLK_PRESET
    { L"簡約", L"简约", L"Simple", L"シンプル", L"심플" },   // CLK_P0
    { L"經典", L"经典", L"Classic", L"クラシック", L"클래식" },   // CLK_P1
    { L"現代", L"现代", L"Modern", L"モダン", L"모던" },   // CLK_P2
    { L"清晰", L"清晰", L"Clear", L"はっきり", L"선명" },   // CLK_P3
    { L"極簡", L"极简", L"Minimal", L"ミニマル", L"미니멀" },   // CLK_P4
    { L"自訂", L"自定义", L"Custom", L"カスタム", L"사용자 지정" },   // CLK_CUSTOM
    { L"外框樣式", L"外框样式", L"Frame", L"枠の形", L"테두리 모양" },   // CLK_FRAME
    { L"圓形", L"圆形", L"Circle", L"円形", L"원형" },   // CLK_FR0
    { L"圓形粗框", L"圆形粗框", L"Thick circle", L"太い円形", L"굵은 원형" },   // CLK_FR1
    { L"圓角方形", L"圆角方形", L"Rounded square", L"角丸四角", L"둥근 사각" },   // CLK_FR2
    { L"無", L"无", L"None", L"なし", L"없음" },   // CLK_FR3
    { L"刻度", L"刻度", L"Ticks", L"目盛り", L"눈금" },   // CLK_TICKS
    { L"60 格＋12 格粗刻度", L"60 格＋12 格粗刻度", L"60 + 12 bold", L"60 目盛＋太 12", L"60칸 + 굵은 12칸" },   // CLK_TK0
    { L"僅 12 格", L"仅 12 格", L"12 only", L"12 目盛のみ", L"12칸만" },   // CLK_TK1
    { L"圓點", L"圆点", L"Dots", L"ドット", L"점" },   // CLK_TK2
    { L"數字", L"数字", L"Numbers", L"数字", L"숫자" },   // CLK_NUMS
    { L"阿拉伯數字", L"阿拉伯数字", L"Arabic", L"アラビア数字", L"아라비아 숫자" },   // CLK_NM0
    { L"羅馬數字", L"罗马数字", L"Roman", L"ローマ数字", L"로마 숫자" },   // CLK_NM1
    { L"僅 12、3、6、9", L"仅 12、3、6、9", L"12, 3, 6, 9 only", L"12・3・6・9 のみ", L"12, 3, 6, 9만" },   // CLK_NM2
    { L"時/分針", L"时/分针", L"Hands", L"時針・分針", L"시/분침" },   // CLK_HANDS
    { L"細線", L"细线", L"Thin line", L"細線", L"가는 선" },   // CLK_HD0
    { L"粗棒", L"粗棒", L"Bar", L"太い棒", L"굵은 막대" },   // CLK_HD1
    { L"尖頭菱形", L"尖头菱形", L"Diamond", L"ひし形", L"마름모" },   // CLK_HD2
    { L"尾端配重", L"尾端配重", L"Counterweight", L"おもり付き", L"추 달린 바늘" },   // CLK_HD3
    { L"配色方案", L"配色方案", L"Color set", L"配色", L"색 구성" },   // CLK_COLORS
    { L"淺色", L"浅色", L"Light", L"ライト", L"밝게" },   // CLK_CO0
    { L"深色", L"深色", L"Dark", L"ダーク", L"어둡게" },   // CLK_CO1
    { L"高對比", L"高对比", L"High contrast", L"ハイコントラスト", L"고대비" },   // CLK_CO2
    { L"米白", L"米白", L"Ivory", L"アイボリー", L"아이보리" },   // CLK_CO3
    { L"秒針顏色", L"秒针颜色", L"Second hand", L"秒針の色", L"초침 색" },   // CLK_SEC
    { L"顯示軸蓋", L"显示轴盖", L"Center cap", L"中心キャップを表示", L"중심 캡 표시" },   // CLK_HUB
    { L"平滑移動", L"平滑移动", L"Smooth", L"滑らかに", L"부드럽게" },   // CLK_SMOOTH
    { L"錶盤大小", L"表盘大小", L"Dial size", L"文字盤の大きさ", L"문자판 크기" },   // CLK_SIZE
    { L"未鎖定時，滑鼠移到浮層上按住 Ctrl，拖曳控制點可調整大小。", L"未锁定时，鼠标移到浮层上按住 Ctrl，拖动控制点可调整大小。", L"When unlocked, hold Ctrl over the overlay and drag a handle to resize it.", L"ロックしていない時、表示の上で Ctrl を押しながらハンドルをドラッグするとサイズを変更できます。", L"잠금 해제 상태에서 오버레이 위에서 Ctrl 을 누른 채 조절점을 끌면 크기가 바뀝니다." },   // TMR_SIZE_NOTE
    { L"浮層按右鍵可開啟設定 (鎖定時要按住 Ctrl)。", L"浮层按右键可打开设置 (锁定时要按住 Ctrl)。", L"Right-click an overlay to open settings (hold Ctrl when locked).", L"表示を右クリックすると設定を開けます（ロック中は Ctrl を押しながら）。", L"오버레이를 오른쪽 클릭하면 설정이 열립니다(잠금 중에는 Ctrl)." },   // CLK_NOTE
    { L"顯示在時間右側", L"显示在时间右侧", L"Right of the time", L"時刻の右側", L"시간 오른쪽" },   // CLK_DPOS_RIGHT
    { L"顯示在下一行", L"显示在下一行", L"On the next line", L"次の行", L"다음 줄" },   // CLK_DPOS_BELOW
    { L"系統提示音", L"系统提示音", L"System sound", L"システム音", L"시스템 소리" },   // SND_SRC_BEEP
    { L"G1 鐘聲", L"G1 钟声", L"G1 bell", L"G1 の鐘", L"G1 종소리" },   // SND_SRC_G1
    { L"塔拉鐘樓", L"塔拉钟楼", L"Tara campanile", L"タラの鐘楼", L"타라 종탑" },   // SND_SRC_TARA
    { L"遊戲鬧鐘", L"游戏闹钟", L"Game alarm", L"ゲームのアラーム", L"게임 알람" },   // SND_SRC_ALARM
    { L"自訂檔案...", L"自定义文件...", L"Custom file...", L"ファイルを指定...", L"직접 파일 선택..." },   // SND_SRC_FILE
    { L"整點報時", L"整点报时", L"Hourly chime", L"時報", L"정시 알림" },   // CHM_TAB
    { L"整點報時", L"整点报时", L"Chime on the hour", L"毎正時に知らせる", L"정시에 알림" },   // CHM_ON
    { L"半點報時", L"半点报时", L"Chime on the half hour", L"30 分にも知らせる", L"30분에도 알림" },   // CHM_HALF
    { L"報時方式", L"报时方式", L"Chime type", L"知らせ方", L"알림 방식" },   // CHM_TYPE
    { L"依時刻敲鐘", L"按时刻敲钟", L"Strike the hour", L"時刻の数だけ鐘", L"시각만큼 종치기" },   // CHM_T_BELL
    { L"播放音效", L"播放音效", L"Play a sound", L"音声を再生", L"소리 재생" },   // CHM_T_SOUND
    { L"朗讀文字", L"朗读文字", L"Read aloud", L"読み上げ", L"음성으로 읽기" },   // CHM_T_TTS
    { L"報時時段", L"报时时段", L"Active hours", L"有効な時間", L"알림 시간대" },   // CHM_RANGE
    { L"測試整點報時", L"测试整点报时", L"Test hourly chime", L"正時テスト", L"정시 테스트" },   // CHM_TEST
    { L"試聽", L"试听", L"Play", L"試聴", L"듣기" },   // CHM_PLAY
    { L"鐘聲", L"钟声", L"Bell sound", L"鐘の音", L"종소리" },   // CHM_BELL
    { L"敲鐘間隔", L"敲钟间隔", L"Interval", L"鐘の間隔", L"종 간격" },   // CHM_GAP
    { L"秒", L"秒", L"s", L"秒", L"초" },   // CHM_SECONDS
    { L"預設音效", L"默认音效", L"Default", L"既定の音", L"기본 소리" },   // CHM_DEFSND
    { L"特定時段音效 (清單中較上面的優先)", L"特定时段音效 (列表中靠上的优先)", L"Sounds by time of day (upper rows win)", L"時間帯ごとの音 (上の行が優先)", L"시간대별 소리 (위쪽 우선)" },   // CHM_RULES
    { L"上移", L"上移", L"Up", L"上へ", L"위로" },   // CHM_UP
    { L"下移", L"下移", L"Down", L"下へ", L"아래로" },   // CHM_DOWN
    { L"起訖時間", L"起止时间", L"Time range", L"時間の範囲", L"시간 범위" },   // CHM_RULETIME
    { L"時段音效", L"时段音效", L"Sound", L"時間帯の音", L"시간대 소리" },   // CHM_RULESND
    { L"整點文字", L"整点文字", L"Hour text", L"正時の文", L"정시 문구" },   // CHM_TEXT
    { L"半點文字", L"半点文字", L"Half-hour text", L"30 分の文", L"30분 문구" },   // CHM_HALFTEXT
    { L"可用變數：{H} = 24 小時制、{h} = 12 小時制、{M} = 分、{S} = 秒、{AMPM} = 上午 / 下午", L"可用变量：{H} = 24 小时制、{h} = 12 小时制、{M} = 分、{S} = 秒、{AMPM} = 上午 / 下午", L"Variables: {H} = 24h, {h} = 12h, {M} = minute, {S} = second, {AMPM} = AM / PM", L"変数：{H} = 24 時間制、{h} = 12 時間制、{M} = 分、{S} = 秒、{AMPM} = 午前 / 午後", L"변수: {H} = 24시간, {h} = 12시간, {M} = 분, {S} = 초, {AMPM} = 오전 / 오후" },   // CHM_VARS
    { L"現在時間{AMPM}{h}{M}{S}", L"现在时间{AMPM}{h}{M}{S}", L"It is {h}:{M} {AMPM}", L"現在の時刻は{AMPM}{h}{M}{S}です", L"현재 시각은 {AMPM} {h} {M} {S}입니다" },   // CHM_DEF_TEXT
    { L"預設", L"默认", L"Default", L"既定", L"기본값" },   // CHM_DEF_BTN
    { L"朗讀時，參數依「發音人」的語系帶入單位與口語格式 (中、日、韓)。\n英文與其他語系的發音人為純數字；顯示的訊息文字不受影響。", L"朗读时，参数按「发音人」的语言带入单位与口语格式 (中、日、韩)。\n英文与其他语言的发音人为纯数字；显示的消息文字不受影响。", L"When reading aloud, variables follow the voice language, with units for Chinese, Japanese and Korean.\nEnglish and other voices get plain numbers; on-screen messages are not affected.", L"読み上げ時、変数は音声の言語に合わせて単位と話し言葉になります (中・日・韓)。\n英語などの音声では数字のみです。表示されるメッセージは変わりません。", L"읽을 때 변수는 음성 언어에 맞춰 단위와 말투가 붙습니다 (중·일·한).\n영어 등 다른 음성은 숫자만 읽으며, 표시되는 메시지는 그대로입니다." },   // TTS_VARS
    { L"時段包含起訖兩端，可跨午夜。", L"时段包含起止两端，可跨午夜。", L"Time ranges include both ends and may cross midnight.", L"時間帯は開始と終了を含み、日をまたぐ指定もできます。", L"시간대는 시작과 끝을 포함하며 자정을 넘길 수 있습니다." },   // CHM_NOTE
    { L"顯示設定圖示", L"显示设置图标", L"Settings icon", L"設定アイコン", L"설정 아이콘" },   // TMR_GEAR
    { L"停止播放", L"停止播放", L"Stop playing", L"再生停止", L"재생 중지" },   // TMR_SND_STOPPLAY
    { L"每天", L"每天", L"Every day", L"毎日", L"매일" },   // CLK_DAILY
    { L"測試半點報時", L"测试半点报时", L"Test half-hour", L"30 分テスト", L"30분 테스트" },   // CHM_TESTHALF
    { L"愛爾琳鬧鐘的變數帶入愛爾琳時間。", L"爱尔琳闹钟的变量使用爱尔琳时间。", L"For Erinn alarms the variables use Erinn time.", L"エリン時間のアラームでは、変数にエリン時間が入ります。", L"에린 알람의 변수에는 에린 시간이 들어갑니다." },   // VARS_ERINN
    { L"遊戲裡的愛爾琳時間由伺服器各分流依自己的系統時間計算，本工具則用本機時間推算，兩者會有落差；各分流之間的秒數也略有不同，可用「校正秒數」微調。", L"游戏里的爱尔琳时间由服务器各频道按自己的系统时间计算，本工具则用本机时间推算，两者会有偏差；各频道之间的秒数也略有不同，可用「校正秒数」微调。", L"In-game Erinn time follows each channel's server clock, so it can differ from this PC by seconds; use the offset.", L"ゲーム内のエリン時間はサーバーの各チャンネルがそれぞれのシステム時刻から計算し、本ツールはこの PC の時刻から算出するため、ずれが生じます。チャンネル間でも秒単位の差があります。「補正秒数」で調整してください。", L"게임의 에린 시간은 서버의 각 채널이 자체 시스템 시간으로 계산하고, 이 도구는 PC 시간으로 계산하므로 차이가 납니다. 채널 사이에도 초 단위 차이가 있으니 「보정(초)」로 조정하세요." },   // ERINN_NOTE
    { L"時間格式", L"时间格式", L"Time format", L"時刻の形式", L"시간 형식" },   // CLK_TFMT
    { L"日期格式", L"日期格式", L"Date format", L"日付の形式", L"날짜 형식" },   // CLK_DFMT
    { L"星期格式", L"星期格式", L"Weekday", L"曜日の形式", L"요일 형식" },   // CLK_WFMT
    { L"日期/星期位置", L"日期/星期位置", L"Date position", L"日付の位置", L"날짜 위치" },   // CLK_DPOS
    { L"跟隨系統設定", L"跟随系统设置", L"System setting", L"システム設定", L"시스템 설정" },   // CLK_SYS
    { L"不顯示", L"不显示", L"Hidden", L"表示しない", L"표시 안 함" },   // CLK_NONE
    { L"外框顏色", L"外框颜色", L"Frame color", L"枠の色", L"테두리 색" },   // CLK_FRAMEC
    { L"外框粗細", L"外框粗细", L"Frame width", L"枠の太さ", L"테두리 굵기" },   // CLK_FRAMEW
    { L"背景類型", L"背景类型", L"Background", L"背景の種類", L"배경 종류" },   // CLK_BGTYPE
    { L"純色背景", L"纯色背景", L"Solid color", L"単色", L"단색" },   // CLK_BG1
    { L"自訂圖片", L"自定义图片", L"Custom image", L"画像を指定", L"사용자 이미지" },   // CLK_BG2
    { L"背景顏色", L"背景颜色", L"Back color", L"背景色", L"배경 색" },   // CLK_BGC
    { L"圖片路徑", L"图片路径", L"Image file", L"画像ファイル", L"이미지 파일" },   // CLK_IMG
    { L"圖片檔", L"图片文件", L"Image files", L"画像ファイル", L"이미지 파일" },   // CLK_IMG_FILTER
    { L"刻度顏色", L"刻度颜色", L"Tick color", L"目盛りの色", L"눈금 색" },   // CLK_TICKC
    { L"數字顏色", L"数字颜色", L"Number color", L"数字の色", L"숫자 색" },   // CLK_NUMC
    { L"指針顏色", L"指针颜色", L"Hand color", L"針の色", L"바늘 색" },   // CLK_HANDC
    { L"顯示秒針", L"显示秒针", L"Second hand", L"秒針を表示", L"초침 표시" },   // CLK_SHOWSEC
    { L"軸蓋顏色", L"轴盖颜色", L"Cap color", L"キャップの色", L"캡 색" },   // CLK_HUBC
};

static inline const wchar_t* T(int id) { return kStr[id][g_lang - 1]; }

// Intel 稱 Hyper-Threading，AMD 等其他廠牌稱 SMT
static const wchar_t* SmtName() { return T(g_isIntel ? S_SMT_INTEL : S_SMT_OTHER); }

// 取得含「超執行緒 / Hyper-Threading / SMT」用詞的字串
static std::wstring TS(int id) {
    wchar_t b[256];
    wsprintfW(b, T(id), SmtName());
    return b;
}

static void DetectCpuVendor() {
    int r[4] = { 0, 0, 0, 0 };
    __cpuid(r, 0);
    char v[13];
    memcpy(v, &r[1], 4);
    memcpy(v + 4, &r[3], 4);
    memcpy(v + 8, &r[2], 4);
    v[12] = 0;
    g_isIntel = (strcmp(v, "GenuineIntel") == 0);
}

static int DetectSystemLang() {
    LANGID id = GetUserDefaultUILanguage();
    WORD p = PRIMARYLANGID(id), sub = SUBLANGID(id);
    if (p == LANG_CHINESE) return (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE) ? UL_ZHCN : UL_ZHTW;
    if (p == LANG_JAPANESE) return UL_JA;
    if (p == LANG_KOREAN) return UL_KO;
    return UL_EN;
}

// 優先讀設定檔的語言；設定為「自動」(或沒有設定) 時依系統語系
static void ApplyLanguage() {
    int sel = g_langSetting;
    g_lang = (sel >= UL_ZHTW && sel <= UL_KO) ? sel : DetectSystemLang();
}

static const wchar_t* LangName(int l) {
    switch (l) {
    case UL_ZHTW: return L"zh-TW";
    case UL_ZHCN: return L"zh-CN";
    case UL_EN: return L"en";
    case UL_JA: return L"ja";
    case UL_KO: return L"ko";
    }
    return L"auto";
}

static const wchar_t* LangLabel(int l) {
    switch (l) {
    case UL_ZHTW: return L"繁體中文 Chinese Traditional";
    case UL_ZHCN: return L"简体中文 Chinese Simplified";
    case UL_EN: return L"英文 English";
    case UL_JA: return L"日本語 Japanese";
    case UL_KO: return L"한국어 Korean";
    }
    return L"";
}

static int LangFromName(const wchar_t* n) {
    if (_wcsicmp(n, L"zh-TW") == 0) return UL_ZHTW;
    if (_wcsicmp(n, L"zh-CN") == 0) return UL_ZHCN;
    if (_wcsicmp(n, L"en") == 0) return UL_EN;
    if (_wcsicmp(n, L"ja") == 0) return UL_JA;
    if (_wcsicmp(n, L"ko") == 0) return UL_KO;
    return UL_AUTO;
}

