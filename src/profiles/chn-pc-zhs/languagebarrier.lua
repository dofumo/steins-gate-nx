local patchDir = ChnPcGameDir .. "/languagebarrier";

-- A file the configuration names: inside the game folder and there. Reported by
-- its name only.
local function File(dir, name)
    if type(name) ~= "string" or name == "" or name:find("..", 1, true) or name:find("[\\:]") or name:sub(1, 1) == "/" then
        error("路径无效", 0);
    end
    local file = io.open(dir .. "/" .. name, "rb");
    if not file then error("缺少文件 " .. name, 0) end
    file:close();
    return dir .. "/" .. name;
end

local function Apply(patchdef)
    for _, path in ipairs({"base.archiveRedirection", "base.fileRedirection", "base.charset", "base.extendedcharset",
                           "settings.newTextSystem.setters", "settings.karaokeSubs.choices.all.fmv.subs"}) do
        local value = patchdef;
        for key in path:gmatch("[^.]+") do value = type(value) == "table" and value[key] or nil end
        if value == nil then error("缺少 " .. path, 0) end
    end
    local base = patchdef.base;

    -- archiveRedirection: whole archives (the Japanese language slot holds the
    -- Chinese text). c0data is the patch's archive of single replacement files.
    local mounts = root.Vfs.Mounts;
    for mount, archive in pairs({script = "script", mes = "mes00", c0data = "c0data"}) do
        mounts[mount] = {File(patchDir, base.archiveRedirection[archive] .. ".cpk")};
    end

    -- fileRedirection: single files, by id. Entries for language 1 belong to the
    -- English slot. Entries with "lcsid" name a second version of a character
    -- whose "id" is byte-identical to the original file; when the patch picks it
    -- is not known, so the original is kept.
    local redirects = {};
    for archive, files in pairs(base.fileRedirection) do
        for key, value in pairs(files) do
            local target = value;
            if type(value) == "table" then
                target = value.lcsid == nil and value.lang ~= 1 and value.id or nil;
            end
            if target ~= nil then
                redirects[#redirects + 1] = {archive, math.tointeger(tonumber(key)), "c0data", math.tointeger(target)};
            end
        end
    end
    -- (The config picture: script 2 loads system 6 or, for the Chinese text, the added 666.)
    root.Vfs.Redirects = redirects;

    -- hookText: the translated scripts index the patch's own character table.
    -- Private use code points stand for special and italic glyphs described in
    -- extendedcharset.
    local charset = {};
    local italic = {};
    do
        local index = 0;
        for _, code in utf8.codes(base.charset) do
            local extended = base.extendedcharset[string.format("%04X", index)];
            if extended then
                if code >= 0xE000 and code <= 0xF8FF then
                    code = utf8.codepoint(extended.glyph or extended.text);
                end
                if extended.italic and not extended.regular then italic[#italic + 1] = index end
            end
            charset[#charset + 1] = utf8.char(code);
            index = index + 1;
        end
    end

    local setters = patchdef.settings.newTextSystem.setters;
    local fontPath = File(ChnPcGameDir, setters.fontPath);
    local lineStartForbidden, lineEndForbidden = {}, {};
    for _, code in utf8.codes(setters.type1Punctuation) do lineStartForbidden[code] = true end
    for _, code in utf8.codes(setters.type2Punctuation) do lineEndForbidden[code] = true end

    root.Charset.Flags = {};
    for i = 1, #charset do
        local code = utf8.codepoint(charset[i]);
        local flags = 0;
        if code == 0x20 or code == 0x3000 then
            flags = CharacterTypeFlags.Space | CharacterTypeFlags.WordStartingPunct;
        elseif lineStartForbidden[code] and not lineEndForbidden[code] then
            flags = CharacterTypeFlags.WordEndingPunct;
        elseif lineEndForbidden[code] and not lineStartForbidden[code] then
            flags = CharacterTypeFlags.WordStartingPunct;
        end
        root.Charset.Flags[i - 1] = flags;
    end

    root.Fonts["Default"] = {
        Type = FontType.Charset,
        Path = fontPath,
        Charset = table.concat(charset),
        BitmapEmWidth = 32,
        BitmapEmHeight = 32,
        -- the patch draws the glyphs smaller than the size of the text (FT2_SCALING of its TextRendering.cpp)
        -- and the baseline an eighth of the size above its lower edge
        GlyphScale = 0.85,
        Baseline = 0.875,
        Italic = italic,
        SpaceWidth = base.spaceWidthPixels or 13
    };
    root.Fonts["LanguageBarrier"] = nil;
    root.SpriteSheets["FontLBForeground"] = nil;
    root.SpriteSheets["FontLBOutline"] = nil;
    root.SpriteSheets["Font"] = nil;

    -- fmv: ASS subtitles for movies, and the fonts they name
    local mappings = {};
    local subs = patchdef.settings.karaokeSubs.choices.all.fmv.subs;
    for movieId, file in pairs(subs) do
        mappings[math.tointeger(tonumber(movieId))] = {
            {Type = SubtitleType.Ass, Config = SubtitleConfigType.Karaoke | SubtitleConfigType.Translation, Path = File(patchDir .. "/subs", file)}
        };
    end
    root.GameFeatures = root.GameFeatures | GameFeature.Subtitles;
    root.Subtitle = {
        SubtitleMappings = {["movie"] = mappings},
        SubtitleFontsDir = {patchDir .. "/subs/fonts"}
    };

    root.WindowName = "CHAOS;HEAD NOAH";
end

-- Without a usable configuration the game would start with the Japanese text and
-- write into the saves of the Chinese version: the engine shows LoadError and
-- ends. (The profile snapshot tool runs without game data and records that.)
local ok, result = pcall(ReadJsonFile, patchDir .. "/patchdef.json");
local reason;
if not ok then
    reason = "目录里的 patchdef.json 格式错误";
elseif not result then
    reason = "目录里找不到 patchdef.json";
else
    ok, result = pcall(Apply, result);
    if not ok then
        reason = "目录里的 patchdef.json 不能使用（" .. tostring(result) .. "）";
    end
end
if reason then
    root.LoadError = "汉化补丁不能使用：languagebarrier " .. reason ..
        "。\n请重新安装完整的汉化补丁（1.0.2），再启动游戏。";
end
