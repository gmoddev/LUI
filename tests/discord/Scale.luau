--!strict
local Discord = require('@Discord/Discord')
local function Reject(Code: string, Call: () -> ())
    local Ok, Reason = pcall(Call)
    assert(not Ok and string.find(tostring(Reason), Code, 1, true))
end
local Invalid: {Discord.RestLimits} = {{MaxConcurrent = 9}, {MaxPending = 4097}, {RequestsPerSecond = 51},
    {MaxQueuedBytes = 33554433}, {InteractionReserve = 8}, {MaxConcurrent = 1, InteractionReserve = 1}}
for _, Input in Invalid do
    Reject('InvalidNumber', function() Discord.CreateBot('CANARY_TEST_TOKEN', {Rest = Input, StrictLimits = true}) end)
end
local One = Discord.CreateBot('CANARY_TEST_TOKEN', {StrictLimits = true, Rest = {MaxConcurrent = 1, MaxQueuedBytes = 100}})
assert(One:GetRestLimits().InteractionReserve == 0)
Reject('QueueBytesExceeded', function() One:SendMessage('2', string.rep('x', 110)) end)
assert(One:GetStats().Pending == 0)
One:Stop()

local Bot = Discord.CreateBot('CANARY_TEST_TOKEN')
local Options = Bot:GetRestLimits()
assert(Options.MaxConcurrent == 8 and Options.MaxPending == 256 and Options.RequestsPerSecond == 50)
assert(Options.MaxQueuedBytes == 16777216 and Options.InteractionReserve == 1)
Options.MaxPending = 1
assert(Bot:GetRestLimits().MaxPending == 256)
assert(Options.HardMaxPending == 4096 and Options.HardMaxQueuedBytes == 33554432)
local Warnings: {[string]: number} = {}
Bot.Warning:Connect(function(Info)
    assert(table.isfrozen(Info))
    assert(Info.Action ~= 'Rejected' or Info.Code == 'RateLimited')
    Warnings[Info.Code] = (Warnings[Info.Code] or 0) + 1
end)
local Done, Interaction = 0, false
local Before = os.clock()
Bot.Error:Connect(function(Code)
    print('[Discord:Scale] Failed ' .. Code)
    Bot:Stop()
end)
local function Success(Result: any, Failure: string?)
    if Failure then print('[Discord:Scale] Unexpected ' .. Failure) end
    assert(not Failure and Result.ok)
    Done += 1
end

-- Six large snapshots pass the old 4 MiB boundary in one admission burst.
local File = buffer.create(810000)
for Number = 1, 6 do
    Bot:SendMessage(tostring(Number), {Files = {{Name = 'large.bin', Data = File}}}, Success)
end
buffer.writeu8(File, 0, 255)
for Seq = 1, 246 do
    local Lane = tostring(10 + (Seq - 1) % 41)
    Bot:Request({Method = 'POST', Path = '/channels/' .. Lane .. '/messages', Body = {seq = Seq}}, Success)
end
Bot:Request({Path = '/guilds/70'}, Success)
Bot:Request({Path = '/guilds/71'}, Success)
Bot:Request({Path = '/guilds/72'}, function(Result, Failure)
    assert(not Result and Failure == 'Http429')
    Done += 1
end)
Bot:Request({Method = 'POST', Path = '/interactions/9/local/callback', Body = {type = 5}}, function(Result, Failure)
    assert(not Failure and Result.ok and Done < 50)
    Interaction = true
    Done += 1
end)
Bot:Request({Path = '/guilds/74'}, Success)
local Peak = Bot:GetStats()
assert(Peak.Pending == 257 and Peak.PendingBytes > 4194304 and Peak.PeakInFlight == 8)
local function Finish()
    local Stats = Bot:GetStats()
    if Stats.State == 'Closed' then return end
    if Done == 257 then
        assert(Interaction and Stats.HandlerErrors == 0 and Stats.Dropped == 0)
        assert(Stats.RateLimits == 5 and Stats.Requests == 261 and Stats.PeakPending == 257)
        assert(Stats.Pending == 0 and Stats.InFlight == 0 and Stats.PendingBytes == 0)
        assert(Warnings.MaxPending == 1 and Warnings.RateLimited == 5 and Warnings.MaxConcurrent >= 1)
        assert(Warnings.RequestsPerSecond >= 1 and Stats.Warnings >= 8)
        assert(os.clock() - Before >= 5)
        Bot:Stop()
        print('[Discord:Scale] Passed ' .. tostring(Done) .. ' tasks, HTTP peak ' .. tostring(Stats.PeakInFlight)
            .. ', pending bytes ' .. tostring(Stats.PeakPendingBytes))
    elseif os.clock() - Before > 13 then
        print('[Discord:Scale] Timeout ' .. tostring(Done))
        Bot:Stop()
    else task.delay(0.01, Finish) end
end
Finish()
