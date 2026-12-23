--!strict
local Json = require('@Json/Json')
local Resources = require('./Resources')
local Rest = require('./Rest')
local Check = require('./Validation')

export type Kind = 'Stage' | 'Voice' | 'External'
export type Status = 'Scheduled' | 'Active' | 'Completed' | 'Canceled'
export type Options = {
    Name: string, Type: Kind, StartAt: string, EndAt: string?, ChannelId: string?,
    Location: string?, Description: string?, Reason: string?,
}
export type Changes = {
    Name: string?, StartAt: string?, EndAt: string?, Description: string?, ChannelId: string?,
    Location: string?, Reason: string?,
}
export type Page = {Limit: number?, Before: string?, After: string?}
export type Subscription = {GuildId: string, EventId: string, UserId: string}
export type Event = {
    Id: string, GuildId: string, ChannelId: string?, CreatorId: string?, Type: Kind, Status: Status,
    Name: string, Location: string?, Description: string?, StartAt: string, EndAt: string?, UserCount: number?,
    Edit: (Self: Event, Input: Changes, Done: ((Event?, string?) -> ())?) -> (),
    Start: (Self: Event, Reason: string?, Done: ((Event?, string?) -> ())?) -> (),
    End: (Self: Event, Reason: string?, Done: ((Event?, string?) -> ())?) -> (),
    Cancel: (Self: Event, Reason: string?, Done: ((Event?, string?) -> ())?) -> (),
    Delete: (Self: Event, Reason: string?, Done: Rest.Callback?) -> (),
    FetchUsers: (Self: Event, Options: Page?, Done: ({Resources.User}?, string?) -> ()) -> (),
}
export type Done = (Event?, string?) -> ()
local Kinds: {Kind} = {'Stage', 'Voice', 'External'}
local States: {Status} = {'Scheduled', 'Active', 'Completed', 'Canceled'}
local Id, Text, Optional = Check.Id, Check.Text, Resources.Optional

local function Time(Value: string): string
    Text(Value, 64)
    assert(string.match(Value, '^%d%d%d%d%-%d%d%-%d%dT%d%d:%d%d') and
        (string.sub(Value, -1) == 'Z' or string.match(Value, '[%+%-]%d%d:%d%d$')), '[Discord:Event] ExpectedTimestamp')
    return Value
end

local function Path(Guild: string, Key: string?): string
    local Base = '/guilds/' .. Id(Guild) .. '/scheduled-events'
    return if Key then Base .. '/' .. Id(Key) else Base
end

local function Open(Submit: Rest.Submit)
    local Api, Methods = {}, {}
    local Meta = table.freeze({__index = Methods})
    function Api.Project(Data: any): Event
        local Type = assert(Kinds[Data.entity_type], '[Discord:Event] InvalidType')
        local Status = assert(States[Data.status], '[Discord:Event] InvalidStatus')
        local Value: any = setmetatable({
            Id = Id(Data.id), GuildId = Id(Data.guild_id), Name = Data.name, Type = Type, Status = Status,
            ChannelId = Optional(Data.channel_id), CreatorId = Optional(Data.creator_id),
            Description = Optional(Data.description), StartAt = Data.scheduled_start_time,
            EndAt = Optional(Data.scheduled_end_time), UserCount = Data.user_count,
            Location = if Data.entity_metadata then Optional(Data.entity_metadata.location) else nil,
        }, Meta)
        return table.freeze(Value) :: Event
    end
    local function Result(Done: Done?): Rest.Callback?
        if not Done then return nil end
        return function(Data, Failure)
            Done(if Failure then nil else Api.Project(Data), Failure)
        end
    end
    function Api.List(Guild: string, Done: ({Event}?, string?) -> ())
        Submit('Guild' .. Guild, 'GET', Path(Guild, nil) .. '?with_user_count=true', nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Items: {Event} = {}
            for _, Item in Data do table.insert(Items, Api.Project(Item)) end
            Done(Items, nil)
        end)
    end
    function Api.Fetch(Guild: string, Key: string, Done: Done)
        Submit('Guild' .. Guild, 'GET', Path(Guild, Key) .. '?with_user_count=true', nil, Result(Done))
    end
    function Api.Create(Guild: string, Input: Options, Done: Done?)
        local Type = assert(table.find(Kinds, Input.Type), '[Discord:Event] InvalidType')
        local Body: any = {name = Text(Input.Name, 100), scheduled_start_time = Time(Input.StartAt),
            privacy_level = 2, entity_type = Type, scheduled_end_time = if Input.EndAt then Time(Input.EndAt) else nil,
            description = if Input.Description then Text(Input.Description, 1000) else nil}
        if Type == 3 then
            assert(Input.Location and Input.EndAt and not Input.ChannelId, '[Discord:Event] ExpectedLocationAndEnd')
            Body.entity_metadata = {location = Text(Input.Location, 100)}
        else
            assert(Input.ChannelId and not Input.Location, '[Discord:Event] ExpectedChannel')
            Body.channel_id = Id(Input.ChannelId)
        end
        Submit('Guild' .. Guild, 'POST', Path(Guild, nil), Body, Result(Done), false, nil, Input.Reason)
    end
    local function Edit(Self: Event, Changes: any, Reason: string?, Done: Done?)
        Submit('Guild' .. Self.GuildId, 'PATCH', Path(Self.GuildId, Self.Id), Changes, Result(Done), false, nil, Reason)
    end
    function Methods.Edit(Self: Event, Input: Changes, Done: Done?)
        local Body: any = {}
        if Input.Name then Body.name = Text(Input.Name, 100) end
        if Input.StartAt then Body.scheduled_start_time = Time(Input.StartAt) end
        if Input.EndAt then Body.scheduled_end_time = Time(Input.EndAt) end
        if Input.Description then
            Body.description = if Input.Description == '' then Json.Null else Text(Input.Description, 1000)
        end
        if Input.ChannelId then
            assert(Self.Type ~= 'External', '[Discord:Event] UnexpectedChannel')
            Body.channel_id = Id(Input.ChannelId)
        end
        if Input.Location then
            assert(Self.Type == 'External', '[Discord:Event] UnexpectedLocation')
            Body.entity_metadata = {location = Text(Input.Location, 100)}
        end
        assert(next(Body), '[Discord:Event] EmptyEdit')
        Edit(Self, Body, Input.Reason, Done)
    end
    function Methods.Start(Self: Event, Reason: string?, Done: Done?) Edit(Self, {status = 2}, Reason, Done) end
    function Methods.End(Self: Event, Reason: string?, Done: Done?) Edit(Self, {status = 3}, Reason, Done) end
    function Methods.Cancel(Self: Event, Reason: string?, Done: Done?) Edit(Self, {status = 4}, Reason, Done) end
    function Methods.Delete(Self: Event, Reason: string?, Done: Rest.Callback?)
        Submit('Guild' .. Self.GuildId, 'DELETE', Path(Self.GuildId, Self.Id), nil, Done, false, nil, Reason)
    end
    function Methods.FetchUsers(Self: Event, Options: Page?, Done: ({Resources.User}?, string?) -> ())
        local Input: Page = Options or {}
        assert(not (Input.Before and Input.After), '[Discord:Event] ConflictingCursors')
        local Query = '?limit=' .. tostring(Check.Integer(Input.Limit or 100, 1, 100))
        if Input.Before then Query ..= '&before=' .. Id(Input.Before) end
        if Input.After then Query ..= '&after=' .. Id(Input.After) end
        Submit('Guild' .. Self.GuildId, 'GET', Path(Self.GuildId, Self.Id) .. '/users' .. Query, nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Users: {Resources.User} = {}
            for _, Item in Data do table.insert(Users, Resources.User(Item.user)) end
            Done(Users, nil)
        end)
    end
    table.freeze(Methods)
    return table.freeze(Api)
end

return table.freeze({Open = Open})
