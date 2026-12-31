#!/bin/bash
# the engine's files that this game uses, for inside the .nro
cd "$(dirname "$0")"; rm -rf romfs; mkdir -p romfs/profiles romfs/shaders romfs/resources/common/font
cp -r src/shaders/opengl romfs/shaders/; cp -r profiles/{common,sg-pc} romfs/profiles/
cp -r resources/common/{controller_glyphs.png,keyboard_glyphs.png,notificationbackground.png,icons} romfs/resources/common/
cp resources/common/font/NotoSansCJKjp-Regular.otf resources/common/font/NotoSansCJKjp-Bold.otf romfs/resources/common/font/
cp -r nxfiles/. romfs/; du -sh romfs
