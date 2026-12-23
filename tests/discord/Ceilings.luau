--!strict
-- Hold the second request behind one start per second. Independent lanes
-- must remain cheap to admit even after the rolling budget is exhausted.
local Discord = require('@Discord/Discord')
local Clock = app:GetService('PerformanceService')
local function Saturate(Bytes: boolean, Done: () -> ())
    local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Rest = {RequestsPerSecond = 1}})
    local Accepted, Rejected, Canceled = 0, 0, 0
    local Code = if Bytes then 'MaxQueuedBytes' else 'MaxPending'
    local Count = if Bytes then 34 else 4096
    local Expected = if Bytes then 'QueueBytesExceeded' else 'QueueFull'
    Bot.Warning:Connect(function(Notice)
        if Notice.Code == Code then
            assert(Notice.Value > Notice.Limit)
            if Notice.Action == 'Accepted' then Accepted += 1
            elseif Notice.Action == 'Rejected' then Rejected += 1 end
        end
    end)
    local function CanceledJob(_: any, Failure: string?)
        assert(Failure == 'Closed')
        Canceled += 1
    end
    local File = buffer.create(if Bytes then 980000 else 0)
    local function Enqueue(Index: number)
        if Bytes then
            buffer.writeu8(File, 0, Index)
            Bot:SendMessage('5', {Files = {{Name = 'data.bin', Data = File}}}, CanceledJob)
        else
            Bot:Request({Path = '/channels/' .. tostring(Index)}, CanceledJob)
        end
    end
    Bot:GetMe(function(Value, Problem)
        assert(Value and not Problem)
        local Start = Clock:GetTime()
        for Index = 1, Count do Enqueue(Index) end
        local Time = Clock:GetTime() - Start
        local Ok, Reason = pcall(Enqueue, Count + 1)
        assert(not Ok and string.find(tostring(Reason), Expected, 1, true))
        local Peak = Bot:GetStats()
        assert(Peak.Pending == Count and Peak.Requests == 1 and Peak.Dropped == 0)
        assert(not Bytes or (Peak.PendingBytes > 33000000 and Peak.PendingBytes <= 33554432))
        task.defer(function()
            Bot:Stop()
            local Stats = Bot:GetStats()
            assert(Accepted == 1 and Rejected == 1 and Stats.HandlerErrors == 0)
            assert(Canceled == Count and Stats.Pending == 0 and Stats.PendingBytes == 0)
            print(string.format('[Discord:Ceilings] %d jobs, %d bytes admitted in %.2f ms', Count, Peak.PendingBytes, Time))
            Done()
        end)
    end)
end

Saturate(false, function()
    Saturate(true, function() print('[Discord:Ceilings] Passed') end)
end)
