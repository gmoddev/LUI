--!strict
local Discord = require('@Discord/Discord')
local Failures = {'InvalidGatewayOrigin', 'InvalidGatewayBudget', 'DistributedShardsRequired', 'Http401'}
local Index = 0
local Warnings: {[string]: number} = {}

local function Next()
    Index += 1
    local Expected = Failures[Index]
    local Subset = Index == 6
    local Settings: Discord.Options = {Intents = 513}
    if Subset then Settings.Sharding = {Count = 32, IDs = {31, 8}}
    elseif not Expected then Settings.Sharding = 8 end
    local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', Settings)
    local Total = if Subset then 32 else 8
    local Owned = if Subset then 2 else 8
    local Ready, Replied = false, 0
    local function Check()
        if not Ready or Replied ~= Owned then return end
        local Stats = Bot:GetStats()
        assert(Stats.Pending == 0 and Stats.SessionStartsRemaining == 0 and Stats.Dropped == 0)
        assert(Stats.HandlerErrors == 0 and Stats.Requests == Owned + (if Subset then 1 else 2))
        Bot:Stop()
        if Subset then
            assert(Warnings.ShardConnections == 1 and Warnings.GatewayDiscovery == 1)
            print('[Discord:Discovery] Passed')
        else task.delay(0.1, Next) end
    end
    Bot.Warning:Connect(function(Notice)
        Warnings[Notice.Code] = (Warnings[Notice.Code] or 0) + 1
    end)
    Bot.Error:Connect(function(Code)
        if not Expected or Code ~= Expected then
            print('[Discord:Discovery] Failed ' .. Code)
            Bot:Stop()
            return
        end
        assert(Bot:GetStats().State == 'Failed' and not Bot:IsReady() and #Bot:GetShardStatistics() == 0)
        Bot:Stop()
        task.defer(Next)
    end)
    Bot.Ready:Connect(function(Info)
        assert(not Expected and Info.ShardCount == Total and Info.GuildCount == Owned)
        local All = Bot:GetShardStatistics()
        assert(#All == Owned and Bot:GetStats().ReadyShards == Owned)
        if Subset then assert(All[1].Id == 8 and All[2].Id == 31) end
        for _, Shard in All do
            assert(Shard.Identifies == 1 and Shard.GuildCount == 1)
        end
        Ready = true
        Check()
    end)
    Bot.MessageReceived:Connect(function(Message)
        local Guild = assert(Message.GuildId)
        local Id = Bot:GetShardForGuild(Guild)
        assert(Message.Content == tostring(Id))
        Message:Reply(Message.Content, function(Result, Failure)
            assert(not Failure and Result.ok)
            Replied += 1
            Check()
        end)
    end)
    Bot:Start()
end
Next()
