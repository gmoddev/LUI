--!strict
local Json = require('@Json/Json')
local Payloads = require('./Payloads')
local Permissions = require('./Permissions')
local Check = require('./Validation')

export type Options = {
    Name: string, Type: ('Text' | 'Voice' | 'Category' | 'Announcement' | 'Stage' | 'Forum' | 'Media')?,
    Topic: string?, ParentId: string?, Nsfw: boolean?, Slowmode: number?, Overwrites: {Permissions.Overwrite}?,
    Position: number?, Reason: string?,
}
export type Edit = {
    Name: string?, Topic: string?, ParentId: string?, RemoveParent: boolean?, Nsfw: boolean?,
    Slowmode: number?, Position: number?, Archived: boolean?, Locked: boolean?, Tags: {string}?, Reason: string?,
}
export type Thread = {
    Name: string, AutoArchiveMinutes: number?, Slowmode: number?, Private: boolean?, Invitable: boolean?, Reason: string?,
}
export type Post = {
    Name: string, AutoArchiveMinutes: number?, Slowmode: number?, Tags: {string}?, Message: Payloads.Body, Reason: string?,
}

local Channels = {}
local Types: {[string]: number} = {Text = 0, Voice = 2, Category = 4, Announcement = 5, Stage = 13, Forum = 15, Media = 16}
table.freeze(Types)

local Id = Check.Id

local function Rate(Seconds: number?): number?
    assert(not Seconds or (Seconds % 1 == 0 and Seconds >= 0 and Seconds <= 21600), '[Discord:Channel] InvalidSlowmode')
    return Seconds
end

local function Tags(Values: {string}?): {string}?
    if not Values then return nil end
    Payloads.Array(Values, 0, 5)
    local Result = Json.Array()
    for _, Value in Values do table.insert(Result, Id(Value)) end
    return Result
end

function Channels.Overwrite(Value: Permissions.Overwrite, IncludeId: boolean): any
    assert(Value.Type == 'Role' or Value.Type == 'Member', '[Discord:Channel] InvalidOverwrite')
    return {id = if IncludeId then Id(Value.Id) else nil, type = if Value.Type == 'Member' then 1 else 0,
        allow = Permissions.Validate(Value.Allow or '0'), deny = Permissions.Validate(Value.Deny or '0')}
end

function Channels.ReadOverwrites(Data: any): {Permissions.Overwrite}?
    if not Data then return nil end
    local Result: {Permissions.Overwrite} = {}
    for _, Item in Data do
        local Entry: Permissions.Overwrite = {Id = Id(Item.id), Type = if Item.type == 1 then 'Member' else 'Role',
            Allow = Item.allow, Deny = Item.deny}
        Result[#Result + 1] = table.freeze(Entry) :: Permissions.Overwrite
    end
    return table.freeze(Result)
end

local function Fields(Name: string?, Topic: string?, Parent: string?, Nsfw: boolean?, Slowmode: number?, Position: number?): any
    assert(not Position or (Position >= 0 and Position % 1 == 0), '[Discord:Channel] InvalidPosition')
    return {name = if Name then Payloads.Text(Name, 100) else nil, topic = if Topic then Payloads.Text(Topic, 1024, true) else nil,
        parent_id = if Parent then Id(Parent) else nil, nsfw = Nsfw, rate_limit_per_user = Rate(Slowmode), position = Position}
end

function Channels.Create(Input: Options): any
    local Data = Fields(Payloads.Text(Input.Name, 100), Input.Topic, Input.ParentId, Input.Nsfw, Input.Slowmode, Input.Position)
    Data.type = assert(Types[Input.Type or 'Text'], '[Discord:Channel] InvalidChannelType')
    if Input.Overwrites then
        Payloads.Array(Input.Overwrites, 0, 100)
        local Seen: {[string]: boolean} = {}
        Data.permission_overwrites = Json.Array()
        for _, Entry in Input.Overwrites do
            assert(not Seen[Entry.Id], '[Discord:Channel] DuplicateOverwrite')
            table.insert(Data.permission_overwrites, Channels.Overwrite(Entry, true))
            Seen[Entry.Id] = true
        end
    end
    return Data
end

function Channels.Edit(Input: Edit): any
    local Data = Fields(Input.Name, Input.Topic, Input.ParentId, Input.Nsfw, Input.Slowmode, Input.Position)
    if Input.RemoveParent then
        assert(not Input.ParentId, '[Discord:Channel] ConflictingParent')
        Data.parent_id = Json.Null
    end
    Data.archived, Data.locked, Data.applied_tags = Input.Archived, Input.Locked, Tags(Input.Tags)
    assert(next(Data), '[Discord:Channel] EmptyEdit')
    return Data
end

local function Thread(Name: string, Archive: number?, Slowmode: number?): any
    assert(not Archive or Archive == 60 or Archive == 1440 or Archive == 4320 or Archive == 10080,
        '[Discord:Channel] InvalidArchiveDuration')
    return {name = Payloads.Text(Name, 100), auto_archive_duration = Archive, rate_limit_per_user = Rate(Slowmode)}
end

function Channels.Thread(Input: Thread, FromMessage: boolean): any
    local Data = Thread(Input.Name, Input.AutoArchiveMinutes, Input.Slowmode)
    assert((not FromMessage or not Input.Private) and (Input.Invitable == nil or Input.Private),
        '[Discord:Channel] InvalidThreadType')
    if not FromMessage then Data.type = if Input.Private then 12 else 11 end
    Data.invitable = Input.Invitable
    return Data
end

function Channels.Post(Input: Post): any
    local Data = Thread(Input.Name, Input.AutoArchiveMinutes, Input.Slowmode)
    Data.message = Payloads.Message(Input.Message)
    Data.applied_tags = Tags(Input.Tags)
    return Data
end

return table.freeze(Channels)
