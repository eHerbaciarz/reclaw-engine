-- ReClaw tester for the original game: plays reclaw_script.txt and logs Claw and
-- the watched objects every frame of gameplay into reclog.txt.
-- Script lines (T = ms of game time since the first gameplay frame):
--   T down KEY | T up KEY | T tap KEY MS | T tp X Y | T watch NAME (logic name part, * = all, BOSS = the boss)
--   T quit
-- KEY: an InputFlags name (Left, Right, Up, Down, Jump, Attack, Pistol, ...)
local M = {}
local f, t0, cmds, idx, ups, watch = nil, nil, {}, 1, {}, {}

local function load()
    local s = io.open("reclaw_script.txt", "r")
    if not s then return end
    for l in s:lines() do
        l = l:gsub("#.*", "")
        local t, rest = l:match("^%s*(%d+)%s+(.+)$")
        if t then table.insert(cmds, { tonumber(t), rest }) end
    end
    s:close()
    table.sort(cmds, function(a, b) return a[1] < b[1] end)
end

local rev = nil
local function logic(o)
    if not rev then
        rev = {}
        for k, v in pairs(BuiltInLogics) do rev[v] = k end
    end
    local ok, a = pcall(function() return ffi.cast("int*", o._v)[4] end)
    if ok and rev[a] then return rev[a] end
    local ok2, n = pcall(_GetLogicName, o)
    if ok2 and n ~= "<unnamed>" then return n end
    return ok and string.format("0x%X", a) or "?"
end

local function img(o)
    local ok, n = pcall(function() return tostring(o.Image) end)
    return ok and n or "?"
end

M.map = function(ptr)
    if _chameleon[0] ~= chamStates.Gameplay then return end
    local t = GetTime()
    if not f then f = io.open("reclog.txt", "w"); t0 = t; load() end
    local rt = t - t0
    while idx <= #cmds and cmds[idx][1] <= rt do
        local c = cmds[idx][2]; idx = idx + 1
        f:write(string.format("t=%d > %s\n", rt, c))
        local a, b, cc = c:match("^(%S+)%s*(%S*)%s*(%S*)")
        if a == "down" then InputPress(b)
        elseif a == "up" then InputRelease(b)
        elseif a == "tap" then InputPress(b); table.insert(ups, { rt + (tonumber(cc) or 80), b })
        elseif a == "tp" then TeleportClaw(tonumber(b), tonumber(cc))
        elseif a == "watch" then table.insert(watch, b)
        elseif a == "quit" then f:close(); os.exit(0)
        end
    end
    for i = #ups, 1, -1 do
        if ups[i][1] <= rt then InputRelease(ups[i][2]); table.remove(ups, i) end
    end
    local c = GetClaw()
    if c == nil then return end
    local cam = GetCameraPoint()
    f:write(string.format("t=%d claw %d,%d hp=%d img=%s i=%d cam=%d,%d bf=%d mr=%d,%d,%d,%d\n", rt, c.X, c.Y, c.Health, img(c), c.I, cam.X, cam.Y, ffi.cast("int*", 0x53b0f8)[0], c.MoveRect.Left, c.MoveRect.Top, c.MoveRect.Right, c.MoveRect.Bottom))
    if #watch > 0 then
        local boss = GetBoss()
        LoopThroughObjects(function(o)
            if o == c then return end
            local n = logic(o)
            for _, w in ipairs(watch) do
                if w == "*" or (w == "BOSS" and boss ~= nil and o == boss) or n:find(w, 1, true) then
                    f:write(string.format("t=%d obj %d %s %d,%d hp=%d img=%s i=%d dir=%d sx=%d sy=%d mr=%d,%d,%d,%d\n", rt, o.ID, n, o.X, o.Y, o.Health, img(o), o.I, o.Direction, o.SpeedX, o.SpeedY, o.MoveRect.Left, o.MoveRect.Top, o.MoveRect.Right, o.MoveRect.Bottom))
                    break
                end
            end
        end)
    end
end
return M
