#include "dialoguebox.h"

#include "../../profile/vm.h"

#include "../nametagdisplay.h"
#include "../../text/dialoguepage.h"
#include "../../renderer/renderer.h"
#include "../../profile/dialogue.h"
#include "../../profile/game.h"
#include "../../profile/games/cc/dialoguebox.h"
#include "../../mem.h"
#include "../../profile/scriptvars.h"
#include "../../log.h"

namespace Impacto {
namespace CC {

using namespace Impacto::Profile::ScriptVars;
using namespace Impacto::Profile::Dialogue;
using namespace Impacto::Profile::CC::DialogueBox;

DialogueBox::DialogueBox(const DialoguePage& page)
    : Impacto::DialogueBox(page) {
  TextBoxEffect.DurationIn = ADVBoxEffectDuration;
  TextBoxEffect.LoopMode = AnimationLoopMode::Loop;
  TextBoxEffect.StartIn();
}

void DialogueBox::Update(float dt) {
  Impacto::DialogueBox::Update(dt);
  TextBoxEffect.Update(dt);
}

// STEINS;GATE has no dissolving box: the picture fades as a whole.
static void DrawBox(const float alpha, const float effect) {
  if (Profile::Vm::GameInstructionSet == Vm::InstructionSet::SGHD) {
    Renderer->DrawSprite(ADVBoxSprite, ADVBoxPos, glm::vec4(1.0f, 1.0f, 1.0f, alpha));
    return;
  }
  Renderer->DrawCCMessageBox(ADVBoxSprite, ADVBoxMask, ADVBoxPos, glm::vec4(1.0f), (int)(alpha * 272.0f), 16, effect);
}

void DialogueBox::Render(const DialoguePageMode mode, const NameInfo& nameInfo,
                         const glm::vec4 tint) {
  switch (mode) {
    case DPM_ADV: {
      DrawBox(tint.a, TextBoxEffect.Progress);

      NametagDisplayInst->Render(nameInfo, tint);
    } break;

    case DPM_NVL: {
      glm::vec4 nvlBoxTint(0.0f, 0.0f, 0.0f, tint.a * NVLBoxMaxOpacity);
      Renderer->DrawQuad(
          RectF(0, 0, Profile::Game::DesignWidth, Profile::Game::DesignHeight),
          nvlBoxTint);
    } break;

    case DPM_REV:
      if (CallBubbleSprite) {
        DrawBox(tint.a, TextBoxEffect.Progress);
        Renderer->DrawSprite(*CallBubbleSprite, CallBubblePos, glm::vec4(1.0f, 1.0f, 1.0f, tint.a));
        break;
      }
      [[fallthrough]];

    default:
      ImpLogSlow(LogLevel::Error, LogChannel::General,
                 "Unexpected dialogue page mode {:d} in Chaos;Child textbox",
                 static_cast<int>(mode));
      break;
  }
}

}  // namespace CC
}  // namespace Impacto