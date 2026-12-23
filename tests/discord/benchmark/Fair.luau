--!strict
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')
local Clock = app:GetService('PerformanceService')
local Warm = assert(tonumber(Context.Get('BENCH_WARM')))
local Count = assert(tonumber(Context.Get('BENCH_COUNT')))
local Capacity = assert(tonumber(Context.Get('FAIR_CACHE')))
local Raw = Context.Get('FAIR_CLIENT') == 'Direct'
local Bot = Discord.CreateBot('local_test_only', {Intents = 1793})
local Ack: WebSocket
local Seen, Hash, Hits, Evictions = 0, 0, 0, 0
local Times = table.create(Count, 0)
local History: {any} = {}
for Index = 1,4 do History[Index] = {Slots = {}, ById = {}, N = 0} end
local function Deliver(At: number, Value: number)
    Seen += 1
    if Seen > Warm then Times[Seen - Warm] = At end
    Hash = (Hash * 131 + Value) % 1000000007
    if Seen % 8 == 0 then Ack:SendAsync(tostring(Seen) .. '/' .. tostring(Hash)) end
end
Bot.MessageReceived:Connect(function(M)
    local At = Clock:GetTime()
    if M.Content == 'Finish' then
        local Stats = Bot:GetStats()
        for _, Lane in History do
            local Size = 0
            for _ in Lane.ById do Size += 1 end
            assert(Size == Capacity)
        end
        assert(Seen == Count + Warm and Stats.Dropped == 0 and Stats.HandlerErrors == 0 and Stats.Reconnects == 0)
        Bot:Stop()
        Ack:Close(1000)
        local Chunk: {string} = {}
        for I, Stamp in Times do
            table.insert(Chunk, string.format('%.6f',Stamp))
            if I % 32 == 0 then
                print('[Bench:Received] ' .. table.concat(Chunk,' '))
                table.clear(Chunk)
            end
        end
        print(string.format('[Bench:Cache] %d %d %d',Hits,Evictions,Hash))
        print(string.format('[Bench:Done] %d 0',Seen))
        return
    end
    local D = M.Raw
    local Author = if Raw then D.author.username else M.Author.Username
    local Channel = if Raw then M.ChannelId else M.Channel.Id
    local File = if Raw then D.attachments[1] else M.Attachments[1]
    local Filename = if Raw then File.filename else File.Name
    local Size = if Raw then File.size else File.Size
    local Role, Nick, Embed = D.member.roles[1], D.member.nick, D.embeds[1]
    local Id = assert(tonumber(M.Id))
    local Key = assert(tonumber(Channel)) - 100
    local Stamp = math.floor(Id / 4194304) + 1420070400000
    local Value = (Stamp % 100000) + assert(tonumber(M.GuildId)) + Key + Size + #Filename
        + #Author + #Nick + #M.Content + #Embed.description + #Embed.fields[1].value
        + assert(tonumber(Role)) + assert(tonumber(M.AuthorId)) + D.flags
    if Capacity > 0 then
        local Lane = History[Key]
        local Slots, Map, N = Lane.Slots, Lane.ById, Lane.N
        if N > 0 then
            local Last = Map[Slots[(N - 1) % Capacity + 1]]
            Value += Last[2] % 97
            Hits += 1
        end
        local Slot = N % Capacity + 1
        if N >= Capacity then
            local Old = Slots[Slot]
            Map[Old] = nil
            assert(Map[Old] == nil)
            Evictions += 1
        end
        Map[M.Id] = {M.Id, Value, Author, Channel, Filename, Nick, Role, M.Content, Embed.description}
        Slots[Slot], Lane.N = M.Id, N + 1
    end
    Deliver(At,Value)
end)
Bot.ReactionAdded:Connect(function(R)
    local At = Clock:GetTime()
    Deliver(At,assert(tonumber(R.MessageId)) % 100000 + assert(tonumber(R.UserId)) + #(R.EmojiName or ''))
end)
Bot.InteractionCreated:Connect(function(I)
    local At = Clock:GetTime()
    Deliver(At,assert(tonumber(I.Id)) % 100000 + assert(tonumber(I.UserId)) + #I.Name + #(I:GetString('query') or ''))
end)
local Presence = (Bot :: any).BenchPresence
if Presence then
    Presence:Connect(function(P: any)
        local At = Clock:GetTime()
        Deliver(At,assert(tonumber(P.user.id)) + #P.status + #P.activities[1].name)
    end)
end
Bot.Error:Connect(function(Code) print('[Bench:Error] ' .. Code); Bot:Stop() end)
task.spawn(function()
    Ack = app:GetService('WebSocketService'):ConnectAsync(assert(Context.Get('FAIR_ACK')))
    Bot:Start()
end)
