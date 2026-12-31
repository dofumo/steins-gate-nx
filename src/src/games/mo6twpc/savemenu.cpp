#include "savemenu.h"

#include <algorithm>
#include <fmt/format.h>

#include "../../profile/ui/savemenu.h"
#include "../../profile/games/mo6twpc/savemenu.h"
#include "../../profile/dialogue.h"
#include "../../profile/patchoptions.h"
#include "../../profile/vm.h"
#include "../../renderer/renderer.h"
#include "../../mem.h"
#include "../../profile/scriptvars.h"
#include "../../inputsystem.h"
#include "../../data/savesystem.h"
#include "../../vm/vm.h"
#include "../../vm/interface/input.h"
#include "../../vm/sc3stream.h"
#include "../../text/text.h"
#include "../../audio/audiosystem.h"

namespace Impacto {
namespace UI {
namespace MO6TWPC {

using namespace Impacto::Profile::SaveMenu;
using namespace Impacto::Profile::MO6TWPC::SaveMenu;
using namespace Impacto::Profile::ScriptVars;

namespace {

int MaxPages() { return SaveSystem::MaxSaveEntries / EntriesPerPage; }

std::vector<ProcessedTextGlyph> LayoutText(const std::string& str,
                                           glm::vec2 pos, float size,
                                           TextAlignment alignment) {
  return TextLayoutPlainString(str, *Profile::Dialogue::DialogueFont, size,
                               Profile::Dialogue::ColorTable[0], 1.0f, pos,
                               alignment);
}

bool Sghd() { return Profile::Vm::GameInstructionSet == Vm::InstructionSet::SGHD; }

class SaveEntryButton : public Widgets::Button {
 public:
  SaveEntryButton(int id, Sprite const& norm, Sprite const& focused,
                  glm::vec2 pos)
      : Widgets::Button(id, norm, focused, Sprite(), pos) {
    DisabledSprite = norm;
  }

  void Render() override {
    const auto outline = Sghd() ? Fonts::RendererOutlineMode::BottomRight : Fonts::RendererOutlineMode::Full;
    // STEINS;GATE has one card: the frame of the chosen slot, the others have none
    if (!Sghd() || HasFocus)
      Renderer->DrawSprite(HasFocus ? FocusedSprite : NormalSprite,
                           glm::vec2(Bounds.X, Bounds.Y), Tint);
    if (Sghd()) {
      if (!Active)
        Renderer->DrawSprite(EmptyThumbnailSprite,
                             RectF(Bounds.X + ThumbnailOffset.x, Bounds.Y + ThumbnailOffset.y, ThumbnailSize.x,
                                   ThumbnailSize.y), Tint);
    }
    if (Active) {
      Renderer->DrawSprite(
          *Thumbnail,
          RectF(Bounds.X + ThumbnailOffset.x, Bounds.Y + ThumbnailOffset.y,
                ThumbnailSize.x, ThumbnailSize.y),
          Tint);
      if (Locked) {
        Renderer->DrawSprite(
            LockIconSprite,
            glm::vec2(Bounds.X + LockIconOffset.x, Bounds.Y + LockIconOffset.y),
            Tint);
      }
      Profile::Dialogue::DialogueFont->DrawProcessedText(
          PlayTime, Tint.a, outline);
      Profile::Dialogue::DialogueFont->DrawProcessedText(
          Date, Tint.a, outline);
    }
    Profile::Dialogue::DialogueFont->DrawProcessedText(
        Number, Tint.a, outline);
    if (!Title.empty())
      Profile::Dialogue::DialogueFont->DrawProcessedText(Title, Tint.a, outline);
  }

  // Number, chapter (or "No data"), times: words and names are the script's, so a translation has them too
  void DescribeSghd(SaveSystem::SaveType type, int id) {
    const glm::vec2 origin(Bounds.X, Bounds.Y);
    const auto script = [&](uint32_t string, float x, float y, float size, uint32_t color) {
      const int buffer = Vm::TextTable[1].scriptBufferId;
      Vm::Sc3Stream stream(&Vm::ScriptBuffers[buffer][Vm::ScriptGetStrAddress(buffer, string)]);
      return TextLayoutPlainLine(stream, std::nullopt, *Profile::Dialogue::DialogueFont, size,
                                 DialogueColorPair{color, 0}, 1.0f, origin + glm::vec2(x, y), TextAlignment::Left);
    };
    const auto right = [&](const std::string& text, float y) {
      auto glyphs = TextLayoutPlainString(text, *Profile::Dialogue::DialogueFont, SghdSmall,
                                          DialogueColorPair{SghdTimeColor, 0}, 1.0f, origin + glm::vec2(0.0f, y),
                                          TextAlignment::Left);
      const float w = GetTextWidth(glyphs);
      for (auto& g : glyphs) g.Move(glm::vec2(766.0f - w, 0.0f));
      return glyphs;
    };
    Number = script(11, 270.0f, 18.0f, 30.0f, 0xffffff);
    const auto digits = LayoutText(fmt::format("{:02d}", id + 1), origin + glm::vec2(278.0f + GetTextWidth(Number), 18.0f),
                                   30.0f, TextAlignment::Left);
    Number.insert(Number.end(), digits.begin(), digits.end());
    if (!Active) {
      Title = script(6, 270.0f, 57.0f, 40.0f, 0xffffff);
      return;
    }
    const int chapter = SaveSystem::GetSaveTitle(type, id);
    Title.clear();
    float x = 270.0f;
    for (int part = 0; part < 2 && chapter >= 0 && chapter < 13; part++) {
      const auto ctx = Vm::ScriptGetTextTableStrAddress(1, chapter * 2 + part);
      Vm::Sc3Stream stream(&ctx.Buffers[ctx.BufferId][ctx.IpOffset]);
      const auto glyphs = TextLayoutPlainLine(stream, std::nullopt, *Profile::Dialogue::DialogueFont, 40.0f,
                                              DialogueColorPair{0xffffff, 0}, 1.0f, origin + glm::vec2(x, 57.0f),
                                              TextAlignment::Left);
      // the prologue has a blank first part
      if (part == 0 && chapter == 0) continue;
      Title.insert(Title.end(), glyphs.begin(), glyphs.end());
      x += GetTextWidth(glyphs) + 16.0f;
    }
    if (GetTextWidth(Title) > 496.0f) SquishText(Title, 496.0f, origin.x + 270.0f);
    const uint32_t t = SaveSystem::GetSavePlayTime(type, id);
    const tm& d = SaveSystem::GetSaveDate(type, id);
    PlayTime = script(7, 384.0f, 110.0f, SghdSmall, SghdTimeColor);
    const auto played = right(fmt::format("{}:{:02d}:{:02d}", t / 3600, t / 60 % 60, t % 60), 110.0f);
    PlayTime.insert(PlayTime.end(), played.begin(), played.end());
    Date = script(8, 384.0f, 136.0f, SghdSmall, SghdTimeColor);
    const std::string day = Profile::PatchOptions::DayFirst
                                ? fmt::format("{:02d}/{:02d}/{:04d}", d.tm_mday, d.tm_mon + 1, d.tm_year + 1900)
                                : fmt::format("{:04d}/{:02d}/{:02d}", d.tm_year + 1900, d.tm_mon + 1, d.tm_mday);
    const auto saved = right(fmt::format("{} {:02d}:{:02d}:{:02d}", day, d.tm_hour, d.tm_min, d.tm_sec), 136.0f);
    Date.insert(Date.end(), saved.begin(), saved.end());
  }

  void Describe(SaveSystem::SaveType type, int id) {
    glm::vec2 origin(Bounds.X, Bounds.Y);
    Active = SaveSystem::GetSaveStatus(type, id) != 0;
    if (Active && Sghd()) {
      Thumbnail = &SaveSystem::GetSaveThumbnail(type, id);
      Locked = SaveSystem::GetSaveFlags(type, id) & SaveSystem::WriteProtect;
    }
    if (Sghd()) return DescribeSghd(type, id);
    if (!Active) {
      Number = LayoutText(fmt::format("No.{:02d}  NO DATA", id + 1),
                          origin + NumberTextOffset, EntryFontSize,
                          TextAlignment::Left);
      return;
    }
    Number = LayoutText(fmt::format("No.{:02d}", id + 1),
                        origin + NumberTextOffset, EntryFontSize,
                        TextAlignment::Left);
    Thumbnail = &SaveSystem::GetSaveThumbnail(type, id);
    Locked = SaveSystem::GetSaveFlags(type, id) & SaveSystem::WriteProtect;
    const uint32_t t = SaveSystem::GetSavePlayTime(type, id);
    PlayTime = LayoutText(
        fmt::format("{:02d}:{:02d}:{:02d}", t / 3600, t / 60 % 60, t % 60),
        origin + PlayTimeTextOffset, EntryFontSize, TextAlignment::Left);
    const tm& d = SaveSystem::GetSaveDate(type, id);
    Date = LayoutText(fmt::format("{:04d}/{:02d}/{:02d} {:02d}:{:02d}",
                                  d.tm_year + 1900, d.tm_mon + 1, d.tm_mday,
                                  d.tm_hour, d.tm_min),
                      origin + DateTextOffset, EntryFontSize,
                      TextAlignment::Left);
  }

 private:
  bool Active = false;
  bool Locked = false;
  Sprite* Thumbnail = nullptr;
  static constexpr float SghdSmall = 24.0f;
  static constexpr uint32_t SghdTimeColor = 0x44ffff;
  std::vector<ProcessedTextGlyph> Number;
  std::vector<ProcessedTextGlyph> Title;
  std::vector<ProcessedTextGlyph> PlayTime;
  std::vector<ProcessedTextGlyph> Date;
};

// The menu is opened by two script flows: the title menu (Load / Continue /
// Quick Load) fades it in through SW_FILEALPHA, the in-game system menu
// through the CC style submenu variables (SW_SYSSUBMENUNO 0 = quick load,
// 3 = save, 4 = load; SW_SYSSUBMENUALPHA ramps 0 -> 256, see _startup.scx
// labels 299 and 339).
//
// STEINS;GATE opens SAVE and LOAD differently: SW_SYSSUBMENUALPHA is 256 at once and SW_SYSSUBMENUCT counts 0 -> 16. On
// Back it counts down and leaves the alpha alone.
int CountedAlpha() {
  static int lastAlpha = 0, lastCount = 0, still = 0;
  static bool counted = false;
  const int alpha = std::clamp(ScrWork[SW_SYSSUBMENUALPHA], 0, 256);
  const int count = std::clamp(ScrWork[SW_SYSSUBMENUCT], 0, 16);
  if (alpha == 256 && lastAlpha == 0) counted = true;
  if (alpha != 256) counted = false;
  still = SaveMenu::Closing && count == lastCount ? still + 1 : 0;
  lastAlpha = alpha;
  lastCount = count;
  if (SaveMenu::Closing && (alpha == 0 || count == 0 || still > 2)) {
    // closed (or the script leaves the screen without counting, as after a load)
    SaveMenu::Closing = false;
    ScrWork[SW_SYSSUBMENUALPHA] = lastAlpha = 0;
    return 0;
  }
  return counted ? alpha * count / 16 : alpha;
}

int MenuAlpha() {
  if (ScrWork[SW_FILEALPHA] != 0) return ScrWork[SW_FILEALPHA];
  const int no = ScrWork[SW_SYSSUBMENUNO];
  if (no == 0 || no == 3 || no == 4) return Sghd() ? CountedAlpha() : ScrWork[SW_SYSSUBMENUALPHA];
  return 0;
}

SaveSystem::SaveType TypeOf(std::optional<SaveMenuPageType> page) {
  return page == SaveMenuPageType::QuickLoad ? SaveSystem::SaveType::Quick
                                             : SaveSystem::SaveType::Full;
}

}  // namespace

void SaveMenu::MenuButtonOnClick(Widgets::Button* target) {
  target->Hovered = false;
  const SaveSystem::SaveType saveType = TypeOf(ActiveMenuType);
  const int slot = target->Id;
  const uint8_t status = SaveSystem::GetSaveStatus(saveType, slot);
  // An empty slot cannot be loaded. It must not count as a handled click, or
  // the OK press would still reach the script, which then confirms the slot
  // that was selected last.
  if (status == 0 && ActiveMenuType != SaveMenuPageType::Save) return;
  // a locked slot stays as it is (this game's script would call it damaged)
  if (Sghd() && ActiveMenuType == SaveMenuPageType::Save && status != 0 &&
      (SaveSystem::GetSaveFlags(saveType, slot) & SaveSystem::WriteProtect))
    return;
  EntryClicked = true;

  ScrWork[SW_SAVEFILENO] = slot;
  ScrWork[SW_SAVEFILETYPE] = static_cast<int>(saveType);
  // 0 = empty, 1 = used, 2 = write protected (the script shows a message)
  const bool protectedSlot =
      (SaveSystem::GetSaveFlags(saveType, slot) & SaveSystem::WriteProtect) &&
      ActiveMenuType == SaveMenuPageType::Save;
  ScrWork[SW_SAVEFILESTATUS] = protectedSlot ? 2 : status;
  ChoiceMade = true;
}

SaveMenu::SaveMenu() : UI::SaveMenu() {
  FadeAnimation.Direction = AnimationDirection::In;
  FadeAnimation.LoopMode = AnimationLoopMode::Stop;
  FadeAnimation.DurationIn = FadeInDuration;
  FadeAnimation.DurationOut = FadeOutDuration;
}

void SaveMenu::ChangePage(int delta) {
  const int page =
      std::clamp(static_cast<int>(ActivePage) + delta, 0, MaxPages() - 1);
  if (page == ActivePage) return;
  ActivePage = static_cast<uint8_t>(page);
  Rebuild();
}

void SaveMenu::Rebuild() {
  if (!ActiveMenuType) return;
  Widgets::Group* old = MainItems;

  const SaveSystem::SaveType saveType = TypeOf(ActiveMenuType);
  Sprite entrySprite, entryHSprite;
  switch (*ActiveMenuType) {
    case SaveMenuPageType::QuickLoad:
      entrySprite = QuickLoadEntrySprite;
      entryHSprite = QuickLoadEntryHighlightedSprite;
      break;
    case SaveMenuPageType::Save:
      entrySprite = SaveEntrySprite;
      entryHSprite = SaveEntryHighlightedSprite;
      break;
    case SaveMenuPageType::Load:
      entrySprite = LoadEntrySprite;
      entryHSprite = LoadEntryHighlightedSprite;
      break;
  }

  MainItems = new Widgets::Group(this);
  MainItems->WrapFocus = false;
  auto onClick = [this](auto* btn) { return MenuButtonOnClick(btn); };

  std::vector<std::vector<SaveEntryButton*>> grid(
      RowsPerPage, std::vector<SaveEntryButton*>(EntriesPerRow));
  for (int i = 0; i < RowsPerPage; i++) {
    for (int j = 0; j < EntriesPerRow; j++) {
      // STEINS;GATE counts down the columns: 01..04 on the left, 05..08 on the right
      const int slot = ActivePage * EntriesPerPage + (Sghd() ? j * RowsPerPage + i : i * EntriesPerRow + j);
      auto* button = new SaveEntryButton(
          slot, entrySprite, entryHSprite,
          glm::vec2(EntryStartX + j * EntryXPadding,
                    EntryStartY + i * EntryYPadding));
      button->OnClickHandler = onClick;
      button->Describe(saveType, slot);
      if (j == EntriesPerRow - 1 && !Sghd()) {
        MainItems->Add(button, FDIR_RIGHT);
      } else {
        MainItems->Add(button);
      }
      grid[i][j] = button;
    }
  }
  for (int j = 0; j < EntriesPerRow; j++) {
    for (int i = 0; i < RowsPerPage - 1; i++) {
      grid[i][j]->SetFocus(grid[i + 1][j], FDIR_DOWN);
      grid[i + 1][j]->SetFocus(grid[i][j], FDIR_UP);
    }
  }

  Sprite nullSprite;
  nullSprite.Bounds = RectF(0.0f, 0.0f, 0.0f, 0.0f);
  auto* prev =
      new Widgets::Button(-1, PrevButtonSprite, PrevButtonHighlightedSprite,
                          nullSprite, PrevButtonPosition);
  auto* next =
      new Widgets::Button(-2, NextButtonSprite, NextButtonHighlightedSprite,
                          nullSprite, NextButtonPosition);
  prev->OnClickHandler = [this](auto* btn) {
    btn->Hovered = false;
    PendingPageDelta = -1;
  };
  next->OnClickHandler = [this](auto* btn) {
    btn->Hovered = false;
    PendingPageDelta = 1;
  };
  MainItems->Add(prev);
  MainItems->Add(next);

  // Centred by hand: TextAlignment::Center does not centre on the position
  const std::string pageStr = fmt::format("{} / {}", ActivePage + 1, MaxPages());
  PageText = LayoutText(pageStr, glm::vec2(0.0f), EntryFontSize + 4,
                        TextAlignment::Left);
  PageText = LayoutText(
      pageStr, PageTextCentre - glm::vec2(GetTextWidth(PageText) / 2.0f, 0.0f),
      EntryFontSize + 4, TextAlignment::Left);

  Slots.clear();
  for (int j = 0; j < EntriesPerRow; j++)
    for (int i = 0; i < RowsPerPage; i++) Slots.push_back(grid[i][j]);

  MainItems->Show();
  Widgets::Button* first = grid[FocusRow][FocusColumn];
  CurrentlyFocusedElement = first;
  first->HasFocus = true;
  delete old;
}

void SaveMenu::Show() {
  if (State != Shown) {
    ActivePage = 0;
    PendingPageDelta = 0;
    FocusRow = FocusColumn = 0;
    delete MainItems;
    MainItems = nullptr;
    CurrentlyFocusedElement = nullptr;
    Rebuild();

    State = Showing;
    FadeAnimation.StartIn();
    if (UI::FocusedMenu != nullptr && UI::FocusedMenu != this) {
      LastFocusedMenu = UI::FocusedMenu;
      LastFocusedMenu->IsFocused = false;
    }
    IsFocused = true;
    UI::FocusedMenu = this;
  }
}

void SaveMenu::Hide() {
  if (State != Hidden) {
    State = Hiding;
    FadeAnimation.StartOut();
    if (MainItems) MainItems->Hide();
    if (LastFocusedMenu != 0) {
      UI::FocusedMenu = LastFocusedMenu;
      LastFocusedMenu->IsFocused = true;
    } else {
      UI::FocusedMenu = 0;
    }
    IsFocused = false;
  }
}

// The original's cursor: up and down go round in the column; left and right cross the columns and go on in the same
// row of the page beside, round from the last to the first. L and R turn the page. One press is one step, decided from
// where the cursor was before it.
void SaveMenu::Navigate() {
  using namespace Impacto::Vm::Interface;
  if (CurrentlyFocusedElement) {
    const int id = static_cast<Widgets::Button*>(CurrentlyFocusedElement)->Id;
    if (id >= 0) FocusColumn = id % EntriesPerPage / RowsPerPage, FocusRow = id % RowsPerPage;
  }
  const uint32_t fired = PADinputButtonRepeatDown;
  const int pages = MaxPages();
  int row = FocusRow, column = FocusColumn, page = ActivePage;
  if (fired & PAD1DOWN) row = (row + 1) % RowsPerPage;
  else if (fired & PAD1UP) row = (row + RowsPerPage - 1) % RowsPerPage;
  else if (fired & PAD1RIGHT) {
    if (++column == EntriesPerRow) column = 0, page = (page + 1) % pages;
  } else if (fired & PAD1LEFT) {
    if (--column < 0) column = EntriesPerRow - 1, page = (page + pages - 1) % pages;
  } else if (fired & PAD1R1) page = (page + 1) % pages;
  else if (fired & PAD1L1) page = (page + pages - 1) % pages;
  if (row == FocusRow && column == FocusColumn && page == ActivePage) return;
  Audio::PlayInGroup(Audio::ACG_SE, "sysse", 1, false, 0.0f);
  FocusRow = row, FocusColumn = column;
  if (page != ActivePage) {
    ActivePage = static_cast<uint8_t>(page);
    Rebuild();
    return;
  }
  if (CurrentlyFocusedElement) CurrentlyFocusedElement->HasFocus = false;
  CurrentlyFocusedElement = Slots[column * RowsPerPage + row];
  CurrentlyFocusedElement->HasFocus = true;
}

void SaveMenu::Update(float dt) {
  if (!Sghd()) UpdateInput(dt);

  FadeAnimation.Update(dt);
  const int alpha = MenuAlpha();
  if (alpha < 256 && State == Shown) {
    Hide();
  } else if (State == Hidden && (alpha == 256 || (Sghd() && alpha > 0 && ActiveMenuType))) {
    Show();
  }
  if (Sghd()) {
    // the script's own fade, not a second one after it
    FadeAnimation.Stop();
    FadeAnimation.Progress = std::clamp(alpha, 0, 256) / 256.0f;
  }

  if (alpha == 256 && FadeAnimation.IsIn())
    State = Shown;
  else if (alpha == 0 && FadeAnimation.IsOut())
    State = Hidden;

  EntryClicked = false;
  if (State == Shown && IsFocused && MainItems && Sghd()) {
    using namespace Impacto::Vm::Interface;
    Navigate();
    const int id = CurrentlyFocusedElement ? static_cast<Widgets::Button*>(CurrentlyFocusedElement)->Id : -1;
    if (id >= 0 && (PADinputButtonWentDown & PAD1Y) && *ActiveMenuType != SaveMenuPageType::QuickLoad &&
        SaveSystem::GetSaveStatus(SaveSystem::SaveType::Full, id) != 0) {
      // DATALOCK: the slot cannot be written over
      SaveSystem::SetSaveFlags(SaveSystem::SaveType::Full, id,
                               SaveSystem::GetSaveFlags(SaveSystem::SaveType::Full, id) ^ SaveSystem::WriteProtect);
      SaveSystem::WriteSaveFile();
      static_cast<SaveEntryButton*>(CurrentlyFocusedElement)->Describe(SaveSystem::SaveType::Full, id);
    }
  }
  if (State == Shown && IsFocused && MainItems) {
    MainItems->Update(dt);
    MainItems->UpdateInput(dt);

    // The widgets are done with this frame's input: now it is safe to replace
    // them
    if (PendingPageDelta != 0) {
      const int delta = PendingPageDelta;
      PendingPageDelta = 0;
      ChangePage(delta);
    }

    // The script confirms the selected slot on any OK press (ControlOnJump),
    // so a tap that is not on a slot entry (empty space, PREV/NEXT) must not
    // reach it: it would act on the slot that was selected last (same idea as
    // the guard in the CC system menu).
    using namespace Impacto::Vm::Interface;
    const bool pointing = Input::CurrentInputDevice == Input::Device::Mouse ||
                          Input::CurrentInputDevice == Input::Device::Touch;
    if (((pointing && (PADinputMouseWentDown & PAD1A)) ||
         (Sghd() && ((PADinputButtonWentDown | PADinputMouseWentDown) & PAD1A))) && !EntryClicked) {
      PADinputMouseWentDown &= ~PAD1A;
      PADinputButtonWentDown &= ~PAD1A;
    }
  }
}

void SaveMenu::Render() {
  if (State == Hidden || !ActiveMenuType || !MainItems) return;
  glm::vec4 col(1.0f, 1.0f, 1.0f, FadeAnimation.Progress);
  switch (*ActiveMenuType) {
    case SaveMenuPageType::QuickLoad:
      Renderer->DrawSprite(
          QuickLoadBackgroundSprite.value_or(SaveMenuBackgroundSprite),
          glm::vec2(0.0f), col);
      Renderer->DrawSprite(QuickLoadTextSprite, MenuTitleTextPos, col);
      break;
    case SaveMenuPageType::Save:
      Renderer->DrawSprite(
          SaveBackgroundSprite.value_or(SaveMenuBackgroundSprite),
          glm::vec2(0.0f), col);
      Renderer->DrawSprite(SaveTextSprite, MenuTitleTextPos, col);
      break;
    case SaveMenuPageType::Load:
      Renderer->DrawSprite(
          LoadBackgroundSprite.value_or(SaveMenuBackgroundSprite),
          glm::vec2(0.0f), col);
      Renderer->DrawSprite(LoadTextSprite, MenuTitleTextPos, col);
      break;
  }
  MainItems->Tint = col;
  MainItems->Render();
  if (Sghd()) {
    // the page of six: its number and a row of lights, from the sheet of the screen
    const SpriteSheet& sheet = (*ActiveMenuType == SaveMenuPageType::Save   ? SaveEntrySprite
                                : *ActiveMenuType == SaveMenuPageType::Load ? LoadEntrySprite
                                                                            : QuickLoadEntrySprite).Sheet;
    const auto piece = [&](float x, float y, float w, float h, float atX, float atY) {
      Sprite s;
      s.Sheet = sheet;
      s.Bounds = RectF(x, y, w, h);
      Renderer->DrawSprite(s, glm::vec2(atX, atY), col);
    };
    if (const auto& guide = *ActiveMenuType == SaveMenuPageType::QuickLoad ? GuidePageSprite : GuideLockSprite)
      Renderer->DrawSprite(*guide, glm::vec2(1.0f, 995.0f), col);
    const int pages = MaxPages();
    const float x0 = 960.0f - (float)pages * 85.0f / 2.0f;
    for (int i = 0; i < pages; i++)
      piece(i == ActivePage ? 2093.0f : 1920.5f, 233.0f, 86.0f, 30.0f, x0 + 85.0f * (float)i, 921.0f);
    piece(1921.0f + 48.0f * (float)(ActivePage + 1), 172.0f, 48.0f, 60.0f, 1700.0f, 896.0f);
    piece(2404.0f, 186.0f, 52.0f, 44.0f, 1750.0f, 908.0f);
    return;
  }
  Profile::Dialogue::DialogueFont->DrawProcessedText(
      PageText, col.a, Fonts::RendererOutlineMode::Full);
}

}  // namespace MO6TWPC
}  // namespace UI
}  // namespace Impacto
