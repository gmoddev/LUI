--!strict
local Json = require('@Json/Json')
local Rest = require('./Rest')
local Check = require('./Validation')
local Payloads = require('./Payloads')

export type Options = {Name: string, Tags: string, File: Payloads.File, Description: string?, Reason: string?}
export type Edit = {Name: string?, Tags: string?, Description: string?, Reason: string?}
export type Sticker = {
    Id: string, GuildId: string?, PackId: string?, Name: string, Tags: string, Description: string?,
    Available: boolean, Format: number,
    Edit: (Self: Sticker, Input: Edit, Done: ((Sticker?, string?) -> ())?) -> (),
    Delete: (Self: Sticker, Reason: string?, Done: Rest.Callback?) -> (),
}
export type Done = (Sticker?, string?) -> ()
local Id, Text = Check.Id, Check.Text
local Mime: {[string]: string} = {png = 'image/png', apng = 'image/apng', gif = 'image/gif', json = 'application/json'}
table.freeze(Mime)

local function Label(Value: string, Limit: number): string
    local Name = Text(Value, Limit)
    assert((utf8.len(Name) or 0) >= 2, '[Discord:Sticker] TooShort')
    return Name
end

local function Base(Guild: string): string return '/guilds/' .. Id(Guild) .. '/stickers' end
local function Optional(Value: any): string? return if type(Value) == 'string' then Value else nil end

local function Open(Submit: Rest.Submit)
    local Api, Methods = {}, {}
    local Meta = table.freeze({__index = Methods})
    local function Project(Data: any, Guild: string?): Sticker
        local Value: any = setmetatable({Id = Id(Data.id), Name = Data.name, Description = Optional(Data.description),
            GuildId = Guild or Optional(Data.guild_id), PackId = Optional(Data.pack_id), Format = Data.format_type,
            Tags = Data.tags, Available = Data.available ~= false}, Meta)
        return table.freeze(Value) :: Sticker
    end
    local function Result(Guild: string?, Done: Done?): Rest.Callback?
        if not Done then return nil end
        return function(Data, Failure) Done(if Failure then nil else Project(Data, Guild), Failure) end
    end
    function Api.Fetch(Guild: string?, Key: string, Done: Done)
        local Collection = if Guild then Base(Guild) else '/stickers'
        Submit(if Guild then 'Guild' .. Guild else 'Stickers', 'GET', Collection .. '/' .. Id(Key), nil, Result(Guild, Done))
    end
    function Api.List(Guild: string, Done: ({Sticker}?, string?) -> ())
        Submit('Guild' .. Guild, 'GET', Base(Guild), nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Items: {Sticker} = {}
            for _, Item in Data do table.insert(Items, Project(Item, Guild)) end
            Done(Items, nil)
        end)
    end
    function Api.Create(Guild: string, Input: Options, Done: Done?)
        local File = Input.File
        local Suffix = assert(string.match(string.lower(File.Name), '%.(%a+)$'), '[Discord:Sticker] MissingFormat')
        local ContentType = assert(Mime[Suffix], '[Discord:Sticker] UnknownFormat')
        local Size = if type(File.Data) == 'buffer' then buffer.len(File.Data) else #File.Data
        Check.Integer(Size, 1, 524288)
        local Description = Input.Description or ''
        if Description ~= '' then Label(Description, 100) end
        local Fields = {name = Label(Input.Name, 30), description = Description, tags = Text(Input.Tags, 200)}
        Submit('Guild' .. Guild, 'POST', Base(Guild), nil, Result(Guild, Done), false, nil, Input.Reason,
            {File = File, Fields = Fields, ContentType = ContentType})
    end
    function Methods.Edit(Self: Sticker, Input: Edit, Done: Done?)
        local Guild = assert(Self.GuildId, '[Discord:Sticker] GuildRequired')
        local Changes: any = {}
        if Input.Name then Changes.name = Label(Input.Name, 30) end
        if Input.Tags then Changes.tags = Text(Input.Tags, 200) end
        if Input.Description then
            Changes.description = if Input.Description == '' then Json.Null else Label(Input.Description, 100)
        end
        assert(next(Changes), '[Discord:Sticker] EmptyEdit')
        Submit('Guild' .. Guild, 'PATCH', Base(Guild) .. '/' .. Self.Id, Changes, Result(Guild, Done), false, nil, Input.Reason)
    end
    function Methods.Delete(Self: Sticker, Reason: string?, Done: Rest.Callback?)
        local Guild = assert(Self.GuildId, '[Discord:Sticker] GuildRequired')
        Submit('Guild' .. Guild, 'DELETE', Base(Guild) .. '/' .. Self.Id, nil, Done, false, nil, Reason)
    end
    table.freeze(Methods)
    return table.freeze(Api)
end

return table.freeze({Open = Open})
