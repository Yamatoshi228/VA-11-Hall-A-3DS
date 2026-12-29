# VA-11 Hall-A for Nintendo 3DS

An unofficial fan port of **VA-11 Hall-A: Cyberpunk Bartender Action** to the Nintendo 3DS family. The bar and the characters are on the top screen; you mix drinks, use Jill's phone and pick songs on the touch screen.

[На русском](README.ru.md) · [How to build it](BUILDING.md) · [Notes for developers](docs/DEVELOPERS.md)

> **You need your own copy of the PC game.** There is no game data here and no ready-made `.cia`. A script on your PC turns your copy of the game into the 3DS version.

## What works

* The whole story: the prologue, Anna's chapter, days 1 to 19, the credits, all six endings and New Game Plus
* Mixing with the game's own rules: ice, aging, blending, big drinks and orders of two drinks
* The apartment: Jill's phone and its apps, the shop, decorations, and bills to pay
* The jukebox with song preview, and both music players
* The recipe book, a log of past lines, 24 save slots and trophies
* English, plus Russian if you have a translated copy of the game

Jill's reaction to one shop item, the shoulder massager, is left out. The item still has its effect in the story.

## What you need

* The PC version of VA-11 Hall-A (the folder with `data.win` and `scripts` in it)
* A Windows PC with about 3 GB of free space
* A 3DS or 2DS with custom firmware, and about 250 MB free on its SD card
* For sound: the console's DSP firmware dumped to `sdmc:/3ds/dspfirm.cdc` (the DSP1 homebrew does this)

## Build and install

1. Set up the free tools once: devkitPro, Python and Pillow. [BUILDING.md](BUILDING.md) goes through it step by step.
2. Download this page's files (**Code → Download ZIP**) and unpack them into a folder with no spaces in its path, for example `C:\va11ds`.
3. Open PowerShell in that folder and run this, with the path to your own game:

   ```powershell
   powershell -ExecutionPolicy Bypass -File build.ps1 -Game "C:\Program Files (x86)\Steam\steamapps\common\VA-11 HALL-A"
   ```

4. After a few minutes the folder `out` holds the result:
   * `va11ds.3dsx`: copy it to `/3ds/` on the SD card and start it from the Homebrew Launcher
   * `va11ds.cia`: install it with FBI (this file is only made if you added two extra tools, see BUILDING.md)

The script only reads your game's folder and never changes it. **Keep the finished files to yourself: they contain the game.**

## Controls

| Button | What it does |
|---|---|
| Touch, or D-pad + **A** | choose, mix, continue the talk |
| **B** | back |
| **Y** (in the bar) | small music player, once the jukebox is set |
| **SELECT** or **Up** | past lines, during a talk |
| **START** | back to the title screen |

## Troubleshooting

| Problem | What to do |
|---|---|
| "there is no data.win" | Give the folder the game is installed in. In Steam: right-click the game → Manage → Browse local files. |
| "folder with a space in its path" | Move this project to a short path such as `C:\va11ds`. |
| No sound on the console | Dump the DSP firmware (see "What you need"). |
| No `.cia` in `out` | Put `bannertool.exe` and `makerom.exe` into a folder named `bin`, then build again. |
| Something looks wrong or crashes | [Open an issue](../../issues) with your console model, the day in the game and what you pressed. Please don't attach game files. |

## State of the port

The game's rules (drinks, story, endings, shop) are checked automatically against the PC game's own code, and 59 complete playthroughs with different choices run in the tests. The app itself was tested in the Azahar emulator, and earlier builds were played on a real 3DS. Nobody has reported a complete playthrough on a real console yet, so save often.

## Credits and rights

VA-11 Hall-A is made by **Sukeban Games** and published by **Ysbryd Games**. Please [buy the game](https://store.steampowered.com/app/447530/) and support them.

This is an independent fan project. It is not affiliated with or approved by Sukeban Games, Ysbryd Games or Nintendo. All names, characters, pictures and music belong to their owners. If you hold those rights and want something changed or removed, please open an issue.

The libraries it uses are listed in [THIRD_PARTY.md](THIRD_PARTY.md). The code was written with the help of Claude, an AI assistant.
