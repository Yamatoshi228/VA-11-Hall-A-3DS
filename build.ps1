<#
  Makes the 3DS version of VA-11 Hall-A from YOUR OWN copy of the PC game.

    powershell -ExecutionPolicy Bypass -File build.ps1 -Game "C:\path\to\VA-11 HALL-A"
    powershell -ExecutionPolicy Bypass -File build.ps1 -Game "C:\path\to\VA-11 HALL-A" -Russian "C:\path\to\translated game"

  The game's folder is only read, never changed. The result, in the folder "out", holds game data: keep it to yourself.
#>
param([Parameter(Mandatory=$true)][string]$Game, [string]$Russian = '', [string]$DevkitPro = 'C:\devkitPro', [string]$Python = '')
$ErrorActionPreference = 'Stop'
function Stop-Build($text) { Write-Host ''; Write-Host "STOPPED: $text" -ForegroundColor Red; exit 1 }
function Invoke-Step($what, $exe, $list) {
    Write-Host "-- $what"
    $ErrorActionPreference = 'Continue'; & $exe @list; $code = $LASTEXITCODE; $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { Stop-Build "$what did not work (the messages above say why)." }
}
function Test-Game($dir, $lang) {
    if (-not (Test-Path -LiteralPath "$dir\data.win")) { Stop-Build "there is no data.win in '$dir'. Give the folder the game is installed in." }
    if (-not (Test-Path -LiteralPath "$dir\scripts\$lang")) { Stop-Build "there is no scripts\$lang folder in '$dir'." }
}
$root = $PSScriptRoot; Set-Location -LiteralPath $root
if ($root -match ' ') { Stop-Build "make cannot work in a folder with a space in its path. Move this folder, for example to C:\va11ds." }

# ---- what has to be there
Test-Game $Game 'eng'; if ($Russian) { Test-Game $Russian 'rus' }
if (-not (Test-Path "$DevkitPro\devkitARM\bin\arm-none-eabi-gcc.exe")) { Stop-Build "devkitPro with 3DS support was not found in $DevkitPro (see BUILDING.md)." }
if (-not (Test-Path "$DevkitPro\portlibs\3ds\lib\libvorbisidec.a")) { Stop-Build "the sound libraries are missing. In the devkitPro window run: pacman -S 3ds-libvorbisidec 3ds-libogg" }
if (-not $Python) { foreach ($n in 'python', 'py') { $c = Get-Command $n -ErrorAction SilentlyContinue; if ($c -and $c.Source -notlike '*WindowsApps\python.exe') { $Python = $c.Source; break } }
    if (-not $Python -and (Get-Command python -ErrorAction SilentlyContinue)) { $Python = 'python' } }
if (-not $Python) { Stop-Build 'Python 3 was not found. Get it from python.org.' }
$ErrorActionPreference = 'Continue'; & $Python -c 'import PIL' 2>$null; $code = $LASTEXITCODE; $ErrorActionPreference = 'Stop'
if ($code -ne 0) { Stop-Build "Python is there, but Pillow is not. Run: $Python -m pip install pillow" }
$env:PYTHONUTF8 = '1'

# ---- 1. read the game
foreach ($d in 'build_data', 'pack_en', 'pack_ru', 'romfs', 'out') { if (Test-Path $d) { Remove-Item $d -Recurse -Force } }
Invoke-Step 'Reading your game' $Python @('tools/pack.py', '--win', "$Game\data.win", '--scripts', "$Game\scripts", '--out', 'build_data')
if ($Russian) {
    Copy-Item build_data pack_en -Recurse
    Invoke-Step 'Reading the Russian game' $Python @('tools/pack.py', '--win', "$Russian\data.win", '--scripts', "$Russian\scripts", '--out', 'pack_ru', '--lang', 'rus', '--tl', 'rus', '--skip-audio')
    Invoke-Step 'Putting both languages together' $Python @('tools/langpack.py', 'pack_en', 'pack_ru', 'build_data', 'tools/ru_words.tsv')
}

# ---- 2. build the app
$env:DEVKITPRO = '/opt/devkitpro'; $old = $env:Path; $env:Path = "$DevkitPro\msys2\usr\bin;$env:Path"
Invoke-Step 'Building the 3DS app' "$DevkitPro\msys2\usr\bin\make.exe" @("-j$([Math]::Max(1, [Math]::Min(4, [Environment]::ProcessorCount - 1)))")
New-Item -ItemType Directory -Force out | Out-Null; Copy-Item va11ds.3dsx out\

# ---- 3. the installable file, when its two tools are there (put them in the folder "bin")
$env:Path = "$root\bin;$old"
$bt = Get-Command bannertool -ErrorAction SilentlyContinue; $mr = Get-Command makerom -ErrorAction SilentlyContinue
if ($bt -and $mr) {
    New-Item -ItemType Directory -Force build\menu | Out-Null
    Invoke-Step 'Icon and banner' $Python @('tools/cia/menu_art.py', 'build_data', '-', 'build/menu')
    Invoke-Step 'A quiet menu sound' $Python @('-c', "import wave; w = wave.open('build/menu/tune.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(22050); w.writeframes(bytes(22050 * 4))")
    Invoke-Step 'Icon file' $bt.Source @('makesmdh', '-s', 'VA-11 Hall-A', '-l', 'VA-11 Hall-A (personal fan port)', '-p', 'fan build', '-i', 'build/menu/icon.png', '-o', 'build/menu/cia.smdh')
    Invoke-Step 'Banner file' $bt.Source @('makebanner', '-i', 'build/menu/banner.png', '-a', 'build/menu/tune.wav', '-o', 'build/menu/cia.bnr')
    Remove-Item romfs\.staged -ErrorAction SilentlyContinue
    Invoke-Step 'The .cia' $mr.Source @('-f', 'cia', '-o', 'out/va11ds.cia', '-rsf', 'tools/cia/va11ds.rsf', '-target', 't', '-exefslogo', '-elf', 'va11ds.elf', '-icon', 'build/menu/cia.smdh', '-banner', 'build/menu/cia.bnr', '-DAPP_ENCRYPTED=false')
} else { Write-Host '-- No .cia this time: bannertool.exe and makerom.exe are not in the folder "bin" (see BUILDING.md).' }
Write-Host ''; Write-Host 'Done. In the folder "out":' -ForegroundColor Green
Get-ChildItem out | ForEach-Object { Write-Host ('  {0}  {1:N0} MB' -f $_.Name, ($_.Length / 1MB)) }
Write-Host 'These files hold game data. They are for your own console only: do not upload or share them.'
