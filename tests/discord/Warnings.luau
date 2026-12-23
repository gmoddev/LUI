--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {
    Rest = {MaxPending = 2, MaxQueuedBytes = 200, MaxConcurrent = 15, RequestsPerSecond = 100},
})
local Settings = Bot:GetRestLimits()
assert(Settings.MaxConcurrent == 8 and Settings.RequestsPerSecond == 50)
local Counts: {[string]: number} = {}
local Done, Failed = 0, false
local function Fail(Code: string)
    Failed = true
    print('[Discord:Warnings] Failed ' .. Code)
    Bot:Stop()
end
Bot.Error:Connect(Fail)
Bot.Warning:Connect(function(Warning)
    local Code = Warning.Code
    assert(table.isfrozen(Warning) and Warning.Value > Warning.Limit)
    if Code == 'MaxConcurrent' or Code == 'RequestsPerSecond' then
        assert(Warning.Action == 'Clamped')
    else
        assert(Warning.Action == 'Accepted')
    end
    assert(Code ~= 'MaxPending' or (Warning.Limit == 2 and Warning.Value == 3))
    assert(Code ~= 'MaxQueuedBytes' or Warning.Limit == 200)
    Counts[Code] = (Counts[Code] or 0) + 1
end)
for _ = 1, 36 do Bot.Ready:Connect(function() end) end
for Index = 1, 514 do Bot:OnButton('test_' .. tostring(Index), function() end) end
local function Burst()
    for _ = 1, 5 do
        Bot:SendMessage('18', string.rep('x', 80), function(_, Failure)
            if Failure then Fail(Failure); return end
            Done += 1
        end)
    end
    assert(Bot:GetStats().Pending == 5)
end
local Round = 1
local function Check()
    if Failed then return end
    if Done == Round * 5 then
        if Round == 1 then
            Round += 1
            Burst()
        else
            local Status = Bot:GetStats()
            assert(Status.PendingBytes == 0 and Status.Pending == 0 and Status.Dropped == 0 and Status.HandlerErrors == 0)
            assert(Counts.MaxPending == 2 and Counts.MaxQueuedBytes == 2)
            assert(Counts.MaxConcurrent == 1 and Counts.RequestsPerSecond == 1)
            assert(Counts.Listeners == 1 and Counts.Routes == 1)
            assert(Status.Warnings == 8 and Status.LastWarning and Status.LastWarning.Code == 'MaxPending')
            Bot:Stop()
            print('[Discord:Warnings] Passed')
            return
        end
    end
    task.delay(0.01, Check)
end
Burst()
Check()
