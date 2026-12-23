--!strict
local Discord = require('@Discord/Discord')
local function Reject(Input: Discord.Options)
    local Ok = pcall(function() Discord.CreateBot('CANARY_TEST_TOKEN', Input) end)
    assert(not Ok)
end
Reject({Sharding = 0})
Reject({Sharding = 9})
Reject({Sharding = {Count = 3, IDs = {0, 0}}})
Reject({Sharding = {Count = 3, IDs = {0, 3}}})
Reject({Sharding = {Count = 4, IDs = {}}})
Reject({Sharding = {Count = 2, IDs = {-1}}})
Reject({Sharding = 'Auto', ShardId = 0, ShardCount = 1})
local Fixed = Discord.CreateBot('CANARY_TEST_TOKEN', {Sharding = 4})
assert(Fixed:GetShardCount() == 4)
Fixed:Stop()
local Owned: {number} = {3, 0, 1, 2}
local Group = Discord.CreateBot('CANARY_TEST_TOKEN', {Sharding = {Count = 8, IDs = Owned}})
assert(Group:GetShardCount() == 8 and Group:GetStats().OwnedShards == 4 and Owned[1] == 3)
assert(Group:GetShardForGuild('9223372036854775807') == 7 and Group:GetShardForGuild('9223372036854775808') == 0)
table.clear(Owned)
assert(Group:GetStats().OwnedShards == 4)
Group:Stop()
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Sharding = 'Auto', Intents = 513, Cache = {Guilds = 3}})
assert(Bot:GetShardCount() == nil)
local Ready, Opened, Resumed, Messages, Disconnects = 0, 0, 0, 0, 0
local Warnings: {[string]: number} = {}
Bot.Warning:Connect(function(Info)
    if Info.Code == 'PresenceRate' then
        assert(Info.Action == 'Accepted' and Info.Value == 6 and Info.Limit == 5 and Info.ShardId == nil)
    else assert(Info.Action == 'Queued' and Info.ShardId ~= nil) end
    Warnings[Info.Code] = (Warnings[Info.Code] or 0) + 1
end)
local Received: {[number]: boolean} = {}
local Guilds = {'9223372036858970112', '9223372036854775807', '9223372036854775808'}
Bot.Error:Connect(function(Code)
    print('[Discord:Shards] Failed ' .. Code)
    Bot:Stop()
end)
Bot.ShardReady:Connect(function(Info)
    assert(Info.Count == 3 and Info.GuildCount == 1)
    Opened += 1
end)
Bot.Ready:Connect(function(Info)
    assert(Bot:IsReady() and Info.ShardCount == 3 and Bot:GetShardCount() == 3 and Info.GuildCount == 3)
    assert(Bot:GetStats().ReadyShards == 3 and Bot:GetStats().SessionStartsRemaining == 0)
    Ready += 1
    for _ = 1, 10 do Bot:SetPresence({Status = 'Idle'}) end
    Bot:SetPresence({Activities = {{Type = 'Playing', Name = 'Across shards'}}})
end)
Bot.ShardDisconnected:Connect(function(Info)
    assert(Info.Id == 1 and not Info.Fatal and Info.WillResume)
    Disconnects += 1
end)
Bot.ShardResumed:Connect(function(Info)
    assert(Info.Id == 1 and Info.Count == 3 and Info.GuildCount == 1)
    Resumed += 1
end)
Bot.MessageReceived:Connect(function(Message)
    local Guild = assert(Message.GuildId)
    local Id = Bot:GetShardForGuild(Guild)
    assert(Id == tonumber(Message.Content) and Guilds[Id + 1] == Guild)
    local Cached = Bot:GetCachedGuild(Guild)
    assert(Cached and Cached.Name == 'Guild ' .. Message.Content)
    if Message.Id ~= '99' then assert(not Received[Id]); Received[Id] = true end
    Messages += 1
end)
local Start = os.clock()
local function Check()
    if Bot:GetStats().State == 'Closed' then return end
    if os.clock() - Start > 14 then print('[Discord:Shards] Timeout'); Bot:Stop(); return end
    if Resumed == 1 and Messages == 4 then
        local Stats = Bot:GetStats()
        assert(Disconnects == 1 and Warnings.SessionStarts == 1 and Warnings.IdentifyWindow == 1 and Warnings.PresenceRate == 1)
        assert(Stats.Reconnects == 1 and Stats.Resumes == 1 and Stats.ReadyShards == 3 and Stats.Requests == 2)
        assert(Stats.HandlerErrors == 0 and Stats.Dropped == 0 and Ready == 1 and Opened == 3 and Bot:IsReady())
        local Snapshots = Bot:GetShardStatistics()
        assert(#Snapshots == 3 and Snapshots[2].Id == 1 and Snapshots[2].Resumes == 1)
        for Index, Entry in Snapshots do
            assert(Entry.Id == Index - 1 and Entry.Identifies == 1 and Entry.State == 'Ready')
        end
        Snapshots[1].State = 'Changed'
        assert(Bot:GetShardStatistics()[1].State == 'Ready')
        Bot:Stop()
        assert(Bot:GetStats().ReadyShards == 0)
        print('[Discord:Shards] Passed')
    else task.delay(0.02, Check) end
end
Bot:Start()
Check()
