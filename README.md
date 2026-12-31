Since Elite and Reboot is on switch, the publisher wouldn't release the original version to compete with them. Fucks corporate shits..

The port runs on a modified version of [impacto](https://github.com/CommitteeOfZero/impacto), MAGES. engine reimplementation made by The Committee of Zero. Language patches and mods supported. 

# STEINS;GATE NX

STEINS;GATE (Steam) on the Nintendo Switch. Uses your own copy.

## Resources used: 

[impacto](https://github.com/CommitteeOfZero/impacto), [devkitPro](https://devkitpro.org/), [libnx](https://github.com/switchbrew/libnx),
  [Mesa](https://github.com/devkitPro/mesa) (OpenGL), [SDL3](https://github.com/libsdl-org/SDL), [OpenAL Soft](https://github.com/kcat/openal-soft),
  [FFmpeg](https://github.com/FFmpeg/FFmpeg), [libbink2](https://github.com/raynorpat/libbink2), [libass](https://github.com/libass/libass)

# TESTED ON
- Plain game
- [Committee of Zero improvement patch](https://github.com/CommitteeOfZero/sghd-patch/releases)
- [Gero Saga Vietnamese patch](https://gerosaga.com/post/hoan-thanh-steinsgate-viet-hoa-5) 

## Install

1. Extract `sg-pc-switch.zip` into `/switch`.
2. Copy your Steam folder's contents (patched on the PC or not) into `/switch/sg-pc/game`.
3. To update, replace `sg-pc.nro` only.

## Build

Linux or WSL with [devkitPro](https://devkitpro.org/), cmake, ninja and [vcpkg](https://github.com/microsoft/vcpkg):

    export VCPKG_ROOT=/path/to/vcpkg DEVKITPRO=/opt/devkitpro
    ./build.sh


## Credits

- MAGES. / 5pb. and Nitroplus - STEINS;GATE
- [Committee of Zero](https://github.com/CommitteeOfZero) and contributors - [impacto](https://github.com/CommitteeOfZero/impacto).
- [Tyranor-Next-MAGES](https://github.com/SIRENA-Core/Tyranor-Next-MAGES) (SIRENA-Core)
- raynorpat ([libbink2](https://github.com/raynorpat/libbink2)), Konstantin Shishkov, Paul B Mahol - Bink 2 video decoding
- devkitPro, libnx, Mesa, and the authors of all the libraries
