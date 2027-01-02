-- Test copy only. Append after Boat.lua, then start at 19260,8090.
-- PlaySound with an absent resource writes one distinct message per sample.
-- Observe the original logic without setting player state or firing hit().
local updateBoat = main
local tick = 0
function main(self)
    updateBoat(self)
    tick = tick + 1
    if tick % 15 == 0 or (self.X > 32100 and tick % 3 == 0) then
        local player = GetClaw()
        PlaySound("QA " .. tick .. " player " .. player.X .. "," .. player.Y ..
            " hp " .. player.Health .. " boat " .. self.X ..
            " on " .. tostring(self:IsBelow(player)) .. " rope " .. self.cuma.I)
    end
end
