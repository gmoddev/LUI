--!strict
-- Build outbound objects without mutating caller-owned data. Empty lists on
-- edits deliberately clear existing embeds/components and must encode as [].
local Json = require('@Json/Json')
local Check = require('./Validation')
local Components = require('./Components')

export type Embed = {
    Title: string?, Description: string?, Url: string?, Color: number?, Timestamp: string?,
    Image: string?, Thumbnail: string?,
    Author: {Name: string, Url: string?, IconUrl: string?}?,
    Footer: {Text: string, IconUrl: string?}?,
    Fields: {{Name: string, Value: string, Inline: boolean?}}?,
}
export type Style = Components.Style
export type Button = Components.Button
export type Select = Components.Select
export type Row = Components.Row
export type Component = Components.Component
export type PollAnswer = string | {Text: string, Emoji: string?, EmojiId: string?}
export type Poll = {Question: string, Answers: {PollAnswer}, DurationHours: number?, AllowMultiple: boolean?}
export type File = {Name: string, Data: string | buffer, Description: string?}
export type Form = {Fields: {[string]: string}, File: File, ContentType: string}
export type MessageOptions = {
    StickerIds: {string}?,
    Components: {Component}?, Poll: Poll?,
    Content: string?, Embeds: {Embed}?, Rows: {Row}?, Buttons: {Button}?, Files: {File}?, Ephemeral: boolean?,
}
export type Body = string | MessageOptions
export type Field = {
    CustomId: string, Label: string, Paragraph: boolean?, Required: boolean?,
    Min: number?, Max: number?, Value: string?, Placeholder: string?,
}
export type Modal = {CustomId: string, Title: string, Fields: {Field}}

local Payloads = {Button = Components.Button, Link = Components.Link, Text = Check.Text, Array = Check.Array}
local Text, Integer = Check.Text, Check.Integer

local function Embeds(Values: {Embed})
    Payloads.Array(Values, 0, 10)
    local Result = Json.Array()
    local Total = 0
    local function Part(Value: string?, Limit: number): string?
        if not Value then return nil end
        Text(Value, Limit)
        local Count = utf8.len(Value)
        assert(Count)
        Total += Count
        assert(Total <= 6000, '[Discord:Payload] EmbedsTooLong')
        return Value
    end
    for _, Value in Values do
        local Item: any = {title = Part(Value.Title, 256), description = Part(Value.Description, 4096),
            color = if Value.Color then Integer(Value.Color, 0, 0xffffff) else nil,
            url = Value.Url, timestamp = Value.Timestamp}
        if Value.Image then Item.image = {url = Value.Image} end
        if Value.Thumbnail then Item.thumbnail = {url = Value.Thumbnail} end
        if Value.Author then
            Item.author = {name = Part(Value.Author.Name, 256), url = Value.Author.Url, icon_url = Value.Author.IconUrl}
        end
        if Value.Footer then Item.footer = {text = Part(Value.Footer.Text, 2048), icon_url = Value.Footer.IconUrl} end
        if Value.Fields then
            Payloads.Array(Value.Fields, 0, 25)
            Item.fields = Json.Array()
            for _, Field in Value.Fields do
                table.insert(Item.fields, {name = Part(Field.Name, 256), value = Part(Field.Value, 1024), inline = Field.Inline})
            end
        end
        table.insert(Result, Item)
    end
    return Result
end

local function Poll(Input: Poll): any
    Check.Array(Input.Answers, 2, 10)
    local Answers = Json.Array()
    for _, Item in Input.Answers do
        local Media: any = {}
        if type(Item) == 'string' then Media.text = Text(Item, 55)
        else
            Media.text = Text(Item.Text, 55)
            assert(not (Item.Emoji and Item.EmojiId), '[Discord:Poll] ConflictingEmoji')
            if Item.Emoji then Media.emoji = {name = Text(Item.Emoji, 64)} end
            if Item.EmojiId then Media.emoji = {id = Check.Id(Item.EmojiId)} end
        end
        table.insert(Answers, {poll_media = Media})
    end
    return {question = {text = Text(Input.Question, 300)}, answers = Answers, duration = Integer(Input.DurationHours or 24, 1, 768),
        allow_multiselect = Input.AllowMultiple, layout_type = 1}
end

local function FileName(Value: string): string
    local Name = Text(Value, 255)
    assert(not string.find(Name, '[%z\1-\31\127"/\\]') and Name ~= '.' and Name ~= '..', '[Discord:Payload] InvalidFileName')
    return Name
end

function Payloads.Message(Value: Body, Editing: boolean?, Interaction: boolean?, AllowStickers: boolean?): any
    local Data: any = {allowed_mentions = {parse = Json.Array(), replied_user = false}}
    if type(Value) == 'string' then
        Data.content = Text(Value, 2000)
        return Data
    end
    assert(type(Value) == 'table' and not (Value.Buttons and Value.Rows), '[Discord:Payload] InvalidMessage')
    if Value.Content then Data.content = Text(Value.Content, 2000, Editing) end
    if Value.Embeds then Data.embeds = Embeds(Value.Embeds) end
    if Value.Buttons then Data.components = Components.Rows({{Buttons = Value.Buttons}}) end
    if Value.Rows then Data.components = Components.Rows(Value.Rows) end
    if Value.StickerIds then
        assert(AllowStickers and not Value.Components, '[Discord:Payload] InvalidStickers')
        Check.Array(Value.StickerIds, 1, 3)
        Data.sticker_ids = Json.Array()
        for _, Key in Value.StickerIds do table.insert(Data.sticker_ids, Check.Id(Key)) end
    end
    if Value.Poll then
        assert(not Editing and not Value.Ephemeral, '[Discord:Poll] InvalidPoll')
        Data.poll = Poll(Value.Poll)
    end
    local Seen: {[string]: boolean}? = nil
    if Value.Files then
        assert(not Editing, '[Discord:Payload] FilesOnEdit')
        Payloads.Array(Value.Files, 1, 10)
        Data.attachments = Json.Array()
        Seen = {}
        for Index, Item in Value.Files do
            local Name = FileName(Item.Name)
            assert(not Seen[Name], '[Discord:Payload] InvalidFileName')
            Seen[Name] = true
            table.insert(Data.attachments, {id = Index - 1, filename = Name,
                description = if Item.Description then Text(Item.Description, 1024) else nil})
        end
    end
    if Value.Components then
        assert(not (Value.Content or Value.Embeds or Value.Rows or Value.Buttons or Value.Poll),
            '[Discord:Payload] MixedLayouts')
        Data.components = Components.Layout(Value.Components, Seen or {}, Editing == true)
        Data.flags = 32768
    end
    if Value.Ephemeral then
        assert(Interaction and not Editing, '[Discord:Payload] InvalidVisibility')
        Data.flags = bit32.bor(Data.flags or 0, 64)
    end
    assert(Data.content or Data.poll or Data.sticker_ids or Data.attachments or (Data.embeds and (Editing or #Data.embeds > 0))
        or (Data.components and (Editing or #Data.components > 0)), '[Discord:Payload] EmptyMessage')
    return Data
end

function Payloads.Files(Value: Body): {File}?
    return if type(Value) == 'table' then Value.Files else nil
end

local function FinishMultipart(Parts: {string}): (string, string)
    for Attempt = 1, 16 do
        local Boundary = 'LuiDiscordUpload' .. tostring(Attempt) .. 'Boundary'
        local Collision = false
        for _, Part in Parts do
            if string.find(Part, Boundary, 1, true) then Collision = true; break end
        end
        if Collision then continue end
        local Wire = {}
        for Index = 1, #Parts, 2 do
            table.insert(Wire, '--' .. Boundary .. '\r\n' .. Parts[Index])
            table.insert(Wire, Parts[Index + 1])
            table.insert(Wire, '\r\n')
        end
        table.insert(Wire, '--' .. Boundary .. '--\r\n')
        local Result = table.concat(Wire)
        assert(#Result <= 1048576, '[Discord:Payload] UploadTooLarge')
        return Result, 'multipart/form-data; boundary=' .. Boundary
    end
    error('[Discord:Payload] UploadBoundary', 0)
end

function Payloads.FormData(Form: Form): (string, string)
    local Parts: {string} = {}
    for Key, Value in Form.Fields do
        assert(string.match(Key, '^%a+$'), '[Discord:Payload] InvalidField')
        table.insert(Parts, 'Content-Disposition: form-data; name="' .. Key .. '"\r\n\r\n')
        table.insert(Parts, Value)
    end
    local File = Form.File
    local Header = 'Content-Disposition: form-data; name="file"; filename="%s"\r\nContent-Type: %s\r\n\r\n'
    table.insert(Parts, string.format(Header, FileName(File.Name), Form.ContentType))
    table.insert(Parts, if type(File.Data) == 'string' then File.Data else buffer.tostring(File.Data))
    return FinishMultipart(Parts)
end

-- Freeze buffer contents at admission, including when the request has to
-- wait for a channel limit. The headless HTTP transport permits 1 MiB total.
function Payloads.Multipart(Body: string, Files: {File}): (string, string)
    local Parts = {'Content-Disposition: form-data; name="payload_json"\r\nContent-Type: application/json\r\n\r\n', Body}
    local Size = #Parts[1] + #Body
    for Index, File in Files do
        local Header = string.format('Content-Disposition: form-data; name="files[%d]"; filename="%s"\r\nContent-Type: application/octet-stream\r\n\r\n',
            Index - 1, File.Name)
        local Data = File.Data
        Size += #Header + (if type(Data) == 'string' then #Data else buffer.len(Data))
        assert(Size <= 1048576, '[Discord:Payload] UploadTooLarge')
        table.insert(Parts, Header)
        table.insert(Parts, if type(Data) == 'string' then Data else buffer.tostring(Data))
    end
    return FinishMultipart(Parts)
end

function Payloads.Dialog(Value: Modal): any
    Payloads.Array(Value.Fields, 1, 5)
    local Items = Json.Array()
    local Seen: {[string]: boolean} = {}
    for _, Input in Value.Fields do
        local Key = Text(Input.CustomId, 100)
        assert(not Seen[Key], '[Discord:Payload] DuplicateComponent')
        Seen[Key] = true
        local Max = Integer(Input.Max or 4000, 1, 4000)
        local Component = {type = 4, custom_id = Key, style = if Input.Paragraph then 2 else 1,
            required = Input.Required, min_length = Integer(Input.Min or 0, 0, Max), max_length = Max,
            value = if Input.Value then Text(Input.Value, Max) else nil,
            placeholder = if Input.Placeholder then Text(Input.Placeholder, 100) else nil}
        table.insert(Items, {type = 18, label = Text(Input.Label, 45), component = Component})
    end
    return {custom_id = Text(Value.CustomId, 100), title = Text(Value.Title, 45), components = Items}
end

return table.freeze(Payloads)
