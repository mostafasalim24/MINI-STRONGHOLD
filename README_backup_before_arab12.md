# MINI-STRONGHOLD
# open RUN_GAME_ENGLISH.bat and play

## Cinematic intro

The game opens with the supplied cinematic `assets/videos/intro.mp4`, played
automatically at the current display size. The original H.264 video and AAC
audio are decoded directly by Windows Media Foundation, so the asset is not
transcoded or duplicated. The picture keeps its 16:9 aspect ratio and is
letterboxed on other window shapes.

- **Enter** or **Esc** skips the intro immediately and goes straight to the main menu.
- When the video ends normally it also goes straight to the main menu; the intro never replays during the session.
- If the file is missing or cannot be decoded, the game skips it gracefully and still opens the menu.
- The intro follows full-screen and windowed launch modes, and all existing menu, options and gameplay behavior is unchanged.

## Main menu

The game opens on the **Kings of Mesopotamia** main menu, drawn from the supplied
reference artwork. The artwork keeps its original proportions at every window size
(aspect-fit letterboxing, never stretched).

- **New Game** - opens the game-mode screen: Campaign, Custom Battle or Tutorial.
- **Load Game** - opens the saved-campaign screen with the autosave summary and every unlocked mission.
- **Campaign** - pick any unlocked mission (the Tutorial is on this screen too).
- **Custom Battle** - choose a rival lord, map, difficulty and enemy unit types.
- **Multiplayer** - shown for completeness; not available in this build.
- **Options** - sound, display, graphics and cheats.
- **Credits** - production credits.
- **Exit Game** - leave the game (settings and campaign progress are saved).

Use the mouse, or Up/Down + Enter, to select an entry. Press **H** for the help pages.
Hovering an entry lights it with a warm gold glow; the design of the artwork is unchanged.

## Controls

- **Mouse / Up / Down / Enter** - menu navigation and selection.
- **O** - options during a mission; the same panel also contains **Quit to main menu**.
- **H** - help pages.
- **F11** - toggle full-screen / windowed.
- **Esc** - step back one screen (closes options, help or advisor panels first).

## Display

The main menu is rendered at the real window resolution with aspect-fit scaling, so
1080p, 1440p, 4K and non-16:9 windows all keep the artwork undistorted. The Options
screen can switch between windowed and full-screen and pick the 1080p, 1440p or 4K
window size. All other screens keep the game's classic layout.

## Building

`RUN_GAME_ENGLISH.bat` compiles both `stronghold_game_english.cpp` and
`video_intro.cpp` with the MSYS2 UCRT64 compiler. The video module uses the Media
Foundation libraries that are part of Windows (`mfplat`, `mfreadwrite`, `mfuuid`,
`ole32`); no separate codec pack or player is required.
