--!strict
-- The runner substitutes a private loopback origin in a disposable project.
local Origin = 'http://127.0.0.1:0'
local Http = app:GetService('HttpService')
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN')
local Freed, Warnings, Received = 0, 0, 0

Bot.Warning:Connect(function(Warning)
    assert(Warning.Code == 'HostBusy' and Warning.Action == 'Queued')
    Warnings += 1
end)
Bot.Error:Connect(function(Code)
    print('[Discord:Pressure] Failed ' .. Code)
    Bot:Stop()
end)

for _ = 1, 8 do
    task.spawn(function()
        assert(Http:GetAsync(Origin .. '/busy').Success)
        Freed += 1
    end)
end
task.delay(0.02, function()
    Bot:SendMessage('18', 'Accepted', function(Value, Failure)
        assert(Value and Value.ok and not Failure)
        Received += 1
    end)
    Bot:SendMessage('18', 'Uncertain', function(Value, Failure)
        assert(not Value and Failure == 'TransportOrDecodeFailed')
        Received += 1
    end)
end)
local function Check()
    local Stats = Bot:GetStats()
    if Stats.State == 'Closed' then return end
    if Received == 2 and Freed == 8 then
        assert(Warnings == 1 and Stats.Requests == 2 and Stats.RateLimits == 0)
        assert(Stats.Pending == 0 and Stats.HandlerErrors == 0 and Stats.PendingBytes == 0)
        Bot:Stop()
        print('[Discord:Pressure] Passed')
    else task.delay(0.01, Check) end
end
Check()
