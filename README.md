Since Elite and Reboot are on the switch, the publisher won't release the original version to compete with them. Screw them!!

This port runs on a modified version of [impacto](https://github.com/CommitteeOfZero/impacto), MAGES. engine reimplementation made by The Committee of Zero. Language patches and mods supported.  

# STEINS;GATE NX

A port of STEINS;GATE (Steam) for the Nintendo Switch. Uses your own copy.

<p align="center">
  <a href="https://ko-fi.com/dofumo"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a>
</p>

## Resources used: 

[impacto](https://github.com/CommitteeOfZero/impacto), [devkitPro](https://devkitpro.org/), [libnx](https://github.com/switchbrew/libnx),
  [Mesa](https://github.com/devkitPro/mesa) (OpenGL), [SDL3](https://github.com/libsdl-org/SDL), [OpenAL Soft](https://github.com/kcat/openal-soft),
  [FFmpeg](https://github.com/FFmpeg/FFmpeg), [libbink2](https://github.com/raynorpat/libbink2), [libass](https://github.com/libass/libass)

# TESTED 
- Plain game
- [Committee of Zero improvement patch](https://github.com/CommitteeOfZero/sghd-patch/releases)
- [Gero Saga Vietnamese patch](https://gerosaga.com/post/hoan-thanh-steinsgate-viet-hoa-5) 
- NOTE FOR MODS, PATCHES: YOU MUST PATCH THE GAME FOLDER ON PC FIRST

## Install
Get the latest release [HERE](https://github.com/dofumo/steins-gate-nx/releases)
1. Extract `sg-pc-switch.zip` then copy `/sg-pc` folder into `/switch`.
2. Copy everything inside your Steam folder `STEINS;GATE` into `/switch/sg-pc/game`
3. Install the .NSP file
4. To update, replace `sg-pc.nro` only.

## Gameplay footages captured on Switch v1 (MAY CONTAIN SPOILERS)
<details>
<summary>Spoiler - click to reveal</summary>

### (Plain game)
<img width="1280" height="720" alt="2026123110185100" src="https://github.com/user-attachments/assets/7ae83910-eb73-4a2e-bf78-a70da6f68e67" />

<img width="1280" height="720" alt="image" src="https://github.com/user-attachments/assets/e1663372-e520-4ce1-9569-ccbf2dc6602c" />

### (Steam Improvement Patch)
<img width="1280" height="720" alt="image" src="https://github.com/user-attachments/assets/e9178b54-9dc9-45f4-a2cc-ba8c867179ca" />

<img width="1280" height="720" alt="image" src="https://github.com/user-attachments/assets/3ff6c287-a6f8-4714-b505-9fe832972c90" />


### (Vietnamese patch)
<img width="1280" height="720" alt="2026123114454400" src="https://github.com/user-attachments/assets/285aadfa-cf33-4847-ac23-31736abde5b5" />

<img width="1280" height="720" alt="2026123114441600" src="https://github.com/user-attachments/assets/438dff25-e96f-45bb-9dd3-713cda756dff" />


</details>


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
