#pragma once
// CHAOS;HEAD NOAH (Steam) instructions whose operands or meaning differ from the LCCSwitch table it otherwise shares.
// Header-only like inst_sg0.h: vm.cpp is the only user.
// Addresses are functions of the x64 Game_Steam.exe (opcode tables 0x1401da770 system, 0x1401da4e0 graph,
// 0x1401daa80 user 1; dispatcher 0x140051980).
#include "inst_sg0.h"
#include "../games/noah/emu.h"
#include "../games/noah/noah.h"
#include "../games/noah/noahfuncs.h"
#include "../character2d.h"
#include "inst_system.h"
#include "inst_misc.h"
#include "inst_movie.h"
#include "../data/savesystem.h"
#include "../profile/scriptvars.h"
#include "../text/dialoguepage.h"

namespace Impacto {

namespace Vm {

namespace NoahDetail {

using Sg0Detail::ReadU16;
using Sg0Detail::ReadU8;

}  // namespace NoahDetail

// an instruction whose handler is the original's own code
template <auto F>
inline void Original(Sc3VmThread* thread, float dt) {
  if constexpr (std::is_convertible_v<decltype(F), Noah::Handler>)
    Noah::RunHandler(F, thread);
  else
    Noah::RunHandler([](int64_t view) { (void)F(view); }, thread);
}

// 10:00 (0x140057080): what the engine keeps besides the script variables follows
inline void InstNoahMSinit(Sc3VmThread* thread, float dt) {
  Sc3VmThread probe = *thread;
  probe.IpOffset += 2;
  const int type = ExpressionEval(&probe);
  Noah::RunHandler(Noah::FUN_140057080, thread);
  if (type == 0) ScrWork[3319] = Profile::Game::PlatformId;
  // the character pictures follow the 8 backgrounds in the original's surfaces, here they are counted from 0
  if (type == 0 || type == 1)
    for (int i = 0; i < 16; i++) ScrWork[3450 + i] = i;
}

// 00:2A: a load of the system data changes the settings the engine applies
inline void InstNoahSave(Sc3VmThread* thread, float dt) { Noah::RunHandler(Noah::FUN_140054610, thread); }

// 10:24 (0x14005af90): 0 the variables, 1 the story thread
inline void InstNoahLoadData(Sc3VmThread* thread, float dt) {
  const int type = thread->GetIp()[2];
  Noah::RunHandler(Noah::FUN_14005af90, thread);
  if (type != 0) Noah::LoadStoryThread();
}

inline void InstNoahSaveMenu(Sc3VmThread* thread, float dt) { Noah::RunHandler(Noah::FUN_14005af40, thread); }

// 01:09 (0x14004ccd0), and the debug mode's checkpoint
inline void InstNoahMesSetID(Sc3VmThread* thread, float dt) {
  const uint8_t* ip = thread->GetIp();
  if (ip[2] < 2) SaveSystem::SetCheckpointId(ip[3] | ip[4] << 8);
  Noah::RunHandler(Noah::FUN_14004ccd0, thread);
}

// 00:53 (0x1400569d0), with the engine's keys and gestures for the controls of the message window
inline void InstNoahControlOnJump(Sc3VmThread* thread, float dt) {
  using namespace NoahDetail;
  thread->IpOffset += 2;
  const uint8_t value = ReadU8(thread);
  const int control = ExpressionEval(thread);
  const uint32_t labelAdr = ScriptGetLabelAddress(thread->ScriptBufferId, ReadU16(thread));
  Noah::SyncInput();
  const bool down = Noah::FUN_14001f7a0(control) != 0;
  if (down == ((value & 1) != 0)) thread->IpOffset = labelAdr;
}

// 01:22 (0x140050850)
inline void InstNoahPlayMovie(Sc3VmThread* thread, float dt) {
  Noah::StopSoundForMovie();
  InstPlayMovie(thread, dt);
}

// 00:31 (0x140054d00)
inline void InstNoahVoiceTableLoad(Sc3VmThread* thread, float dt) {
  Sc3VmThread probe = *thread;
  probe.IpOffset += 2;
  const int file = ExpressionEval(&probe);
  InstVoiceTableLoadMaybe(thread, dt);
  if (!BlockCurrentScriptThread) Noah::LoadVoiceTable(file);
}

// 01:02 (0x14004ab50), 01:01 / 01:03 (0x14004aae0)
inline void InstNoahLoadPic(Sc3VmThread* thread, float dt) {
  const uint32_t start = thread->IpOffset;
  thread->IpOffset += 2;
  const int slot = ExpressionEval(thread);
  const int archive = ExpressionEval(thread);
  const int file = ExpressionEval(thread);
  if (!Noah::LoadSurface(slot, archive, file)) {
    thread->IpOffset = start;
    BlockCurrentScriptThread = true;
  }
}
inline void InstNoahReleaseSurf(Sc3VmThread* thread, float dt) {
  thread->IpOffset += 2;
  Noah::ReleaseSurface(ExpressionEval(thread));
}

// 00:5E (0x140056f70): the font the text is drawn with (0 full width, 1 the western one)
inline void InstNoahTextLanguage(Sc3VmThread* thread, float dt) {
  thread->IpOffset += 2;
  ScrWork[3374] = ExpressionEval(thread) != 0;
}

// 01:27, 10:1B, 10:3F: one byte
inline void InstNoahByte(Sc3VmThread* thread, float dt) { thread->IpOffset += 3; }

// 10:05 (0x140059450): the face is the upper half of the number, also when that is 0; the whole number is kept, the
// scripts load it again after a saved game
inline void InstNoahCHAload(Sc3VmThread* thread, float dt) {
  using namespace Profile::ScriptVars;
  const uint32_t start = thread->IpOffset;
  thread->IpOffset += 2;
  const bool exact = NoahDetail::ReadU8(thread) != 0;
  const int slot = GetBufferId(ExpressionEval(thread));
  const int characterId = ExpressionEval(thread);
  int* const cha = &ScrWork[Profile::Vm::ScrWorkChaStructSize * slot];
  Character2D& character = Characters2D[ScrWork[SW_CHA1SURF + slot]];
  if (character.Status == LoadStatus::Loading) {
    thread->IpOffset = start;
    BlockCurrentScriptThread = true;
    return;
  }
  cha[SW_CHA1FACE] = (int)((uint32_t)characterId >> 16);
  if (((cha[SW_CHA1NO] ^ characterId) & (exact ? 0xFFFFFF : 0xFFFF)) == 0) return;
  cha[SW_CHA1NO] = exact ? characterId | 0x10000000 : characterId;
  character.LoadAsync(characterId);
  thread->IpOffset = start;
  BlockCurrentScriptThread = true;
}

// 10:3C / 10:3D (0x14005d6f0, 0x14005d760): read and ignored
inline void InstNoahFaceLoad(Sc3VmThread* thread, float dt) {
  thread->IpOffset += 3;
  (void)ExpressionEval(thread);
  (void)ExpressionEval(thread);
}
inline void InstNoahFaceRelease(Sc3VmThread* thread, float dt) {
  thread->IpOffset += 2;
  (void)ExpressionEval(thread);
}
// handlers that only skip the opcode (0x140054520) or do nothing visible with it
inline void InstNoahNop(Sc3VmThread* thread, float dt) { thread->IpOffset += 2; }

}  // namespace Vm

}  // namespace Impacto
