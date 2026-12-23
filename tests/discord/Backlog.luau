--!strict
-- Exercise the same dispatch queue as the Gateway without overflowing
-- the host's smaller socket inbox. No network calls are necessary.
local Signals = require('@Discord/Signals')
local Capacity = require('@Discord/Capacity')

local function Verify(Strict: boolean, Finish: () -> ())
    local Stats = {Warnings = 0, Dropped = 0, HandlerErrors = 0, Pending = 0}
    local Limits = Capacity.Open(Stats, Strict)
    local Signal, _, _, Close = Signals.Open(Stats, function() end, Limits)
    local Messages, Dispatch = Signal()
    local Warnings, Notify = Signal(true, true)
    Limits.Bind(function(Info) Notify(Info); return true end)
    local Accepted, Lost, Seen, Once = 0, 0, 0, 0
    local Bound = if Strict then 64 else 256
    Warnings:Connect(function(Info: Capacity.Warning)
        assert(Info.Code == 'EventBacklog')
        if Info.Action == 'Accepted' then
            assert(Info.Value == 65 and Info.Limit == 64)
            Accepted += 1
        else
            assert(Info.Action == 'Dropped' and Info.Value == Bound + 1 and Info.Limit == Bound)
            Lost += 1
        end
    end)
    Messages:Once(function() Once += 1 end)
    Messages:Connect(function(Id: number)
        Seen += 1
        assert(Id == Seen)
    end)
    local function Burst(Round: number)
        for Index = 1, Bound + 4 do Dispatch((Round - 1) * Bound + Index) end
        task.defer(function()
            assert(Stats.HandlerErrors == 0 and Once == 1 and Seen == Round * Bound)
            assert(Stats.Dropped == Round * 4 and Lost == Round)
            assert(Accepted == (if Strict then 0 else Round) and Stats.Warnings == Lost + Accepted)
            if Round == 1 then Burst(2) else Close(); Finish() end
        end)
    end
    Burst(1)
end
Verify(false, function()
    Verify(true, function() print('[Discord:Backlog] Passed') end)
end)
