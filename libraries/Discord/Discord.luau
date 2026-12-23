--!strict
local Audit = require('./Audit')
local Scheduled = require('./ScheduledEvents')
local Stickers = require('./Stickers')
local Capacity = require('./Capacity')
local Cache = require('./Cache')
local Commands = require('./Commands')
local Channels = require('./Channels')
local ShardManager = require('./ShardManager')
local Guilds = require('./Guilds')
local Interactions = require('./Interactions')
local Payloads = require('./Payloads')
local Permissions = require('./Permissions')
local Presence = require('./Presence')
local Resources = require('./Resources')
local Rest = require('./Rest')
local Routes = require('./Routes')
local Signals = require('./Signals')
local Webhooks = require('./Webhooks')
local Voice = require('./Voice')

export type Callback = Rest.Callback
export type Request = Rest.Request
export type RestLimits = Rest.Limits
export type RestSettings = Rest.Settings
export type Warning = Capacity.Warning
export type Connection = Signals.Connection
export type Signal<T> = Signals.Signal<T>
export type User = Resources.User
export type Guild = Guilds.Guild
export type Role = Guilds.Role
export type Member = Guilds.Member
export type RoleOptions = Guilds.RoleOptions
export type BanOptions = Guilds.BanOptions
export type CacheOptions = Cache.Options
export type MemberRemoval = Guilds.Removed
export type GuildRemoval = Guilds.Unavailable
export type Channel = Resources.Channel
export type ChannelOptions = Channels.Options
export type ChannelEdit = Channels.Edit
export type ThreadOptions = Channels.Thread
export type PostOptions = Channels.Post
export type History = Resources.History
export type Message = Resources.Message
export type Change = Resources.Change
export type Reaction = Resources.Reaction
export type PollVote = Resources.PollVote
export type ScheduledEvent = Scheduled.Event
export type ScheduledEventOptions = Scheduled.Options
export type ScheduledEventEdit = Scheduled.Changes
export type ScheduledEventSubscription = Scheduled.Subscription
export type Sticker = Stickers.Sticker
export type StickerOptions = Stickers.Options
export type StickerEdit = Stickers.Edit
export type StickerItem = Resources.StickerItem
export type AuditEntry = Audit.Entry
export type AuditOptions = Audit.Options
export type AuditLog = Audit.Log
export type Attachment = Resources.Attachment
export type Interaction = Interactions.Interaction
export type Command = Commands.Definition
export type Option = Commands.Option
export type Choice = Commands.Choice
export type Body = Payloads.Body
export type File = Payloads.File
export type Overwrite = Permissions.Overwrite
export type PermissionInput = Permissions.Input
export type MessageOptions = Payloads.MessageOptions
export type Embed = Payloads.Embed
export type Button = Payloads.Button
export type Select = Payloads.Select
export type Component = Payloads.Component
export type Poll = Payloads.Poll
export type PollAnswer = Payloads.PollAnswer
export type Webhook = Webhooks.Webhook
export type WebhookOptions = Webhooks.Options
export type WebhookEdit = Webhooks.Edit
export type VoiceAdapter = Voice.Adapter
export type VoiceConnection = Voice.Connection
export type VoiceState = Voice.StateUpdate
export type AudioSource = Voice.Source
export type Playback = Voice.Playback
export type Row = Payloads.Row
export type Modal = Payloads.Modal
export type Activity = Presence.Activity
export type Presence = Presence.Options
export type Sharding = ShardManager.Sharding
export type ShardStatistics = ShardManager.Statistics
export type Options = {
    Intents: number?, IncludeBots: boolean?, StrictLimits: boolean?, Cache: CacheOptions?, Sharding: Sharding?,
    ShardId: number?, ShardCount: number?, Presence: Presence?, Rest: RestLimits?, Voice: VoiceAdapter?,
}
export type Ready = {UserId: string, Username: string, User: User, GuildCount: number, ShardCount: number}
export type ShardDisconnect = {Id: number, Count: number, Code: number?, WillResume: boolean, Fatal: boolean}
export type ShardReady = {Id: number, Count: number, GuildCount: number}
export type Stats = {
    GatewayDecoder: ('Native' | 'Luau')?,
    State: string, Events: number, Heartbeats: number, Acks: number, PingMs: number?,
    Reconnects: number, Resumes: number, Requests: number, RateLimits: number, Pending: number,
    Warnings: number, LastWarning: Warning?, Dropped: number, HandlerErrors: number, PendingBytes: number,
    InFlight: number, PeakInFlight: number, PeakPending: number, PeakPendingBytes: number,
    ShardCount: number?, ReadyShards: number, OwnedShards: number, SessionStartsRemaining: number,
}
type Handler = (Interaction) -> ()
export type Client = {
    Ready: Signal<Ready>, Resumed: Signal<Stats>, MessageReceived: Signal<Message>,
    ShardReady: Signal<ShardReady>, ShardResumed: Signal<ShardReady>, ShardDisconnected: Signal<ShardDisconnect>,
    VoiceStateChanged: Signal<VoiceState>,
    JoinVoice: (Self: Client, GuildId: string, ChannelId: string) -> VoiceConnection,
    GetVoiceConnection: (Self: Client, GuildId: string) -> VoiceConnection?,
    LeaveVoice: (Self: Client, GuildId: string) -> (),
    ChannelCreated: Signal<Channel>, ChannelUpdated: Signal<Channel>, ChannelDeleted: Signal<Channel>,
    MessageUpdated: Signal<Change>, MessageDeleted: Signal<Change>,
    ReactionAdded: Signal<Reaction>, ReactionRemoved: Signal<Reaction>,
    PollVoteAdded: Signal<PollVote>, PollVoteRemoved: Signal<PollVote>,
    AuditEntryCreated: Signal<AuditEntry>,
    ScheduledEventCreated: Signal<ScheduledEvent>, ScheduledEventUpdated: Signal<ScheduledEvent>,
    ScheduledEventDeleted: Signal<ScheduledEvent>, ScheduledEventUserAdded: Signal<ScheduledEventSubscription>,
    ScheduledEventUserRemoved: Signal<ScheduledEventSubscription>,
    GuildAvailable: Signal<Guild>, GuildUpdated: Signal<Guild>, GuildRemoved: Signal<GuildRemoval>,
    MemberAdded: Signal<Member>, MemberUpdated: Signal<Member>, MemberRemoved: Signal<MemberRemoval>,
    InteractionCreated: Signal<Interaction>, Error: Signal<string>, Warning: Signal<Warning>,
    Start: (Self: Client) -> (), Stop: (Self: Client) -> (), IsReady: (Self: Client) -> boolean,
    GetStats: (Self: Client) -> Stats, GetUser: (Self: Client) -> User?,
    SetPresence: (Self: Client, Status: Presence) -> (),
    GetShardCount: (Self: Client) -> number?,
    GetShardForGuild: (Self: Client, GuildId: string) -> number,
    GetShardStatistics: (Self: Client) -> {ShardStatistics},
    GetMe: (Self: Client, Done: Callback) -> (),
    Request: (Self: Client, Options: Request, Done: Callback?) -> (),
    GetRestLimits: (Self: Client) -> RestSettings,
    GetWebhook: (Self: Client, Key: string, Token: string) -> Webhook,
    FetchWebhook: (Self: Client, Key: string, Done: (Webhook?, string?) -> ()) -> (),
    FetchGuildWebhooks: (Self: Client, GuildId: string, Done: ({Webhook}?, string?) -> ()) -> (),
    FetchSticker: (Self: Client, Key: string, Done: (Sticker?, string?) -> ()) -> (),
    GetGuild: (Self: Client, Key: string) -> Guild,
    GetCachedGuild: (Self: Client, Key: string) -> Guild?,
    FetchGuild: (Self: Client, Key: string, Done: (Guild?, string?) -> ()) -> (),
    GetChannel: (Self: Client, Key: string) -> Channel,
    GetCachedChannel: (Self: Client, Key: string) -> Channel?,
    FetchChannel: (Self: Client, Key: string, Done: (Channel?, string?) -> ()) -> (),
    FetchUser: (Self: Client, Key: string, Done: (User?, string?) -> ()) -> (),
    OpenDM: (Self: Client, UserId: string, Done: (Channel?, string?) -> ()) -> (),
    Command: (Self: Client, Definition: Command, Call: Handler) -> Connection,
    OnCommand: (Self: Client, Name: string, Call: Handler) -> Connection,
    OnUserCommand: (Self: Client, Name: string, Call: Handler) -> Connection,
    OnMessageCommand: (Self: Client, Name: string, Call: Handler) -> Connection,
    OnAutocomplete: (Self: Client, Name: string, Call: Handler) -> Connection,
    OnButton: (Self: Client, Key: string, Call: Handler) -> Connection,
    OnSelect: (Self: Client, Key: string, Call: Handler) -> Connection,
    OnModal: (Self: Client, Key: string, Call: Handler) -> Connection,
    PublishGuildCommands: (Self: Client, GuildId: string, Done: Callback?) -> (),
    PublishGlobalCommands: (Self: Client, Done: Callback?) -> (),
    CreateGlobalCommand: (Self: Client, Definition: Command, Done: Callback?) -> (),
    CreateGuildCommand: (Self: Client, GuildId: string, Name: string, Description: string, Done: Callback?) -> (),
    SendMessage: (Self: Client, ChannelId: string, Content: Body, Done: Callback?) -> (),
    EditMessage: (Self: Client, ChannelId: string, MessageId: string, Content: Body, Done: Callback?) -> (),
    DeleteMessage: (Self: Client, ChannelId: string, MessageId: string, Done: Callback?) -> (),
}

local Discord = {
    Version = Rest.Version,
    ShardForGuild = ShardManager.ForGuild,
    Permissions = Permissions,
    RequiredCapabilities = table.freeze({'network.client'}),
    Intents = table.freeze({
        Guilds = 1, GuildMembers = 2, GuildModeration = 4, GuildExpressions = 8, GuildIntegrations = 16,
        GuildWebhooks = 32, GuildInvites = 64, GuildVoiceStates = 128, GuildPresences = 256,
        GuildMessages = 512, GuildMessageReactions = 1024, GuildMessageTyping = 2048,
        DirectMessages = 4096, DirectMessageReactions = 8192, DirectMessageTyping = 16384,
        MessageContent = 32768, GuildScheduledEvents = 65536, AutoModerationConfiguration = 1048576,
        AutoModerationExecution = 2097152, GuildMessagePolls = 16777216, DirectMessagePolls = 33554432,
    }),
    Button = Payloads.Button,
    Link = Payloads.Link,
}

function Discord.CreateBot(Token: string, Options: Options?): Client
    assert(type(Token) == 'string' and #Token <= 512 and string.match(Token, '^[%w%._%-]+$'), '[Discord:Client] InvalidToken')
    local Intents = if Options and Options.Intents then Options.Intents else Discord.Intents.Guilds
    assert(Intents >= 0 and Intents < 2^31 and Intents % 1 == 0, '[Discord:Client] InvalidIntents')
    if Options and Options.Voice then Intents = bit32.bor(Intents, Discord.Intents.GuildVoiceStates) end
    local IncludeBots = Options and Options.IncludeBots
    local Stats: Stats = {Warnings = 0, State = 'Idle', Events = 0, Heartbeats = 0, Acks = 0, PingMs = nil,
        ShardCount = nil, ReadyShards = 0, OwnedShards = 0, SessionStartsRemaining = 0,
        InFlight = 0, PeakInFlight = 0, PeakPending = 0, PeakPendingBytes = 0,
        Reconnects = 0, Resumes = 0, Requests = 0, RateLimits = 0, Pending = 0, Dropped = 0, HandlerErrors = 0, PendingBytes = 0}
    local Policy = Capacity.Open(Stats, Options ~= nil and Options.StrictLimits == true)
    local StartOne: () -> ()
    local Signal, Errors, Report, CloseSignals = Signals.Open(Stats, function() StartOne() end, Policy)
    local Warnings, OnWarning, WantsWarnings = Signal(true, true)
    Policy.Bind(function(Info)
        if not WantsWarnings() then return false end
        OnWarning(Info)
        return true
    end)
    local ReadySignal, OnReady = Signal()
    local ShardReady, OnShardReady, WantsShardReady = Signal()
    local ShardResumed, OnShardResumed, WantsShardResumed = Signal()
    local Disconnected, OnDisconnect, WantsDisconnect = Signal()
    local VoiceState, OnVoiceState, WantsVoiceState = Signal()
    local ResumeSignal, OnResume, WantsResume = Signal()
    local Messages, OnMessage, WantsMessages = Signal()
    local ChannelsAdded, OnChannelAdded, WantsChannelAdded = Signal()
    local ChannelsChanged, OnChannelChanged, WantsChannelChanged = Signal()
    local ChannelsRemoved, OnChannelRemoved, WantsChannelRemoved = Signal()
    local Updates, OnUpdate, WantsUpdates = Signal()
    local Deletes, OnDelete, WantsDeletes = Signal()
    local Added, OnAdded, WantsAdded = Signal()
    local Removed, OnRemoved, WantsRemoved = Signal()
    local Voted, OnVote, WantsVotes = Signal()
    local Unvoted, OnUnvote, WantsUnvotes = Signal()
    local AuditEntryCreated, OnAudit, WantsAudit = Signal()
    local ScheduledCreated, OnScheduled, WantsScheduled = Signal()
    local ScheduledUpdated, OnScheduledUpdate, WantsScheduledUpdate = Signal()
    local ScheduledDeleted, OnScheduledDelete, WantsScheduledDelete = Signal()
    local Subscribed, OnSubscribe, WantsSubscribe = Signal()
    local Unsubscribed, OnUnsubscribe, WantsUnsubscribe = Signal()
    local GuildAvailable, OnGuild, WantsGuild = Signal()
    local GuildUpdated, OnGuildUpdate, WantsGuildUpdate = Signal()
    local GuildRemoved, OnGuildRemove, WantsGuildRemove = Signal()
    local MemberAdded, OnMember, WantsMember = Signal()
    local MemberUpdated, OnMemberUpdate, WantsMemberUpdate = Signal()
    local MemberRemoved, OnMemberRemove, WantsMemberRemove = Signal()
    local Events, OnInteraction, WantsInteractions = Signal()
    local Bot: any = {
        Ready = ReadySignal, Resumed = ResumeSignal, Error = Errors, Warning = Warnings, MessageReceived = Messages,
        ShardReady = ShardReady, ShardResumed = ShardResumed, ShardDisconnected = Disconnected,
        VoiceStateChanged = VoiceState,
        ChannelCreated = ChannelsAdded, ChannelUpdated = ChannelsChanged, ChannelDeleted = ChannelsRemoved,
        MessageUpdated = Updates, MessageDeleted = Deletes, ReactionAdded = Added, ReactionRemoved = Removed,
        InteractionCreated = Events,
        PollVoteAdded = Voted, PollVoteRemoved = Unvoted,
        AuditEntryCreated = AuditEntryCreated,
        ScheduledEventCreated = ScheduledCreated, ScheduledEventUpdated = ScheduledUpdated, ScheduledEventDeleted = ScheduledDeleted,
        ScheduledEventUserAdded = Subscribed, ScheduledEventUserRemoved = Unsubscribed,
        GuildAvailable = GuildAvailable, GuildUpdated = GuildUpdated, GuildRemoved = GuildRemoved,
        MemberAdded = MemberAdded, MemberUpdated = MemberUpdated, MemberRemoved = MemberRemoved,
    }
    local Submit, Close, RunJob, Limits = Rest.Open(Token, Stats, Report, if Options then Options.Rest else nil, Policy)
    StartOne = RunJob
    local Caches = if Options then Options.Cache else nil
    local Objects = Resources.Open(Submit, Caches, Policy, Report)
    local Servers = Guilds.Open(Submit, Objects.CaptureChannels, Caches, Report, Policy)
    local Handlers = Routes.Open(Submit, Report, Policy)
    local CurrentUser: User? = nil

    function Bot:GetMe(Done: Callback) Submit('Me', 'GET', '/users/@me', nil, Done) end
    function Bot:Request(Input: Request, Done: Callback?) Rest.Request(Submit, Input, Done) end
    function Bot:GetRestLimits() return table.clone(Limits) end
    function Bot:GetWebhook(Key: string, Secret: string) return Objects.Webhooks.Get(Key, Secret) end
    function Bot:FetchWebhook(Key: string, Done: (Webhook?, string?) -> ()) Objects.Webhooks.Fetch(Key, Done) end
    function Bot:FetchGuildWebhooks(Key: string, Done: ({Webhook}?, string?) -> ()) Objects.Webhooks.List(Key, true, Done) end
    function Bot:GetUser(): User? return CurrentUser end
    function Bot:FetchSticker(Key: string, Done: Stickers.Done) Servers.FetchSticker(Key, Done) end
    function Bot:GetGuild(Key: string) return Servers.Get(Key) end
    function Bot:GetCachedGuild(Key: string) return Servers.Cached(Key) end
    function Bot:FetchGuild(Key: string, Done: (Guild?, string?) -> ()) Servers.Fetch(Key, Done) end
    function Bot:GetChannel(Key: string) return Objects.GetChannel(Key, nil) end
    function Bot:GetCachedChannel(Key: string) return Objects.CachedChannel(Key) end
    function Bot:FetchUser(Key: string, Done: (User?, string?) -> ()) Objects.FetchUser(Key, Done) end
    function Bot:FetchChannel(Key: string, Done: (Channel?, string?) -> ()) Objects.FetchChannel(Key, Done) end
    function Bot:OpenDM(Key: string, Done: (Channel?, string?) -> ()) Objects.OpenDM(Key, Done) end
    function Bot:SendMessage(Key: string, Content: Body, Done: Callback?) Objects.Send(Key, Content, nil, Done) end
    function Bot:DeleteMessage(Key: string, MessageId: string, Done: Callback?) Objects.Delete(Key, MessageId, Done) end
    function Bot:EditMessage(Key: string, MessageId: string, Content: Body, Done: Callback?)
        Objects.Edit(Key, MessageId, Content, Done)
    end
    function Bot:Command(Definition: Command, Call: Handler)
        local Value = Commands.Encode(Definition)
        local Kind: Interactions.Kind = if Value.type == 2 then 'UserCommand' elseif Value.type == 3 then 'MessageCommand' else 'Command'
        return Handlers.Connect(Kind, Definition.Name, Call, Value)
    end
    function Bot:OnCommand(Name: string, Call: Handler) return Handlers.Connect('Command', Name, Call) end
    function Bot:OnUserCommand(Name: string, Call: Handler) return Handlers.Connect('UserCommand', Name, Call) end
    function Bot:OnMessageCommand(Name: string, Call: Handler) return Handlers.Connect('MessageCommand', Name, Call) end
    function Bot:OnAutocomplete(Name: string, Call: Handler) return Handlers.Connect('Autocomplete', Name, Call) end
    function Bot:OnButton(Key: string, Call: Handler) return Handlers.Connect('Button', Key, Call) end
    function Bot:OnSelect(Key: string, Call: Handler) return Handlers.Connect('Select', Key, Call) end
    function Bot:OnModal(Key: string, Call: Handler) return Handlers.Connect('Modal', Key, Call) end
    function Bot:PublishGuildCommands(Guild: string, Done: Callback?) Handlers.Publish(Resources.Id(Guild), Done) end
    function Bot:PublishGlobalCommands(Done: Callback?) Handlers.Publish(nil, Done) end
    function Bot:CreateGlobalCommand(Definition: Command, Done: Callback?) Handlers.Create(nil, Definition, Done) end
    function Bot:CreateGuildCommand(Guild: string, Name: string, Description: string, Done: Callback?)
        Handlers.Create(Resources.Id(Guild), {Name = Name, Description = Description}, Done)
    end

    local Optional = Resources.Optional
    local Audio: any
    local function Dispatch(Name: string, Data: any, ShardId: number)
        if Name == 'MESSAGE_CREATE' then
            if WantsMessages() and (IncludeBots or Data.author.bot ~= true) then
                OnMessage(Objects.Message(Data))
            end
        elseif Name == 'SHARD_READY' then
            local Count = Bot:GetShardCount()
            if Count == 1 then
                Servers.Clear()
                Objects.ClearChannels(nil)
            else
                local function Owns(Key: string?): boolean
                    return if Key then ShardManager.ForGuild(Key, Count) == ShardId else ShardId == 0
                end
                Servers.ClearShard(Owns)
                Objects.ClearChannels(Owns)
            end
            Handlers.Ready(if Data.application then Data.application.id else Data.user.id)
            CurrentUser = Resources.User(Data.user)
            Audio.Rejoin(function(Key: string) return ShardManager.ForGuild(Key, Count) == ShardId end)
            if WantsShardReady() then OnShardReady(table.freeze({Id = ShardId, Count = Count, GuildCount = #Data.guilds})) end
        elseif Name == 'SHARD_DISCONNECTED' then
            if WantsDisconnect() then
                OnDisconnect(table.freeze({Id = ShardId, Count = Bot:GetShardCount(),
                    Code = Data.Code, WillResume = Data.WillResume, Fatal = Data.Fatal}))
            end
        elseif Name == 'READY' then
            OnReady(table.freeze({UserId = Data.user.id, Username = Data.user.username, User = CurrentUser,
                GuildCount = Data.guild_count, ShardCount = Bot:GetShardCount()}))
        elseif Name == 'RESUMED' then
            if WantsResume() then OnResume(Bot:GetStats()) end
            if WantsShardResumed() then
                for _, Info in Bot:GetShardStatistics() do
                    if Info.Id == ShardId then
                        OnShardResumed(table.freeze({Id = ShardId, Count = Info.Count, GuildCount = Info.GuildCount}))
                    end
                end
            end
        elseif Name == 'VOICE_STATE_UPDATE' or Name == 'VOICE_SERVER_UPDATE' then
            if CurrentUser and Data.guild_id then Audio.Update(Name, Data, CurrentUser.Id) end
            if Name == 'VOICE_STATE_UPDATE' and Data.guild_id and WantsVoiceState() then
                OnVoiceState(table.freeze({GuildId = Data.guild_id, UserId = Data.user_id, ChannelId = Optional(Data.channel_id),
                    Mute = Data.mute == true, Deaf = Data.deaf == true, SelfMute = Data.self_mute == true, SelfDeaf = Data.self_deaf == true}))
            end
        elseif Name == 'GUILD_AUDIT_LOG_ENTRY_CREATE' and WantsAudit() then
            OnAudit(Audit.Entry(Data.guild_id, Data, nil))
        elseif Name == 'GUILD_SCHEDULED_EVENT_CREATE' and WantsScheduled() then
            OnScheduled(Servers.Scheduled(Data))
        elseif Name == 'GUILD_SCHEDULED_EVENT_UPDATE' and WantsScheduledUpdate() then
            OnScheduledUpdate(Servers.Scheduled(Data))
        elseif Name == 'GUILD_SCHEDULED_EVENT_DELETE' and WantsScheduledDelete() then
            OnScheduledDelete(Servers.Scheduled(Data))
        elseif (Name == 'GUILD_SCHEDULED_EVENT_USER_ADD' and WantsSubscribe())
            or (Name == 'GUILD_SCHEDULED_EVENT_USER_REMOVE' and WantsUnsubscribe()) then
            local Fire = if Name == 'GUILD_SCHEDULED_EVENT_USER_ADD' then OnSubscribe else OnUnsubscribe
            Fire(table.freeze({GuildId = Data.guild_id, EventId = Data.guild_scheduled_event_id, UserId = Data.user_id}))
        elseif Name == 'GUILD_CREATE' or Name == 'GUILD_UPDATE' then
            local Created = Name == 'GUILD_CREATE'
            if Created then Objects.GuildChannels(Data) end
            local Wanted = if Created then WantsGuild() else WantsGuildUpdate()
            local Guild = Servers.GuildEvent(Data, Wanted)
            if Wanted and Guild then
                if Created then OnGuild(Guild) else OnGuildUpdate(Guild) end
            end
        elseif Name == 'GUILD_DELETE' then
            Servers.GuildRemoved(Data.id)
            Objects.ClearChannels(function(Key) return Key == Data.id end)
            if WantsGuildRemove() then OnGuildRemove(table.freeze({Id = Data.id, Unavailable = Data.unavailable == true})) end
        elseif Name == 'THREAD_LIST_SYNC' then
            Objects.ThreadSync(Data)
        elseif Name == 'CHANNEL_CREATE' or Name == 'THREAD_CREATE' then
            local Item = Objects.ChannelEvent(Data, false, WantsChannelAdded())
            if Item then OnChannelAdded(Item) end
        elseif Name == 'CHANNEL_UPDATE' or Name == 'THREAD_UPDATE' then
            local Item = Objects.ChannelEvent(Data, false, WantsChannelChanged())
            if Item then OnChannelChanged(Item) end
        elseif Name == 'CHANNEL_DELETE' or Name == 'THREAD_DELETE' then
            local Item = Objects.ChannelEvent(Data, true, WantsChannelRemoved())
            if Item then OnChannelRemoved(Item) end
        elseif Name == 'GUILD_MEMBER_ADD' or Name == 'GUILD_MEMBER_UPDATE' then
            local Joined = Name == 'GUILD_MEMBER_ADD'
            local Wanted = if Joined then WantsMember() else WantsMemberUpdate()
            local Member = Servers.MemberEvent(Data, Wanted)
            if Wanted and Member then
                if Joined then OnMember(Member) else OnMemberUpdate(Member) end
            end
        elseif Name == 'GUILD_MEMBER_REMOVE' then
            Servers.MemberRemoved(Data)
            if WantsMemberRemove() then OnMemberRemove(table.freeze({GuildId = Data.guild_id, User = Resources.User(Data.user)})) end
        elseif Name == 'GUILD_ROLE_CREATE' or Name == 'GUILD_ROLE_UPDATE' or Name == 'GUILD_ROLE_DELETE' then
            Servers.RolesChanged(Data.guild_id)
        elseif Name == 'INTERACTION_CREATE' and (WantsInteractions() or Handlers.Any()) then
            local Event = Interactions.Create(Data, Submit, Report, Objects.Message)
            if Event then OnInteraction(Event, Handlers.Lookup(Event)) end
        elseif (Name == 'MESSAGE_UPDATE' and WantsUpdates()) or (Name == 'MESSAGE_DELETE' and WantsDeletes()) then
            local Fire = if Name == 'MESSAGE_UPDATE' then OnUpdate else OnDelete
            Fire(table.freeze({Id = Data.id, ChannelId = Data.channel_id, GuildId = Optional(Data.guild_id),
                Content = Optional(Data.content), Raw = Data}))
        elseif (Name == 'MESSAGE_REACTION_ADD' and WantsAdded()) or (Name == 'MESSAGE_REACTION_REMOVE' and WantsRemoved()) then
            local Fire = if Name == 'MESSAGE_REACTION_ADD' then OnAdded else OnRemoved
            Fire(table.freeze({MessageId = Data.message_id, ChannelId = Data.channel_id, GuildId = Optional(Data.guild_id),
                UserId = Data.user_id, EmojiId = Optional(Data.emoji.id), EmojiName = Optional(Data.emoji.name)}))
        elseif (Name == 'MESSAGE_POLL_VOTE_ADD' and WantsVotes()) or (Name == 'MESSAGE_POLL_VOTE_REMOVE' and WantsUnvotes()) then
            local Fire = if Name == 'MESSAGE_POLL_VOTE_ADD' then OnVote else OnUnvote
            Fire(table.freeze({MessageId = Data.message_id, ChannelId = Data.channel_id, GuildId = Optional(Data.guild_id),
                UserId = Data.user_id, AnswerId = Data.answer_id}))
        end
    end

    local Sharding = if Options then Options.Sharding else nil
    if Options and (Options.ShardId ~= nil or Options.ShardCount ~= nil) then
        assert(not Sharding, '[Discord:Shards] ConflictingSettings')
        local Pair = assert(Presence.Shard(Options.ShardId, Options.ShardCount))
        Sharding = {Count = Pair[2], IDs = {Pair[1]}}
    end
    local Shards = ShardManager.Open(Token, Intents, Sharding, if Options then Options.Presence else nil,
        Stats, Submit, Dispatch, Report, Policy)
    Audio = Voice.Open(if Options then Options.Voice else nil, Shards.VoiceState, Shards.OwnsReady, Stats, Report, StartOne, Policy)
    function Bot:JoinVoice(Guild: string, Channel: string) return Audio.Join(Guild, Channel) end
    function Bot:GetVoiceConnection(Guild: string) return Audio.Get(Guild) end
    function Bot:LeaveVoice(Guild: string)
        local Connection = Audio.Get(Guild)
        if Connection then Connection:Disconnect() end
    end
    function Bot:SetPresence(Status: Presence) Shards.SetPresence(Status) end
    function Bot:GetShardCount() return Shards.Count() end
    function Bot:GetShardForGuild(Key: string) return Shards.ForGuild(Key) end
    function Bot:GetShardStatistics() return Shards.Statistics() end
    function Bot:Start() Shards.Start() end
    function Bot:Stop()
        if Stats.State == 'Closed' then return end
        CloseSignals()
        Handlers.Close()
        Servers.Clear()
        Objects.ClearChannels(nil)
        Audio.Close()
        Shards.Stop()
        Close()
    end
    function Bot:IsReady(): boolean return Stats.State == 'Ready' end
    function Bot:GetStats(): Stats return Shards.Snapshot() end
    return table.freeze(Bot) :: Client
end

return table.freeze(Discord)
