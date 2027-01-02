/* Game addresses the patches use, GOG version (S4_Main.exe 2.50.1516 and its GfxEngine.dll),
 * each in docs/game-notes.md; functions as 8 hex digits for MOD_REPLACE. */
#ifndef S4R_ADDR_H
#define S4R_ADDR_H

/* GfxEngine's IGfxEngine::InitEngine and RebuildRenderEnvironment (stdcall): the render
 * configuration comes by value after this, so its flags dword is the second stack argument */
#define FN_GFX_INIT_ENGINE 18c05220
#define FN_GFX_REBUILD_RENDER 18c05cd0

/* Selection drawing before Lock: EAX points to the RECT, ECX to the renderer. */
#define HOOK_SELECTION_OUTLINE 18c15915
#define SELECTION_OUTLINE_DONE 0x18c15a8cu
#define SELECTION_COLOR 0x18c39068u
#define GFX_SCENE_WRAPPER 0x3cu
#define GFX_WRAPPER_SURFACE 4u

/* the right-button drag in the map's input handler: the test whether dragging may scroll
 * (BorderScroll off, or not fullscreen), and where dragging goes on (a config hook) */
#define HOOK_DRAG_SCROLL_TEST 004c8287
#define DRAG_SCROLL_ALLOWED 0x4c829bu
/* the map input handler's this (EBX) during the drag: the press point in
 * client pixels */
#define DRAG_PRESS_X 0x98u
#define DRAG_PRESS_Y 0x9cu
/* scroll mode set; FixCursor and the jump to the middle follow */
#define HOOK_DRAG_START 004c82dc
/* a move while scrolling: pointer in ECX, ESI (client pixels); the distance
 * goes to EDI and [EBP+8], and the camera moves from DRAG_MOVE_CAMERA on */
#define HOOK_DRAG_MOVE 004c8378
#define DRAG_MOVE_CAMERA 0x4c83b2u
#define HOOK_DRAG_RECENTER 004c83cc      /* the pointer back to the middle */
#define HOOK_DRAG_RELEASE 004c8762       /* the pointer back to the press point */
#define DRAG_DONE 0x4ca47du              /* the handler's common exit */

/* the map handler's zoom, thiscall (steps), ret 4: the triangle size grows or shrinks by
 * 20000 (16.16 pixels) a step within 14 and 72 pixels, the camera with it */
/* the constructor of the map handler's view, thiscall (the handler + 0x20): its triangle size at
 * +0x1c is the handler's +0x3c, 24 pixels when a game starts */
#define FN_MAP_VIEW_NEW 00583830
#define MAP_VIEW_TRIANGLE 0x1cu
#define FN_ZOOM_IN 004ca6c0
#define FN_ZOOM_OUT 004ca7c0
/* where the wheel's case (event 0xe, WM_MOUSEWHEEL) returns from them: 5 steps a notch, the
 * delta divided by 120 first; the event in ESI keeps WM_MOUSEWHEEL's wParam at +8 */
#define WHEEL_IN_RET 0x4c869fu
#define WHEEL_IN_SHIFT_RET 0x4c86bdu
#define WHEEL_OUT_RET 0x4c86e7u
#define WHEEL_STEPS 5
#define WHEEL_EVENT_VALUE 8u
/* GfxEngine's IGfxEngine::SetWidthOfLeftGuiBorder value: the map is drawn from there */
#define GFX_LEFT_BORDER 0x18c39028u

/* the startup path's block that queues the Ubisoft logo, the Blue Byte logo and S4.bik;
 * the main menu is queued after it, where the game goes when its video flag is off */
#define HOOK_QUEUE_VIDEOS 004eb2d4
#define QUEUE_MAIN_MENU 0x4eb381u

/* f_004ec270 builds GfxEngine's render flags in EAX (bit 0 landscape, bit 1 objects on the
 * card); here the objects bit is set, and the game later writes the flags back into its
 * settings. 0x7b8e70: GfxEngine refused hardware objects (InitEngine error 0x1b). */
#define HOOK_RENDER_FLAGS 004ec3ec
#define HW_OBJECTS_REFUSED 0x7b8e70u

/* GfxEngine's f_18c10520 after its table of mode sizes: the size in EBP x EBX, ESI its copy
 * of the render configuration with the mode index (Screenmode) at +8 */
#define HOOK_GFX_MODE_SIZE 18c106c7
#define RENDER_CONFIG_MODE 8u
#define MODE_FOR_CHOSEN_SIZE 3u          /* 1280x1024, the game's largest choice */
/* the static initializer that registers Screenmode with its default, 1 (800x600) */
#define FN_SCREENMODE_DEFAULT 004e74f0

/* The graphics panel, dialog 0x24 of the people's GUI set (docs/game-notes.md, Graphics
 * options): the set goes to f_004c6f10 in EDX here */
#define HOOK_GUI_SET_LOADED 004c6333
#define GFX_PANEL 0x24u
/* its controls: titles, radios and their labels, lines and tree pictures */
#define GFX_TITLE_RES 0x480u
#define GFX_LABEL_ROW1 0x481u            /* 0x482, 0x483: the three mode rows */
#define GFX_RADIO_ROW1 0x48du            /* 0x48e, 0x48f */
#define GFX_RADIO_TEX_LOW 0x490u
#define GFX_RADIO_TEX_HIGH 0x491u
#define GFX_RADIO_OBJ_SW 0x492u
#define GFX_RADIO_OBJ_HW 0x493u
#define GFX_RADIO_LSC_SW 0x494u
#define GFX_RADIO_LSC_HW 0x495u
#define GFX_CHECK_FILTER 0x496u
#define GFX_LABEL_TEX_HIGH 0x484u
#define GFX_LABEL_TEX_LOW 0x485u
#define GFX_TITLE_OBJ 0x486u
#define GFX_LABEL_OBJ_HW 0x487u
#define GFX_LABEL_OBJ_SW 0x488u
#define GFX_TITLE_LSC 0x489u
#define GFX_LABEL_LSC_HW 0x48au
#define GFX_LABEL_LSC_SW 0x48bu
#define GFX_LABEL_FILTER 0x48cu
#define GFX_LINE_LOWER 0x497u
#define GFX_LINE_UPPER 0x498u
#define GFX_LABEL_TEX 0x499u
#define GFX_TREE_TEX 0x49au
#define GFX_TREE_FILTER 0x49bu
/* pictures of the set: the arrows of a list (dialog 0x21), up and down, each with its
 * pressed picture */
#define PIC_ARROW_UP 0x20eu
#define PIC_ARROW_UP_PRESSED 0x20fu
#define PIC_ARROW_DOWN 0x210u
#define PIC_ARROW_DOWN_PRESSED 0x211u
/* the thumb up of the set's yes and no questions (dialogs 0x22 and 0x2b) */
#define PIC_THUMB_UP 0xaau
#define PIC_THUMB_UP_PRESSED 0xabu
/* the panel's code: labels, refresh, and the click dispatch with EDX the control id
 * (EBX 0), its common exit and the cases this patch sends clicks on to */
#define FN_PANEL_LABELS 00565150
#define FN_PANEL_REFRESH 00564dd0
#define HOOK_PANEL_CLICK 00565446
#define PANEL_CLICK_DONE 0x565a75u
#define PANEL_CASE_LSC_SW 0x565737u      /* option 1, landscape in software */
#define PANEL_CASE_LSC_HW 0x5657bau      /* option 1, landscape on the card */
/* the mode radios' event 0x1f (option 4, mode in ESI) to the map handler, past their test
 * that the mode is new; the handler checks the mode and rebuilds GfxEngine at its size */
#define PANEL_SEND_MODE 0x5655b8u
#define PANEL_BUSY 0xa30ca0u             /* byte: the refresh is selecting, clicks wait */
#define GUI_OBJECT 0xa32a0cu             /* the in-game IGuiEngine */
#define MAP_HANDLER 0xa32a04u            /* the map handler while a map runs, 0 in the menus; its options: */
#define OPT_MODE 0xe8u
#define OPT_LANDSCAPE 0xf8u
#define GAME_LANGUAGE 0x7b8d48u          /* 1 German */
#define SCREENMODE 0x7b8d88u             /* the GameSettings value Screenmode */
#define FN_SAVE_SETTINGS 0x4bf870u       /* writes Config\GameSettings.cfg, no arguments */
/* IGuiEngine::OpenDialog, stdcall (this, dialog, callback); GUI_SET is GuiEngine's current set */
#define FN_GUI_OPEN_DIALOG 188039f0
#define GUI_SET 0x18811b08u
/* IGfxEngine::EnableCameraWindow (this, on, x, y, width, height), stdcall: the side panel's small
 * view, which the game asks for at 16,818 174x190 (0x55f6a7); GfxEngine takes only views below
 * CAMERA_MAX_W (210) by CAMERA_MAX_H (256) */
#define FN_GFX_CAMERA_WINDOW 18c07d10
#define CAMERA_MAX_W 0x18c333e4u
#define CAMERA_MAX_H 0x18c333e8u
/* GuiEngine's text field with the input focus (control types 5 and 0x14), 0 for none. The
 * record's words from +0 are x, y, width and height in its dialog; the byte at +0x1f is the
 * dialog's index in the set. IGuiEngine::RenderGui (stdcall this) runs every frame. */
#define GUI_PRESSED 0x18811b10u         /* the control held down, its record from +2 on */
#define GUI_FOCUS 0x18811b14u
#define GUI_FIELD_DIALOG 0x1fu
#define FN_GUI_RENDER 18807850
/* IGuiEngine's imports, each stdcall (this, dialog, control[, value]) */
#define IMP_GUI_SET_TEXT 0x5c127cu
#define IMP_GUI_SELECT 0x5c12b8u
#define IMP_GUI_RESET_RADIOS 0x5c1290u
#define IMP_GUI_ENABLE 0x5c1298u
#define IMP_GUI_VISIBILITY 0x5c124cu
/* stdcall (this, dialog, out: four dwords left, top, right, bottom) and (this, dialog, x, y) */
#define IMP_GUI_DIALOG_RECT 0x5c1260u
#define IMP_GUI_MOVE_DIALOG 0x5c1270u
/* the in-game view's object: its GUI's width, and the clock's dialog while it is open, else -1 */
#define GAME_VIEW_PTR 0xa32a30u
#define VIEW_WIDTH 0x10u
#define VIEW_CLOCK 0x4cu
#define CLOCK_DIALOG 0x4au

/* The main menu (menu.c): IGuiEngine::Init (this, IGfxEngine *, CGfxManager *, set, int,
 * callback, language), stdcall, the one place a set reaches GuiEngine; the menus' set is
 * Menu\GUISetStartscreens.dat, whose dialog 0 is the main menu. f_0053f1d0 builds it:
 * the state, the column's labels and which rows show, the copyright line (0x540257:
 * "(c) " and text 0x466) and the version (0x53ff5e). */
#define FN_GUI_INIT 188075d0
#define FN_MAIN_MENU 0053f1d0

#define FN_DARK_TRIBE_MENU 00534fb0
#define DARK_TRIBE_COMPLETED 0x7b4504u
#define DARK_TRIBE_DIALOG 9u
#define DARK_TRIBE_FIRST_CONTROL 0x821u
#define DARK_TRIBE_MISSIONS 12u

/* The next two logs after a map starts get their string arguments in EAX. */
#define HOOK_MAP_NAME 004c4c42
#define HOOK_GAME_TYPE 004c4c6c
#define MENU_COPYRIGHT 0x9f3u
#define MENU_VERSION 0x9ebu
/* which extras the copy has (0 to 15); a row's byte "shown" at + 0xc0 * row + 12 * state */
#define MENU_STATE 0xa161a8u
#define MENU_ROW_SHOWN 0xa158b0u
/* the main menu dialog's callback, cdecl (kind, control | flags << 16, tooltip): kind 3 a click */
/* the Multiplayer screen's events, thiscall (event), ret 4: its number at +4 is 0x34 for the
 * Internet button (a computer and a globe) and 0x35 for LAN (two computers) */
#define FN_MULTIPLAYER_EVENT 004d3b50
#define MULTIPLAYER_INTERNET 0x34u
#define MULTIPLAYER_LAN 0x35u
#define FN_MENU_EVENT 00540420

/* The host's lobby (dialog LOBBY_DIALOG of the menus' set), its dialog callback as
 * FN_MENU_EVENT and its frame (thiscall). Starting a save from the load screen: cdecl, a
 * std::string by value with the save's name, without folder and extension. */
#define LOBBY_DIALOG 4u
#define FN_LOBBY_EVENT 0053a540
#define FN_LOBBY_FRAME 004d1280
#define FN_START_SAVE 004d5c50
/* The network's turn in a menu's frame (thiscall), where the lobby's call returns to, and the
 * milliseconds a host waits after Start for the others to log in (45000) */
#define FN_NETWORK_FRAME 0057c860
#define LOBBY_NETWORK_RETURN 0x4d12eeu
#define HOST_LOGIN_TIMEOUT 0xa31b10u
#define FN_DELETE 0x5afef6u              /* operator delete, cdecl */
#define FN_NEW 0x5b0242u                 /* operator new, cdecl (size) */
/* The LAN screen's frame and events (thiscall; event, ret 4): number LAN_JOIN enters the
 * game LAN_SELECTED of the LAN_FOUND in the list, whose entries lie in the screen itself */
#define FN_LAN_FRAME 004cc280
#define FN_LAN_EVENT 004cc4a0
#define LAN_JOIN 0x3cu
#define LAN_FOUND 0x7b75dcu
#define LAN_SELECTED 0x7b75e0u
#define LAN_ENTRY_SAVED 0x48u            /* byte in the first entry: a saved game */
/* The game's settings object: a byte "a saved game", the kind (2 with other computers), the
 * seat of this computer, "is the host", and per seat its kind and its computer's address */
#define GAME_SETTINGS_PTR 0x7b65c0u
#define GS_MAP_NAME 0x14u                /* its text; a saved game's stands in <> */
#define GS_SAVED 0x294u
#define GS_KIND 0x290u
#define GS_KIND_FREE 1u                  /* 3 and 4 missions */
#define GS_KIND_NETWORK 2u
#define GS_SEAT 0x4a5u
#define GS_HOST 0x4a6u
#define GS_SEATS 0x58u
#define GS_SEAT_KIND 0x5cu
#define GS_PERSON 1u                     /* 2 and 3: the computer plays */
#define GS_SEAT_ADDRESS 0xa4u
#define GS_SEAT_PEOPLE 0x17cu            /* PEOPLE_..., PEOPLE_ANY for the question mark */
#define GS_SEAT_CHOICE 0x36bu            /* byte per seat: the map leaves its people open */
#define GS_START_GOODS 0x24u             /* 1: a player begins with goods, not with the map's houses */
/* The lobby's messages (thiscall (message), ret 4): its number at +4, a seat at +8; the settings
 * go to everybody with FN_LOBBY_TELL */
#define FN_LOBBY_MESSAGE 004ce550
#define LOBBY_SEAT_KIND 0x57u            /* a click on a computer player's sign: weak, strong */
/* A player's arrows in the lobby, worked out by the host for everybody (thiscall, {seat, what, 6 back or 7 on}, ret 4, 1 in al) */
#define FN_LOBBY_ARROW 0057b870
#define LOBBY_ARROW_PEOPLE 1u
#define LOBBY_ARROW_BACK 6u
#define ADDON_FLAGS 0xa15880u            /* a byte, 1: with the Trojans */
#define FN_LOBBY_TELL 0x57d300
/* cdecl (path, out): the GENERAL chunk of a save, with the seat of whoever saved it (0 the
 * first); and the reader of the PLAYERS chunk, which sets LOCAL_PLAYER (1 the first) */
#define FN_SAVE_GENERAL 004e6750
#define GENERAL_SEAT 0x83cu
#define FN_LOAD_PLAYERS 004f1430
#define LOCAL_PLAYER 0x7d2080u
#define MENU_EVENT_CLICK 3u
/* Goods (thiscall): a pile's need for one more unit (ECX the pile, EAX the score), and a producer's
 * goods to the nearest storage (ECX the sector of connected land, arg the pile, ret 4) */
#define FN_PILE_NEED 0041a760
#define FN_TO_STORAGE 0049d980
#define PILE_GOOD 0x44u                  /* bytes */
#define PILE_AMOUNT 0x45u
#define GOOD_BOARD 7u
#define GOOD_COAL 10u
#define GOOD_GOLD_BAR 14u
#define GOOD_IRON_BAR 20u
#define GOOD_STONE 32u
#define PILE_COMING 0x47u                /* carriers on their way with one */
#define PILE_FULL 8u
#define PILE_TAKEN 0x46u                 /* bytes: promised to carriers; what the pile is for */
#define PILE_KIND 0x48u
#define PILE_KIND_OUT 0u                 /* a producer's, one on the ground, a storage's; 1 a consumer's, 5 a building site's */
#define PILE_KIND_GROUND 3u
#define PILE_KIND_STORAGE 4u
#define OBJ_IS_PILE 0x10u                /* the byte at OBJ_CLASS */
#define OBJ_CLASS 0xau
/* What the scripts' Goods.Delete and Goods.AddPileEx do: takes goods nobody was promised out of a
 * pile (thiscall; number, ret 4); lays up to 8 down at the nearest free cell (x, y, good, number, ret 16) */
#define FN_PILE_TAKE 0x41a560u
#define FN_PILE_LAY 0x41b6f0u
/* the same as a function to replace; a pile's constructor from a save (ECX the pile, arg the stream, ret 4)
 * and its reader of the carriers' list (ECX the list): 8 entries of 4 bytes, then their number */
#define FN_LAY_GOODS 0041b6f0
#define FN_PILE_FROM_SAVE 00419d30
#define FN_PILE_USERS_READ 0041bc40
#define PILE_USERS 0x20u
#define PILES 0x68cf60u                  /* the latter's this */
/* the connected piece of land a cell is in, words; a piece's record, whose low 4 bits are its owner */
#define LAND_OF_CELL_PTR 0x681dfcu
#define LANDS 0x9040f8u
#define LAND_SIZE 20u
#define STORAGE 34u                      /* a building type */
#define PILE_BUILDING 0x52u              /* word: whose pile it is, 0 none */
#define BUILDING_ROLE 0x58u              /* its object; at ROLE_PILE_FOR in its table: (good) -> pile's id */
#define ROLE_PILE_FOR 0x38u
#define GOOD_BREAD 9u
#define GOOD_FISH 11u
#define GOOD_MEAT 24u
#define MINE_FIRST 14u                   /* building types: stone, iron, gold, coal, sulfur */
#define MINE_LAST 18u
#define SECTOR_WAITING 0x18cu            /* the buildings that wait, a queue for each good */
#define WAITING_SIZE 0x30u
#define WAITING_COUNT 0x2cu
/* SoundEngine: stdcall (engine, codec folder, rate, stereo, bits, voices for effects, streams) */
#define FN_SOUND_START 190010a8
/* The game's sound manager: thiscall (sound 1 to 108, volume, side 0 to 127, speed, looped), all 0 to 100 but
 * the side; it scales the volume by its own two settings. JOB_SOUNDS has 8 bytes for each list of figures
 * (S4_AnimListDefines): sound, chance in percent, the picture it falls on. */
#define FN_PLAY_SOUND 0x4f3680u
/* birds, butterflies: the animals' manager lets them loose, the effects' records move and draw them */
#define FN_LOOSE_GULLS 00417ae0
#define GULL_BLOCKS 0x158u              /* std::vector of x | y << 16, blocks of 16 cells: begin, end */
#define FN_GULL_CELL 0x416310u          /* thiscall (x, y): water a gull may start from */
#define FN_FLYING_EFFECT 004a2a90
#define EFFECT_X 0x2b8u
#define EFFECT_Y 0x2bcu
#define SOUND_MANAGER 0xa32a20u
#define SOUND_ENGINE 0xa32a14u          /* 0 without sound */
#define SOUND_EFFECTS 0x14u
#define SOUND_ALL 0x18u
#define JOB_SOUNDS 0x732f80u
#define LIST_DIGGER_DIGS 51u
#define LIST_PIONEER_DIGS 299u
/* cdecl (n): the menus' sound n, 2 the click every button of the column makes */
#define FN_MENU_SOUND 0x5723d0u
#define MENU_SOUND_CLICK 2u

/* the game loop (f_004c54a0) draws one frame, this = the loop; it keeps how long that took */
#define FN_DRAW_FRAME 004c6110
#define LOOP_FRAME_MS 8

/* GameRun::Run, one tick of the simulation (no arguments). The game's state object: its
 * tick at +0, the random generator's state at +0x2c and its call count at +0x30. The CRC
 * the update check sends, and the two sync trace rings: an index (negative: off), then
 * SYNC_RING_SIZE entries of a format string and five dwords from +8. */
#define FN_GAME_RUN 004e5030
#define GAME_STATE_PTR 0xa326c0u
#define GAME_TICK 0x0u
#define GAME_SEED 0x2cu
#define GAME_SEED_COUNT 0x30u
#define UPDATE_CRC 0x62c980u
/* when the players' random numbers, and their update checks, last differed (ms, 0 never) */
#define DESYNC_RANDOM 0x7b65e8u
#define DESYNC_UPDATE 0x7b65ecu
#define SYNC_RING_A_PTR 0x65d588u
#define SYNC_RING_B_PTR 0x65d58cu
#define SYNC_RING_SIZE 0x800u
#define SYNC_RING_ENTRY 0x18u

/* autosave.c: the save function (cdecl, a std::string by reference with NAME.exe; al 1 when it
 * worked), as the game's save event calls it at 0x4ca372, and the message it shows then (cdecl:
 * number, position, 1) */
#define FN_SAVE_GAME 0x4e5d10u
#define FN_SHOW_MESSAGE 0x4f5bb0u
#define MESSAGE_SAVED 0x7a5u
#define MESSAGE_SAVE_FAILED 0x9e4u

/* The wait for a player whose commands are missing (patches/s4/wait.c): names the player on the
 * screen, and after NotReadyKickDelay ms (20000, NETWORK section) removes them */
#define FN_NET_WAIT 00579750
/* May the next tick run: everybody's orders for it are there (thiscall, 1 takes them, ret 4). The
 * running game asks at two places, and reads its wish to leave only behind them. */
#define FN_NET_READY 00579640
#define NET_READY_ASKED 0x4c57f2u           /* return addresses of the two calls */
#define NET_READY_TAKEN 0x4c580au
#define GAME_LEAVE 0xbbu                    /* from the state at GAME_STATE_PTR */
#define NET_KICK_DELAY 0xa31b60u

/* ui_scale (patches/s4/uiscale.c). GfxEngine: the output size, the per-surface clip of the GUI
 * surfaces (cdecl, number) with its destination rectangles, RenderFrame, the minimap's picture
 * (its corner and the rectangle it is blitted to), SetWidthOfLeftGuiBorder (stdcall this, width).
 * GuiEngine: its event procedure (cdecl, event; code, two parameters, the second the pointer) */
#define GFX_SCREEN_W 0x18c38fd8u
#define GFX_SCREEN_H 0x18c38fdcu
#define FN_GFX_CLIP_GUI_SURFACE 18c08920
#define GFX_GUI_DEST 0x18c40b88u
#define GFX_GUI_SURFACES 14
#define FN_GFX_DRAW_GUI 18c08560          /* blits them; skips those that start off the screen */
#define FN_GFX_RENDER_FRAME 18c055c0
#define GFX_MINIMAP_CORNER 0x18c39070u
#define GFX_MINIMAP_RECT 0x18c40940u
#define MINIMAP_W 240
#define MINIMAP_H 160
#define FN_GFX_LEFT_BORDER 18c06db0
/* the renderer's viewport, thiscall (x, y, width, height), for the main view and the small one
 * (0x18c058ce); the engine object, whose +0x38 wraps the surface the landscape is kept and the
 * small view drawn in (the wrapper's +4, as its Blt 0x18c04600 uses it) */
#define FN_GFX_SET_VIEWPORT 18c0e910
#define GFX_ENGINE 0x18c664f4u
#define GFX_ENGINE_SCENE 0x38u
#define GFX_WRAPPED_SURFACE 4u
/* IGfxEngine::GetOutputWidth and GetOutputHeight (stdcall this); GuiEngine2.dll's own calls
 * keep its tooltips on the screen */
#define FN_GFX_OUTPUT_WIDTH 18c05e10
#define FN_GFX_OUTPUT_HEIGHT 18c05e20
#define GUI_ENGINE_BASE 0x18800000u
#define GUI_ENGINE_END 0x18900000u
#define FN_GUI_EVENT 18804b60
/* the map handler's test whether a screen point lies in the minimap (stdcall, point, out): it
 * subtracts the picture's corner (15,8) itself */
#define FN_MINIMAP_POINT 004c6690
/* the in-game GUI's event handler (object, event), and the event that tells it the screen: a
 * rectangle at +8. It places its boxes and the message window by that size */
#define FN_GAME_GUI_EVENT 0055f860
#define EVENT_SCREEN_SIZE 0x272u

/* panel.c: f_00561430 opens the side panel's boxes by the screen's height in ECX, tested at
 * 0x561566 (above 600: the box at 0,600, which ends at line 768) and 0x56161c (above 768: the
 * box at 0,768 with the small view, which ends at 1024). At the hook the flags of the first
 * test are set; the height stays at [esp+0x70] for the message window. */
#define HOOK_PANEL_BOXES 00561570
#define PANEL_BOXES_MORE 0x56161cu      /* above 600: the second test */
#define PANEL_BOXES_NONE 0x561576u      /* up to 600: both boxes closed */
#define PANEL_FIRST_BOX_END 768
#define PANEL_LAST_BOX_END 1024
#define PANEL_SHORT_HEIGHT 600
/* the small view in screen pixels (y with the window's origin), as EnableCameraWindow keeps it;
 * RenderFrame draws the view while the width is above 0 (0x18c05889) */
#define CAMERA_X 0x18c39040u
#define CAMERA_Y 0x18c39044u
#define CAMERA_W 0x18c39048u
#define CAMERA_H 0x18c3904cu
/* what the small view shows: a settler by its number and its own id, else a place on the map */
#define CAMERA_OBJECT 0xa18262u
#define CAMERA_OBJECT_ID 0xa18264u
#define CAMERA_PLACE_X 0xa1826cu
#define CAMERA_PLACE_Y 0xa18270u
#define CAMERA_SIZE 0x66177cu            /* a triangle's size there: 10, 24 or 48 */
#define FN_CAMERA_POSITION 18c07d90      /* stdcall: engine, x, y of the view's corner on the map, in pixels */
#define IMP_CAMERA_SIZE 0x5c11b8u        /* stdcall: engine, size in 16.16 */
#define GAME_GFX 0xa32a08u
/* the numbers (words) of what is selected */
#define SELECTION_BEGIN 0x794c0cu
#define SELECTION_END 0x794c10u
#define SELECTION 0x794c08u              /* the vector of ids itself; its insert (thiscall: where, how many, what, ret 12) */
#define SELECTION_MOST 100u
#define FN_SELECTION_INSERT 0x41e3f0u
/* What the left button does on the map: a state (0 none, 4 placing a building) and that building. FN_UNSELECT and
 * FN_SELECTED, which tells the GUI, are thiscall without arguments. */
#define MAP_MODE 0x794b98u
#define MAP_MODE_STATE 0x50u
#define MAP_MODE_BUILDING 0x10u
#define MAP_MODE_PLACING 4u
#define FN_UNSELECT 0x4b0240u
#define FN_SELECTED 004b0320
/* events of the game's own: 0x18 bytes, posted stdcall (engine, event) */
#define EVENT_ENGINE 0xa32a10u
#define IMP_EVENT_VTABLE 0x5c10a8u
#define IMP_EVENT_SEND 0x5c10a4u
#define EVENT_NOTHING_SELECTED 0x25bu    /* 0, 0: the page from before comes back */
#define EVENT_PLACE_BUILDING 0x1b5u      /* 0, which */

/* panel_scroll (panel.c). The column's dialogs by type, which is also their GUI surface's
 * number: 2 the menu boxes (some 399 wide), 3 the boxes beside them, 4 the statistics, 5 the
 * small view's box, 6 the tab rows, 8 a button at its edge. Below the minimap's dialog they
 * scroll. GuiEngine keeps its open dialog per type (0 none, else the dialog's index + 1). */
#define PANEL_TYPES 0x17cu
#define PANEL_W 210
#define PANEL_TOP 210
#define GUI_OPEN_DIALOGS 0x18811ac4u
#define GUI_DIALOG_TYPES 17u
/* GfxEngine's GUI surfaces, per number: the rectangle in GUI lines (left, top, right, bottom,
 * then a dword), the source rectangle and a byte "shown"; f_18c08560 blits each shown one whose
 * left and top lie on the screen. The engine's +0x3c wraps the back buffer they go to. */
#define GFX_GUI_RECT 0x18c40a68u
#define GFX_GUI_RECT_SIZE 20u
#define GFX_GUI_SRC 0x18c40d60u
#define GFX_GUI_SHOWN 0x18c40d50u
#define GFX_ENGINE_BACK 0x3cu
#define GFX_ENGINE_GUI 0x110u            /* the wrappers of the GUI surfaces, 4 bytes each */
#define GUI_TOOLTIP_SURFACE 10u         /* GuiEngine's tooltip, put by the pointer */
/* f_18c08a40 makes the GUI surfaces for a game from the table at 0x18c33470, 0x1c bytes each: width
 * and height for the classes up to 800x600, up to 1024x768 and larger, then the lowest class that
 * gets one; the class by width or height (0x18c08b17) */
#define FN_GFX_MAKE_GUI_SURFACES 18c08a40
#define GFX_GUI_SIZES 0x18c33470u
#define GFX_GUI_SIZE_ENTRY 0x1cu
#define GFX_GUI_SIZE_LARGEST 16u
#define GFX_GUI_NEEDS 0x18u
/* RenderFrame draws the small view only while the engine has GUI surface 13 (its +0x144,
 * 0x18c05875), which the table makes 210x256 for the largest class and 2x2 for none before;
 * no dialog of the set shows it */
#define GFX_VIEW_SURFACE 13u
/* GuiEngine's events: code, wParam, lParam. The pointer's codes have it in lParam (x in the low
 * word), the wheel's its delta in wParam's high word, a move MK_LBUTTON in wParam. */
#define GUI_EV_WPARAM 4u
#define GUI_EV_POINTER 8u
#define GUI_EV_MOVE 5u
#define GUI_EV_LEFT_DOWN 7u
#define GUI_EV_LEFT_UP 8u
#define GUI_EV_RIGHT_DOWN 9u
#define GUI_EV_RIGHT_UP 10u
#define GUI_EV_WHEEL 14u
#define GUI_EV_TICK 21u                 /* every 100 ms (f_004eab90) */
#define MK_LBUTTON 1u

/* EconomyAI's constructor of the task that builds one building (this in ECX, ret 0x14), and
 * the fields it leaves unset although code reads them (0x19806900, 0x198066c9, 0x19806915,
 * 0x198060dd) */
#define FN_ECO_BUILDING_TASK 19805f90
#define ECO_TASK_RESULT 0x5cu
#define ECO_TASK_STATE 0x60u
#define ECO_TASK_RETRIES 0x68u
#define ECO_TASK_COUNTDOWN 0x6cu

/* The computer player: its start with every game, the test of one enemy building as a target
 * (ret 8), the agent that attacks (docs/game-notes.md, "Advantages of the computer players") */
#define FN_AI_START 0050aed0
#define FN_AI_TARGET 005108a0
#define FN_ATTACK_FIND 005038e0
#define FN_ATTACK_FIND_ANY 0x5038e0u
#define FN_ATTACK_TURN 00504020
#define FN_ATTACK_NEAR 00503e60          /* (squad, how far, out: a tower's id) */
#define FN_ATTACK_SEND 00503b00          /* (how many squads, 0 four of five), 1 in al: they march, ret 4 */
#define FN_ATTACK_BACK 00503750          /* (player who attacked, how many squads), only while the attack waits, ret 8 */
#define FN_ATTACK_ARRIVED 0x503cf0u     /* squads there, 0 none left, -1 on the way */
#define FN_ATTACK_RELEASE 0x503d50u     /* sends the squads with an order home, ret 4 */
#define FN_ATTACK_RESET 0x5037d0u
#define ATTACK_AI 0x24u
#define ATTACK_STATE 0x28u
#define ATTACK_FIGHTERS 0x2cu
#define ATTACK_NEXT 0x34u               /* the AI's clock from which it may attack again */
#define ATTACK_CHANCE 0x38u             /* of 65536, every turn */
#define ATTACK_TARGET 0x3cu             /* the tower's id */
#define ATTACK_X 0x48u
#define ATTACK_Y 0x4cu
#define AI_FIGHTING_SQUADS 0xccu
#define AI_HOME_X 0xf8u
#define AI_HOME_Y 0xfcu
#define AI_LAND 0x104u
#define AI_TARGETS 0x5b0u               /* how many the attack chooses from */
#define AI_TARGET_LISTS 0x420u          /* three lists, the count at +4 */
#define AI_TARGET_LIST_SIZE 0x18cu
#define ARMY_STRENGTH 0x7d89b0u         /* of all soldiers of a player, 88 bytes each */
#define ARMY_SIZE 88u
#define AI_TARGETS_FIRST 0x5c0u         /* 12 bytes each: the building's id, its uid, what the list is sorted by */
/* each player's settings, the third a pointer to those of his attacks: dwords, 0 whether any, 1 the first after so many
 * minutes, 2 how many of a hundred are raids by one squad, 3 and 4 the strength needed in percent of the enemy's */
#define AI_SETTINGS 0x805f48u
#define AI_SETTINGS_SIZE 380u
#define AI_SETTINGS_ATTACK 8u
#define SQUAD_MARCH 3u
#define SQUAD_FIGHT 4u
#define SQUAD_MEMBERS 0x10u             /* a list, the unit's id first, the next at +0x10 */
#define SQUAD_VT_GOAL 0x2cu             /* in its vtable: (place) sets where the walk ends, ret 4 */
#define SQUAD_STEP 0x35u                /* a byte: what it does now */
#define SQUAD_STEP_NEXT 0x36u           /* a byte: the step after the walk */
#define SQUAD_IS 0x37u                  /* a byte: 2 on the way, 5 there, 1 idle */
#define SQUAD_STEP_WALK 0x66u
#define SQUAD_STEP_THERE 6u
#define SQUAD_IS_WALKING 2u
#define MAP_OBJECTS 0x738a4cu
#define OBJECT_BUILDING 0xcu
#define MAP_SIZE 0x6829a8u
#define MAP_AREAS 0x9a4124u
#define AREA_LAND 0x9040fcu

/* Friend and foe (patches/s4/peace.c). Built once at a game's start (al 1), read live by soldiers,
 * ships, towers and spells: per player (1 the first) a team, 0 none, and masks of friends and
 * enemies, bit player - 1. */
#define FN_TEAMS_BUILT 00518470
#define TEAMS 0x8076dcu
#define FOG 0x66063cu                   /* what the player here sees: an object, held by the game's own terms */
#define FOG_ANEW 0x4eu                  /* a byte: whose land it sees is worked out again with the next round */
#define FRIENDS 0x807700u
/* the game's own way to teams: all forgotten, one player's set (cdecl, player, team 1 to 8), then built */
#define FN_TEAMS_FORGET 0x5183a0u
#define FN_TEAM_SET 0x5183e0u
#define FN_TEAMS_BUILD 0x518470u
#define ENEMIES 0x807724u
/* The end of a game. The state holds whether it is won and by which team; the lowest bit of a
 * player's scrambled dword at PLAYER_LOST tells that he is beaten. The two checks are those of the
 * maps' scripts: whoever has no manned tower is beaten (cdecl, no arguments), and the last team wins
 * (cdecl, two texts, 0 the usual ones). A script stops asking once a team has won. */
#define GAME_WON 0x34u
#define GAME_WINNER 0x38u
#define PLAYER_LOST 0x7d1b64u
#define PLAYER_LOST_SIZE 0x90u
#define PLAYER_LOST_KEY 0x536034cfu
#define PLAYER_ACTIVE 0x7d19dcu
#define STATISTICS_CLOSED 0x79f3c4u
#define FN_PLAYERS_LOST_CHECK 0x4850b0u
#define FN_GAME_END_CHECK 0x485230u
#define FN_WITHOUT_TOWER 0x485090u          /* cdecl, a player */
#define FOG_REVEAL_METHOD 0x28u             /* thiscall, 1 shows the whole map, 0 no longer */
#define VIEW_WON_DIALOG 0x2cu               /* -1 closed */
#define IMP_GUI_CLOSE_DIALOG 0x5c12b4u
/* How strong each team is in every 16x16 fields of the map, and around them: 9 words, all and then
 * by team. Towers and soldiers first look there whether an enemy can be near. Each object is counted
 * at a place, negative while it is not, by its kind's weight: settlers, buildings, 1 for vehicles. */
#define FN_TARGET_FITS 0047b570          /* thiscall (unit, number of its target): may it still be attacked? */
#define FN_STRENGTH_ADD 0x51be00u           /* cdecl, block x, y, player, weight */
#define STRENGTH_PLACE 0x9b8cacu
#define STRENGTH_SETTLER 0x9b8b90u
#define STRENGTH_BUILDING 0x9a4174u
/* a soldier looks for an enemy tower beside him, and within 20 fields (cdecl, player first): these
 * and the check of a running attack go by the team, not by the masks */
#define FN_TOWER_BESIDE 0045f230
#define FN_TOWER_NEAR 0045f320
#define FN_ATTACK_CHECK 00503a90
#define FN_ATTACK_CHECK_ANY 0x503a90u
/* The players, 0x30 bytes each: people, color, name (wide string: text, length), who plays, takes part */
#define PLAYER_COUNT 0x7d207cu
#define PLAYER_SIZE 0x30u
#define PLAYER_PEOPLE 0x7d19b4u
#define PLAYER_START_X 4u                /* from there: the cell this player begins at; in the save, too */
#define PLAYER_START_Y 8u
/* The Dark Tribe's attack, thiscall, ret 8: 1 looks for a target among the players of a mask, 1 the first */
#define FN_DARK_ATTACK_TURN 00502bc0
#define DARK_ATTACK_FOES 0x2cu
#define AI_TICK 0x7d8950u
#define PEOPLE_DARK_TRIBE 3u
#define PEOPLE_TROJANS 4u
#define PEOPLE_ANY 5u
/* The computer players: an object with the eight at +0x10; FN_AI_ADD_ANY makes one where none is (thiscall, player). A
 * group of theirs takes a unit in (thiscall, its id, flags, ret 8; 0 in eax: no). */
#define AI_MAIN 0x7d8fe0u
#define AI_MAIN_ON 4u                    /* a byte */
#define AI_MAIN_PLAYERS 0xcu             /* and 4 for each, 1 the first */
#define FN_AI_ADD_ANY 0050b020
#define FN_AI_REMOVE 0x50b050u           /* the same way */
#define FN_AI_TAKE_IN 00514870
#define FN_AI_LOSES 0x515490u           /* cdecl (a unit's id): out of its group, as if it had died */
#define FN_AI_TURN 0050afc0              /* all of them, every tick */
#define FN_AI_EVENT 0050b0f0             /* (what, and three more, ret 0x10) */
/* An order on its way (thiscall, the event, ret 4): a computer player's every computer queues for itself, as all work it
 * out, a person's goes to the others, who count how many came. With its turn it gets to the first method of ORDER_TAKER. */
#define FN_ORDER_OUT 0057a050
#define ORDER_TAKER 0x651514u
#define ORDER_TAKER_FIRST 0x1389u        /* numbers of orders it takes */
#define ORDER_TAKER_LAST 0x13bcu
#define FN_AI_IS_COMPUTER 0050b0c0       /* thiscall (player), ret 4: whether the eight hold one for him */
/* whether a building may stand there (thiscall: x, y, player, which, how, ret 0x14), more than 0: yes */
#define FN_CAN_BUILD 00427610
#define BUILDING_DARK_FIRST 49u          /* the Dark Tribe's own: mushroom farm, temple, fortress */
#define BUILDING_DARK_LAST 51u
#define BUILDING_TEMPLE 50u
#define BUILDING_FORTRESS 51u
#define BUILDING_MANAKOPTER 80u
/* A building site's role (ECX) as it begins and at each of its turns (the building, ret 4), and a building that gets its
 * own role (ECX the building). Its state: 6 to 8 shut the ground, wait until nobody stands there and end it. */
#define FN_SITE_BEGINS 0042cee0
#define FN_SITE_TURN 0042b3c0
#define FN_SITE_ENDS 0041f3d0
#define FN_SITE_STOPS 0042c3f0           /* thiscall, ECX its role: the player's button stops it or has it go on */
/* (player) ret 4: the temple his farmers carry their mana to, the first of his list, else his first fortress; an id or
 * 0. A site at the front would keep them all waiting. The lists are linked by a half-word of the buildings. */
#define FN_MAIN_TEMPLE 0048ee00
#define FN_FIRST_BUILDING 0x426020u      /* ECX 0x6e4f80 (player, type), ret 8: an id or 0 */
#define BUILDINGS 0x6e4f80u
#define OBJ_NEXT 0x2au
/* (base) ret 4: a turn of a Dark Tribe's computer player; it gives up with the temple it began with */
#define FN_DARK_AI_TURN 0050d8e0
#define DARK_AI_PLAYER 0xcu
#define DARK_AI_TEMPLE 0x2acu            /* id, type */
/* FN_CAN_BUILD for the Dark Tribe: ECX BUILDINGS (x, y, player, type, how), ret 20; below 1 none can stand there. The
 * ground it wants is a bit for each cell, 32 to a row, the highest the first. */
#define FN_DARK_CAN_BUILD 00427e30
#define DARK_HOUSES 0x6c0880u            /* + 848 * type: two signed bytes from the door to the first cell */
#define HOUSE_SIZE 848u
#define HOUSE_GROUND 0x2e4u              /* begin, end: what it stands on; at 0x2d4 with what builders dig around it */
#define LAND_TAKEN 0x5fu                 /* of LAND_FLAGS with LAND_DARK: what must not be there */
#define LAND_BLOCKED 1u                  /* by a tree or a stone itself */
#define GROUNDS 0x6829a0u                /* four bytes for each cell: its height, what ground it is */
#define FN_NEW_BUILDING 0x424750u        /* ECX BUILDINGS (x, y, player, type, 1 a site), ret 20: its id or 0 */
#define GROUND_OBJECTS 0x6829a4u         /* a half-word for each cell: the tree, stone or plant standing there */
#define FN_TAKE_AWAY 0x4105e0u            /* ECX TREES (x, y, 0), ret 12: what stands there, many cells may share it */
#define TREE_REACH 0x962fu               /* +8 * kind in TREES: two bytes, how many rings it marks with LAND_BESIDE */
#define RINGS 0x66e5bcu                  /* a word every 4: the cells up to there; each with its x and y, two bytes of 4 */
#define RING_CELLS 0x66e6ecu
#define TREES 0x682a38u
#define FN_NEAREST_TREE 00410740         /* ECX TREES (x, y, rings, where its x and y go), ret 20: its id or 0 */
#define CLASS_TREE 0x20u
#define LAND_BESIDE 0x40u                /* beside one */
#define ROLE_BUILDING 0x6u               /* of a house's role, a word: which */
#define SITE_STATE 0x18cu                /* a byte */
#define SITE_DONE 0x19cu                 /* steps worked, all of them, 0x1fffe / all, steps shown */
#define SITE_ALL 0x1a0u
#define SITE_PART 0x1a4u
#define SITE_SHOWN 0x1acu
#define OBJ_WORKING 0x1000u              /* of OBJ_STATE: the player has not stopped it */
#define FN_PAY_MANA 0x4b7800u            /* cdecl (player, how much): whether he had it */
#define SETTLER_GARDENER 52u
#define SETTLER_SHAMAN 54u
/* block x, y (16 cells each): a cell of free grass? and who asks (both thiscall) */
#define FN_FREE_GRASS 00416190
#define FN_ANIMALS_OUT 00417980
#define OBJECT_KIND 0xcu                 /* a word: which settler, which building */
#define PLAYER_COLOR 0x7d19c4u
#define PLAYER_NAME 0x7d19ccu
#define PLAYER_NAME_LENGTH 0x7d19d0u
#define PLAYER_KIND 0x7d19d8u
#define PLAYER_ACTIVE 0x7d19dcu
/* stdcall (GfxEngine, color, out: three dwords red, green, blue) */
#define IMP_PLAYER_COLOR 0x5c1190u
#define GFX_ENGINE_PTR 0xa32a08u
/* The PLAYERS chunk's writer, as its reader stdcall (object, stream). A stream's methods, stdcall
 * with it first: read a dword, write a dword; a reading one has its size, start and position */
#define FN_SAVE_PLAYERS 004f14b0
#define STREAM_READ_DWORD 0x8u
#define STREAM_WRITE_DWORD 0x14u
#define STREAM_SIZE 0x8u
#define STREAM_START 0xcu
#define STREAM_AT 0x10u
/* Orders: sent by one computer (stdcall, ECX the network manager), carried out on all in the same
 * tick (stdcall): number, two dwords, the sending player as a byte. 0x13b5 is free. */
#define FN_SEND_ORDER 0x57c980u
#define NETWORK_MANAGER_PTR 0xa32a38u
#define FN_ORDER 004b7bb0
#define ORDER_VTABLE_PTR 0x5c10acu
#define ORDER_NUMBER 0x4u
#define ORDER_FIRST 0x8u
#define ORDER_SECOND 0xcu
#define ORDER_LIST 0x18u                 /* the units' ids, a word each, and how many bytes */
#define ORDER_LIST_BYTES 0x1cu
#define ORDER_SENDER 0x1eu
#define ORDER_SIZE 0x28u
#define ORDER_DIPLOMACY 0x13b5u
#define ORDER_MOVE 0x1396u               /* y << 16 | x, 0, and the units */
#define ORDER_BUILD 0x13a1u              /* which building, y << 16 | x */
/* a building's id << 16 | which settler, how many more; from 10000 on that many, less 10000 */
#define ORDER_TRAIN 0x13b7u
/* The Dark Temple's role: what is still to be made for each of its slots, a slot's settler, the mana it costs */
#define VT_TEMPLE_ROLE 0x5c540cu
#define TEMPLE_QUEUE 0x180u
#define TEMPLE_COSTS 0x72c32cu           /* a pointer for each slot */
#define TEMPLE_COST_MANA 8u
/* mana of a player, hidden under a key */
#define PLAYER_MANA 0x7d1b6cu
#define PLAYER_MANA_SIZE 0x90u
#define PLAYER_MANA_KEY 0x27356334u

/* The side panel's pages by their place in the GUI set; an open dialog's number is one more */
#define GUI_ENGINE 0xa32a0cu
#define IMP_GUI_PICTURE 0x5c1294u        /* dialog, control, picture, 0 */
#define TABS_HOUSES 3u
#define TABS_SETTLERS 4u
#define BOX_HOUSES 9u                    /* the houses of the first kind */
#define BOX_FIND 0x1du
#define BOX_TRAINING 0x1eu               /* specialists */
#define BOX_LIST 0x1fu                   /* all settlers */
#define BOX_SPECIALISTS 0x2cu            /* selected ones */
#define BOX_SOLDIERS 0x2du
#define MENU_TYPE 2u                     /* the type those boxes share */
/* a picture of the GUI by number (thiscall: out, number, ret 8): its head (words width and height, a byte 0x20 at 8 when
 * not packed, pixels from 12) and its 256 colors; a text by number (thiscall, ret 4) */
#define FN_GUI_PICTURE 00585e30
#define PIC_ANY_PACKED 776u
#define PIC_MANA 503u
#define FN_GAME_TEXT 004f5620
/* Writes a page's numbers from its table. Houses: 16 bytes each, which, finished, sites, costs. Specialists: 24 bytes each,
 * which, here, ordered, tool there, tools; then the free carriers and whether any can be made. */
#define FN_HOUSES_NUMBERS 00554920
#define FN_HOUSES_COST 00554a50         /* cdecl (row, none): what the house under the mouse costs, 0 for none */
#define HOUSES_TABLE 0x793fb4u
#define HOUSES_ROWS 10u
#define FARM_BUTTON 0x17bu               /* the woodcutter's, and its building */
#define FARM_STAND_IN 1u
#define HOUSES_COST 0x18bu               /* the boards' picture and their number */
#define HOUSES_COST_TEXT 0x18eu
#define FN_TRAINING_NUMBERS 00567a40
#define TRAINING_TABLE 0x794110u
#define TRAINING_ROWS 6u
#define TRAINING_FREE 0x7941a0u
#define TRAINING_CAN 0x7941a4u
#define TRAINING_CARRIERS 0x4edu         /* their picture */
#define FN_LIST_NUMBERS 00568260
#define LIST_BEDS 0x54au
#define LIST_BEDS_TEXT 0x54cu
/* of those selected, 12 bytes for each kind: health, what is missing, how many */
#define FN_SPECIALISTS_NUMBERS 0052dbb0
#define SPECIALISTS_TABLE 0x794558u
#define FN_SOLDIERS_NUMBERS 0052d170
#define SOLDIERS_LEADER 0x794a94u
#define SOLDIERS_PRIEST 0x794aa0u
#define SETTLER_HEALTH 0x72e14au         /* the most of each kind: a byte every 44, 70 kinds for each people */
#define SETTLER_KINDS 70u
#define OBJ_HEALTH 0x21u
/* EventEngine's SendAMessage, stdcall (engine, event) */
#define FN_EVENT_SEND 18401265
#define EVENT_HOUSE_CHOSEN 0x1e6u        /* 0, which */
#define EVENT_TRAIN 0x1e1u               /* which settler, how many more, 0 none at all */
#define EVENT_FIND 0x1b9u                /* which settler */

/* a click on a house: the building's role, then its window (building, whether it is a new one) */
#define FN_TEMPLE_CLICKED 0042e8e0
#define FN_MUSHROOM_FARM_CLICKED 0042e190
#define FN_EYE_CATCHER_CLICKED 0042fb40
#define FN_HOUSE_PICTURE 005706b0        /* people, type: the large picture */
#define FN_HOUSE_NAME 00571a90           /* people, type: a text */
#define BOX_HOUSE 0xfu                   /* houses without work */
#define HOUSE_TEAR_DOWN 0x1d2u

#endif

/* The living map (world.c). GfxEngine: the object pass (0 the main view, 1 the small one), the
 * queue of sprites with its count and flush, and the draw of one of its entries. */
#define FN_DRAW_OBJECTS 18c11bb0
#define OBJECT_PASS 0x18c11bb0u
#define OBJECT_PASS_SIZE 0x3fa0u
#define FN_QUEUE_SPRITE 18c0c510

/* where f_18c0b5c0 (the frame's figures) and f_18c0bcb0 (kept pictures) unpack one into a cache page, where each
 * goes on after it, and what they have put down for it: page and bytes a row, size, data, 16-bit palette */
#define HOOK_UNPACK_FIGURE 18c0b745
#define UNPACKED_FIGURE 0x18c0bb11u
#define HOOK_UNPACK_KEPT 18c0be9a
#define UNPACKED_KEPT 0x18c0c266u
#define UNPACK_TO 0x18c40e84u
#define UNPACK_PITCH 0x18c40ea0u
#define UNPACK_WIDTH 0x18c40e40u
#define UNPACK_HEIGHT 0x18c40e8cu
#define UNPACK_FROM 0x18c60f08u
#define UNPACK_PALETTE 0x18c40e4cu
#define MARK_QUEUED 0x18c0bd70u           /* returns here for a tree, plant or stone, and for a border post or the ball of a building ground */
#define MARK_QUEUED_DIM 0x18c0c2c9u       /* the same at the fog's edge */
#define EFFECT_QUEUED 0x18c0b5b4u         /* returns here for an effect, a settler and an animal */
#define EFFECT_BY 0x18c0bd2bu             /* and that one here, for an effect or an animal */
#define OBJECT_DRAWS 0x18c09f30u          /* the function that draws an object there; a post comes from 0x18c0a2c0 */
#define OBJECT_DRAWS_SIZE 0x390u
#define OBJECT_DRAW_PTR 0x18c76740u       /* to that function, cdecl (light 0 to 0x3f, x and y in 16.16, info) */
#define FOG_LIGHT 0x18c793dcu             /* the light for a cell's darkness: 8 bytes for each, 128 rows by 8 for a phase */
#define FOG_PHASE 0x18ca11f8u
#define FN_FLUSH_SPRITES 18c0c320
#define FN_DRAW_SPRITE 18c03df0
#define SPRITE_QUEUE_N 0x18c40e58u
#define GFX_ENGINE_SCENE 0x38u
/* the next frame draws the landscape anew and measures its way from here: the view's cell it is measured from, and the
 * last frame's (f_18c230f0) */
#define LANDSCAPE_ANEW 0x18c3906bu
#define LANDSCAPE_FROM_X 0x18ca07ecu
#define LANDSCAPE_FROM_Y 0x18ca08c4u
#define LANDSCAPE_LAST_X 0x18c76780u
#define LANDSCAPE_LAST_Y 0x18c7677cu
/* the map's elements (4 bytes: height, ground, light, darkness of the fog in the low 6 bits, 0 seen), its width, and the
 * view: cell size (16.16), first cell, pixels into it, left border, size, height factor */
#define MAP_CELLS 0x18c3900cu
#define MAP_WIDTH 0x18c39008u
/* the engine's own note of the same cells; it is told dark land cell by cell, bit 0x40 of a cell's third byte */
#define FN_GFX_MAP 18c02050
#define FN_GFX_DARK 0x18c02280u
#define GFX_CELLS 0x18c3b6bcu
#define GFX_CELLS_WIDTH 0x18c3b6b4u
/* S4_Main: a byte for each cell (MAP_SIZE to a row), 4 dark land */
#define FN_MAKE_DARK 0048f330            /* thiscall (x, y, a square or seven), without a look at the edges */
#define LAND_FLAGS 0x681cf0u
/* a byte for each cell, too: what is in the ground or the water. 1 to 15 fish are caught from land up to two cells
 * away (f_004385c0), one less with each catch; from 0x10 on it is ore, by its high four bits */
#define TREASURE_PTR 0x681e0cu
#define LAND_DARK 4u
#define CELL_W 0x18c38ff8u
#define CELL_H 0x18c38ffcu
#define VIEW_X 0x18c39014u
#define VIEW_Y 0x18c39018u
#define VIEW_OFF_X 0x18c3901cu
#define VIEW_OFF_Y 0x18c39020u
#define VIEW_LEFT 0x18c39028u
#define VIEW_W 0x18c38fd8u
#define VIEW_H 0x18c38fdcu
#define HEIGHT_FACTOR 0x18c3a508u
/* S4_Main: the picture of an object (ECX its number, EAX an SGfxObjectInfo), and the objects */
#define FN_OBJECT_INFO 00476d00
/* of that info: a second picture, how it is drawn (0x10 a thing that stays), whether at all */
#define INFO_OVER 0x16u
#define INFO_KIND 0x2c8u
#define INFO_SHOWN 0x2cau
/* any picture of the scenery, set 5 of Gfx: thiscall (info, job, frame, direction from 1), ret 16; its frames (job), ret 4 */
#define GFX_MANAGER 0xa32a1cu
/* files of Gfx, for game_picture: a people's follow its number */
#define SCENERY_FILE 5
#define BUILDING_FILES 10
#define SETTLER_FILES 20
#define VEHICLE_FILES 30
#define FN_SCENERY_PICTURE 0x5864e0u
#define FN_SCENERY_FRAMES 0x5860c0u
#define TREE_FRAME 0x24u
#define TREE_JOB 0x26u                   /* 11 for each kind: 4 on full grown, two below it young, above it felled */
#define TREE_STATE 0x49                 /* 3: full-grown */
#define VT_TREE 0x5c2e44u
#define VT_DECO 0x5c25a4u
#define VT_PILE 0x5c3a80u
#define VT_SETTLER 0x5c8238u
#define VT_LAND_ANIMAL 0x5c3558u
#define VT_BUILDING 0x5c464cu
#define VT_PLANT 0x5c2a5cu
#define VT_HIVE 0x5c27c4u
#define VT_MUSHROOM 0x5c2910u
#define VT_SHADOW_HERB 0x5c2ba8u
#define VT_STONE 0x5c2cf4u
/* CFerryShip, CShip, CTransportShip, CWarShip and its four peoples */
#define VT_SHIPS {0x5ca328u, 0x5ca4e4u, 0x5ca698u, 0x5cb250u, 0x5cb34cu, 0x5cb448u, 0x5cb544u, 0x5cb640u}
#define OBJ_TYPE 0xcu
#define OBJ_NUMBER 0x8u                  /* a word: its place in MAP_OBJECTS */
#define OBJ_STATE 0x14u
#define OBJ_CHOSEN 0x200u                /* selected; with OBJ_CHOSEN_OTHER set the next bit instead */
#define OBJ_CHOSEN_OTHER 0x4000u
#define OBJ_ROLE 0x58u
#define OBJ_FINISHED 0x10000u            /* of a building: no site any more */
#define OBJ_PLACE 0x18u                  /* y << 16 | x */
#define OBJ_PLAYER 0x20u                 /* in the high nibble */
/* The Manacopter: made thiscall (its number, x, y, player, ...), moved on with each step (thiscall). It carries who stands within
 * three cells of it and was told to get in, a list of 12 bytes each, and lets all out at once (cdecl: its number). */
#define VT_COPTER 0x5cbbe4u
#define FN_COPTER_NEW 0046f6c0
#define FN_COPTER_STEP 0046fec0
#define FN_COPTER_FLY 0x46ec00u          /* thiscall (x, y) */
#define FN_COPTER_OUT 0x508730u
#define FN_GET_IN 0x5086a0u              /* cdecl (who, into which) */
#define FN_UNDER_MOUSE 004aed70          /* thiscall (x, y of the cell): who stands there and may be chosen, or 0 */
#define COPTER_STATE 0x50u               /* 1 on its way */
#define COPTER_LIST 0x64u                /* and its end */
#define VT_FARM_ROLE 0x5c4908u           /* the mushroom farm's */
#define FN_WORKER_LOST 0041cf10          /* thiscall (the building, who), ECX its role: empty, for roles that do not mind */
#define FN_FARM_WAITS 0x42a630u          /* thiscall (the building): it has no worker and waits for one */
#define FARM_WORKER 0x8u                 /* a word */
#define FN_ROLE_STEP 00459020            /* thiscall (the settler, the step), ECX his role: takes the next step of his job */
#define ROLE_GETS_IN 0x18                /* states, at 4 of the role */
#define ROLE_STOPS 0x11
#define ROLE_VEHICLE 0x20u               /* a word: which */
#define OBJ_NUMBER 0x8u                  /* a word: its place in MAP_OBJECTS */
#define OBJ_ABOARD 0x8000u               /* of OBJ_STATE: in a vehicle */
#define OBJ_CHOSEN_BY_CLICK 0x2000u      /* of OBJ_STATE: the mouse may choose it */
/* in the frame of the object pass (EBP) while it asks for an object: its column and row */
#define PASS_COLUMN 0x2cu
#define PASS_ROW 0x18u
/* GfxEngine's own waves, a sprite for a cell of water (cdecl) */
#define FN_DRAW_WAVE 18c09110
/* two layers of object numbers, a uint16 for each cell: what stands and walks, what lies below */
#define MAP_LAYER_UPPER 0x18c39054u
#define MAP_LAYER_LOWER 0x18c39058u
