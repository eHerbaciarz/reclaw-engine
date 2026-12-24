R"LUA(
-- ReClaw's side of the scripts' API, in Lua. N: what the engine gives (LuaLevel.cpp).
local N = __native
__native = nil
local traceback = debug.traceback
debug, dofile, loadfile, newproxy = nil, nil, nil, nil
-- (compiled chunks are not checked by Lua 5.1)
local loadstring_ = loadstring
function loadstring(s, name)
    if type(s) ~= "string" or s:byte(1) == 27 then return nil, "not a text script" end
    return loadstring_(s, name)
end
load = nil

----------------------------------------------------------------- constants
Flags = { NoHit = 1, AlwaysActive = 2, Safe = 4, AutoHitDamage = 8, OnElevator = 0x10, Destroy = 0x10000, OnDeathTile = 0x400000 }
DrawFlags = { NoDraw = 1, Mirror = 2, Invert = 4, Flash = 8 }
InputFlags = { Jump = 1, Attack = 2, Projectile = 4, ToggleProjectile = 8, Lift = 0x20, Pistol = 0x40, Magic = 0x80,
               Dynamite = 0x100, Special = 0x200, Left = 0x1000000, Right = 0x2000000, Up = 0x4000000, Down = 0x8000000 }
-- (the .WWD format's object types: libwap.h, WAP_OBJECT_TYPE_*)
ObjectType = { Generic = 1, Player = 2, Enemy = 4, Powerup = 8, Shot = 16, PShot = 32, EShot = 64, Special = 128,
               User1 = 256, User2 = 512, User3 = 1024, User4 = 2048 }
TreasureType = setmetatable({ Coin = 33, Coins = 33, MapPiece = 31 }, { __index = function(_, k)
    N.missing("TreasureType." .. tostring(k)); return 33 end })

----------------------------------------------------------------- bits
local function bits(op)
    return function(a, b, ...)
        a, b = (tonumber(a) or 0) % 4294967296, (tonumber(b) or 0) % 4294967296
        local r, p = 0, 1
        while a > 0 or b > 0 do
            local x, y = a % 2, b % 2
            if op(x, y) then r = r + p end
            a, b, p = (a - x) / 2, (b - y) / 2, p * 2
        end
        return r
    end
end
local bor2, band2, bxor2 = bits(function(x, y) return x + y > 0 end), bits(function(x, y) return x + y == 2 end), bits(function(x, y) return x ~= y end)
local function fold(f) return function(a, ...) for i = 1, select("#", ...) do a = f(a, (select(i, ...))) end return a end end
OR, AND, XOR = fold(bor2), fold(band2), fold(bxor2)
function NOT(a) return 4294967295 - (tonumber(a) or 0) % 4294967296 end

-- a number whose bits have names: obj.Flags.AlwaysActive = true, obj.Flags.flags = OR(...)
local function flagset(names, value)
    local v = value or 0
    return setmetatable({}, {
        __index = function(_, k)
            if k == "flags" then return v end
            local m = names[k]
            return m and band2(v, m) ~= 0 or false
        end,
        __newindex = function(_, k, x)
            if k == "flags" then v = tonumber(x) or 0 return end
            local m = names[k]
            if not m then return N.missing("flag " .. tostring(k)) end
            local on = x and x ~= 0
            if on then v = bor2(v, m) elseif band2(v, m) ~= 0 then v = v - m end
        end })
end

----------------------------------------------------------------- objects
local objects, order, pending = {}, {}, {}      -- id -> object
local data = setmetatable({}, { __mode = "k" }) -- object -> its fields
local cameraOn

local function trunc(v) return v >= 0 and math.floor(v) or math.ceil(v) end
local INTS = {}
for w in ("X Y Z I ID State TimeDelay FrameDelay UserFlags XMin XMax YMin YMax XTweak YTweak Counter Speed Width Height " ..
          "HitTypeFlags AttackTypeFlags ObjectTypeFlags PhysicsType Score Points Powerup Damage Smarts Health Direction " ..
          "FacingDir SpeedX SpeedY MoveClawX MoveClawY MoveResX MoveResY"):gmatch("%S+") do INTS[w] = true end
local RECTS = { MoveRect = 1, HitRect = 1, AttackRect = 1, UserRect1 = 1, UserRect2 = 1, ClipRect = 1 }

local function rect(t)
    if not t then return { Left = 0, Top = 0, Right = 0, Bottom = 0 } end
    return { Left = t.Left or t[1] or 0, Top = t.Top or t[2] or 0, Right = t.Right or t[3] or 0, Bottom = t.Bottom or t[4] or 0 }
end

local methods = {}
local meta = {}
meta.__index = function(o, k)
    local m = methods[k]
    if m then return m end
    local d = data[o]
    if d.__native and (k == "X" or k == "Y" or k == "Health") then
        local alive, x, y, hp = N.actorState(d.__native)
        if alive then if k == "X" then return trunc(x) elseif k == "Y" then return trunc(y) else return hp end end
    end
    local v = d[k]
    if v == nil then
        if INTS[k] then return 0 end
        if RECTS[k] then v = rect() d[k] = v return v end
    end
    return v
end
meta.__newindex = function(o, k, v)
    local d = data[o]
    if INTS[k] then
        v = tonumber(v)
        if not v then error("a number expected for " .. k, 2) end
        v = trunc(v)
        if d.__native and (k == "X" or k == "Y") then
            if o[k] == v then return end
            d[k] = v
            N.moveActor(d.__native, k == "X" and v or o.X, k == "Y" and v or o.Y)
            return
        end
    elseif RECTS[k] then v = rect(v)
    elseif k == "Flags" then v = flagset(Flags, type(v) == "table" and v.flags or v)
    elseif k == "DrawFlags" then v = flagset(DrawFlags, type(v) == "table" and v.flags or v)
    end
    d[k] = v
end

local nextId = 0
local function newObject(fields, kind)
    nextId = nextId + 1
    local o, d = {}, { __id = nextId, __kind = kind, __time = 0 }
    data[o] = d
    setmetatable(o, meta)
    d.Flags, d.DrawFlags = flagset(Flags, 0), flagset(DrawFlags, 0)
    d.User = {}
    for i = 0, 7 do d.User[i] = 0 end
    for k, v in pairs(fields) do o[k] = v end
    objects[nextId] = o
    return o, d
end

function methods:Destroy() self.Flags.Destroy = true if data[self].__native then N.destroyActor(data[self].__native) end end
function methods:GetSelf() return self end
function methods:GetData() return data[self] end

function methods:SetImage(name)
    local d = data[self]
    if d.__image == name then return end
    d.__image, d.__frames = name, nil
    if d.__actor then
        d.__frames = N.setImages(d.__id, name)
        local f = d.__frames
        if #f > 0 and (not d.I or d.I < f[1] or d.I > f[#f]) then d.I = f[1] end
    end
end

function methods:SetFrame(n) data[self].I = trunc(n) end

-- GAME_CYCLE100: every picture for 100 ms, in a loop; GAME_FORWARD50 / BACKWARD50: once
function methods:SetAnimation(name)
    local d = data[self]
    d.__time, d.__pos, d.__done = 0, 1, false
    local kind, ms = tostring(name):match("^GAME_(%u+)(%d+)$")
    if kind == "CYCLE" or kind == "FORWARD" or kind == "BACKWARD" then
        d.__anim = { kind = kind, ms = tonumber(ms) }
    else
        local frames = N.loadAni(name)
        d.__anim = frames and { kind = "ANI", list = frames } or nil
        if not frames then N.missing("animation " .. tostring(name)) end
    end
    if d.__anim and d.__anim.list then d.I = d.__anim.list[1].image end
end

function methods:AnimationStep()
    local d = data[self]
    local a, f = d.__anim, d.__frames
    if not a or not f or #f == 0 or d.__done then return 0 end
    d.__time = d.__time + N.step()
    while true do
        local count = a.list and #a.list or #f
        local ms = a.list and a.list[d.__pos].ms or a.ms
        if ms <= 0 or d.__time < ms then break end
        d.__time = d.__time - ms
        if d.__pos >= count and a.kind ~= "CYCLE" and a.kind ~= "ANI" then d.__done = true break end
        d.__pos = d.__pos % count + 1
        if a.list and a.list[d.__pos].sound then PlaySound(a.list[d.__pos].sound) end
    end
    if a.list then d.I = a.list[d.__pos].image
    elseif a.kind == "BACKWARD" then d.I = f[#f + 1 - d.__pos]
    else d.I = f[d.__pos] end
    return 0
end

-- true: other (Claw) stands on this object
function methods:IsBelow(other) return other == GetClaw() and N.clawIsOn(data[self].__id, data[self].__native) end

function methods:IsVisible(x) return N.onScreen(self.X, self.Y, tonumber(x) or 0) end
function methods:DropCoin() N.pickup(33, self.X, self.Y) end
function methods:AlignToGround() N.missing("AlignToGround") end
function methods:InRect(other, r)
    r = rect(r)
    local x, y = other.X - self.X, other.Y - self.Y
    return x >= r.Left and x <= r.Right and y >= r.Top and y <= r.Bottom
end
function methods:Physics(x, y) self.X, self.Y = x, y return 0 end

----------------------------------------------------------------- Claw
local claw
local clawMeta = {}
local BLOCK = {}
clawMeta.__index = function(o, k)
    if k == "X" or k == "Y" or k == "Health" or k == "Score" then
        local x, y, hp, score = N.claw()
        return k == "X" and trunc(x) or k == "Y" and trunc(y) or k == "Health" and hp or score
    end
    local d = data[o]
    if k == "State" then return d.State or 24 end
    if k == "Z" then return 4000 end
    if methods[k] then return methods[k] end
    local v = d[k]
    if v == nil and INTS[k] then return 0 end
    if v == nil and RECTS[k] then return k == "MoveRect" and { Left = -16, Top = -52, Right = 16, Bottom = 60 } or rect() end
    return v
end
clawMeta.__newindex = function(o, k, v)
    local d = data[o]
    if k == "X" then N.moveClaw(v, o.Y)
    elseif k == "Y" then N.moveClaw(o.X, v)
    elseif k == "Health" then N.setHealth(trunc(v))
    elseif k == "State" then
        -- states the game itself never has (666, -1): scripts hold Claw with them
        local free = v == 24 or v == d.__free
        if not free and d.State == nil then d.__free = 24 end
        d.State = not free and v or nil
        N.freezeClaw(not free)
    else d[k] = v end
end
function GetClaw()
    if not claw then
        claw = {}
        data[claw] = { __id = 0, __claw = true, Flags = flagset(Flags, 0), DrawFlags = flagset(DrawFlags, 0) }
        setmetatable(claw, clawMeta)
    end
    return claw
end

----------------------------------------------------------------- functions of the scripts
-- objects of these logics are only pictures: the script keeps hold of them
local PICTURES = { DoNothing = 1, DoNothingNormal = 1, BehindCandy = 1, FrontCandy = 1, BehindAniCandy = 1, FrontAniCandy = 1,
                   AniCycle = 1, SimpleAnimation = 1 }
local ALIAS = { x = "X", y = "Y", z = "Z", i = "I", flags = "Flags", powerup = "Powerup", name = "Name", logic = "Logic", image = "Image" }

function CreateObject(p)
    local fields, logic, name, image = {}, "CustomLogic", nil, nil
    for k, v in pairs(p) do
        k = ALIAS[k] or k
        if k == "Name" then name = v elseif k == "Logic" then logic = v elseif k == "Image" then image = v else fields[k] = v end
    end
    local kind = logic == "CustomLogic" and "script" or PICTURES[logic] and "picture" or "native"
    local o, d = newObject(fields, kind)
    d.__logic, d.__name = logic, name
    if image then d.__image = image end
    if logic:find("Ani") then d.__auto = true end
    pending[#pending + 1] = o
    return o
end

function CreateGoodie(p) N.pickup(p.powerup or p.Powerup or 33, p.x or p.X, p.y or p.Y) end
function GetObject(id)
    for _, o in pairs(objects) do if data[o].ID == id then return o end end
    N.missing("GetObject of an object without a script")
end
function LoopThroughObjects(f, arg) for _, o in pairs(objects) do if not data[o].Flags.Destroy then f(o, arg) end end end
function RegisterTreasure(t, n) N.treasure(t, n or 1) end
function GetTime() return N.time() end
GetTicks = GetTime
function PlaySound(name) N.sound(tostring(name)) end
ClawSound = PlaySound
function TextOut(t) N.text(tostring(t)) end
function MessageBox(t) N.text(tostring(t)) end
function CameraToObject(o) cameraOn = o end
function CameraToClaw() cameraOn = nil N.camera(nil) end
function GetInput(name)
    local v = N.input()
    if type(name) == "string" then return band2(v, InputFlags[name] or 0) ~= 0 end
    return name and band2(v, name) ~= 0 or v
end
function BlockClaw() N.freezeClaw(true) end
function UnblockClaw() N.freezeClaw(false) end
function KillClaw() N.setHealth(0) end
function ClawTakeDamage(n) N.damageClaw(trunc(n)) end
function TeleportClaw(x, y) N.moveClaw(x, y) end
Teleport = TeleportClaw
function Attempt() return N.deaths() end
Attemp = Attempt
-- Lives and ammunition
local PLAYER = { Lives = 1, PistolAmmo = 1, MagicAmmo = 1, TNTAmmo = 1 }
local player = setmetatable({}, {
    __index = function(_, k)
        if PLAYER[k] then return N.player(k) end
        N.missing("PlayerData()." .. tostring(k))
        return 0
    end,
    __newindex = function(_, k, v)
        if PLAYER[k] then N.player(k, trunc(tonumber(v) or 0)) else N.missing("PlayerData()." .. tostring(k)) end
    end })
function PlayerData() return player end
PData = PlayerData
function GetMapFolder() return N.folder() end

-- An original logic called on the script's own object: Officer(self), TogglePeg(self) ...
-- The engine makes the real thing in its place and the object follows it.
local function runNative(logic, o)
    local d = data[o]
    if d.__claw then return end
    if d.State == 0 or d.State == nil then
        d.__native = nil
        d.__runs = logic
        d.State = 5
        d.__native = N.spawn(logic, d, o.X, o.Y)
        d.__hidden = true
        return
    end
    if d.__runs ~= logic then return end
    local alive, x, y, hp, enemy = N.actorState(d.__native)
    if alive and (not enemy or hp > 0) then d.X, d.Y = trunc(x), trunc(y)
    elseif d.State ~= 2004 then
        d.__native = nil
        d.State = 2004        -- (CLAW.EXE: an enemy falling dead)
    end
end

setmetatable(_G, { __index = function(_, k)
    if N.isLogic(k) then
        local f = function(o) return runNative(k, o) end
        rawset(_G, k, f)
        return f
    end
    if N.isApi(k) then
        N.missing(k)
        return function() end
    end
end })

----------------------------------------------------------------- called by the engine
local logics, mainEnv = {}, {}
local function report(e) return traceback(tostring(e), 2) end
local function call(f, what, ...)
    local a = { ... }
    local ok, err = xpcall(function() return f(unpack(a)) end, report)
    if not ok then N.error(what .. ": " .. tostring(err)) end
    return ok
end

local function flush()
    while #pending > 0 do
        local list = pending
        pending = {}
        for _, o in ipairs(list) do
            local d = data[o]
            if not d.Flags.Destroy then
                if d.__kind == "native" then
                    d.__native = N.spawn(d.__logic, d, o.X, o.Y)
                else
                    N.createActor(d.__id, d.__name or d.__logic, o.X, o.Y, o.Z)
                end
            end
        end
    end
    if cameraOn then
        local d = data[cameraOn]
        N.camera(d.__native, d.__id)
        cameraOn = nil
    end
end

local E = {}
function E.script(name, chunk)
    local env = setmetatable({}, { __index = _G })
    setfenv(chunk, env)
    if not call(chunk, name) then return end
    if name:lower() == "main" then
        for k, v in pairs(env) do rawset(_G, k, v) end
        mainEnv = env
    end
    if env.main then logics[name] = env end
end
function E.has(name) return logics[name] ~= nil end
-- an object of the level: its fields come from the .WWD
function E.object(fields, name, image)
    local user = fields.User
    fields.User = nil
    local o, d = newObject(fields, "script")
    for i = 0, 7 do d.User[i] = user[i + 1] or 0 end
    d.__name, d.__image, d.__level = name, image, true
    order[#order + 1] = o
    return d.__id
end
-- its actor exists now
function E.ready(id)
    local o = objects[id]
    if not o then return end
    local d = data[o]
    d.__actor = true
    local img = d.__image
    d.__image = nil
    if img and img ~= "" then
        local i = d.I
        o:SetImage(img)
        if i and i > 0 then d.I = i end
    end
end
function E.loaded()
    if mainEnv.OnMapLoad then call(mainEnv.OnMapLoad, "OnMapLoad") end
    for _, o in ipairs(order) do
        local l = logics[data[o].__name]
        if l and l.init then call(l.init, data[o].__name .. ".init", o) end
    end
    if mainEnv.OnMapLoad2 then call(mainEnv.OnMapLoad2, "OnMapLoad2") end
    flush()
end

local function inside(r, x, y, l, t, rr, b)
    return x + r.Left < rr and x + r.Right > l and y + r.Top < b and y + r.Bottom > t
end

-- one logic step of an object; returns what the engine draws and collides
function E.step(id, struck)
    local o = objects[id]
    if not o then return true end
    local d = data[o]
    if d.__kind == "script" and not d.__broken then
        local name = d.__name
        local l = logics[name]
        if not l then
            N.missing("script " .. tostring(name))
            d.__broken = true
        else
            if struck and l.hit then if not call(l.hit, name .. ".hit", o) then d.__broken = true end end
            if l.attack and (d.AttackTypeFlags or 0) ~= 0 and d.AttackRect then
                local x, y = N.claw()
                if inside(d.AttackRect, o.X, o.Y, x - 16, y - 52, x + 16, y + 60) then
                    if not d.__touching then
                        d.__touching = true
                        if not call(l.attack, name .. ".attack", o) then d.__broken = true end
                    end
                else d.__touching = false end
            end
            if not d.Flags.Destroy and not d.__broken and not call(l.main, name .. ".main", o) then d.__broken = true end
        end
    elseif d.__auto then
        if not d.__anim and d.__logic ~= "SimpleAnimation" then o:SetAnimation("GAME_CYCLE100") end
        o:AnimationStep()
    end
    flush()
    if d.Flags.Destroy then
        if d.__name and logics[d.__name] and logics[d.__name].destroy then call(logics[d.__name].destroy, d.__name .. ".destroy", o) end
        if d.__native then N.destroyActor(d.__native) end
        objects[id] = nil
        return true
    end
    local h = d.HitRect or rect()
    return false, o.X, o.Y, d.I or 0, d.DrawFlags.NoDraw or d.__hidden or false, d.DrawFlags.Mirror, d.DrawFlags.Invert,
           d.ObjectTypeFlags or 0, d.HitTypeFlags or 0, h.Left, h.Top, h.Right, h.Bottom
end
return E
)LUA"
