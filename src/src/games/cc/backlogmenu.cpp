#include "backlogmenu.h"
#include "../../animation.h"

#include <algorithm>

#include "../../profile/game.h"
#include "../../profile/vm.h"
#include "../../ui/backlogmenu.h"
#include "../../ui/widgets/cc/backlogentry.h"
#include "../../profile/ui/backlogmenu.h"
#include "../../profile/games/cc/backlogmenu.h"
#include "../../profile/scriptvars.h"
#include "../../audio/audiosystem.h"

#include "../cclcc/systemmenu.h"

namespace Impacto {
namespace UI {
namespace CC {

using namespace Impacto::Profile::BacklogMenu;
using namespace Impacto::Profile::CC::BacklogMenu;
using namespace Impacto::UI::Widgets::CC;
using namespace Impacto::Profile::ScriptVars;

void BacklogMenu::MenuButtonOnClick(Widgets::BacklogEntry* target) {
  UI::BacklogMenu<BacklogEntry>::MenuButtonOnClick(target);

  if (!target->AudioId.has_value())
    Audio::PlayInGroup(Audio::ACG_SE, "sysse", 4, false, 0.0f);
}

void BacklogMenu::Show() {
  CommonMenu::OnShow(FadeInDuration, FadeOutDuration, FadeAnimation);
  UI::BacklogMenu<BacklogEntry>::Show();
}

void BacklogMenu::Hide() {
  Audio::Channels[Audio::AC_REV]->Stop(0.0f);
  UI::BacklogMenu<BacklogEntry>::Hide();
}

// STEINS;GATE: SW_SYSSUBMENUCT stays at 32 and SW_SYSSUBMENUALPHA counts 0 -> 256 and back; the screen follows it.
void BacklogMenu::FollowScriptAlpha() {
  const int alpha = ScrWork[SW_SYSSUBMENUNO] == 1 && ScrWork[SW_SYSSUBMENUCT] > 0
                        ? std::clamp(ScrWork[SW_SYSSUBMENUALPHA], 0, 256)
                        : 0;
  if (alpha > LastScriptAlpha && (State == Hidden || State == Hiding)) Show();
  if (alpha < LastScriptAlpha && (State == Shown || State == Showing)) Hide();
  LastScriptAlpha = alpha;
  if (State == Hidden) return;
  FadeAnimation.Stop();
  FadeAnimation.Progress = alpha / 256.0f;
  if (alpha == 256 && State == Showing) {
    State = Shown;
    IsFocused = true;
  } else if (alpha == 0) {
    State = Hidden;
    IsFocused = false;
    if (UI::FocusedMenu) UI::FocusedMenu->IsFocused = true;
    for (auto& entry : Entries) entry.Hide();
  }
}

void BacklogMenu::UpdateVisibility() {
  if (Profile::Vm::GameInstructionSet == Vm::InstructionSet::SGHD) {
    FollowScriptAlpha();
    return;
  }
  if (LastSubMenuCt > ScrWork[SW_SYSSUBMENUCT] &&
      ScrWork[SW_SYSSUBMENUCT] < 32 && State != Hidden && State != Hiding) {
    Hide();
  } else if (LastSubMenuCt < ScrWork[SW_SYSSUBMENUCT] &&
             ScrWork[SW_SYSSUBMENUCT] > 0 && ScrWork[SW_SYSSUBMENUNO] == 1 &&
             State != Shown && State != Showing) {
    Show();
  }

  if (FadeAnimation.IsIn() && ScrWork[SW_SYSSUBMENUCT] == 32) {
    State = Shown;
    IsFocused = true;
  } else if (State == Hiding && FadeAnimation.IsOut() &&
             ScrWork[SW_SYSSUBMENUCT] == 0) {
    State = Hidden;
    IsFocused = false;
    if (UI::FocusedMenu) UI::FocusedMenu->IsFocused = true;

    for (auto& entry : Entries) {
      entry.Hide();
    }
  }
  LastSubMenuCt = ScrWork[SW_SYSSUBMENUCT];
}

void BacklogMenu::Update(float dt) {
  float prevScrollPos = *MainScrollbar.Value;
  UI::BacklogMenu<BacklogEntry>::Update(dt);
  if (IsFocused && prevScrollPos != *MainScrollbar.Value) {
    if (auto* menu = dynamic_cast<UI::CCLCC::SystemMenu*>(UI::SystemMenuPtr)) {
      menu->BGPosition.y += (prevScrollPos - *MainScrollbar.Value) * 0.5f;
    }
  }
}

void BacklogMenu::Render() {
  if (State == Hidden) return;

  const float opacity = FadeCurve(FadeAnimation.Progress);
  const glm::vec4 transition(1.0f, 1.0f, 1.0f, opacity);

  // the panel of STEINS;GATE is one picture and stays where it is
  const bool still = Profile::Vm::GameInstructionSet == Vm::InstructionSet::SGHD;
  const float backgroundY = still ? 0.0f : static_cast<float>(fmod(PageY, BacklogBackground.Bounds.Height));

  if (!still && OpenedAsDirect) CommonMenu::DrawBgSprite<false>(State, FadeAnimation);

  for (float yPos = still ? 0.0f : backgroundY - Profile::Game::DesignHeight;
       still ? yPos <= 0.0f : yPos <= Profile::Game::DesignHeight;
       yPos += BacklogBackground.Bounds.Height) {
    Renderer->DrawSprite(BacklogBackground, {0.0f, yPos}, transition);
  }

  RenderHighlight();
  Renderer->DrawSprite(BacklogHeaderSprite, BacklogHeaderPosition, transition);

  for (auto& entry : Entries) {
    if (!entry.Bounds.Intersects(RenderingBounds)) continue;
    entry.Tint = transition;
    entry.Render();
  }

  MainScrollbar.Tint = transition;
  MainScrollbar.Render();

  if (!still && ScrWork[SW_SYSSUBMENUNO] == 1) {  // (pictures STEINS;GATE does not have)
    CommonMenu::DrawOverlay(OpenedAsDirect ? opacity : 1.0f);
    if (GetFlag(SF_TITLEMODE)) {
      CommonMenu::DrawSmoke(Profile::CCLCC::SystemMenu::SmokeOpacityNormal *
                            (1.0f - FadeAnimation.Progress));
    }
  }

  UI::DrawButtonPrompt(BacklogControlsSprite, BacklogControlsPosition,
                       transition);
}

}  // namespace CC
}  // namespace UI
}  // namespace Impacto