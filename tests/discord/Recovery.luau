--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Intents = 513, Cache = {Guilds = 4, Channels = 4}})
local First, Second = '288230376151711745', '288230376155906049'
local Readies, Lost, Active, Refresh = 0, 0, false, false
local function Check()
    if not Active or not Refresh then return end
    local Stats = Bot:GetStats()
    assert(Readies == 2 and Lost == 1 and Bot:IsReady() and Stats.ReadyShards == 2)
    assert(Stats.HandlerErrors == 0 and Stats.Dropped == 0 and Stats.SessionStartsRemaining == 0)
    local Shards = Bot:GetShardStatistics()
    assert(Shards[1].Identifies == 1 and Shards[1].Reconnects == 0 and Shards[2].Identifies == 2)
    assert(Shards[2].Reconnects == 1 and Stats.Resumes == 0 and Stats.Requests == 1)
    Bot:Stop()
    print('[Discord:Recovery] Passed')
end
Bot.Error:Connect(function(Code)
    print('[Discord:Recovery] Failed ' .. Code)
    Bot:Stop()
end)
Bot.Ready:Connect(function(Info)
    Readies += 1
    assert(Info.GuildCount == 2 and Info.ShardCount == 2)
    if Readies == 2 then
        assert(Bot:GetCachedGuild(First) and Bot:GetCachedChannel('100'))
        assert(not Bot:GetCachedGuild(Second) and not Bot:GetCachedChannel('101'))
    end
    Bot:SetPresence({Activities = {{Name = tostring(Readies)}}})
end)
Bot.ShardDisconnected:Connect(function(Info)
    assert(Info.Id == 1 and not Info.WillResume and not Info.Fatal)
    Lost += 1
end)
Bot.MessageReceived:Connect(function(Message)
    local Guild = assert(Bot:GetCachedGuild(assert(Message.GuildId)))
    if Message.Content == 'alive' then
        assert(Guild.Id == First and Guild.Name == 'First' and Bot:GetCachedChannel('100'))
        assert(Bot:GetStats().ReadyShards == 1)
        Active = true
    else
        assert(Guild.Id == Second and Guild.Name == 'Rejoined' and Bot:GetCachedChannel('102'))
        assert(Bot:GetCachedGuild(First) and not Bot:GetCachedChannel('101'))
        Refresh = true
    end
    Check()
end)
Bot:Start()
