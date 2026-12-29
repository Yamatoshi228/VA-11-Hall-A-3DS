# How to build it (Windows)

You do steps 1 to 3 once. After that, step 4 is all you need.

## 1. devkitPro (builds 3DS apps)

1. Download the installer from [devkitPro's releases](https://github.com/devkitPro/installer/releases) and run it. Keep the folder `C:\devkitPro` and choose **3DS Development**.
2. Open **devkitPro MSYS2** from the Start menu and run:

   ```
   pacman -S 3ds-dev 3ds-libvorbisidec 3ds-libogg
   ```

## 2. Python (reads your game)

1. Install Python 3 from [python.org](https://www.python.org/downloads/) and tick **Add python.exe to PATH**.
2. In PowerShell, run:

   ```powershell
   python -m pip install pillow
   ```

## 3. Only for a `.cia`: two more tools

Without them you still get `va11ds.3dsx`, which works from the Homebrew Launcher. For a `.cia`, make a folder named `bin` inside this project and put these two files in it:

* `makerom.exe`, from [Project_CTR](https://github.com/3DSGuy/Project_CTR/releases)
* `bannertool.exe` (its original page is gone; use a copy you trust)

## 4. Build

Keep this project in a folder with no spaces in its path. The game's own folder may have spaces.

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1 -Game "C:\path\to\VA-11 HALL-A"
```

With Russian too (the second folder is a translated copy, with its own `data.win` and `scripts\rus`):

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1 -Game "C:\path\to\VA-11 HALL-A" -Russian "C:\path\to\translated game"
```

If devkitPro is somewhere else, add `-DevkitPro "D:\devkitPro"`. For another Python, add `-Python "C:\path\python.exe"`.

The result is in `out`. It holds the game's pictures, text and music, so **never upload it or share it**. The same goes for `build_data`, `pack_en`, `pack_ru` and `romfs`. The `.gitignore` file already keeps all of them out of Git.

Building by hand or on Linux, and the tests: see [docs/DEVELOPERS.md](docs/DEVELOPERS.md).
