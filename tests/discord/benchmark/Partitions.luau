--!strict
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')
local Clock = app:GetService('PerformanceService')
local Count = assert(tonumber(Context.Get('BENCH_COUNT')))
local Warm = assert(tonumber(Context.Get('BENCH_WARM')))
local Shards = assert(tonumber(Context.Get('BENCH_SHARDS')))
local Guilds = {'288230376151711745', '288230376155906049', '288230376160100353', '288230376164294657'}
local Next = {1, 2, 3, 4}
local Times: {number} = table.create(Count, 0)
local Seen, Invalid, Connected = 0, 0, 0
local Bot = Discord.CreateBot('local_test_only', {Intents = 513})
Bot.Error:Connect(function(Code)
    print('[Bench:Error] ' .. Code)
    Bot:Stop()
end)
Bot.Ready:Once(function(Event)
    assert(Event.ShardCount == Shards and Event.GuildCount == 4)
    for Index, Key in Guilds do assert(Bot:GetShardForGuild(Key) == (Index - 1) % Shards) end
    Connected = #Bot:GetShardStatistics()
end)
Bot.MessageReceived:Connect(function(Message)
    local At = Clock:GetTime()
    if Message.Content == 'Finish' then
        local Stats = Bot:GetStats()
        Bot:Stop()
        assert(Seen == Warm + Count and Invalid == 0 and Connected == Shards and Stats.ReadyShards == Shards)
        assert(Stats.HandlerErrors == 0 and Stats.Dropped == 0 and Stats.Reconnects == 0)
        local Chunk: {string} = {}
        for Index, Stamp in Times do
            table.insert(Chunk, string.format('%.6f', Stamp))
            if #Chunk == 32 or Index == #Times then
                print('[Bench:Received] ' .. table.concat(Chunk, ' '))
                table.clear(Chunk)
            end
        end
        print('[Bench:Done] ' .. tostring(Seen) .. ' 0')
        return
    end
    Seen += 1
    local Id = assert(tonumber(Message.Id))
    local Index = (Id - 1) % 4 + 1
    if Id ~= Next[Index] or Guilds[Index] ~= Message.GuildId or Message.Content ~= 'Payload'
        or Message.AuthorIsBot or Message.AuthorId ~= '9007199254740994' then Invalid += 1 end
    Next[Index] += 4
    if Id > Warm then Times[Id - Warm] = At end
end)
Bot:Start()
