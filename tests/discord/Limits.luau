--!strict
local Discord = require('@Discord/Discord')
local Saturated = Discord.CreateBot('CANARY_TEST_TOKEN', {StrictLimits = true, Rest = {MaxPending = 32}})
local Canceled = 0
for _ = 1, 32 do
    Saturated:GetMe(function(_, Failure)
        assert(Failure == 'Closed')
        Canceled += 1
    end)
end
local Ok, Reason = pcall(function() Saturated:GetMe(function() end) end)
assert(not Ok and string.find(tostring(Reason), 'QueueFull', 1, true))
Saturated:Stop()
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN')
Bot.Error:Connect(function(Code)
    if Code == 'GatewayDisconnected' then return end
    assert(Code == 'Gateway4014')
    assert(Bot:GetStats().State == 'Failed' and Bot:GetStats().Reconnects == 2)
    assert(Saturated:GetStats().Pending == 0 and Canceled == 32)
    Bot:Stop()
    print('[Discord:Limits] Passed')
end)
Bot:Start()
