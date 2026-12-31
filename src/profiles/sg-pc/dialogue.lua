root.Sprites["ADVBox"] = {
    Sheet = "Data",
    Bounds = { X = 1150, Y = 1206, Width = 1920, Height = 330 }
};

root.Sprites["ADVBoxMask"] = {
    Sheet = "Data",
    Bounds = { X = 1150, Y = 1206, Width = 1920, Height = 330 }
};

-- the turning gear after the last letter
root.Sprites["WaitIconSprite"] = {
    Sheet = "Data",
    Bounds = { X = 0, Y = 144, Width = 50, Height = 50 },
};

root.Sprites["CallBubble"] = {
    Sheet = "Data",
    Bounds = { X = 1, Y = 953, Width = 932, Height = 293 },
};

root.Dialogue = {
    SystemMesMessageModeIdx = 8,
    TipsMessageModeIdx = 7,

    REVMessageModeIdx = 9,
    REVColor = 0,
    REVNameColor = 61, -- Unsure
    REVOutlineMode = 1,
    REVNameOutlineMode = 1,
    ADVBoxSprite = "ADVBox",
    ADVBoxMask = "ADVBoxMask",
    ADVBoxEffectDuration = 10,
    ADVBoxPos = { X = 0, Y = 750 },
    -- the voice from the phone: a speech bubble over the empty text box (window mode 2)
    CallBubbleSprite = "CallBubble",
    CallBubblePos = { X = 470, Y = 280 },
    -- measured on the original, frame by frame: everything takes 16 frames
    FadeOutDuration = 16 / 60,
    FadeInDuration = 16 / 60,
    TextFadeInDuration = 16 / 60,
    TextFadeOutDuration = 16 / 60,
    DialogueBoxCurrentType = DialogueBoxType.CC,
    NVLBoxMaxOpacity = 0.55,

    -- the name stands in the middle of the bottom edge between two lines that move apart with its width
    FixedNameCenterOnHalfWidth = true,
    NametagCurrentType = NametagType.CenteredTwoPiece,
    NametagPosition = { X = 960, Y = 1026 },
    NametagLeftSprite = "NametagLeft",
    NametagRightSprite = "NametagRight",
    NametagSideOffsets = { X = 282, Y = 0 },
    NametagSidePadding = 30,

    WaitIconCurrentType = WaitIconType.Rotating,
    WaitIconSprite = "WaitIconSprite",
    WaitIconAnimationDuration = 64 / 60, -- one turn in 64 frames, measured on the original
    WaitIconOffset = { X = 0, Y = -43 },
    KeyWaitIconPos = { X = 1800, Y = 960 },

    -- AUTO and SKIP over the pair of still gears in the corner
    AutoIconCurrentType = AutoIconType.CHLCC,
    AutoIconSprite = "AutoIconSprite",
    AutoIconRotationDuration = 0,
    AutoSkipArrowsSprite = "AutoSkipGears",
    AutoSkipArrowsOffset = { X = 23, Y = -7 },
    AutoIconOffset = { X = 1721, Y = 959 },
    SkipIconCurrentType = SkipIconType.CHLCC,
    SkipIconSprite = "SkipIconSprite",
    SkipIconRotationDuration = 0,
    SkipIconOffset = { X = 1721, Y = 959 },
    -- which buttons these are, in the lower left corner
    GuideLabels = {
        { Sprite = "GuideAuto", Position = { X = 0, Y = 1038 } },
        { Sprite = "GuideAutoButton", Position = { X = 5, Y = 1043 } },
        { Sprite = "GuideSkip", Position = { X = 110, Y = 1038 } },
        { Sprite = "GuideSkipButton", Position = { X = 115, Y = 1043 } },
    },
    DialogueFont = "Default",
    SetFontSizeRatio = 800.0,
    DefaultFontSize = 48,
    ColorTable = {
        {0xFFFFFF, 0x000000}, {0x5080FF, 0x000000},
        {0xFF7080, 0x000000}, {0xFFA0F8, 0x000000},
        {0x46FF80, 0x000000}, {0x90FFFF, 0x000000},
        {0xFFFF70, 0x000000}, {0x80FFC0, 0x000000},
        {0xFFB080, 0x000000}, {0xB080FF, 0x000000},
        {0x000000, 0x808080}, {0x000000, 0x5080FF},
        {0x000000, 0xFF7080}, {0x000000, 0xFFA0F8},
        {0x000000, 0x268840}, {0x000000, 0x409999},
        {0x000000, 0x888830}, {0x000000, 0x80FFC0},
        {0x000000, 0xFFB080}, {0x000000, 0xB080FF},
        {0xD0D0D0, 0x000000}, {0xD0D0FF, 0x000000},
        {0xFFD0D0, 0x000000}, {0xFFD0FF, 0x000000},
        {0xD0FFD0, 0x000000}, {0xD0FFFF, 0x000000},
        {0xFFFFD0, 0x000000}, {0xE8FFD0, 0x000000},
        {0xFFE8D0, 0x000000}, {0xD0E8FF, 0x000000},
        {0xFFFFFF, 0x808080}, {0xFFFFFF, 0x5080FF},
        {0xFFFFFF, 0xFF7080}, {0xFFFFFF, 0xFFA0F8},
        {0xFFFFFF, 0x46FF80}, {0xFFFFFF, 0x90FFFF},
        {0xFFFFFF, 0xFFFF70}, {0xFFFFFF, 0x80FFC0},
        {0xFFFFFF, 0xFFB080}, {0xFFFFFF, 0xB080FF},
        {0xFFEEEE, 0x000000}, {0xFFCCCC, 0x000000},
        {0xFFAAAA, 0x000000}, {0xFF9999, 0x000000},
        {0xFF8888, 0x000000}, {0xFFFF00, 0x000000},
        {0xFEF000, 0x000000}, {0xFF7777, 0x000000},
        {0xFF6666, 0x000000}, {0xFF5555, 0x000000},
        {0xFF4444, 0x000000}, {0xFF3333, 0x000000},
        {0xFF2222, 0x000000}, {0xFF0000, 0x000000},
        {0xDD0000, 0x000000}, {0xBB0000, 0x000000},
        {0xB00000, 0x000000}, {0xAA0000, 0x000000},
        {0x950000, 0x000000}, {0x808080, 0x000000},
        {0xAAAAAA, 0x000000}, {0xAAC1C9, 0x000000},
        {0x000000, 0x000000}, {0x000000, 0x000000},
        {0x000000, 0x000000}, {0x000000, 0x000000},
        {0x000000, 0x000000}, {0xF80B0B, 0x000000},
        {0xF8910B, 0x000000}, {0x33F12A, 0x000000}
    },
    MaxPageSize = 2000,
    PageCount = 3,
    ColorTagIsUint8 = false,
};

local function icon(name, x, y, w, h, frames, step, duration)
    MakeAnimation({ Name = name, Sheet = "Data", FirstFrameX = x, FirstFrameY = y, FrameWidth = w, ColWidth = step or w,
                    FrameHeight = h, RowHeight = h, Frames = frames, Duration = duration or 0.5, Rows = 1, Columns = frames,
                    PrimaryDirection = AnimationDirections.Right });
end
local function part(name, sheet, x, y, w, h) root.Sprites[name] = { Sheet = sheet, Bounds = { X = x, Y = y, Width = w, Height = h } }; end
part("AutoIconSprite", "Data", 443, 146, 113, 37);
part("SkipIconSprite", "Data", 443, 184, 113, 37);
part("AutoSkipGears", "Data", 260, 147, 176, 132);
part("GuideAuto", "Data", 2, 722, 106, 40);
part("GuideSkip", "Data", 112, 722, 106, 40);
part("GuideAutoButton", "GuideButtons", 0, 0, 30, 30);
part("GuideSkipButton", "GuideButtons", 32, 0, 30, 30);
root.Sprites["NametagLeft"] = { Sheet = "Data", Bounds = { X = 1163, Y = 1182, Width = 282, Height = 17 } };
root.Sprites["NametagRight"] = { Sheet = "Data", Bounds = { X = 1452, Y = 1182, Width = 282, Height = 17 } };
