-- Shared by chn-pc and chn-pc-zhs. Starts from the upstream CHN profile; the
-- Steam release numbers its system archive differently, so only the parts
-- checked against the Steam data are re-pointed here.
include(root.BasePaths.RootProfilesDir .. "/chn/game.lua");

-- The Steam executable is a newer engine build than the one CHN stands for.
root.Vm.GameInstructionSet = InstructionSet.NOAH;
root.Vm.ScrWorkMesStructSize = 10;
root.Vm.ScrWorkMaskCount = 3;
root.Vm.ScrWorkMaskStructSize = 10;
root.Vm.ScrWorkMaskPri2Offset = 7;
root.UseMoviePriority = true;
-- The waves of 10:30 bend the captured screen in the delusions (0x140014c50): room for 100, 161 x 91 points.
root.UseWaveEffects = true;
root.WaveEffects = { WaveMaxCount = 100, BGWaveGridSize = { X = 161, Y = 91 } };
root.PlatformId = 2097152; -- 0x200000, Game_Steam.exe 0x140057080
do
    local sv = root.ScriptVars;
    sv.SW_MESWIN0TYPE = 4362;
    sv.SW_CHA1ROTX_OFS = 2502;
    sv.SW_CHA1ROTY_OFS = 2503;
    sv.SW_CHA1ROTZ_OFS = 2504;
end

-- the default keys of this release (0x1400475f0) where they differ from the shared table
do
    local SC, keys = KeyboardScanCode, root.Input.KBcustom;
    keys[6] = {SC._DELETE};
    keys[54] = nil;
    keys[55] = {SC._F4};
    keys[56] = {SC._F5};
    keys[57] = {SC._F6};
    keys[58] = {SC._F9};
    keys[59] = {SC._F7};
    keys[60] = {SC._F11};
    keys[61] = {SC._ESCAPE};
    keys[62] = {SC._F10};
    keys[64] = {SC._LSHIFT, SC._RSHIFT};
end

-- resources/chn/icondata is not part of the pinned checkout
root.WindowIconPath = nil;
root.CursorArrowPath = nil;
root.CursorPointerPath = nil;

include(root.BasePaths.RootProfilesDir .. "/chn-pc/vfs.lua");

-- The interface is the original's code (src/games/noah); the save file has the format of the PC release.
root.GameSpecific = { Type = GameSpecificType.NOAH };
root.SaveData = { Type = SaveDataType.None, WriteSystemDataOnBackground = true, SaveFilePath = root.BasePaths.RootSavesDir .. "/" .. ChnPcId .. "/SYSTEM" };
root.TitleMenu = nil;

-- The upstream wait icon uses a stale key and frame coordinates outside the
-- Steam sheet (system 30 is 600 pixels high). Disabled until it is measured.
root.Dialogue.WaitIconCurrentType = WaitIconType.None;

-- Hover areas missing from the upstream CHN message box. The button centres are
-- the same as in the CC profile, so its areas are used (not checked in game).
root.SysMesBoxDisplay.ButtonYesHoverBounds = { X = 1128, Y = 847, Width = 141, Height = 103 };
root.SysMesBoxDisplay.ButtonNoHoverBounds = { X = 1224, Y = 744, Width = 156, Height = 121 };
root.SysMesBoxDisplay.ButtonOkHoverBounds = { X = 0, Y = 0, Width = 0, Height = 0 };
