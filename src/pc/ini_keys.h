// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef INI_KEYS_H
#define INI_KEYS_H

// Save order. NUMBER: target, default, min, max, read rule, save rule,
// description. CHOICE: target, default index, read rule, description, names
// array, names. TEXT: target buffer, default, length limit, description. BIND:
// PS button bit, default keyboard name, default gamepad name.
// clang-format off
#define PORT_INI_KEYS(NUMBER, CHOICE, TEXT, BIND) \
    NUMBER(scale, g_IniScale, 5, 1, 8, SCALE, SAVE, "Set the integer output scale. max selects the highest scale that fits the screen.") \
    NUMBER(fullscreen, g_Fullscreen, 0, 0, 1, BOOL, DESKTOP, "Start in borderless fullscreen on desktop.") \
    CHOICE(aspect, g_Aspect, 0, LOG_DEFAULT, "Set the picture shape inside the window. auto follows the window or screen.", g_AspectNames, "auto", "4:3", "16:10", "16:9", "21:9", "2.39:1", "32:9") \
    CHOICE(voice, g_VoiceSet, 0, VOICE, "Choose PS1 English, Japanese, or PSP English. Extra sets require clips under voice/.", g_VoiceSetNames, "ps1", "jp", "psp") \
    CHOICE(language, g_LangNext, 0, DEFAULT, "Choose English, Ukrainian, or Spanish (needs lang/es/) at the next start.", language_names, "en", "uk", "es") \
    CHOICE(buttons, g_ButtonPick, -1, DEFAULT, "Choose menu button marks. auto follows the gamepad.", g_ButtonSetNames, "switch", "xbox", "psx") \
    CHOICE(menu_confirm, g_MenuConfirm, 0, CONFIRM, "Choose the menu confirm button. east is right, south is bottom, and auto follows the gamepad.", g_MenuConfirmNames, "auto", "east", "south") \
    NUMBER(stick_dpad, g_StickDpad, 1, 0, 1, BOOL, SAVE, "Use the left stick as an eight-direction D-pad in the game and menus.") \
    NUMBER(stick_dead, g_StickDead, 35, 5, 90, CLAMP, SAVE, "Set the left stick dead zone in percent.") \
    NUMBER(look_stick_range_px, g_LookRange, 48, 0, 120, CLAMP, SAVE, "Set the right stick camera travel in game pixels. 0 disables it.") \
    NUMBER(look_stick_dead, g_LookDead, 20, 5, 90, CLAMP, SAVE, "Set the right stick dead zone in percent.") \
    NUMBER(touch_size, g_TouchSize, 100, 60, 130, CLAMP, SAVE, "Set the size of the touch buttons in percent. Android only.") \
    NUMBER(touch_opacity, g_TouchOpacity, 50, 10, 100, CLAMP, SAVE, "Set how solid the touch buttons are in percent. Android only.") \
    NUMBER(second_screen, g_SecondScreen, 1, 0, 1, BOOL, SAVE, "Show the map and the hero status on the second screen. Android only.") \
    CHOICE(second_screen_items, g_SecondItems, 0, DEFAULT, "What a tap on an item of the second screen does: pocket puts it in the Pocket, use uses it at once and turns the Pocket off. Android only.", second_items_names, "pocket", "use") \
    CHOICE(pad_letters, g_PadLetters, 0, DEFAULT, "The button letters of the built-in pad: found by itself (auto), A on the right (nintendo) or A at the bottom (xbox). Applies at the next start. Android only.", pad_letters_names, "auto", "nintendo", "xbox") \
    NUMBER(map_hero_pulse, g_MapHeroPulse, 1, 0, 1, BOOL, SAVE, "Pulse a ring around the hero's room on the port map.") \
    NUMBER(map_hero_pulse_period, g_MapHeroPeriod, 47, 16, 240, CLAMP, SAVE, "Set the map ring pulse period in frames.") \
    CHOICE(rumble, g_RumbleEnabled, 2, RUMBLE, "Vibrate on HP loss (damage), also on sound effects by their distance (sound), or not at all (off).", rumble_names, "off", "damage", "sound") \
    NUMBER(rumble_strength, g_RumbleStrength, 100, 0, 100, CLAMP, SAVE, "Set vibration strength in percent.") \
    NUMBER(rumble_min, g_RumbleMin, 1, 0, 100, CLAMP, SAVE, "Set the weakest vibration that is still sent, in percent of full motor power.") \
    NUMBER(rumble_max, g_RumbleMax, 7, 0, 100, CLAMP, SAVE, "Set the strongest vibration, in percent of full motor power.") \
    NUMBER(rumble_distance, g_RumbleDistance, 100, 0, 200, CLAMP, SAVE, "Set how fast the sound rumble fades with the distance of its source, in percent. 0 does not fade, 200 fades twice as fast.") \
    NUMBER(rumble_texture, g_RumbleTexture, 1, 0, 1, BOOL, SAVE, "Set the feel of the sound rumble. 1 is fine ticks whose rhythm follows the sound (low sounds slow and heavy, high sounds fast and light), 0 is the old steady hum.") \
    NUMBER(rumble_balance, g_RumbleBalance, 0, -50, 50, CLAMP, SAVE, "Balance vibration in steps of 5 percent. Negative favours left, positive favours right. Switch only: PC gamepads have a heavy and a light motor, not a left and a right one.") \
    CHOICE(sound_mode, g_SoundMode, 0, LOG_DEFAULT, "Force stereo or mono, or follow the original game's save rules.", sound_modes, "stereo", "mono", "save") \
    CHOICE(stereo_pan, g_StereoPan, 0, LOG_DEFAULT, "Use wide-aware sound effect panning or the original PS1 panning.", stereo_pans, "strong", "ps1") \
    NUMBER(own_pan_depth, g_OwnPanDepth, 50, 0, 100, CLAMP, SAVE, "Set how much the player's own sounds pan by the player's screen X in strong pan, in percent. 0 is centred, 50 lets the far side fall linearly to about -6 dB at the screen edge, 100 is the full strong pan.") \
    NUMBER(music_menu_volume, g_RoomMix.menu, 60, 0, 100, CLAMP, SAVE, "Music volume in the pause, status and port menus, in percent.") \
    NUMBER(music_map_volume, g_RoomMix.map, 80, 0, 100, CLAMP, SAVE, "Music volume on the full map, in percent.") \
    NUMBER(music_save_volume, g_RoomMix.save, 60, 0, 100, CLAMP, SAVE, "Music volume in save rooms, in percent.") \
    NUMBER(music_teleport_volume, g_RoomMix.teleport, 60, 0, 100, CLAMP, SAVE, "Music volume in teleport rooms, in percent.") \
    NUMBER(teleport_music, g_RoomMix.teleport_music, 1, 0, 1, BOOL, SAVE, "Play the music in teleport rooms. 0 is silent there.") \
    NUMBER(music_muffle, g_RoomMix.muffle, 1, 0, 1, BOOL, SAVE, "Muffle the music in save rooms, teleport rooms and menus, and half on the full map.") \
    NUMBER(room_reverb, g_RoomMix.reverb, 40, 0, 100, CLAMP, SAVE, "Room reverb on all sound in save and teleport rooms, in percent. 0 is off.") \
    NUMBER(audio_swap_lr, Psyz_AudioSwapLR, 0, 0, 1, BOOL, SAVE, "Diagnostic: swap the left and right audio channels of all sound and music.") \
    NUMBER(music_volume, g_MusicVolume, 100, 0, 100, CLAMP, SAVE, "Volume of all music (disc, enhanced files, Saturn librarian), in percent. It multiplies the music_*_volume keys. 0 is off.") \
    NUMBER(sfx_volume, Psyz_AudioSfxVolume, 100, 0, 100, CLAMP, SAVE, "Volume of sound effects and voices, voice lines from the disc included, in percent.") \
    NUMBER(audio_balance, Psyz_AudioBalance, 0, -50, 50, CLAMP, SAVE, "Output balance in steps of 5. Negative boosts the left output channel, positive the right, up to +6 dB at 50; the other channel is unchanged. Acts after audio_swap_lr.") \
    NUMBER(debug_audio_haptic, g_DebugAudioHaptic, 0, 0, 1, ONE, SAVE, "Show SFX level meters and sound source marks. Only 1 enables them.") \
    NUMBER(dev_keys, g_DevKeys, 0, 0, 1, ONE, SAVE, "PC developer keys: F2 castle map, F5 reload the room, Shift+F5 the stage and the room. Only 1 enables them.") \
    BIND(l2, 0, "W", "lefttrigger") \
    BIND(r2, 1, "E", "righttrigger") \
    BIND(l1, 2, "Q", "leftshoulder") \
    BIND(r1, 3, "R", "rightshoulder") \
    BIND(triangle, 4, "S", "y") \
    BIND(circle, 5, "D", "b") \
    BIND(cross, 6, "X", "a") \
    BIND(square, 7, "Z", "x") \
    BIND(select, 8, "Backspace", "back") \
    BIND(l3, 9, "1", "leftstick") \
    BIND(r3, 10, "2", "rightstick") \
    BIND(start, 11, "Return", "start") \
    BIND(up, 12, "Up", "dpup") \
    BIND(right, 13, "Right", "dpright") \
    BIND(down, 14, "Down", "dpdown") \
    BIND(left, 15, "Left", "dpleft") \
    CHOICE(jp_cards, g_JpCards, 0, LOG_DEFAULT, "Keep all US items plus the two JP familiar cards, use JP placements, or use only the US relics.", g_JpCardsNames, "extra", "jp", "off") \
    CHOICE(relic_toggle, g_RelicToggle, 0, LOG_DEFAULT, "Use the modern relic switch picture or the original ON/OFF picture.", relic_toggle_names, "modern", "stock") \
    NUMBER(relic_hint, g_RelicHint, 1, 0, 1, BOOL, SAVE, "Describe each new relic in its pick-up banner.") \
    TEXT(spawn, g_IniSpawn, "", 47, "Start at a named test point such as np3-stage15-door. Leave empty for a normal start.") \
    NUMBER(cheat_refill, g_Cheat.refill, 0, 0, 2, SESSION, SAVE, "Keep HP, MP, and hearts full. 2: on until restart.") \
    NUMBER(cheat_invincible, g_Cheat.invincible, 0, 0, 2, SESSION, SAVE, "Prevent damage from hits. 2: on until restart.") \
    NUMBER(cheat_walls, g_Cheat.walls, 0, 0, 2, SESSION, SAVE, "Pass through walls as mist without draining MP or ending mist form. 2: on until restart.") \
    NUMBER(cheat_items, g_Cheat.items, 0, 0, 2, SESSION, SAVE, "Grant all available weapons, items, and relics. The save can keep them. 2: on until restart.") \
    NUMBER(cheat_map, g_Cheat.map, 0, 0, 2, SESSION, SAVE, "Reveal both castle maps. The save can keep them. 2: on until restart.") \
    NUMBER(cheat_max_level, g_Cheat.maxLevel, 0, 0, 2, SESSION, SAVE, "Raise Alucard and every familiar to level 99 in each game. The save can keep it. 2: on until restart.") \
    NUMBER(cheat_luck, g_Cheat.stat[STAT_LCK], 0, 0, 2, SESSION, SAVE, "Set Alucard's total luck to 999. The base stat and the save do not change. 2: on until restart.") \
    NUMBER(cheat_hp, g_Cheat.hp, 0, 0, 2, SESSION, SAVE, "Keep HP full. A single hit above the maximum can still kill. 2: on until restart.") \
    NUMBER(cheat_mp, g_Cheat.mp, 0, 0, 2, SESSION, SAVE, "Keep MP full. 2: on until restart.") \
    NUMBER(cheat_hearts, g_Cheat.hearts, 0, 0, 2, SESSION, SAVE, "Keep hearts full. 2: on until restart.") \
    NUMBER(cheat_stats, g_Cheat.stats, 0, 0, 2, SESSION, SAVE, "Set all four total stats to 999. The base stats and the save do not change. 2: on until restart.") \
    NUMBER(cheat_str, g_Cheat.stat[STAT_STR], 0, 0, 2, SESSION, SAVE, "Set the total strength to 999. The base stat and the save do not change. 2: on until restart.") \
    NUMBER(cheat_con, g_Cheat.stat[STAT_CON], 0, 0, 2, SESSION, SAVE, "Set the total constitution to 999. The base stat and the save do not change. 2: on until restart.") \
    NUMBER(cheat_int, g_Cheat.stat[STAT_INT], 0, 0, 2, SESSION, SAVE, "Set the total intelligence to 999. The base stat and the save do not change. 2: on until restart.") \
    NUMBER(cheat_alucard_level, g_Cheat.alucardLevel, 0, 0, 2, SESSION, SAVE, "Raise Alucard to level 99 in each game. The save can keep it. 2: on until restart.") \
    NUMBER(cheat_familiar_level, g_Cheat.familiarLevel, 0, 0, 2, SESSION, SAVE, "Raise every familiar to level 99 in each game. The save can keep it. 2: on until restart.") \
    CHOICE(cheat_gold_mult, g_Cheat.goldMult, 0, LOG_DEFAULT, "Multiply the gold you pick up. Selling does not change.", g_GoldMultNames, "x1", "x2", "x5", "x10") \
    CHOICE(cheat_exp_mult, g_Cheat.expMult, 0, LOG_DEFAULT, "Multiply Alucard's experience for each enemy.", g_ExpMultNames, "x1", "x2", "x5", "x10") \
    CHOICE(cheat_familiar_exp_mult, g_Cheat.familiarExpMult, 0, LOG_DEFAULT, "Multiply the experience of the active familiar, also when Alucard is at level 99.", g_FamiliarExpMultNames, "x1", "x2", "x5", "x10") \
    NUMBER(cheat_skip_prologue, g_Cheat.skipPrologue, 0, 0, 1, BOOL, SAVE, "Start a new game as Alucard at the castle gate.") \
    NUMBER(controller_background, g_BackgroundInput, 1, 0, 1, BOOL, SAVE, "Accept gamepad input while the window lacks focus.") \
    NUMBER(warp_map, g_WarpMapPick, 1, 0, 1, BOOL, SAVE, "Choose warp destinations on the map instead of cycling through rooms.") \
    NUMBER(editor, g_EditorOn, 0, 0, 1, BOOL, SAVE, "Serve the tile editor without a password on port 8080. Use a trusted network.") \
    NUMBER(ftp_server, g_FtpOn, 0, 0, 1, BOOL, SAVE, "Run an FTP server while the game runs. It serves the whole SD card (on PC the game folder) without a password. Off by default; turn it on only on a network you trust.") \
    NUMBER(ftp_port, g_FtpPort, 5000, 1, 65535, CLAMP, SAVE, "Set the FTP server port. If another server already uses it, the game's FTP server does not start.") \
    NUMBER(minimap, g_Minimap, 0, 0, 1, BOOL, SAVE, "Show explored rooms in a corner minimap during play.") \
    CHOICE(minimap_size, g_MinimapSize, 3, DEFAULT, "Minimap size in map cells, width x height.", minimap_size_names, "5x3", "4x4", "7x5", "11x7") \
    CHOICE(minimap_look, g_MinimapLook, 0, DEFAULT, "What the minimap shows: classic, the map of the game; painted, the rooms of the painted castle map. A program built without the painted map shows the classic one.", minimap_look_names, "classic", "painted") \
    NUMBER(minimap_x, g_MinimapX, -4, -400, 400, CLAMP, SAVE, "Move the minimap from the top right corner. Negative is left.") \
    NUMBER(minimap_y, g_MinimapY, 2, -400, 400, CLAMP, SAVE, "Move the minimap from the top right corner. Positive is down.") \
    NUMBER(minimap_hints, g_MinimapHints, 1, 0, 1, BOOL, SAVE, "Mark the map hint pins on the minimap.") \
    NUMBER(minimap_v2, g_MinimapV2, 1, 0, 1, BOOL, SAVE, "Internal: the minimap defaults of this file are up to date.") \
    CHOICE(castle_map, g_CastleMapLook, 1, DEFAULT, "The picture of the castle map: classic (the original), or a painted one: living tiles, engraving, ink, silhouette, parchment. A program built without the painted map shows the classic one.", castle_map_names, "classic", "living", "engraving", "ink", "silhouette", "parchment") \
    NUMBER(overlay, g_OverlayOn, 0, 0, 1, BOOL, SAVE, "Show the stage, room, map cell, and cheat status.") \
    NUMBER(music_overlay, g_MusicOverlayOn, 0, 0, 1, BOOL, SAVE, "Show the playing music and its source in the bottom row.") \
    NUMBER(fps, g_FpsOn, 0, 0, 1, BOOL, SAVE, "Show frames per second.") \
    NUMBER(auto_recording, g_AutoRecord, 0, 0, 1, BOOL, SAVE, "Record input to recordings/rec1.bin at startup and keep four recordings.") \
    NUMBER(hd_textures, g_HdTextures, 1, 0, 1, BOOL, SAVE, "Replace original pictures with HD textures when available.") \
    NUMBER(hd_movies, g_HdMovies, 1, 0, 1, BOOL, SAVE, "Play the remastered HD movies when their files are there. 0 plays the original PS1 movies. Acts at the next movie.") \
    CHOICE(movie_filter, g_MovieFilter, 0, DEFAULT, "The screen shader of the movies: game is the one of shader, off shows them clean, or one of the built-in shaders. A filtered movie has the 240 lines of the game.", movie_filter_names, "game", "off", "scanlines", "lcd", "zfast", "easymode", "geom") \
    NUMBER(hd_dump, g_HdDump, 0, 0, 1, BOOL, SAVE, "Write sampled pictures to data/textures/dump/. This slows the game.") \
    NUMBER(hd_stats, g_HdStats, 0, 0, 1, BOOL, SAVE, "Log HD and frame statistics every two seconds and show HD counts with fps enabled.") \
    CHOICE(shader, Psyz_Shader, 0, DEFAULT, "Draw the game picture through a retro screen shader: off, scan lines, LCD grid, CRT (zfast, Easymode, Geom), or the RetroArch presets of shader_preset. HD textures are drawn at the game's own resolution while a shader is on.", shader_names, "off", "scanlines", "lcd", "zfast", "easymode", "geom", "retroarch") \
    TEXT(shader_preset, g_ShaderPreset, "", 200, "The RetroArch .glslp preset of shader = retroarch, a path under the shaders folder. Empty: none.") \
    TEXT(shader_preset2, g_ShaderPreset2, "", 200, "A second preset that runs on top of shader_preset. Empty: none.") \
    TEXT(shader_params, g_ShaderParams, "", 900, "Changed parameters of the presets as ID=value;ID=value. The port menu writes it.") \
    NUMBER(shader_curve, Psyz_ShaderCurve, 100, 0, 200, CLAMP, SAVE, "How much the CRT Geom shader bends the picture, in percent. 0 is flat.") \
    CHOICE(portraits, g_Portraits, 0, DEFAULT, "Character portraits: auto shows the HD ones, and the original PS1 ones while a RetroArch preset is on.", portrait_names, "auto", "hd", "ps1") \
    NUMBER(perf_log, g_PerfLog, 0, 0, 2, CLAMP, SAVE, "Write slow frames with their phase times, a summary every 5 seconds and room load times to logs/perf.log (2 MB, then logs/perf.prev.log). 2: also the GPU time of each pass, which costs frame time. The Switch default is 1.") \
    NUMBER(gl_finish, g_GlFinish, 1, 0, 1, BOOL, SAVE, "Switch only: wait for the GPU (glFinish) before each frame is shown, while the frames are short enough for it. 0 never waits: the CPU goes on while the GPU draws; it can add input delay.") \
    CHOICE(music_source, g_MusicFiles, 0, DEFAULT, "Play disc audio or use matching MP3 and FLAC tracks from music/ when available. alternative: the Harmony of Despair arrangements in music/hd/, other tracks as enhanced.", music_names, "original", "enhanced", "alternative") \
    NUMBER(music_files, g_MusicFiles, 0, 0, 1, BOOL, LEGACY, "Read the legacy music_source setting as 0 for original or 1 for enhanced.") \
    NUMBER(room_patch_builtin, g_RoomPatchBuiltin, 1, 0, 1, BOOL, SAVE, "Apply the room changes that are built into the program (tiles and entity places from data/patches/ of the source). 0 shows the stock rooms. Read once at start: a change at run time acts after a restart. A room_patch.json file next to sotn.ini applies on top in both cases.") \
    NUMBER(room_stitch, g_RoomStitch, 0, 0, 2, CLAMP, SAVE, "Join side-by-side rooms of the same height into one wide room. 1 joins only the pairs of the list (built-in pairs and stitch_pairs.json next to sotn.ini), 2 joins every pair with a room one screen wide whose picture goes on in the other room (a test). A stage takes the value when it loads; a change in the port menu loads the stage again at the same place when the menu closes.") \
    NUMBER(room_edge_fade, g_RoomEdgeFade, 1, 0, 1, BOOL, SAVE, "Fade wide room edges to black instead of drawing the older edge fill.") \
    NUMBER(room_edge, g_RoomEdge, 0, 0, 3, CLAMP, SAVE, "Fill the wide screen beside a room narrower than the screen. 0 is black (room_edge_fade decides the old look), 1 continues the room's own edge tiles into darkness, 2 shows the darkened next room where it uses the same tiles and otherwise as 1, 3 shows the next room undarkened to the screen edge where its art joins the room (a table of map rows) and otherwise as 1. room_fill = 1 replaces this value by 3 in a room one map cell wide.") \
    NUMBER(room_fill, g_RoomFill, 0, 0, 1, BOOL, SAVE, "Fill the sides of a room one map cell wide, of any height, as room_edge 3: each map row shows the next room where its art joins the room (a table of map rows), and the room's own edge tiles into darkness elsewhere. 1 wins over room_edge 0 to 2 in such a room; a wider room keeps room_edge. 0 leaves room_edge alone.") \
    NUMBER(room_fill_dim, g_RoomFillDim, 50, 0, 100, CLAMP, SAVE, "Make the side strips of room_edge 1 to 3 and room_fill darker, in percent of the way to black. 0 is the look before this key, 100 is black. A band whose art joins the room with no seam is not darkened.") \
    NUMBER(room_slide, g_RoomSlide, 0, 0, 1, BOOL, SAVE, "Wide view only: a walk through the left or right edge into the next room shows no fade to black. The view slides to the new room and the room that was left stays beside it, drawn from its tiles and darkened step by step. Only between two rooms of the same height and the same tile set; every other room change keeps the fade (a boss room, a save or loading room, a teleport, a stage door, a room change up or down). The objects of the room that was left are not drawn.") \
    NUMBER(room_slide_time, g_RoomSlideTime, 800, 300, 1500, CLAMP, SAVE, "The time of the room_slide view move, in milliseconds.") \
    NUMBER(room_fog, g_RoomFog, 1, 0, 1, BOOL, SAVE, "16:9 view only: in a room one map cell wide the room's own corridor goes on at the sides into darkness and moving fog, with ash in the air. Only the picture changes. While this is on it replaces the side fill settings in such rooms, and room_slide does not act there.") \
    NUMBER(room_light, g_RoomLight, 1, 0, 1, BOOL, SAVE, "Candle, torch and lamp light: the flames of a room light its walls, and the room between them is darker. Only the picture changes. A room without a light is dark too.") \
    NUMBER(room_fill_damage, g_RoomFillDamage, 1, 0, 1, BOOL, SAVE, "Draw small dark marks (cracks, chips, stains) over the side strips that repeat the room's own edge tiles, so the copies look less alike. 0 shows the plain tiles.") \
    NUMBER(elevator_front_ornaments, g_ElevatorFront, 1, 0, 1, BOOL, SAVE, "Draw the Alchemy Laboratory elevator lattice in front of the lift and player.") \
    NUMBER(dithering, g_Dithering, 1, 0, 1, BOOL, SAVE, "PS1 dithering, the fine dot pattern on color gradients in the light and fog, and the dots painted into the Underground Garden ground. 0 turns it off: they are then smooth. Acts at once.") \
    NUMBER(sharp_3d, g_Sharp3d, 0, 0, 1, BOOL, SAVE, "Draw the save room crystal and coffin at the window's resolution. No effect under a screen shader or when the window has no more pixels than the game picture. Acts at once.") \
    CHOICE(hud_style, g_HudStyle, 1, DEFAULT, "Alucard's HUD: classic is the PS1 one, without the Pocket icon; improved is the one of the port.", hud_style_names, "classic", "improved") \
    NUMBER(hud_liquid_motion, g_HudLiquidSim, 1, 0, 1, BOOL, SAVE, "Animate the hearts liquid in the HUD.") \
    NUMBER(glass_fx, g_GlassFx, 1, 0, 1, BOOL, SAVE, "Draw the Marble Gallery clock glass with reflected windows, dirt and moving glare. 0 shows the original glass sprites.") \
    NUMBER(skip_cd_rooms, g_SkipCdRooms, 0, 0, 1, BOOL, SAVE, "Skip the CD loading corridor between areas.") \
    NUMBER(title_menu, g_TitleMenu, 1, 0, 1, BOOL, SAVE, "Show the Saturn-style menu after START on the title screen. 0 starts at once, as the original.") \
    NUMBER(show_loading_text, g_ShowLoadingText, 0, 0, 1, BOOL, SAVE, "Show the loading text and logo while a stage loads.") \
    CHOICE(balance_set, g_BalanceSet, 0, DEFAULT, "Base balance set. Custom toggles keep this set for all other rules.", balance_sets, "port", "ps1", "saturn") \
    NUMBER(balance_toggles, g_BalanceToggles, -1, -1, 8388607, CLAMP, SAVE, "Custom Saturn rules: bit Bn-1 for each development-menu toggle. -1 uses the set defaults.") \
    NUMBER(saturn_balance, legacy_balance, -1, 0, 1, BOOL, LEGACY, "Read the C184 balance setting as 0 for PS1 or 1 for Saturn when balance_set is absent.") \
    NUMBER(quick_item, g_QuickEnabled, 1, 0, 1, BOOL, SAVE, "Enable the Pocket item slot on the Equip screen.") \
    NUMBER(easy_spells, g_EasySpells, 1, 0, 2, CLAMP, SAVE, "Cast spells with the easy_spells_button held and one more button. 0: off. 1: sold spells only after you learn them. 2: all spells from the start.") \
    CHOICE(easy_spells_button, g_EasyButton, 7, DEFAULT, "The button held for easy spells, named by its action. A combo that uses this button takes the Pocket button instead. Alucard only.", easy_button_names, "right_hand", "left_hand", "jump", "backdash", "wolf", "mist", "bat", "pocket") \
    CHOICE(bestiary, g_BestiaryMode, 0, DEFAULT, "The bestiary in the Start menu. buy: 1000 gold once at the librarian. start: there from the start. original: the librarian's free list only.", bestiary_names, "buy", "start", "original") \
    CHOICE(equip_sort_hand, g_EquipSortHand, 0, DEFAULT, "Sort the hand equipment list. Manual preserves the saved order.", equip_sort_hand_names, "manual", "type", "name", "attack", "defense") \
    CHOICE(equip_sort_body, g_EquipSortBody, 0, DEFAULT, "Sort the body equipment list. Manual preserves the saved order.", equip_sort_body_names, "manual", "name", "attack", "defense") \
    NUMBER(equip_sort_hand_reverse, g_EquipSortHandRev, 0, 0, 1, BOOL, SAVE, "Reverse the hand list sort: Name from Z, Attack and Defense from the lowest, Type from the last category. R3 on the Equip screen flips it; Select and a new sort reset it.") \
    NUMBER(equip_sort_body_reverse, g_EquipSortBodyRev, 0, 0, 1, BOOL, SAVE, "Reverse the body list sort: Name from Z, Attack and Defense from the lowest. R3 on the Equip screen flips it; Select and a new sort reset it.") \
    NUMBER(dialogue_skip, g_DialogSkip, 0, 0, 1, BOOL, SAVE, "Let Start fast-forward dialogue and Cross reveal or advance each box.") \
    CHOICE(maria_boss, g_MariaBoss, 1, DEFAULT, "The Maria scene in the Castle Center for Alucard: off plays the PS1 scene, psp the PSP fight. Read when the area loads.", maria_boss_names, "off", "psp") \
    NUMBER(no_pause, g_NoPause, 0, 0, 1, BOOL, SAVE, "No freeze for the Life Max Up, Heart Max Up, level up and relic words. The words still show, one after the other.") \
    NUMBER(prologue_fast_forward, g_PrologueFF, 1, 0, 1, BOOL, SAVE, "Let holding Cross run the prologue text scroll four times faster.") \
    NUMBER(menu_fill_screen, g_MenuFill, 1, 0, 1, BOOL, SAVE, "Fill the wide screen with the pause, status, and equip menus.") \
    NUMBER(glitch_ring, g_GlitchRing, 0, 0, 1, BOOL, SAVE, "Keep the last frames in memory for visual bug reports. L3 (F8 on PC) saves them as PNGs with frames.json in recordings/glitch_*/.") \
    NUMBER(input_overlay, g_InputOverlay, 0, 0, 1, BOOL, SAVE, "Show pressed gamepad and PS1 buttons in the lower left corner.") \
    NUMBER(album_ring_fps, g_AlbumRingFps, 30, 0, 60, CLAMP, SAVE, "Set the glitch ring rate in frames per second. 0 turns the ring off.") \
    NUMBER(album_ring_secs, g_AlbumRingSecs, 7, 1, 30, CLAMP, SAVE, "Set how many seconds of frames the glitch ring keeps, within the memory limit.") \
    NUMBER(album_ring_home, g_AlbumRingHome, 0, 0, 1, BOOL, SAVE, "Save the glitch ring to a new recordings/glitch_*/ folder when the Switch HOME menu opens.") \
    NUMBER(rewind, g_Rewind, 1, 0, 1, BOOL, SAVE, "Keep the last 30 seconds of play for rewind. 0 saves a VRAM read and a state compare every second. Read at start. The Switch default is 0.") \
    NUMBER(log_sync, g_LogSync, 0, 0, 1, BOOL, SAVE, "Write every sotn.log line at once, sync the file to the SD card every second and on room changes, and log every button. 0 buffers the log, which is faster.")

// clang-format on

#define INI_NUMBER_DEFAULT(key, target, def, ...) INI_DEFAULT_##key = def,
#define INI_CHOICE_DEFAULT(key, target, def, ...) INI_DEFAULT_##key = def,
#define INI_SKIP_DEFAULT(...)
enum {
    PORT_INI_KEYS(INI_NUMBER_DEFAULT, INI_CHOICE_DEFAULT, INI_SKIP_DEFAULT,
                  INI_SKIP_DEFAULT)
};
#undef INI_NUMBER_DEFAULT
#undef INI_CHOICE_DEFAULT
#undef INI_SKIP_DEFAULT

extern int g_EquipSortHand, g_EquipSortBody;
extern int g_EquipSortHandRev, g_EquipSortBodyRev;
extern int g_SecondScreen, g_SecondItems, g_PadLetters;
extern int g_Minimap, g_MinimapSize, g_MinimapX, g_MinimapY, g_MinimapHints;
extern int g_MinimapLook;
extern int g_Rewind, g_LogSync;
extern int g_InputOverlay;
extern int g_TitleMenu;
extern int g_NoPause;
extern int g_IniScale; // 0 before an INI or CLI option sets the scale
// One key a menu row can edit: its variable, its limits and, for a choice, the
// value names (max + 1 of them). Not for text, key binding or legacy keys.
typedef struct {
    int* number;
    const char* const* names; // NULL: a number or a toggle
    int min, max;
    int session; // a cheat: 0 off, 1 on, 2 on until the program closes
} PortIniMenuKey;
int PortIni_Find(const char* name, PortIniMenuKey* out); // 1: found
int PortIni_Denied(const char* name); // 1: no file may set it (menu.json)
void PortIni_Load(const char* path);
// Defaults from the "defaults" section of menu.json (docs/MENU_JSON.md).
// LoadDefaults reads and checks them (view: MJ_PC or MJ_SWITCH). Load applies
// them under sotn.ini; ApplyDefaults is also for a run that reads no ini.
const char* PortIni_CheckDefault(const char* name, const char* value);
void PortIni_LoadDefaults(const char* path, int view, const char* builtin,
                          int builtin_len);
void PortIni_ApplyDefaults(void);
void PortMenu_LoadIniDefaults(void); // port_menu.c: LoadDefaults of menu.json
void PortIni_Save(void);  // __SWITCH__: a thread writes the file
void PortIni_Flush(void); // waits for that write
void PortIni_Shutdown(void);  // ends the thread; a later Save writes itself
void PortIni_CrashWait(void); // Flush for the crash handler, 200 ms at most
extern int g_IniLocked;       // bench.c: PortIni_Save does nothing

#endif
