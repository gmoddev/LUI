--!strict
local Json = require('@Json/Json')
local Check = require('./Validation')

export type Style = 'Primary' | 'Secondary' | 'Success' | 'Danger'
export type Button = {Label: string, CustomId: string?, Style: Style?, Url: string?, Disabled: boolean?}
export type Choice = {Label: string, Value: string, Description: string?, Default: boolean?}
export type Select = {
    Type: ('String' | 'User' | 'Role' | 'Mentionable' | 'Channel')?, CustomId: string, Options: {Choice}?,
    Placeholder: string?, Min: number?, Max: number?, Disabled: boolean?, ChannelTypes: {number}?,
}
export type Row = {Buttons: {Button}?, Select: Select?}
export type Media = {Url: string, Description: string?, Spoiler: boolean?}
export type Component = {Type: 'TextDisplay', Content: string}
    | {Type: 'Separator', Divider: boolean?, Spacing: number?}
    | {Type: 'ActionRow', Buttons: {Button}?, Select: Select?}
    | {Type: 'Section', Text: {string}, Button: Button?, Thumbnail: Media?}
    | {Type: 'MediaGallery', Items: {Media}}
    | {Type: 'File', Name: string, Spoiler: boolean?}
    | {Type: 'Container', Components: {Component}, AccentColor: number?, Spoiler: boolean?}

local Text, Array, Integer = Check.Text, Check.Array, Check.Integer
local Styles: {[string]: number} = {Primary = 1, Secondary = 2, Success = 3, Danger = 4}
local Selects: {[string]: number} = {String = 3, User = 5, Role = 6, Mentionable = 7, Channel = 8}
table.freeze(Styles)
table.freeze(Selects)
local Components = {}

function Components.Button(CustomId: string, Label: string, StyleName: Style?): Button
    return {CustomId = CustomId, Label = Label, Style = StyleName}
end

function Components.Link(Label: string, Url: string): Button
    return {Label = Label, Url = Url}
end

local function Encoder()
    local Count = 0
    local Seen: {[string]: boolean} = {}
    local function Add(Amount: number)
        Count += Amount
        assert(Count <= 40, '[Discord:Payload] TooManyComponents')
    end
    local function CheckId(Key: string): string
        Text(Key, 100)
        assert(not Seen[Key], '[Discord:Payload] DuplicateComponent')
        Seen[Key] = true
        return Key
    end
    local function Button(Input: Button): any
        Add(1)
        local Item: any = {type = 2, label = Text(Input.Label, 80), disabled = Input.Disabled}
        if Input.Url then
            assert(not Input.CustomId and not Input.Style, '[Discord:Payload] InvalidLink')
            Item.style, Item.url = 5, Text(Input.Url, 512)
        else
            Item.style = assert(Styles[Input.Style or 'Primary'], '[Discord:Payload] InvalidStyle')
            Item.custom_id = CheckId(assert(Input.CustomId, '[Discord:Payload] MissingId'))
        end
        return Item
    end
    local function Menu(Input: Select): any
        Add(1)
        local Kind = assert(Selects[Input.Type or 'String'], '[Discord:Payload] InvalidSelect')
        local Item: any = {type = Kind, custom_id = CheckId(Input.CustomId), disabled = Input.Disabled,
            placeholder = if Input.Placeholder then Text(Input.Placeholder, 150) else nil}
        local Limit = 25
        if Kind == 3 then
            local Values = assert(Input.Options, '[Discord:Payload] MissingOptions')
            Array(Values, 1, 25)
            Item.options = Json.Array()
            local Used: {[string]: boolean} = {}
            for _, Option in Values do
                assert(not Used[Option.Value], '[Discord:Payload] DuplicateOption')
                table.insert(Item.options, {label = Text(Option.Label, 100), value = Text(Option.Value, 100),
                    description = if Option.Description then Text(Option.Description, 100) else nil, default = Option.Default})
                Used[Option.Value] = true
            end
            Limit = #Values
        else
            assert(not Input.Options, '[Discord:Payload] UnexpectedOptions')
        end
        if Input.ChannelTypes then
            assert(Kind == 8, '[Discord:Payload] UnexpectedChannelTypes')
            Array(Input.ChannelTypes, 1, 25)
            Item.channel_types = Json.Array()
            for _, Value in Input.ChannelTypes do table.insert(Item.channel_types, Integer(Value, 0, 255)) end
        end
        local Max = Integer(Input.Max or 1, 1, Limit)
        Item.min_values, Item.max_values = Integer(Input.Min or 1, 0, Max), Max
        return Item
    end
    local function ActionRow(Buttons: {Button}?, Select: Select?): any
        Add(1)
        local Items = Json.Array()
        if Buttons then
            assert(not Select, '[Discord:Payload] MixedRow')
            Array(Buttons, 1, 5)
            for _, Value in Buttons do table.insert(Items, Button(Value)) end
        else
            table.insert(Items, Menu(assert(Select, '[Discord:Payload] EmptyRow')))
        end
        return {type = 1, components = Items}
    end
    local function Media(Input: Media): any
        return {media = {url = Text(Input.Url, 2048)}, spoiler = Input.Spoiler,
            description = if Input.Description then Text(Input.Description, 1024) else nil}
    end
    local function Display(Content: string): any
        Add(1)
        return {type = 10, content = Text(Content, 4000)}
    end
    local function Layout(Values: {Component}, Nested: boolean, Names: {[string]: boolean}, Editing: boolean): {any}
        Array(Values, 1, 40)
        local Result = Json.Array()
        for _, Item in Values do
            local Data: any
            if Item.Type == 'ActionRow' then
                Data = ActionRow(Item.Buttons, Item.Select)
            elseif Item.Type == 'TextDisplay' then
                Data = Display(Item.Content)
            elseif Item.Type == 'Separator' then
                Add(1)
                Data = {type = 14, divider = Item.Divider, spacing = Integer(Item.Spacing or 1, 1, 2)}
            elseif Item.Type == 'Section' then
                Add(1)
                Array(Item.Text, 1, 3)
                Data = {type = 9, components = Json.Array()}
                for _, Content in Item.Text do table.insert(Data.components, Display(Content)) end
                if Item.Thumbnail then
                    assert(not Item.Button, '[Discord:Payload] MultipleAccessories')
                    Add(1)
                    Data.accessory = Media(Item.Thumbnail)
                    Data.accessory.type = 11
                else
                    Data.accessory = Button(assert(Item.Button, '[Discord:Payload] MissingAccessory'))
                end
            elseif Item.Type == 'MediaGallery' then
                Add(1)
                Array(Item.Items, 1, 10)
                Data = {type = 12, items = Json.Array()}
                for _, Image in Item.Items do table.insert(Data.items, Media(Image)) end
            elseif Item.Type == 'File' then
                Add(1)
                local Name = Text(Item.Name, 255)
                assert(Editing or Names[Name], '[Discord:Payload] MissingAttachment')
                Data = {type = 13, file = {url = 'attachment://' .. Name}, spoiler = Item.Spoiler}
            elseif Item.Type == 'Container' then
                assert(not Nested, '[Discord:Payload] NestedContainer')
                Add(1)
                Data = {type = 17, components = Layout(Item.Components, true, Names, Editing), spoiler = Item.Spoiler,
                    accent_color = if Item.AccentColor then Integer(Item.AccentColor, 0, 0xffffff) else nil}
            else
                error('[Discord:Payload] InvalidComponent', 0)
            end
            table.insert(Result, Data)
        end
        return Result
    end
    return ActionRow, Layout
end

function Components.Rows(Values: {Row})
    Array(Values, 0, 5)
    local ActionRow = Encoder()
    local Result = Json.Array()
    for _, Row in Values do table.insert(Result, ActionRow(Row.Buttons, Row.Select)) end
    return Result
end

function Components.Layout(Values: {Component}, Names: {[string]: boolean}, Editing: boolean)
    local _, Encode = Encoder()
    return Encode(Values, false, Names, Editing)
end

return table.freeze(Components)
