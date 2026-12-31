#pragma once
// CHAOS;HEAD NOAH (Steam, x64 Game_Steam.exe): tables 0x1401da770 (00, 97 entries), 0x1401da4e0 (01, 49) and
// 0x1401daa80 (10, 65). The operand shapes are those of the LCCSwitch table except for the entries below; checked
// against every handler and by decoding all scripts of both language versions (tools/impacto/noah/scxdis.py).
#include "inst_noah.h"

namespace Impacto {

namespace Vm {

inline InstructionProc OpcodeTableSystem_NOAH[256];
inline InstructionProc OpcodeTableGraph_NOAH[256];
inline InstructionProc OpcodeTableUser1_NOAH[256];

inline void Configure_NOAH() {
  for (int i = 0; i < 256; i++) {
    OpcodeTableSystem_NOAH[i] = OpcodeTableSystem_LCCSwitch[i];
    OpcodeTableGraph_NOAH[i] = OpcodeTableGraph_LCCSwitch[i];
    OpcodeTableUser1_NOAH[i] = OpcodeTableUser1_LCCSwitch[i];
  }
  // system: these have no type byte here
  OpcodeTableSystem_NOAH[0x01] = InstCreateThread;
  OpcodeTableSystem_NOAH[0x12] = InstSetFlag;
  OpcodeTableSystem_NOAH[0x13] = InstResetFlag;
  OpcodeTableSystem_NOAH[0x31] = InstNoahVoiceTableLoad;
  OpcodeTableSystem_NOAH[0x35] = InstNoahByte;  // SignIn
  OpcodeTableSystem_NOAH[0x41] = InstNoahByte;
  OpcodeTableSystem_NOAH[0x4c] = Original<Noah::FUN_140056660>;
  OpcodeTableSystem_NOAH[0x52] = InstNoahNop;
  OpcodeTableSystem_NOAH[0x54] = InstSg0CallIfFlag;
  OpcodeTableSystem_NOAH[0x55] = InstSg0JumpFarIfFlag;
  OpcodeTableSystem_NOAH[0x56] = InstSg0CallFarIfFlag;
  OpcodeTableSystem_NOAH[0x57] = InstReturnIfFlag;
  OpcodeTableSystem_NOAH[0x5e] = InstNoahTextLanguage;

  OpcodeTableSystem_NOAH[0x15] = Original<Noah::FUN_140052e00>;
  OpcodeTableSystem_NOAH[0x16] = Original<Noah::FUN_140052f40>;
  OpcodeTableSystem_NOAH[0x21] = Original<Noah::FUN_140053890>;  // music
  OpcodeTableSystem_NOAH[0x22] = Original<Noah::FUN_140053ca0>;
  OpcodeTableSystem_NOAH[0x23] = Original<Noah::FUN_140053da0>;  // effects
  OpcodeTableSystem_NOAH[0x24] = Original<Noah::FUN_140054080>;
  OpcodeTableSystem_NOAH[0x26] = Original<Noah::FUN_1400543d0>;  // system sounds
  OpcodeTableSystem_NOAH[0x27] = InstNoahNop;
  OpcodeTableSystem_NOAH[0x2a] = InstNoahSave;
  OpcodeTableSystem_NOAH[0x2c] = Original<Noah::FUN_140054ba0>;
  OpcodeTableSystem_NOAH[0x32] = Original<Noah::FUN_140054f30>;
  OpcodeTableSystem_NOAH[0x37] = Original<Noah::FUN_1400551b0>;  // voices
  OpcodeTableSystem_NOAH[0x38] = Original<Noah::FUN_140055280>;
  OpcodeTableSystem_NOAH[0x39] = Original<Noah::FUN_140055380>;
  OpcodeTableSystem_NOAH[0x3a] = Original<Noah::FUN_140055410>;  // two pieces of music
  OpcodeTableSystem_NOAH[0x3b] = Original<Noah::FUN_1400556e0>;  // pause
  OpcodeTableSystem_NOAH[0x3c] = Original<Noah::FUN_140055a10>;
  OpcodeTableSystem_NOAH[0x3e] = Original<Noah::FUN_140055c10>;
  OpcodeTableSystem_NOAH[0x43] = Original<Noah::FUN_140055cb0>;
  OpcodeTableSystem_NOAH[0x44] = Original<Noah::FUN_140056040>;
  OpcodeTableSystem_NOAH[0x46] = Original<Noah::FUN_1400560f0>;
  OpcodeTableSystem_NOAH[0x53] = InstNoahControlOnJump;

  OpcodeTableGraph_NOAH[0x01] = InstNoahReleaseSurf;
  OpcodeTableGraph_NOAH[0x02] = InstNoahLoadPic;
  OpcodeTableGraph_NOAH[0x03] = InstNoahReleaseSurf;
  OpcodeTableGraph_NOAH[0x08] = Original<Noah::FUN_14004c670>;  // the message windows
  OpcodeTableGraph_NOAH[0x09] = InstNoahMesSetID;
  OpcodeTableGraph_NOAH[0x0a] = Original<Noah::FUN_14004cdf0>;
  OpcodeTableGraph_NOAH[0x0b] = Original<Noah::FUN_14004d590>;
  OpcodeTableGraph_NOAH[0x0c] = Original<Noah::FUN_14004d740>;
  OpcodeTableGraph_NOAH[0x0d] = Original<Noah::FUN_14004e040>;
  OpcodeTableGraph_NOAH[0x0e] = Original<Noah::FUN_14004eb90>;
  OpcodeTableGraph_NOAH[0x0f] = Original<Noah::FUN_14004ec40>;
  OpcodeTableGraph_NOAH[0x10] = Original<Noah::FUN_14004ee30>;  // backlog
  OpcodeTableGraph_NOAH[0x11] = Original<Noah::FUN_14004ef60>;
  OpcodeTableGraph_NOAH[0x12] = Original<Noah::FUN_14004f2c0>;  // choices
  OpcodeTableGraph_NOAH[0x13] = Original<Noah::FUN_14004f640>;
  OpcodeTableGraph_NOAH[0x14] = Original<Noah::FUN_140050120>;
  OpcodeTableGraph_NOAH[0x15] = Original<Noah::FUN_140050360>;
  OpcodeTableGraph_NOAH[0x21] = Original<Noah::FUN_140050770>;
  OpcodeTableGraph_NOAH[0x22] = InstNoahPlayMovie;
  OpcodeTableGraph_NOAH[0x25] = Original<Noah::FUN_140051110>;
  OpcodeTableGraph_NOAH[0x27] = InstNoahByte;

  OpcodeTableUser1_NOAH[0x00] = InstNoahMSinit;
  OpcodeTableUser1_NOAH[0x01] = InstBGload;
  OpcodeTableUser1_NOAH[0x05] = InstNoahCHAload;
  OpcodeTableUser1_NOAH[0x0a] = InstNoahNop;
  OpcodeTableUser1_NOAH[0x0b] = InstNoahNop;
  OpcodeTableUser1_NOAH[0x0f] = InstNoahNop;
  OpcodeTableUser1_NOAH[0x13] = Original<Noah::FUN_14005a050>;  // config
  OpcodeTableUser1_NOAH[0x14] = Original<Noah::FUN_14005a5d0>;
  OpcodeTableUser1_NOAH[0x1a] = Original<Noah::FUN_14005a7c0>;  // help
  OpcodeTableUser1_NOAH[0x1b] = InstNoahByte;
  OpcodeTableUser1_NOAH[0x1d] = Original<Noah::FUN_14005a960>;  // sound library
  OpcodeTableUser1_NOAH[0x1f] = Original<Noah::FUN_14005a990>;  // CG library
  OpcodeTableUser1_NOAH[0x20] = Original<Noah::FUN_14005aa40>;  // movie library
  OpcodeTableUser1_NOAH[0x21] = Original<Noah::FUN_14005aa70>;  // clear list
  OpcodeTableUser1_NOAH[0x22] = Original<Noah::FUN_14005aae0>;  // quick saves
  OpcodeTableUser1_NOAH[0x23] = InstNoahSaveMenu;
  OpcodeTableUser1_NOAH[0x24] = InstNoahLoadData;
  OpcodeTableUser1_NOAH[0x25] = Original<Noah::FUN_14005b050>;  // trophies
  OpcodeTableUser1_NOAH[0x27] = Original<Noah::FUN_14005b0c0>;
  OpcodeTableUser1_NOAH[0x28] = Original<Noah::FUN_14005b270>;
  OpcodeTableUser1_NOAH[0x29] = Original<Noah::FUN_14005b2c0>;
  OpcodeTableUser1_NOAH[0x2a] = Original<Noah::FUN_14005b310>;
  OpcodeTableUser1_NOAH[0x2d] = InstNoahNop;
  OpcodeTableUser1_NOAH[0x2e] = Original<Noah::FUN_14005b440>;
  OpcodeTableUser1_NOAH[0x2f] = InstNoahNop;
  OpcodeTableUser1_NOAH[0x32] = Original<Noah::FUN_14005b920>;
  OpcodeTableUser1_NOAH[0x33] = Original<Noah::FUN_14005b9d0>;  // TIPS
  OpcodeTableUser1_NOAH[0x34] = Original<Noah::FUN_14005bbe0>;  // title
  OpcodeTableUser1_NOAH[0x37] = Original<Noah::FUN_14005bd10>;  // delusion trigger, 3D text
  OpcodeTableUser1_NOAH[0x3a] = Original<Noah::FUN_14005d640>;
  OpcodeTableUser1_NOAH[0x3c] = InstNoahFaceLoad;
  OpcodeTableUser1_NOAH[0x3d] = InstNoahFaceRelease;
  OpcodeTableUser1_NOAH[0x3f] = InstNoahByte;
}

}  // namespace Vm

}  // namespace Impacto
