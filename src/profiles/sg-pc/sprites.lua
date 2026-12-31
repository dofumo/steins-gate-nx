-- STEINS;GATE (Steam) sprite sheets. Ids are the order of the system.mpk table of contents:
--  2 BACKLOG, 3 BLOGMASK, 6 DATA01, 9 FONT, 27 SYSMESSWINDOW, 30 TITLE_CHIP (see docs/steins-gate-steam-sghd.md).
-- The sheets below that are not measured yet ("MesBox", "NamePlate", "Menu", "MenuChip", "Title", "SysMesBox") alias
-- the Data sheet so that the copied Chaos;Child HUD definitions still load; their sprites are placeholders.
root.SpriteSheets = {
    -- The phone textures are loaded by the scripts (LoadTexture into surfaces 170..179), so these sheets are script
    -- handled: 15 PACG, 16..20 PHONE / _B.._E (one per phone design), 21 PHONE2, 22 PHONE3, 23 PWCG, 24 PWCGTHUM.
    ["ClearListMenu"] = {
        Path = { Mount = "system", Id = 4 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["AlbumMenu"] = {
        Path = { Mount = "system", Id = 0 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["AlbumThumbs"] = {
        Path = { Mount = "system", Id = 1 },
        DesignWidth = 3072,
        DesignHeight = 4224,
        ScriptHandled = true
    },
    ["SoundMenu"] = {
        Path = { Mount = "system", Id = 14 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["MovieMenu"] = {
        Path = { Mount = "system", Id = 13 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["Phone"] = {
        Path = { Mount = "system", Id = 16 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["PhoneB"] = {
        Path = { Mount = "system", Id = 17 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["PhoneC"] = {
        Path = { Mount = "system", Id = 18 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["PhoneD"] = {
        Path = { Mount = "system", Id = 19 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["PhoneE"] = {
        Path = { Mount = "system", Id = 20 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["Phone2"] = {
        Path = { Mount = "system", Id = 21 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["Phone3"] = {
        Path = { Mount = "system", Id = 22 },
        DesignWidth = 3072,
        DesignHeight = 1536,
        ScriptHandled = true
    },
    ["PhoneWallpapers"] = {
        Path = { Mount = "system", Id = 23 },
        DesignWidth = 4096,
        DesignHeight = 2048,
        ScriptHandled = true
    },
    ["PhoneWallpaperThumbs"] = {
        Path = { Mount = "system", Id = 24 },
        DesignWidth = 768,
        DesignHeight = 768,
        ScriptHandled = true
    },
    ["PhonePictures"] = {
        Path = { Mount = "system", Id = 15 },
        DesignWidth = 4096,
        DesignHeight = 4096,
        ScriptHandled = true
    },
    ["Data"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    },
    ["Font"] = {
        Path = { Mount = "system", Id = 9 },
        DesignWidth = root.SgPcFontCells and root.SgPcFontCells.Columns * root.SgPcFontCells.Size.X or 3072,
        DesignHeight = root.SgPcFontCells and root.SgPcFontCells.Rows * root.SgPcFontCells.Size.Y or 48 * root.SgPcFontRows,
        -- the 2018 Chinese patch draws id 226 (middle dot) as a centred full-width glyph; the original's is
        -- proportional (advance 32 in font-widths.lua)
        -- a font redrawn inside system.mpk brings no list of widths: they are measured. Keep: the original's own signs
        -- that are narrow but stand in a full cell { cell, right edge, ... }
        InkWidths = not root.SgPcPatchWidths and { CellSize = 48, Columns = 64, FirstWide = 227, MaxLeft = 8,
            MaxRight = 36, Pad = 3, Keep = { 232, 33, 233, 32, 234, 27, 235, 34, 236, 34, 237, 34, 238, 36, 239, 32, 240, 32, 241, 36, 242, 34, 243, 31, 244, 30, 245, 34, 246, 34, 247, 34, 248, 36, 249, 35, 250, 28, 251, 30, 252, 32, 253, 35, 267, 16, 268, 22, 269, 12, 270, 32, 271, 34, 273, 23, 2880, 34, 2885, 23, 2888, 23, 2893, 23 } } or nil,
        CentredInkProbe = not root.SgPcFontCells and { CellSize = 48, Columns = 64, Cells = { 226 } } or nil,
    },
    ["TitleChip"] = {
        Path = { Mount = "system", Id = 30 },
        DesignWidth = 3072,
        DesignHeight = 1536
    },
    ["Backlog"] = {
        Path = { Mount = "system", Id = 2 },
        DesignWidth = 2048,
        DesignHeight = 1080
    },
    ["BacklogMask"] = {
        Path = { Mount = "system", Id = 3 },
        DesignWidth = 1920,
        DesignHeight = 1080
    },
    ["TipsMask"] = {
        Path = { Mount = "system", Id = 29 },
        DesignWidth = 1920,
        DesignHeight = 1080
    },
    ["MesBox"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    },
    ["NamePlate"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    },
    ["Menu"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    },
    ["MenuChip"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    },
    ["Title"] = {
        Path = { Mount = "system", Id = 30 },
        DesignWidth = 3072,
        DesignHeight = 1536
    },
    ["SysMesBox"] = {
        Path = { Mount = "system", Id = 6 },
        DesignWidth = 3072,
        DesignHeight = 1788
    }
};

if root.SgPcPatchOutline then   -- a patch's drawings of the letters' outlines
    root.SpriteSheets["FontOutline"] = { Path = root.SgPcPatchOutline.Path, DesignWidth = root.SgPcPatchOutline.Width,
        DesignHeight = root.SgPcPatchOutline.Height };
end

root.Sprites = {};


-- The console's buttons in the hints that show keyboard keys (nxtools/mkbuttons.py)
root.SgPcSwitchButtons = HomeDir ~= nil or os.getenv("SGPC_BUTTONS") ~= nil;
if root.SgPcSwitchButtons then
    include(root.BasePaths.RootProfilesDir .. '/sg-pc/buttons.lua');
    local dir = HomeDir and "resources/sg/" or "nxfiles/resources/sg/";
    local hints = { Path = dir .. "hints.png", X = 0, Y = 1530, Rects = root.SgPcButtonRects,
        Original = root.SgPcOriginalSystem and { Mount = root.SgPcOriginalSystem, Id = 6 } or nil };
    local data = root.SpriteSheets["Data"].Path;
    for _, sheet in pairs(root.SpriteSheets) do   -- (several names share DATA01)
        if type(sheet.Path) == "table" and sheet.Path.Mount == data.Mount and sheet.Path.Id == data.Id then sheet.Overlay = hints; end
    end
    root.SpriteSheets["TitleChip"].Overlay = { Path = dir .. "press.png", X = 312, Y = 1082,   -- "Press Enter"
        Rects = { { X = 2, Y = 1084, Width = 596, Height = 42, FromX = 0, FromY = 2, LastWord = true } } };
end
