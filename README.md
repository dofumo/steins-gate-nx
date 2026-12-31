# sg-pc 1.6.1 - complete source

- `src/` : the whole source, unedited, exactly what the 1.6.1 `sg-pc.nro` was built from
- `symbols/sg-pc-1.6.1.elf` : the same program with function names, for crash reports
- `my-changes.patch` : only what was changed for this port
- `build.sh` : builds `sg-pc.nro`

## Build (Linux or WSL)

Needs devkitPro (Switch tools, plus the switch- packages mesa, ffmpeg, libass, harfbuzz, freetype, libwebp, libogg,
libvorbis), cmake, ninja and a full clone of vcpkg.

    export VCPKG_ROOT=/path/to/vcpkg DEVKITPRO=/opt/devkitpro
    ./build.sh

## Where things are (in src/)

- `src/nx/nx.cpp` : Switch side (folders, HOME, closing, log)
- `src/games/sghd/` : phone, TIPS, CONFIG, title, questions
- `src/games/mo6tw/systemmenu.cpp`, `src/games/mo6twpc/savemenu.cpp`, `src/games/cc/backlogmenu.cpp` : menus
- `src/profile/patchoptions.cpp`, `profiles/sg-pc/patches.lua` : the Vietnamese (Gero Saga) and Committee of Zero patches
- `src/vm/` : script engine, text, skip and auto
- `src/video/` : videos and subtitles
- `profiles/sg-pc/*.lua` : positions, timings, buttons, patches and mods (no C++ needed)

## Debug

- `log.txt` in /switch/sg-pc; set `LogLvl = "Info"` in settings.toml for more
- Crash report in /atmosphere/crash_reports: take the offset after the program's name, then

      aarch64-none-elf-addr2line -Cfpe symbols/sg-pc-1.6.1.elf 0x123456

## Private use

Contains patches of Tyranor-Next-MAGES that have no final licence, and code for two other games
(`src/games/noah`, `src/games/sg0`) partly translated from those games. Do not publish. No STEINS;GATE game files and no files of
the translation patches are included.
