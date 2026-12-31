-- Minimal JSON reader for the LanguageBarrier configuration shipped with a
-- translation (patchdef.json). Returns nil if the file cannot be read.
local function decode(text)
    local pos = 1
    local value

    local function skip()
        pos = text:find("[^ \t\r\n]", pos) or #text + 1
    end

    local escapes = { b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }

    local function str()
        local parts = {}
        pos = pos + 1
        while true do
            local stop = assert(text:find('["\\]', pos), "unterminated string")
            parts[#parts + 1] = text:sub(pos, stop - 1)
            if text:sub(stop, stop) == '"' then
                pos = stop + 1
                return table.concat(parts)
            end
            local c = text:sub(stop + 1, stop + 1)
            if c == "u" then
                local code = tonumber(text:sub(stop + 2, stop + 5), 16)
                pos = stop + 6
                if code >= 0xD800 and code < 0xDC00 then
                    local low = tonumber(text:sub(pos + 2, pos + 5), 16)
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00)
                    pos = pos + 6
                end
                parts[#parts + 1] = utf8.char(code)
            else
                parts[#parts + 1] = escapes[c] or c
                pos = stop + 2
            end
        end
    end

    function value()
        skip()
        local c = text:sub(pos, pos)
        if c == '"' then return str() end
        if c == "{" or c == "[" then
            local close = c == "{" and "}" or "]"
            local result = {}
            pos = pos + 1
            skip()
            while text:sub(pos, pos) ~= close do
                if c == "{" then
                    local key = str()
                    skip()
                    pos = pos + 1 -- ':'
                    result[key] = value()
                else
                    result[#result + 1] = value()
                end
                skip()
                if text:sub(pos, pos) == "," then
                    pos = pos + 1
                    skip()
                end
                assert(pos <= #text, "unterminated container")
            end
            pos = pos + 1
            return result
        end
        local word = assert(text:match("^[-+%.%w]+", pos), "bad value")
        pos = pos + #word
        if word == "true" then return true end
        if word == "false" then return false end
        if word == "null" then return nil end
        return tonumber(word)
    end

    return value()
end

function ReadJsonFile(path)
    local file = io.open(path, "rb")
    if not file then return nil end
    local text = file:read("a")
    file:close()
    if text:sub(1, 3) == "\239\187\191" then text = text:sub(4) end
    return decode(text)
end
