--!strict
-- Only staged with a loopback policy. Clock samples leave the process after measurement.
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')
local Clock = app:GetService('PerformanceService')
local Count = assert(tonumber(Context.Get('BENCH_COUNT')))
local Warm = assert(tonumber(Context.Get('BENCH_WARM')))
local Window = assert(tonumber(Context.Get('BENCH_WINDOW')))
local Ack: WebSocket? = nil
local Stamps: {number} = table.create(Count, 0)
local Returns: {number} = table.create(Count, 0)
local Seen, Replied, Invalid = 0, 0, 0
local Bot = Discord.CreateBot('local_test_only', {Intents = 513})

local function Dump(Name: string, Times: {number})
    local Chunk: {string} = {}
    for Index, Stamp in Times do
        table.insert(Chunk, string.format('%.6f', Stamp))
        if #Chunk == 32 or Index == #Times then
            print('[Bench:' .. Name .. '] ' .. table.concat(Chunk, ' '))
            table.clear(Chunk)
        end
    end
end

Bot.Error:Connect(function(Code)
    print('[Bench:Error] ' .. Code)
    Bot:Stop()
end)
Bot.MessageReceived:Connect(function(Message)
    local At = Clock:GetTime()
    if Message.Content == 'Finish' then
        local Status = Bot:GetStats()
        Bot:Stop()
        if Ack then Ack:Close(1000) end
        assert(Seen == Warm + Count and Invalid == 0 and Status.HandlerErrors == 0 and Status.Dropped == 0)
        assert(Status.Pending == 0 and Status.Reconnects == 0)
        Dump('Received', Stamps)
        if Replied > 0 then Dump('Returned', Returns) end
        print(string.format('[Bench:Done] %d %d', Seen, Replied))
        return
    end
    Seen += 1
    local Index = Seen - Warm
    if Message.AuthorId ~= '9007199254740994' or Message.AuthorIsBot or Message.Id ~= tostring(Seen) then
        Invalid += 1
    end
    if Index > 0 then Stamps[Index] = At end
    if Message.Content == '!ping' then
        Message:Reply('Pong!', function(Data, Failure)
            local Complete = Clock:GetTime()
            assert(not Failure and Data.content == 'Pong!')
            if Index > 0 then Returns[Index] = Complete end
            Replied += 1
        end)
    elseif Message.Content ~= 'Payload' then
        Invalid += 1
    end
    if Ack and Seen % Window == 0 then Ack:SendAsync(tostring(Seen)) end
end)
task.spawn(function()
    if Window > 0 then
        local Port = assert(tonumber(Context.Get('BENCH_PORT')))
        Ack = app:GetService('WebSocketService'):ConnectAsync('ws://127.0.0.1:' .. tostring(Port) .. '/ack')
    end
    Bot:Start()
end)
