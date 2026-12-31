-- Patches and mods for STEINS;GATE (Steam), without changing the game's files.
--   * a patch built on Committee of Zero's LanguageBarrier (a folder "languagebarrier" with patchdef.json), installed in
--     the game's folder or put in mods/<name>/ : its scripts, pictures, font, letter widths, videos and subtitles are read
--     straight from its own files. Its Windows programs (.dll, .asi, .exe) are not used. Some patches split it: part of the
--     files in GATE/languagebarrier, and lists of moved pictures and dates in reloaded2/Mods/<mod> (Gero Saga's).
--   * mods/<name>/<archive>.mpk            an archive whose files take the place of the game's files with the same number
--   * mods/<name>/<archive>/<file>         single files, by the name or the number they have in the game's archive
--   * mods/<name>/movie/<video>            a video with the game's name for it (.bk2, or .mp4 / .webm)
-- Mods are read in alphabetical order, the last one wins. A name that starts with "_" is skipped.
local dataDir = root.SgPcDataDir;
local gameDir = dataDir:gsub("/USRDIR$", "");
local modsDir = root.SgPcModsDir;
local Mounts, Redirects = root.Vfs.Mounts, {};
local movieNames = Mounts["movie"][1].Names;
root.SgPcPatchInfo = {};

local gameFile = nil;   -- Game.exe, whatever its case
for _, e in ipairs(listDir(gameDir)) do if not e[2] and e[1]:lower() == "game.exe" then gameFile = gameDir .. "/" .. e[1]; end end
root.SgPcGameFile = gameFile;

local function info(text) root.SgPcPatchInfo[#root.SgPcPatchInfo + 1] = text; print(text .. "\n"); end
local function slurp(path)
    local f = io.open(path, "rb");
    if not f then return nil; end
    local s = f:read("a"); f:close();
    return s;
end
-- { lower case name = {name, isDirectory} }: Windows does not mind the case, the card's names are as they are
local function entries(dir)
    local t = {};
    for _, e in ipairs(listDir(dir)) do t[e[1]:lower()] = e; end
    return t;
end
local function find(dir, name)
    local e = entries(dir)[name:lower()];
    return e and (dir .. "/" .. e[1]) or nil;
end
-- the first of the folders that has `name` (a path with "/" goes down through folders)
local function findIn(dirs, name)
    for _, dir in ipairs(dirs) do
        local at = dir;
        for part in name:gmatch("[^/]+") do at = at and find(at, part); end
        if at then return at; end
    end
end
local function stem(name) return (name:lower():gsub("%.[^.]*$", "")); end

-- JSON, as far as the patches use it (comments allowed)
local function json(s)
    local p = 1;
    local value;
    local function skip()
        while true do
            p = s:find("[^%s\239\187\191]", p) or #s + 1;
            if s:sub(p, p + 1) == "//" then p = s:find("\n", p, true) or #s + 1;
            elseif s:sub(p, p + 1) == "/*" then p = (select(2, s:find("*/", p, true)) or #s) + 1;
            else return; end
        end
    end
    local escapes = { b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" };
    local function str()
        local out = {};
        p = p + 1;
        while true do
            local q = s:find('["\\]', p) or error("unfinished text");
            out[#out + 1] = s:sub(p, q - 1);
            if s:sub(q, q) == '"' then p = q + 1; return table.concat(out); end
            local c = s:sub(q + 1, q + 1);
            if c == "u" then
                out[#out + 1] = utf8.char(tonumber(s:sub(q + 2, q + 5), 16) or 63); p = q + 6;
            else out[#out + 1] = escapes[c] or c; p = q + 2; end
        end
    end
    value = function()
        skip();
        local c = s:sub(p, p);
        if c == "{" or c == "[" then
            local t, close = {}, c == "{" and "}" or "]";
            p = p + 1; skip();
            while s:sub(p, p) ~= close do
                if p > #s then error("unfinished list"); end
                if c == "{" then
                    local k = str(); skip(); p = p + 1; t[k] = value();
                else t[#t + 1] = value(); end
                skip();
                if s:sub(p, p) == "," then p = p + 1; skip(); end
            end
            p = p + 1;
            return t;
        elseif c == '"' then return str(); end
        local w = s:match("^[%w%.%+%-]+", p) or error("unknown sign at " .. p);
        p = p + #w;
        if w == "true" then return true; elseif w == "false" then return false; elseif w == "null" then return nil; end
        return tonumber(w);
    end
    return value();
end
local function readJson(path)
    local s = path and slurp(path);
    if not s then return nil; end
    local ok, r = pcall(json, s);
    if ok and type(r) == "table" then return r; end
    info("Not readable: " .. path .. " (" .. tostring(r) .. ")");
    return nil;
end
local function merge(into, from)
    for k, v in pairs(from) do
        if type(v) == "table" and type(into[k]) == "table" then merge(into[k], v); else into[k] = v; end
    end
end

-- { lower case name (with and without its ending) = number } of an MPK archive
local tables = {};
local function mpkNames(path)
    if tables[path] then return tables[path]; end
    local t, f = {}, io.open(path, "rb");
    if f then
        local head = f:read(0x40) or "";
        if head:sub(1, 4) == "MPK\0" and #head == 0x40 then
            for _ = 1, string.unpack("<I4", head, 9) do
                local e = f:read(0x100);
                if not e or #e < 0x100 then break; end
                local id, name = string.unpack("<I4", e, 5), e:sub(33):match("^[^\0]*"):lower();
                t[name] = id;
                if t[stem(name)] == nil then t[stem(name)] = id; end
            end
        end
        f:close();
    end
    tables[path] = t;
    return t;
end

local function dropRedirects(mount, ids)
    for id in pairs(ids) do Redirects[mount .. ":" .. id] = nil; end
end
local function mountArchive(mount, path)
    local list, ids = Mounts[mount], {};
    if not list then list = {}; Mounts[mount] = list; end
    list[#list + 1] = path;
    for _, id in pairs(mpkNames(path)) do ids[id] = true; end
    dropRedirects(mount, ids);
end
-- files = { id = file name in dir }
local function mountFiles(mount, dir, files)
    local top, names = -1, {};
    for id in pairs(files) do top = math.max(top, id); end
    if top < 0 then return 0; end
    local n = 0;
    for id = 0, top do
        names[id + 1] = files[id] or ("\1" .. id);  -- (a name that no file has)
        if files[id] then n = n + 1; end
    end
    local list = Mounts[mount];
    list[#list + 1] = { Path = dir, Names = names };
    dropRedirects(mount, files);
    return n;
end
local movieIds = {};
for i, name in ipairs(movieNames) do movieIds[stem(name)] = i - 1; end
local function mountMovies(dir, wanted)  -- wanted: { file name = the video it stands for }, or nil for all by name
    local files = {};
    for _, e in ipairs(listDir(dir)) do
        if not e[2] then
            local id = movieIds[wanted and wanted[e[1]:lower()] or (not wanted and stem(e[1])) or ""];
            if id then files[id] = e[1]; end
        end
    end
    return mountFiles("movie", dir, files);
end

local subtitles, subtitleFonts, movieSounds = {}, nil, {};

-- How a patch's sheet of letters is divided: square cells, as many as it has widths for. The game's own is 64 across.
local function sheetSize(b)
    if b:sub(2, 4) == "PNG" then return string.unpack(">I4I4", b, 17); end
    if b:sub(1, 4) == "DDS " then local h, w = string.unpack("<I4I4", b, 13); return w, h; end
end
local function columnsOf(w, h, count)
    if w % 64 == 0 and h % (w // 64) == 0 then
        local rows = h // (w // 64);
        if rows * 64 >= count and (rows - 1) * 64 < count then return 64; end
    end
    for columns = 256, 8, -1 do
        if w % columns == 0 and h % (w // columns) == 0 then
            local rows = h // (w // columns);
            if rows * columns >= count and (rows - 1) * columns < count then return columns; end
        end
    end
end

local options = {};     -- what the engine does differently (src/profile/patchoptions.h)

-- The parts of pictures that a patch moved: { sprites = { { enabled, atlas = { original, edit }, offset }, ... } }
local function movedPictures(name, dir)
    local ids, n = mpkNames(dataDir .. "/system.mpk"), 0;
    for _, e in ipairs(listDir(dir)) do
        local id = not e[2] and e[1]:lower():match("%.json$") and ids[stem(e[1])];
        local map = id and readJson(dir .. "/" .. e[1]);
        for _, sprite in ipairs(map and map.sprites or {}) do
            local a, o = sprite.atlas, sprite.offset or {};
            if sprite.enabled and a and a.original and a.edit then
                local function rect(r) return { X = r.x, Y = r.y, Width = r.width, Height = r.height }; end
                options.Sprites = options.Sprites or {};
                table.insert(options.Sprites, { File = id, From = rect(a.original), To = rect(a.edit),
                                                Offset = { X = o.x or 0, Y = o.y or 0 } });
                n = n + 1;
            end
        end
    end
    return n;
end
-- Changes to the program that such a mod describes as bytes to look for and to put there. They are not applied (there is
-- no such program here); the ones known by name are done by the engine itself.
local function programChanges(dir)
    local dates, texts = slurp(find(dir, "dateFormat.expatch") or "") or "", slurp(find(dir, "text.expatch") or "") or "";
    if dates:find("save data date", 1, true) and dates:find("day first digit", 1, true) then options.DayFirst = true; end
    if texts:find("inbox list", 1, true) then options.SquishSubjects = true; end
    local function row(title)   -- lea reg, [reg + row]: where a line of text stands on the phone
        local from, to = texts:match(title .. "[^\n]*\n%s*pattern = 8D %x%x (%x%x)[^\n]*\n%s*replacement = bytes%(8D %x%x (%x%x)");
        return from and tonumber(to, 16) - tonumber(from, 16) or 0;
    end
    local out, into = row("phonecall outgoing name"), row("phonecall incomin%a* name");
    if out ~= 0 or into ~= 0 then options.CallNameShift = { X = out, Y = into }; end
end
local function reloadedMods(root_)
    local mods = findIn({ root_ }, "reloaded2/Mods");
    for _, e in ipairs(mods and listDir(mods) or {}) do
        local dir = e[2] and mods .. "/" .. e[1];
        local maps, changes = dir and find(dir, "SpriteMapper"), dir and find(dir, "InabaPatches");
        if maps then
            local n = movedPictures(e[1], maps);
            if n > 0 then info("Patch part \"" .. e[1] .. "\": " .. n .. " pictures moved"); end
        end
        if changes then programChanges(changes); end
    end
end

local function languageBarrier(name, dirs)
    local function find(_, file) return findIn(dirs, file); end
    local dir = dirs;
    local def = readJson(find(dir, "patchdef.json"));
    if not def or type(def.base) ~= "table" then info("Patch \"" .. name .. "\": patchdef.json is missing or damaged"); return; end
    local cfg, chosen = def.base, readJson(find(dir, "defaultconfig.json")) or {};
    -- the songs' subtitles come with and without thousands of moving lights: the plain ones, unless asked for. Not if they
    -- are in another language: Gero Saga's plain ones are still the English of the patch it was made from.
    if chosen.karaokeSubs == "all" then
        local choices = type(def.settings) == "table" and def.settings.karaokeSubs and def.settings.karaokeSubs.choices or {};
        local function text(choice)
            local subs = choices[choice] and choices[choice].fmv and choices[choice].fmv.subs or {};
            return slurp(find(dir, "subs/" .. tostring(subs["ar.bk2"] or subs["op.bk2"])) or "") or "";
        end
        local accents = "\xE1[\xBA\xBB]";   -- of Vietnamese
        if choices.karaonly and (text("karaonly"):find(accents) or not text("all"):find(accents)) then
            chosen.karaokeSubs = "karaonly";
        end
    end
    merge(chosen, readJson(root.BasePaths.RootSavesDir .. "/patch-settings.json") or {});
    for option, s in pairs(def.settings or {}) do
        local v = chosen[option];
        if type(s) == "table" and type(s.setters) == "table" then
            if s.type == "bool" or s.type == nil then
                if v == true then merge(cfg, s.setters); end
            elseif v ~= nil and type(s.setters[tostring(v)]) == "table" then merge(cfg, s.setters[tostring(v)]); end
        elseif type(s) == "table" and type(s.choices) == "table" and type(s.choices[tostring(v)]) == "table" then
            merge(cfg, s.choices[tostring(v)]);
        end
    end
    local pictures, videos = 0, 0;
    -- whole archives (the scripts)
    for file, other in pairs(cfg.physicalFileRedirection or {}) do
        local mount, path = stem(file), find(dir, other);
        if Mounts[mount] and path then mountArchive(mount, path);
        else info("Patch \"" .. name .. "\": " .. tostring(other) .. " is missing"); end
    end
    -- single files, by number, from its own archive
    local own, scripts = find(dir, "c0data.mpk"), {};
    for _, other in pairs(cfg.physicalFileRedirection or {}) do scripts[tostring(other):lower()] = true; end
    for _, d in ipairs(own and {} or dirs) do   -- (each patch calls it by another name)
        for _, e in ipairs(listDir(d)) do
            if not own and not e[2] and e[1]:lower():match("%.mpk$") and not scripts[e[1]:lower()] then own = d .. "/" .. e[1]; end
        end
    end
    if own then
        local mount = "c0data:" .. name;
        Mounts[mount] = { own };
        for archive, list in pairs(cfg.fileRedirection or {}) do
            if Mounts[archive] and type(list) == "table" then
                for id, target in pairs(list) do
                    id, target = tonumber(id), tonumber(target);
                    if id and target then
                        id, target = math.tointeger(id), math.tointeger(target);
                        Redirects[archive .. ":" .. id] = { archive, id, mount, target };
                        pictures = pictures + 1;
                    end
                end
            end
        end
    end
    -- its font is drawn on the game's grid; the widths are for letters 32 high
    local widths = find(dir, "widths.bin");
    Mounts["system:original"] = { dataDir .. "/system.mpk" };   -- to recognise the game's own drawings by
    root.SgPcOriginalSystem = "system:original";
    if widths and cfg.hookText ~= false then
        root.SgPcPatchWidths = { Path = widths, BytesPerGlyph = 1, EmWidth = 32 };
        root.SgPcPatchLetters = #(slurp(widths) or "");
        local outline = cfg.improveDialogueOutlines and cfg.fontOutlineAFileName and find(dir, cfg.fontOutlineAFileName);
        root.SgPcPatchOutline = outline and { Path = outline, Padding = cfg.outlinePadding or 4,
            CellWidth = cfg.outlineCellWidth or 38, CellHeight = cfg.outlineCellHeight or 38 } or nil;
        options.WrapWords = true;
        options.DialogueShift = (tonumber(cfg.dialogueRedesignYOffsetShift) or 0) * 1.5;
        options.LineHeightShift = (tonumber(cfg.dialogueRedesignLineHeightShift) or 0) * 1.5;
        options.PhonePadding = cfg.sghdPhoneXPadding or 0;
    end
    -- videos, and the subtitles over them
    local fmv = type(cfg.fmv) == "table" and cfg.fmv or {};
    local videoDir = find(dir, root.SgPcMovieSize == "1280x720" and "videos/720p" or "videos/1080p") or
        find(dir, "videos/720p") or find(dir, "videos");
    if videoDir and fmv.videoRedirection then
        local wanted = {};
        for original, other in pairs(fmv.videoRedirection) do wanted[tostring(other):lower()] = stem(original); end
        videos = mountMovies(videoDir, wanted);
    end
    if find(dir, "subs") then
        subtitleFonts = find(dir, "subs/fonts") or subtitleFonts;
        local function add(list, kind)
            for original, file in pairs(type(list) == "table" and list or {}) do
                local id, path = movieIds[stem(original)], type(file) == "string" and find(dir, "subs/" .. file);
                if id and path then
                    subtitles[id] = subtitles[id] or {};
                    table.insert(subtitles[id], { Type = SubtitleType.Ass, Path = path, Config = kind });
                end
            end
        end
        add(fmv.subs, SubtitleConfigType.Translation);
    end
    -- sound tracks that take the place of a video's own
    for original, file in pairs(type(fmv.audioRedirection) == "table" and fmv.audioRedirection or {}) do
        local path = type(file) == "string" and find(dir, "audio/" .. file);
        if path then movieSounds[original:lower()] = path; end
    end
    info(string.format("Patch \"%s\": %s, %d pictures, %d videos%s", name, def.patchName or "no title", pictures, videos,
        root.SgPcPatchWidths and ", its own font" or ""));
end

-- A patch as its installer leaves it in the game's folder (or the same files in a mod's folder)
local function installedPatch(name, dir)
    local dirs = {};
    for _, place in ipairs({ "languagebarrier", "GATE/languagebarrier" }) do dirs[#dirs + 1] = findIn({ dir }, place); end
    if #dirs == 0 then return false; end
    languageBarrier(name, dirs);
    reloadedMods(dir);
    return true;
end

local function mod(name, dir)
    local found, any = entries(dir), installedPatch(name, dir);
    for _, place in ipairs({ find(dir, "USRDIR") or false, dir }) do
        if place then
            for lower, e in pairs(entries(place)) do
                local mount, n = stem(lower), 0;
                if e[2] and lower == "movie" then
                    local movies = place .. "/" .. e[1];
                    n = mountMovies(find(movies, root.SgPcMovieSize) or movies);
                elseif not e[2] and lower:match("%.mpk$") and Mounts[mount] then
                    mountArchive(mount, place .. "/" .. e[1]); any = true;
                    info("Mod \"" .. name .. "\": " .. e[1]);
                elseif e[2] and mount == lower and Mounts[mount] and mount ~= "movie" then
                    local known, files = mpkNames(dataDir .. "/" .. mount .. ".mpk"), {};
                    for _, f in ipairs(listDir(place .. "/" .. e[1])) do
                        local id = known[f[1]:lower()] or known[stem(f[1])] or math.tointeger(tonumber(stem(f[1])) or 0.5);
                        if not f[2] and id then files[id] = f[1];
                        elseif not f[2] then info("Mod \"" .. name .. "\": the game has no " .. mount .. "/" .. f[1]); end
                    end
                    n = mountFiles(mount, place .. "/" .. e[1], files);
                end
                if n > 0 then any = true; info(string.format("Mod \"%s\": %d file(s) for %s", name, n, mount)); end
            end
        end
    end
    -- letter widths for a redrawn font: 8000 bytes, one per cell, for cells 48 wide
    local widths = find(dir, "font-widths.bin");
    if widths then root.SgPcPatchWidths = { Path = widths, BytesPerGlyph = 1, EmWidth = 48 }; any = true; end
    if not any then info("Mod \"" .. name .. "\": nothing in it that fits this game"); end
end

installedPatch("game folder", gameDir);
for _, e in ipairs(modsDir and listDir(modsDir) or {}) do
    if e[2] and not e[1]:match("^[_.]") then mod(e[1], modsDir .. "/" .. e[1]); end
end

local list = {};
for _, r in pairs(Redirects) do list[#list + 1] = r; end
table.sort(list, function(a, b) return a[1] < b[1] or (a[1] == b[1] and a[2] < b[2]); end);
if #list > 0 then root.Vfs.Redirects = list; end
if next(movieSounds) then root.MovieSounds = movieSounds; end
if next(subtitles) then
    root.GameFeatures = root.GameFeatures | GameFeature.Subtitles;
    root.Subtitle = { SubtitleMappings = { ["movie"] = subtitles }, SubtitleFontsDir = { subtitleFonts } };
end

-- The rows of the font sheet (system 9), which differ between copies of the game and patches: 64 letters in a row.
local function bytesOf(path, id)   -- the first bytes of file `id` in an MPK archive
    local f, r = io.open(path, "rb"), nil;
    if not f then return nil; end
    local head = f:read(0x40) or "";
    for _ = 1, #head == 0x40 and string.unpack("<I4", head, 9) or 0 do
        local e = f:read(0x100);
        if not e or #e < 0x100 then break; end
        local _, i, at = string.unpack("<I4I4I8", e);
        if i == id then f:seek("set", at); r = f:read(32); break; end
    end
    f:close();
    return r;
end
local function start(mount, id)
    local r = Redirects[mount .. ":" .. id];
    if r then mount, id = r[3], r[4]; end
    for i = #Mounts[mount], 1, -1 do
        local m, b = Mounts[mount][i], nil;
        if type(m) == "table" then
            local f = m.Names[id + 1] and io.open(m.Path .. "/" .. m.Names[id + 1], "rb");
            if f then b = f:read(32); f:close(); end
        else b = bytesOf(m, id); end
        if b then return b; end
    end
end
local w, h = sheetSize(start("system", 9) or "");
root.SgPcFontRows = w and w >= 64 and math.max(1, h * 64 // w) or 46;
-- A patch's sheet can be divided otherwise: Gero Saga's has 56 letters in a row, each in a cell of 72 with room around it
-- (their plug-in puts a letter's place 10 pixels into the cell and draws from 6 to its left and 8 above up to 7 past it).
local columns = w and root.SgPcPatchLetters and columnsOf(w, h, root.SgPcPatchLetters) or 64;
if columns ~= 64 then
    local cell = w // columns;
    local pad = (cell - 48) / 2;   -- 12: the letters' places are 48 high, 1.5 pixels for one of the game's
    local k = pad / 12;
    root.SgPcFontCells = { Columns = columns, Rows = h // cell, Size = { X = cell, Y = cell },
        Origin = { X = 10 * k, Y = 10 * k }, From = { X = 4 * k, Y = 2 * k }, Past = { X = 7 * k, Y = 0 } };
end
if root.SgPcPatchOutline then
    local o = root.SgPcPatchOutline;
    local f = io.open(o.Path, "rb");
    local ow, oh = sheetSize(f and f:read(32) or "");
    if f then f:close(); end
    local size = { X = o.CellWidth * 1.5, Y = o.CellHeight * 1.5 };
    if not ow then root.SgPcPatchOutline = nil;
    elseif columns ~= 64 and ow == w and oh == h then   -- divided like the letters' sheet, the letters 4 pixels further in
        local c = root.SgPcFontCells;
        o.Cells = { Columns = columns, Size = c.Size, Origin = { X = c.Origin.X + o.Padding, Y = c.Origin.Y + o.Padding },
            From = c.From, Past = { X = c.Past.X + o.Padding, Y = o.Padding } };
    else
        o.Cells = { Columns = math.tointeger(ow // size.X), Size = size, Origin = { X = o.Padding, Y = o.Padding },
            From = { X = 0, Y = 0 }, Past = { X = o.Padding, Y = o.Padding } };
    end
    o.Width, o.Height = ow, oh;
end
if next(options) then root.PatchOptions = options; end
