--!strict
local Capacity = require('./Capacity')
local Gateway = require('./Gateway')
local Presence = require('./Presence')
local Rest = require('./Rest')
local Check = require('./Validation')

export type Sharding = 'Auto' | number | {Count: number, IDs: {number}}
export type Statistics = {
    Id: number, Count: number, State: string, GuildCount: number, Events: number, LastCloseCode: number?,
    GatewayDecoder: ('Native' | 'Luau')?,
    Heartbeats: number, Acks: number, PingMs: number?, Reconnects: number, Resumes: number, Identifies: number,
}
local MaxSockets = 8
local function Count(Value: number): number
    assert(type(Value) == 'number' and Value >= 1 and Value <= 2147483647 and Value % 1 == 0, '[Discord:Shards] InvalidCount')
    return Value
end

-- Long division before the modulo keeps every intermediate integer exact.
-- Converting the snowflake itself to a double would misroute some guilds.
local function ForGuild(Key: string, Total: number): number
    Check.Id(Key)
    Count(Total)
    assert(#Key < 20 or Key <= '18446744073709551615', '[Discord:Shards] InvalidSnowflake')
    local Remainder, Shard = 0, 0
    for Index = 1, #Key do
        Remainder = Remainder * 10 + string.byte(Key, Index) - 48
        Shard = (Shard * 10 + math.floor(Remainder / 4194304)) % Total
        Remainder %= 4194304
    end
    return Shard
end

local function Assigned(Input: Sharding?): (number?, {number})
    local Ids: {number} = {}
    if Input == nil or Input == 'Auto' then return nil, Ids end
    if type(Input) == 'number' then
        local Total = Count(Input)
        assert(Total <= MaxSockets, '[Discord:Shards] UseDistributedIDs')
        for Id = 0, Total - 1 do table.insert(Ids, Id) end
        return Total, Ids
    end
    assert(type(Input) == 'table', '[Discord:Shards] InvalidSharding')
    local Total = Count(Input.Count)
    Check.Array(Input.IDs, 1, MaxSockets)
    local Seen: {[number]: boolean} = {}
    for _, Id in Input.IDs do
        assert(type(Id) == 'number' and Id >= 0 and Id < Total and Id % 1 == 0 and not Seen[Id],
            '[Discord:Shards] InvalidShardId')
        Seen[Id] = true
        table.insert(Ids, Id)
    end
    table.sort(Ids)
    return Total, Ids
end

local function Open(Token: string, Intents: number, Config: Sharding?, Initial: Presence.Options?, Stats: any,
        Submit: Rest.Submit, Dispatch: (string, any, number) -> (), Report: (string) -> (), Policy: Capacity.Policy)
    local Total, Ids = Assigned(Config)
    local Status = if Initial then Presence.Encode(Initial) else nil
    local Sessions: {[number]: Gateway.Session} = {}
    local Records: {[number]: Statistics} = {}
    local GuildIds: {[number]: {[string]: boolean}} = {}
    local Waiting: {[number]: boolean} = {}
    local EmptyWarning = false
    local Starts: {[number]: number} = {}
    local PresenceCalls: {number} = {}
    local Busy: {[number]: number} = {}
    local Remaining, Reserved, Concurrency, ResetAt = 0, 0, 1, 0
    local Started, Closed, Fetching, NeedsReady = false, false, false, false
    local DiscoveryRetries = 0
    local UserId: string? = nil
    local LastReady: any = nil
    local Manager = {}

    function Manager.Count(): number? return Total end
    function Manager.ForGuild(Key: string): number
        return ForGuild(Key, assert(Total, '[Discord:Shards] NotDiscovered'))
    end
    function Manager.Statistics(): {Statistics}
        local Result: {Statistics} = {}
        for _, Id in Ids do
            if Records[Id] then table.insert(Result, table.clone(Records[Id])) end
        end
        return Result
    end
    function Manager.Snapshot(): any
        local Result = table.clone(Stats)
        local Ping, CountPing = 0, 0
        Result.ShardCount, Result.OwnedShards, Result.ReadyShards = Total, #Ids, 0
        Result.SessionStartsRemaining = Remaining
        for _, Info in Records do
            Result.GatewayDecoder = Info.GatewayDecoder
            Result.Events += Info.Events
            Result.Reconnects += Info.Reconnects
            Result.Resumes += Info.Resumes
            Result.Heartbeats += Info.Heartbeats
            Result.Acks += Info.Acks
            if Info.State == 'Ready' then
                Result.ReadyShards += 1
                if Info.PingMs then Ping += Info.PingMs; CountPing += 1 end
            end
        end
        if CountPing > 0 then Result.PingMs = Ping / CountPing end
        return Result
    end
    function Manager.SetPresence(Input: Presence.Options)
        assert(not Closed, '[Discord:Gateway] Closed')
        Status = Presence.Encode(Input)
        -- Warn once for the burst across all shards. Each Gateway still
        -- coalesces changes and paces its actual sends independently.
        local Now = os.clock()
        while PresenceCalls[1] and PresenceCalls[1] + 20 <= Now do table.remove(PresenceCalls, 1) end
        if #PresenceCalls == 5 then Policy.Warn('PresenceRate', 6, 5, 'Accepted', nil, nil) end
        if #PresenceCalls == 6 then table.remove(PresenceCalls, 1) end
        table.insert(PresenceCalls, Now)
        for _, Session in Sessions do Session.SetPresence(Status) end
    end
    function Manager.VoiceState(Guild: string, Channel: string?, Muted: boolean, Deaf: boolean): boolean
        if Closed or not Total then return false end
        local Session = Sessions[ForGuild(Guild, assert(Total))]
        return Session ~= nil and Session.VoiceState(Guild, Channel, Muted, Deaf)
    end
    function Manager.OwnsReady(Guild: string): boolean
        if Closed or not Total then return false end
        local Info = Records[Manager.ForGuild(Guild)]
        return Info ~= nil and Info.State == 'Ready'
    end

    local function Changed()
        if Closed then return end
        local Ready, Retrying, Failed = 0, false, false
        for _, Info in Records do
            if Info.State == 'Ready' then Ready += 1 end
            if Info.State == 'Failed' then Failed = true end
            if Info.Reconnects > 0 and Info.State ~= 'Ready' then Retrying = true end
        end
        Stats.State = if Failed then 'Failed' elseif Ready == #Ids then 'Ready' elseif Retrying then 'Reconnecting' else 'Connecting'
    end
    local function Event(Id: number, Name: string, Data: any)
        if Closed then return end
        local Info = Records[Id]
        if Name == 'READY' or Name == 'RESUMED' then
            if Name == 'READY' then
                local Key = Check.Id(Data.user.id)
                assert(not UserId or UserId == Key, '[Discord:Shards] IdentityMismatch')
                UserId = Key
                Info.GuildCount = #Data.guilds
                local Keys: {[string]: boolean} = {}
                for _, Guild in Data.guilds do
                    if type(Guild.id) == 'string' then Keys[Guild.id] = true end
                end
                GuildIds[Id] = Keys
                NeedsReady = true
                LastReady = {user = Data.user, application = Data.application}
            end
            Changed()
            if Name == 'READY' then Dispatch('SHARD_READY', Data, Id)
            else Dispatch('RESUMED', Data, Id) end
            if NeedsReady and Stats.State == 'Ready' then
                NeedsReady = false
                local GuildCount = 0
                for _, Entry in Records do GuildCount += Entry.GuildCount end
                LastReady.guild_count = GuildCount
                Dispatch('READY', LastReady, Id)
            end
        else
            if Name == 'GUILD_CREATE' or Name == 'GUILD_DELETE' then
                local Keys = GuildIds[Id]
                if Keys and type(Data.id) == 'string' then
                    if Name == 'GUILD_CREATE' and not Keys[Data.id] then
                        Keys[Data.id] = true
                        Info.GuildCount += 1
                    elseif Name == 'GUILD_DELETE' and not Data.unavailable and Keys[Data.id] then
                        Keys[Data.id] = nil
                        Info.GuildCount -= 1
                    end
                end
            end
            Dispatch(Name, Data, Id)
        end
    end

    local Discover: () -> ()
    local function Release(Id: number)
        local Bucket = Id % Concurrency
        if Busy[Bucket] == Id then
            Busy[Bucket] = nil
            Reserved -= 1
        end
    end
    local function Reserve(Id: number): number
        local Bucket, Now = Id % Concurrency, os.clock()
        if Fetching then return 0.5 end
        if Reserved == 0 and Now >= ResetAt then Discover(); return 0.5 end
        if Remaining <= Reserved then
            if Remaining == 0 and not EmptyWarning then
                EmptyWarning = true
                Policy.Warn('SessionStarts', 1, 0, 'Queued', math.max(0, ResetAt - Now), Id)
            end
            return math.max(0.05, ResetAt - Now)
        end
        if Busy[Bucket] ~= nil then return 0.1 end
        local Until = Starts[Bucket] or 0
        if Until > Now then
            if not Waiting[Id] then
                Waiting[Id] = true
                Policy.Warn('IdentifyWindow', 2, 1, 'Queued', Until - Now, Id)
            end
            return Until - Now
        end
        for _, Earlier in Ids do
            if Earlier >= Id then break end
            if Earlier % Concurrency == Bucket and Records[Earlier].Identifies == 0
                and Records[Earlier].State ~= 'Failed' then return 0.1 end
        end
        Waiting[Id] = nil
        Busy[Bucket] = Id
        Reserved += 1
        return 0
    end
    local function Identify(Id: number)
        assert(Busy[Id % Concurrency] == Id and Remaining > 0, '[Discord:Shards] MissingPermit')
        Release(Id)
        Remaining -= 1
        Records[Id].Identifies += 1
        -- Time from the actual IDENTIFY, not from opening the TCP connection.
        Starts[Id % Concurrency] = os.clock() + 5.1
    end
    local Permit: Gateway.Permit = {Reserve = Reserve, Identify = Identify, Release = Release}
    local function Activate(Size: number)
        for _, Id in Ids do
            local Info: Statistics = {Id = Id, Count = Size, State = 'Waiting', Events = 0, GuildCount = 0,
                Heartbeats = 0, Acks = 0, PingMs = nil, Reconnects = 0, Resumes = 0, Identifies = 0}
            Records[Id] = Info
            Sessions[Id] = Gateway.Open(Token, Intents, Info, function(Name, Data)
                Event(Id, Name, Data)
            end, Report, {Id, Size}, Status, Permit, Changed, Policy)
        end
        Stats.State = 'Connecting'
        for _, Id in Ids do Sessions[Id].Start() end
    end

    local function Accept(Data: any): string?
        -- Discovery is only a source of counts and budgets. Never forward
        -- credentials to an arbitrary origin provided by a response.
        if type(Data) ~= 'table' or (Data.url ~= Gateway.Origin and Data.url ~= Gateway.Origin .. '/') then
            return 'InvalidGatewayOrigin'
        end
        local Budget = Data.session_start_limit
        if type(Budget) ~= 'table' or type(Budget.remaining) ~= 'number' or type(Budget.total) ~= 'number'
            or type(Budget.reset_after) ~= 'number' or type(Budget.max_concurrency) ~= 'number'
            or Budget.total < 1 or Budget.total % 1 ~= 0 or Budget.remaining < 0 or Budget.remaining > Budget.total or Budget.remaining % 1 ~= 0
            or Budget.reset_after < 0 or Budget.max_concurrency < 1 or Budget.max_concurrency % 1 ~= 0
            or type(Data.shards) ~= 'number' or Data.shards % 1 ~= 0 or Data.shards < 1 then
            return 'InvalidGatewayBudget'
        end
        if not Total then
            if Data.shards > MaxSockets then
                Policy.Warn('ShardConnections', Data.shards, MaxSockets, 'Rejected', nil, nil)
                return 'DistributedShardsRequired'
            end
            Total = Data.shards
            for Id = 0, Data.shards - 1 do table.insert(Ids, Id) end
        end
        if Concurrency ~= Budget.max_concurrency then
            -- Changing bucket assignments must not shorten a previous wait.
            local Latest = 0
            for _, Until in Starts do Latest = math.max(Latest, Until) end
            table.clear(Starts)
            for _, Id in Ids do Starts[Id % Budget.max_concurrency] = Latest end
        end
        EmptyWarning = false
        Remaining, Concurrency = Budget.remaining, Budget.max_concurrency
        ResetAt = os.clock() + math.max(1, Budget.reset_after / 1000)
        if not next(Sessions) then Activate(assert(Total)) end
        return nil
    end
    local function Complete(Data: any, Failure: string?)
        Fetching = false
        if Closed then return end
        local Code = Failure or Accept(Data)
        if not Code then DiscoveryRetries = 0; return end
        if not next(Sessions) and DiscoveryRetries < 2 and (Code == 'TransportOrDecodeFailed'
            or Code == 'HostBusy' or Code == 'Http429' or string.match(Code, '^Http5%d%d$')) then
            DiscoveryRetries += 1
            local Delay = 2 ^ (DiscoveryRetries - 1)
            Policy.Warn('GatewayDiscovery', DiscoveryRetries, 2, 'Retrying', Delay, nil)
            task.delay(Delay, Discover)
            return
        end
        if not next(Sessions) then Stats.State = 'Failed'
        else
            Remaining = 0
            ResetAt = os.clock() + 30
        end
        Report(Code)
    end
    Discover = function()
        if Fetching or Closed then return end
        Fetching = true
        if not pcall(Submit, 'Gateway', 'GET', '/gateway/bot', nil, Complete, false, nil, nil) then
            Complete(nil, 'GatewayDiscoveryFailed')
        end
    end
    function Manager.Start()
        if Started or Closed then error('[Discord:Gateway] AlreadyStartedOrClosed', 0) end
        Started = true
        Stats.State = 'Discovering'
        Discover()
    end
    function Manager.Stop()
        if Closed then return end
        Closed = true
        Stats.State = 'Closed'
        table.clear(GuildIds)
        for _, Session in Sessions do Session.Stop() end
    end
    return table.freeze(Manager)
end

return table.freeze({Open = Open, ForGuild = ForGuild})
