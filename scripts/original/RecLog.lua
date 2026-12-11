-- ReClaw tester: drives Claw and logs him every frame of gameplay into reclog.txt
local M = {}
local f, t0, pressed = nil, nil, false
M.map = function(ptr)
    if _chameleon[0] ~= chamStates.Gameplay then return end
    if not f then f = io.open("reclog.txt", "w") end
    local t = GetTime()
    if not t0 then t0 = t end
    local c = GetClaw()
    if c == nil then return end
    if not pressed and t - t0 > 3000 then InputPress("Right"); pressed = true; f:write(string.format("t=%d > down Right\n", t)) end
    if pressed and pressed ~= "up" and t - t0 > 5000 then InputRelease("Right"); pressed = "up"; f:write(string.format("t=%d > up Right\n", t)) end
    f:write(string.format("t=%d claw %d,%d\n", t, c.X, c.Y))
    f:flush()
end
return M
