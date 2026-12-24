-- ReClaw tester for the original game: plays reclaw_script.txt and logs Claw and
-- the watched objects every frame of gameplay into reclog.txt.
-- Script lines (T = ms of game time since the first gameplay frame):
--   T down KEY | T up KEY | T tap KEY MS | T tp X Y | T watch NAME (logic name part, * = all, BOSS = the boss)
--   T unlink X Y (the stacked crate at X Y falls as if the one below it broke)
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

-- the C++ object behind an object of a class logic ([ObjectV+0x18]): its state
-- (member function in [obj+4]) and a few fields, given as "cx=OFF,OFF,..." in the script
local cfields = {}
local function cobj(o)
    local ok, r = pcall(function()
        local v = ffi.cast("int*", o._v)
        local p = v[6]
        if p == 0 or p < 0x10000 then return "" end
        local q = ffi.cast("int*", p)
        local out = string.format(" vs=%d vt=%d st=0x%X", v[7], v[8], q[1])
        for _, off in ipairs(cfields) do
            if off == 0xFFFF then
                for k = 0, 0x4a0 / 4 - 1 do
                    local x = q[k]
                    if x >= 0x401000 and x < 0x50c000 then out = out .. string.format(" c%X=%X", k * 4, x) end
                end
            else
                out = out .. string.format(" f%X=%d", off, q[off / 4])
            end
        end
        return out
    end)
    return ok and r or ""
end

-- what an object can hurt: its attack rectangle, attack type flags and damage
local function arect(o)
    local ok, r = pcall(function()
        local a = o.AttackRect
        return string.format(" ar=%d,%d,%d,%d at=%X dmg=%d", a.Left, a.Top, a.Right, a.Bottom, o.AttackTypeFlags, o.Damage)
    end)
    return ok and r or ""
end

local function img(o)
    local ok, n = pcall(function() return tostring(o.Image) end)
    return ok and n or "?"
end

M.map = function(ptr)
    if _chameleon[0] ~= chamStates.Gameplay then return end
    local t = GetTime()
    if not f then
        f = io.open("reclog.txt", "w"); t0 = t; load()
        -- state -> handler maps (Raux 0x53a888, base enemy 0x5acd30)
        for _, m in ipairs({ 0x53a888, 0x5acd30 }) do
            local q = ffi.cast("int*", m)
            local mn, mx, arr, stride = q[2], q[3], q[4], q[6]
            f:write(string.format("map %X min=%d max=%d arr=%X stride=%d\n", m, mn, mx, arr, stride))
            if arr ~= 0 and stride > 0 and mx - mn < 5000 then
                for st = mn, mx do
                    local e = ffi.cast("int*", arr + (st - mn) * stride)
                    if e[0] ~= 0 then
                        local line = string.format("  %d -> %X", st, e[0])
                        if e[0] > 0x1000000 then
                            local nd = ffi.cast("int*", e[0])
                            for k = 0, 7 do line = line .. string.format(" %X", nd[k]) end
                        end
                        f:write(line .. "\n")
                    end
                end
            end
        end
    end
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
        elseif a == "cfields" then for x in b:gmatch("[^,]+") do table.insert(cfields, tonumber(x, 16)) end
        elseif a == "unlink" then
            -- a stacked crate loses the one below it (CLAW.EXE 0x4358b0 does this when that one breaks)
            LoopThroughObjects(function(o)
                if logic(o) == "Crate" and o.X == tonumber(b) and o.Y == tonumber(cc) then
                    ffi.cast("int*", ffi.cast("int*", o._v)[6])[0x42c / 4] = 0
                end
            end)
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
                    f:write(string.format("t=%d obj %d %s %d,%d hp=%d img=%s i=%d dir=%d sx=%d sy=%d mr=%d,%d,%d,%d", rt, o.ID, n, o.X, o.Y, o.Health, img(o), o.I, o.Direction, o.SpeedX, o.SpeedY, o.MoveRect.Left, o.MoveRect.Top, o.MoveRect.Right, o.MoveRect.Bottom) .. arect(o) .. cobj(o) .. "\n")
                    break
                end
            end
        end)
    end
end
return M
