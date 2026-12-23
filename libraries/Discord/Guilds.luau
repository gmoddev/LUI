--!strict
local Audit = require('./Audit')
local Scheduled = require('./ScheduledEvents')
local Stickers = require('./Stickers')
local Capacity = require('./Capacity')
local Cache = require('./Cache')
local Channels = require('./Channels')
local Json = require('@Json/Json')
local Payloads = require('./Payloads')
local Permissions = require('./Permissions')
local Resources = require('./Resources')
local Rest = require('./Rest')

type Callback = Rest.Callback
type Channel = Resources.Channel
type OnChannel = (Channel?, string?) -> ()
export type BanOptions = {DeleteMessageSeconds: number?, Reason: string?}
export type RoleOptions = {
    Name: string?, Color: number?, Permissions: string?, Hoist: boolean?, Mentionable: boolean?, Reason: string?,
}
export type Role = {
    Id: string, GuildId: string, Name: string, Color: number, Permissions: string, Mention: string,
    Position: number, Managed: boolean, Mentionable: boolean, Hoist: boolean,
    Edit: (Self: Role, Options: RoleOptions, Done: ((Role?, string?) -> ())?) -> (),
    Delete: (Self: Role, Reason: string?, Done: Callback?) -> (),
}
export type Member = {
    Id: string, GuildId: string, User: Resources.User, RoleIds: {string}, DisplayName: string, Nickname: string?,
    JoinedAt: string?, TimeoutUntil: string?,
    HasRole: (Self: Member, Id: string) -> boolean, IsTimedOut: (Self: Member) -> boolean,
    AddRole: (Self: Member, Id: string, Reason: string?, Done: Callback?) -> (),
    RemoveRole: (Self: Member, Id: string, Reason: string?, Done: Callback?) -> (),
    SetNickname: (Self: Member, Nickname: string?, Reason: string?, Done: Callback?) -> (),
    Kick: (Self: Member, Reason: string?, Done: Callback?) -> (),
    Ban: (Self: Member, Options: BanOptions?, Done: Callback?) -> (),
    Timeout: (Self: Member, Seconds: number, Reason: string?, Done: Callback?) -> (),
    ClearTimeout: (Self: Member, Reason: string?, Done: Callback?) -> (),
}
export type Guild = {
    Id: string, Name: string?, OwnerId: string?, Roles: {Role}?, MemberCount: number?,
    FetchAuditLog: (Self: Guild, Options: Audit.Options?, Done: Audit.Done) -> (),
    FetchScheduledEvents: (Self: Guild, Done: ({Scheduled.Event}?, string?) -> ()) -> (),
    FetchScheduledEvent: (Self: Guild, Id: string, Done: Scheduled.Done) -> (),
    CreateScheduledEvent: (Self: Guild, Options: Scheduled.Options, Done: Scheduled.Done?) -> (),
    FetchStickers: (Self: Guild, Done: ({Stickers.Sticker}?, string?) -> ()) -> (),
    FetchSticker: (Self: Guild, Id: string, Done: Stickers.Done) -> (),
    CreateSticker: (Self: Guild, Options: Stickers.Options, Done: Stickers.Done?) -> (),
    GetMember: (Self: Guild, UserId: string) -> Member?,
    FetchMember: (Self: Guild, UserId: string, Done: (Member?, string?) -> ()) -> (),
    FetchMembers: (Self: Guild, Options: {Limit: number?, After: string?}?, Done: ({Member}?, string?) -> ()) -> (),
    GetRole: (Self: Guild, Id: string) -> Role?,
    FetchRoles: (Self: Guild, Done: ({Role}?, string?) -> ()) -> (),
    CreateRole: (Self: Guild, Options: RoleOptions, Done: ((Role?, string?) -> ())?) -> (),
    FetchChannels: (Self: Guild, Done: ({Channel}?, string?) -> ()) -> (),
    CreateChannel: (Self: Guild, Options: Channels.Options, Done: OnChannel?) -> (),
    Ban: (Self: Guild, UserId: string, Options: BanOptions?, Done: Callback?) -> (),
    Unban: (Self: Guild, UserId: string, Reason: string?, Done: Callback?) -> (),
    Can: (Self: Guild, Target: Member, Permission: string, InChannel: Channel?, Options: {Parent: Channel?, Connected: boolean?}?) -> boolean,
    PermissionsFor: (Self: Guild, Target: Member, InChannel: Channel?) -> string,
}
export type Removed = {GuildId: string, User: Resources.User}
export type Unavailable = {Id: string, Unavailable: boolean}
type CaptureChannels = () -> ((any, string?) -> Channel)
local Id, Optional = Resources.Id, Resources.Optional

local function RoleBody(Input: RoleOptions): any
    local Data: any = {name = if Input.Name then Payloads.Text(Input.Name, 100) else nil,
        permissions = if Input.Permissions then Permissions.Validate(Input.Permissions) else nil,
        hoist = Input.Hoist, mentionable = Input.Mentionable}
    if Input.Color then
        assert(Input.Color >= 0 and Input.Color <= 0xffffff and Input.Color % 1 == 0, '[Discord:Role] InvalidColor')
        Data.colors = {primary_color = Input.Color}
    end
    assert(next(Data), '[Discord:Role] EmptyOptions')
    return Data
end

local function Base(Key: string): string return '/guilds/' .. Id(Key) end
local function Path(Self: Member): string return Base(Self.GuildId) .. '/members/' .. Id(Self.Id) end
local function Open(Submit: Rest.Submit, Capture: CaptureChannels, Options: Cache.Options?, Report: (string) -> (), Policy: Capacity.Policy)
    local Guilds = Cache.Open(Policy.Setting('GuildCache', if Options then Options.Guilds or 0 else 0, 0, 1024))
    local Members = Cache.Open(Policy.Setting('MemberCache', if Options then Options.Members or 0 else 0, 0, 10000))
    local Api, GuildMethods, MemberMethods, RoleMethods = {}, {}, {}, {}
    local Events = Scheduled.Open(Submit)
    local StickerApi = Stickers.Open(Submit)
    Api.Scheduled = Events.Project
    function Api.FetchSticker(Key: string, Done: Stickers.Done) StickerApi.Fetch(nil, Key, Done) end
    function GuildMethods.FetchAuditLog(Self: Guild, Query: Audit.Options?, Done: Audit.Done)
        Audit.Fetch(Submit, Self.Id, Query, Done)
    end
    function GuildMethods.FetchScheduledEvents(Self: Guild, Done: ({Scheduled.Event}?, string?) -> ())
        Events.List(Self.Id, Done)
    end
    function GuildMethods.FetchScheduledEvent(Self: Guild, Key: string, Done: Scheduled.Done)
        Events.Fetch(Self.Id, Key, Done)
    end
    function GuildMethods.CreateScheduledEvent(Self: Guild, Input: Scheduled.Options, Done: Scheduled.Done?)
        Events.Create(Self.Id, Input, Done)
    end
    function GuildMethods.FetchStickers(Self: Guild, Done: ({Stickers.Sticker}?, string?) -> ())
        StickerApi.List(Self.Id, Done)
    end
    function GuildMethods.FetchSticker(Self: Guild, Key: string, Done: Stickers.Done)
        StickerApi.Fetch(Self.Id, Key, Done)
    end
    function GuildMethods.CreateSticker(Self: Guild, Input: Stickers.Options, Done: Stickers.Done?)
        StickerApi.Create(Self.Id, Input, Done)
    end
    local GuildMeta = table.freeze({__index = GuildMethods})
    local MemberMeta = table.freeze({__index = MemberMethods})
    local RoleMeta = table.freeze({__index = RoleMethods})
    local Revision = 0

    local function Role(Key: string, Data: any): Role
        local Value: any = setmetatable({Id = Id(Data.id), GuildId = Key, Name = Data.name,
            Mention = '<@&' .. Data.id .. '>', Color = if Data.colors then Data.colors.primary_color else Data.color or 0,
            Permissions = Data.permissions, Position = Data.position, Managed = Data.managed == true,
            Mentionable = Data.mentionable == true, Hoist = Data.hoist == true}, RoleMeta)
        return table.freeze(Value) :: Role
    end
    local function Roles(Key: string, Items: any): {Role}
        local Result: {Role} = {}
        for _, Item in Items do table.insert(Result, Role(Key, Item)) end
        return table.freeze(Result)
    end
    local function Member(Key: string, Data: any, Remember: boolean): Member
        local User = Resources.User(Data.user)
        local Nickname = Optional(Data.nick)
        local Value: any = setmetatable({Id = Id(User.Id), GuildId = Key, User = User,
            RoleIds = table.freeze(table.clone(Data.roles)), Nickname = Nickname, DisplayName = Nickname or User.DisplayName,
            JoinedAt = Optional(Data.joined_at), TimeoutUntil = Optional(Data.communication_disabled_until)}, MemberMeta)
        table.freeze(Value)
        if Remember then Members.Put(Key .. ':' .. User.Id, Value) end
        return Value :: Member
    end
    local function Guild(Key: string, Data: any?, Remember: boolean): Guild
        local Value: any = setmetatable({Id = Id(Key)}, GuildMeta)
        if Data then
            Value.Name = Optional(Data.name)
            Value.OwnerId = Optional(Data.owner_id)
            Value.MemberCount = Data.member_count or Data.approximate_member_count
            if Data.roles then Value.Roles = Roles(Key, Data.roles) end
        end
        table.freeze(Value)
        if Remember then Guilds.Put(Key, Value) end
        return Value :: Guild
    end
    local function Finish(Done: Callback?, Value: any, Failure: string?)
        if Done then Done(Value, Failure) elseif Failure and Failure ~= 'Closed' then Report(Failure) end
    end
    local function Invalidate(Key: string, UserId: string?, Done: Callback?): Callback
        return function(Value, Failure)
            if not Failure then
                Revision += 1
                if UserId then Members.Remove(Key .. ':' .. UserId) else Guilds.Remove(Key) end
            end
            Finish(Done, Value, Failure)
        end
    end

    function Api.Get(Key: string): Guild return Guilds.Get(Id(Key)) or Guild(Key, nil, false) end
    function Api.Cached(Key: string): Guild? return Guilds.Get(Id(Key)) end
    function Api.Fetch(Key: string, Done: (Guild?, string?) -> ())
        local Stamp = Revision
        Submit('Guild' .. Key, 'GET', Base(Key) .. '?with_counts=true', nil, function(Data, Failure)
            Done(if Failure then nil else Guild(Key, Data, Stamp == Revision), Failure)
        end)
    end
    function GuildMethods.GetMember(Self: Guild, UserId: string): Member?
        return Members.Get(Self.Id .. ':' .. Id(UserId))
    end
    function GuildMethods.FetchMember(Self: Guild, UserId: string, Done: (Member?, string?) -> ())
        local Key, Stamp = Self.Id, Revision
        Submit('Guild' .. Key, 'GET', Base(Key) .. '/members/' .. Id(UserId), nil, function(Data, Failure)
            Done(if Failure then nil else Member(Key, Data, Stamp == Revision), Failure)
        end)
    end
    function GuildMethods.FetchMembers(Self: Guild, Options: {Limit: number?, After: string?}?, Done: ({Member}?, string?) -> ())
        local Key, Stamp = Self.Id, Revision
        local Limit = if Options then Options.Limit or 100 else 100
        assert(Limit % 1 == 0 and Limit >= 1 and Limit <= 1000, '[Discord:Guild] InvalidLimit')
        local Query = '?limit=' .. tostring(Limit)
        if Options and Options.After then Query ..= '&after=' .. Id(Options.After) end
        Submit('Guild' .. Key, 'GET', Base(Key) .. '/members' .. Query, nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Result: {Member} = {}
            for _, Item in Data do table.insert(Result, Member(Key, Item, Stamp == Revision)) end
            Done(Result, nil)
        end)
    end
    function GuildMethods.GetRole(Self: Guild, Key: string): Role?
        if Self.Roles then
            for _, Item in Self.Roles do if Item.Id == Key then return Item end end
        end
        return nil
    end
    function GuildMethods.FetchRoles(Self: Guild, Done: ({Role}?, string?) -> ())
        Submit('Guild' .. Self.Id, 'GET', Base(Self.Id) .. '/roles', nil, function(Data, Failure)
            Done(if Failure then nil else Roles(Self.Id, Data), Failure)
        end)
    end
    type OnRole = (Role?, string?) -> ()
    local function WriteRole(Key: string, Target: string?, Input: RoleOptions, Done: OnRole?)
        local Url = Base(Key) .. '/roles' .. (if Target then '/' .. Id(Target) else '')
        Submit('Guild' .. Key, if Target then 'PATCH' else 'POST', Url, RoleBody(Input), Invalidate(Key, nil,
            if Done then function(Data, Failure)
                Done(if Failure then nil else Role(Key, Data), Failure)
            end else nil), false, nil, Input.Reason)
    end
    function GuildMethods.CreateRole(Self: Guild, Input: RoleOptions, Done: OnRole?)
        WriteRole(Self.Id, nil, Input, Done)
    end
    function RoleMethods.Edit(Self: Role, Input: RoleOptions, Done: OnRole?)
        WriteRole(Self.GuildId, Self.Id, Input, Done)
    end
    function RoleMethods.Delete(Self: Role, Reason: string?, Done: Callback?)
        Submit('Guild' .. Self.GuildId, 'DELETE', Base(Self.GuildId) .. '/roles/' .. Id(Self.Id), nil,
            Invalidate(Self.GuildId, nil, Done), false, nil, Reason)
    end
    function GuildMethods.FetchChannels(Self: Guild, Done: ({Channel}?, string?) -> ())
        local Channel = Capture()
        Submit('Guild' .. Self.Id, 'GET', Base(Self.Id) .. '/channels', nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Result: {Channel} = {}
            for _, Item in Data do table.insert(Result, Channel(Item, Self.Id)) end
            Done(Result, nil)
        end)
    end
    function GuildMethods.CreateChannel(Self: Guild, Input: Channels.Options, Done: OnChannel?)
        local Channel = Capture()
        Submit('Guild' .. Self.Id, 'POST', Base(Self.Id) .. '/channels', Channels.Create(Input),
            function(Data, Failure)
                Finish(Done, if Failure then nil else Channel(Data, Self.Id), Failure)
            end, false, nil, Input.Reason)
    end
    function MemberMethods.HasRole(Self: Member, Key: string): boolean
        return Key == Self.GuildId or table.find(Self.RoleIds, Id(Key)) ~= nil
    end
    function MemberMethods.IsTimedOut(Self: Member): boolean
        -- Discord sends UTC ISO timestamps. Compare at second precision.
        return Self.TimeoutUntil ~= nil and string.sub(Self.TimeoutUntil, 1, 19) > os.date('!%Y-%m-%dT%H:%M:%S')
    end
    local function ChangeRole(Self: Member, Method: string, Key: string, Reason: string?, Done: Callback?)
        Submit('Guild' .. Self.GuildId, Method, Path(Self) .. '/roles/' .. Id(Key), nil,
            Invalidate(Self.GuildId, Self.Id, Done), false, nil, Reason)
    end
    function MemberMethods.AddRole(Self: Member, Key: string, Reason: string?, Done: Callback?)
        ChangeRole(Self, 'PUT', Key, Reason, Done)
    end
    function MemberMethods.RemoveRole(Self: Member, Key: string, Reason: string?, Done: Callback?)
        ChangeRole(Self, 'DELETE', Key, Reason, Done)
    end
    local function Edit(Self: Member, Data: any, Reason: string?, Done: Callback?)
        Submit('Guild' .. Self.GuildId, 'PATCH', Path(Self), Data, Invalidate(Self.GuildId, Self.Id, Done), false, nil, Reason)
    end
    function MemberMethods.SetNickname(Self: Member, Nickname: string?, Reason: string?, Done: Callback?)
        Edit(Self, {nick = if Nickname then Payloads.Text(Nickname, 32) else Json.Null}, Reason, Done)
    end
    function MemberMethods.Timeout(Self: Member, Seconds: number, Reason: string?, Done: Callback?)
        assert(Seconds >= 1 and Seconds <= 2419200 and Seconds % 1 == 0, '[Discord:Member] InvalidTimeout')
        Edit(Self, {communication_disabled_until = os.date('!%Y-%m-%dT%H:%M:%SZ', os.time() + Seconds)}, Reason, Done)
    end
    function MemberMethods.ClearTimeout(Self: Member, Reason: string?, Done: Callback?)
        Edit(Self, {communication_disabled_until = Json.Null}, Reason, Done)
    end
    function MemberMethods.Kick(Self: Member, Reason: string?, Done: Callback?)
        Submit('Guild' .. Self.GuildId, 'DELETE', Path(Self), nil, Invalidate(Self.GuildId, Self.Id, Done), false, nil, Reason)
    end
    local function Ban(Key: string, UserId: string, Options: BanOptions?, Done: Callback?)
        local Seconds = if Options then Options.DeleteMessageSeconds or 0 else 0
        assert(Seconds >= 0 and Seconds <= 604800 and Seconds % 1 == 0, '[Discord:Guild] InvalidDeletionWindow')
        Submit('Guild' .. Key, 'PUT', Base(Key) .. '/bans/' .. Id(UserId), {delete_message_seconds = Seconds},
            Invalidate(Key, UserId, Done), false, nil, if Options then Options.Reason else nil)
    end
    function MemberMethods.Ban(Self: Member, Options: BanOptions?, Done: Callback?)
        Ban(Self.GuildId, Self.Id, Options, Done)
    end
    function GuildMethods.Ban(Self: Guild, UserId: string, Options: BanOptions?, Done: Callback?)
        Ban(Self.Id, UserId, Options, Done)
    end
    function GuildMethods.Unban(Self: Guild, UserId: string, Reason: string?, Done: Callback?)
        Submit('Guild' .. Self.Id, 'DELETE', Base(Self.Id) .. '/bans/' .. Id(UserId), nil, Done, false, nil, Reason)
    end
    function GuildMethods.PermissionsFor(Self: Guild, Target: Member, InChannel: Channel?): string
        assert(Target.GuildId == Self.Id and (not InChannel or InChannel.GuildId == Self.Id), '[Discord:Guild] WrongGuild')
        assert(Self.Roles and Self.OwnerId and (not InChannel or InChannel.Overwrites), '[Discord:Guild] IncompletePermissions')
        local Entries: {{Id: string, Permissions: string}} = {}
        for _, Item in Self.Roles do table.insert(Entries, {Id = Item.Id, Permissions = Item.Permissions}) end
        return Permissions.Resolve({GuildId = Self.Id, OwnerId = Self.OwnerId, UserId = Target.Id,
            Roles = Entries, RoleIds = Target.RoleIds, TimedOut = Target:IsTimedOut(),
            Overwrites = if InChannel then InChannel.Overwrites else nil})
    end
    function GuildMethods.Can(Self: Guild, Target: Member, Permission: string, InChannel: Channel?,
            Options: {Parent: Channel?, Connected: boolean?}?): boolean
        local Scope = InChannel
        if InChannel then
            assert(InChannel.Type and InChannel.GuildId == Self.Id, '[Discord:Guild] IncompletePermissions')
            if Permissions.IsThread(InChannel.Type) then
                local Parent = if Options then Options.Parent else nil
                assert(Parent and InChannel.ParentId == Parent.Id, '[Discord:Guild] ThreadParentRequired')
                Scope = Parent
            end
        end
        local Value = Self:PermissionsFor(Target, Scope)
        return Permissions.Can(Value, Permission, if InChannel then InChannel.Type else nil, Options ~= nil and Options.Connected == true)
    end
    function Api.Clear()
        Revision += 1
        Members.Clear()
        Guilds.Clear()
    end
    function Api.ClearShard(Match: (string) -> boolean)
        Revision += 1
        Guilds.RemoveWhere(function(Key: string, _: any) return Match(Key) end)
        Members.RemoveWhere(function(Key: string, _: any) return Match(assert(string.match(Key, '^%d+'))) end)
    end
    function Api.GuildEvent(Data: any, Wanted: boolean): Guild?
        if not Wanted and not Guilds.Enabled and not Members.Enabled then return nil end
        Revision += 1
        local Key = Id(Data.id)
        if Data.members and Members.Enabled then
            Members.Clear(Key .. ':')
            for _, Item in Data.members do
                if Item.user and Item.roles then Member(Key, Item, true) end
            end
        end
        return if Wanted or Guilds.Enabled then Guild(Key, Data, true) else nil
    end
    function Api.GuildRemoved(Key: string)
        Revision += 1
        Guilds.Remove(Key)
        Members.Clear(Key .. ':')
    end
    function Api.RolesChanged(Key: string)
        Revision += 1
        Guilds.Remove(Key)
    end
    function Api.MemberEvent(Data: any, Wanted: boolean): Member?
        if not Wanted and not Members.Enabled then return nil end
        Revision += 1
        return Member(Id(Data.guild_id), Data, true)
    end
    function Api.MemberRemoved(Data: any)
        Revision += 1
        Members.Remove(Id(Data.guild_id) .. ':' .. Id(Data.user.id))
    end
    table.freeze(GuildMethods)
    table.freeze(RoleMethods)
    table.freeze(MemberMethods)
    return table.freeze(Api)
end

return table.freeze({Open = Open})
