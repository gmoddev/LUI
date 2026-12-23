--!strict
local Commands = require('./Commands')
local Payloads = require('./Payloads')
local Resources = require('./Resources')
local Rest = require('./Rest')

type Body = Payloads.Body
type Callback = Rest.Callback
type User = Resources.User
export type Kind = 'Command' | 'UserCommand' | 'MessageCommand' | 'Autocomplete' | 'Button' | 'Select' | 'Modal'
export type Interaction = {
    Id: string, Kind: Kind, ChannelId: string?, GuildId: string?, MessageId: string?, UserId: string?, User: User?,
    Name: string, Options: {any}, Subcommand: string?, Group: string?, CustomId: string?, Values: {string},
    TargetId: string?, TargetUser: User?, TargetMessage: Resources.Message?,
    GetString: (Self: Interaction, Name: string) -> string?,
    GetInteger: (Self: Interaction, Name: string) -> number?,
    GetNumber: (Self: Interaction, Name: string) -> number?,
    GetBoolean: (Self: Interaction, Name: string) -> boolean?,
    GetId: (Self: Interaction, Name: string) -> string?,
    GetUser: (Self: Interaction, Name: string) -> User?,
    GetAttachment: (Self: Interaction, Name: string) -> Resources.Attachment?,
    GetField: (Self: Interaction, Name: string) -> string?,
    GetFocused: (Self: Interaction) -> (string?, any),
    Reply: (Self: Interaction, Content: Body, Ephemeral: boolean?, Done: Callback?) -> (),
    Defer: (Self: Interaction, Ephemeral: boolean?, Done: Callback?) -> (),
    Update: (Self: Interaction, Content: Body, Done: Callback?) -> (),
    DeferUpdate: (Self: Interaction, Done: Callback?) -> (),
    ShowModal: (Self: Interaction, Modal: Payloads.Modal, Done: Callback?) -> (),
    RespondChoices: (Self: Interaction, Choices: {Commands.Choice}, Done: Callback?) -> (),
    EditReply: (Self: Interaction, Content: Body, Done: Callback?) -> (),
    DeleteReply: (Self: Interaction, Done: Callback?) -> (),
    FollowUp: (Self: Interaction, Content: Body, Ephemeral: boolean?, Done: Callback?) -> (),
}

local Id, Optional = Resources.Id, Resources.Optional
local Interactions = {}

local function GetKind(Data: any): Kind?
    if Data.type == 2 then
        if Data.data.type == 2 then return 'UserCommand' end
        if Data.data.type == 3 then return 'MessageCommand' end
        if not Data.data.type or Data.data.type == 1 then return 'Command' end
        return nil
    end
    if Data.type == 3 then
        local Component = Data.data.component_type
        if Component == 2 then return 'Button' end
        if Component == 3 or (Component >= 5 and Component <= 8) then return 'Select' end
    elseif Data.type == 4 then return 'Autocomplete'
    elseif Data.type == 5 then return 'Modal' end
    return nil
end

local function ReadOptions(Result: any, Input: any)
    local Items = Input.options or {}
    Result.Options = Items
    if Items[1] and Items[1].type == 2 then
        Result.Group = Items[1].name
        Items = Items[1].options or {}
    end
    if Items[1] and Items[1].type == 1 then
        Result.Subcommand = Items[1].name
        Items = Items[1].options or {}
    end
    local Lookup: {[string]: any} = {}
    local Focused: any = nil
    for _, Item in Items do
        Lookup[Item.name] = Item
        if Item.focused then Focused = Item end
    end
    local Fields: {[string]: string} = {}
    for _, Row in Input.components or {} do
        -- Discord sends label-wrapped inputs and legacy action rows.
        local Children = if Row.component then {Row.component} else (Row.components or {})
        for _, Child in Children do
            if Child.type == 4 then Fields[Child.custom_id] = Child.value end
        end
    end
    local Users = if Input.resolved then Input.resolved.users else nil
    local function Value(Key: string, Expected: number): any
        local Item = Lookup[Key]
        return if Item and Item.type == Expected then Item.value else nil
    end
    function Result:GetString(Key: string): string? return Value(Key, 3) end
    function Result:GetInteger(Key: string): number? return Value(Key, 4) end
    function Result:GetNumber(Key: string): number? return Value(Key, 10) end
    function Result:GetBoolean(Key: string): boolean? return Value(Key, 5) end
    function Result:GetId(Key: string): string?
        local Item = Lookup[Key]
        if Item and ((Item.type >= 6 and Item.type <= 9) or Item.type == 11) then return Item.value end
        return nil
    end
    function Result:GetUser(Key: string): User?
        local UserId = Value(Key, 6) or Value(Key, 9)
        return if UserId and Users and Users[UserId] then Resources.User(Users[UserId]) else nil
    end
    function Result:GetAttachment(Key: string): Resources.Attachment?
        local FileId = Value(Key, 11)
        local Attachments = if Input.resolved then Input.resolved.attachments else nil
        return if FileId and Attachments and Attachments[FileId] then Resources.Attachment(Attachments[FileId]) else nil
    end
    function Result:GetField(Key: string): string? return Fields[Key] end
    function Result:GetFocused(): (string?, any)
        if Focused then return Focused.name, Focused.value end
        return nil, nil
    end
    return if Focused then Focused.type else nil
end

function Interactions.Create(Data: any, Submit: Rest.Submit, Report: (string) -> (),
        Message: (any) -> Resources.Message): Interaction?
    local Kind = GetKind(Data)
    if not Kind then return nil end
    local Key, Secret = Id(Data.id), Data.token
    if not string.match(Secret, '^[%w%._%-]+$') then Report('InvalidInteraction'); return nil end
    local Lane = 'Interaction' .. Key
    local Hook = '/webhooks/' .. Id(Data.application_id) .. '/' .. Secret
    local Initial = '/interactions/' .. Key .. '/' .. Secret .. '/callback'
    local Original = Hook .. '/messages/@original'
    local Replied, Acknowledged = false, false
    local User = if Data.member then Data.member.user else Data.user
    local Input = Data.data
    local Result: any = {
        Kind = Kind, Id = Key, ChannelId = Optional(Data.channel_id), GuildId = Optional(Data.guild_id),
        UserId = if User then User.id else nil, User = if User then Resources.User(User) else nil,
        MessageId = if Data.message then Data.message.id else nil,
        Name = Input.name or '', CustomId = Input.custom_id, Values = Input.values or {},
    }
    local Target, Resolved = Input.target_id, Input.resolved
    if Target then
        Result.TargetId = Target
        if Kind == 'UserCommand' and Resolved and Resolved.users and Resolved.users[Target] then
            Result.TargetUser = Resources.User(Resolved.users[Target])
        elseif Kind == 'MessageCommand' and Resolved and Resolved.messages and Resolved.messages[Target] then
            Result.TargetMessage = Message(Resolved.messages[Target])
        end
    end
    local FocusType = ReadOptions(Result, Input)
    local function Respond(Code: number, Response: any, Ephemeral: boolean?, Done: Callback?, Files: {Payloads.File}?)
        assert(not Replied, '[Discord:Interaction] AlreadyReplied')
        assert((Kind == 'Autocomplete') == (Code == 8), '[Discord:Interaction] WrongResponse')
        if Code == 6 or Code == 7 then
            assert(Kind == 'Button' or Kind == 'Select' or (Kind == 'Modal' and Result.MessageId),
                '[Discord:Interaction] NotComponent')
        end
        assert(Code ~= 9 or Kind ~= 'Modal', '[Discord:Interaction] InvalidModal')
        if Ephemeral then
            assert(not Response.poll, '[Discord:Poll] InvalidPoll')
            Response.flags = bit32.bor(Response.flags or 0, 64)
        end
        Submit(Lane, 'POST', Initial, {type = Code, data = Response}, function(Value, Failure)
            Acknowledged = Failure == nil and Code ~= 8 and Code ~= 9
            if Done then Done(Value, Failure) elseif Failure then Report(Failure) end
        end, true, Files)
        Replied = true
    end
    function Result:Reply(Content: Body, Ephemeral: boolean?, Done: Callback?)
        Respond(4, Payloads.Message(Content, false, true), Ephemeral, Done, Payloads.Files(Content))
    end
    function Result:Defer(Ephemeral: boolean?, Done: Callback?) Respond(5, {}, Ephemeral, Done) end
    function Result:DeferUpdate(Done: Callback?) Respond(6, nil, false, Done) end
    function Result:Update(Content: Body, Done: Callback?)
        Respond(7, Payloads.Message(Content, true), false, Done)
    end
    function Result:RespondChoices(Choices: {Commands.Choice}, Done: Callback?)
        Respond(8, {choices = Commands.Choices(Choices, FocusType)}, false, Done)
    end
    function Result:ShowModal(Modal: Payloads.Modal, Done: Callback?)
        Respond(9, Payloads.Dialog(Modal), false, Done)
    end
    function Result:EditReply(Content: Body, Done: Callback?)
        assert(Acknowledged, '[Discord:Interaction] NotAcknowledged')
        Submit(Lane, 'PATCH', Original, Payloads.Message(Content, true), Done, true)
    end
    function Result:DeleteReply(Done: Callback?)
        assert(Acknowledged, '[Discord:Interaction] NotAcknowledged')
        Submit(Lane, 'DELETE', Original, nil, Done, true)
    end
    function Result:FollowUp(Content: Body, Ephemeral: boolean?, Done: Callback?)
        assert(Acknowledged, '[Discord:Interaction] NotAcknowledged')
        local Response = Payloads.Message(Content, false, true)
        if Ephemeral then
            assert(not Response.poll, '[Discord:Poll] InvalidPoll')
            Response.flags = bit32.bor(Response.flags or 0, 64)
        end
        Submit(Lane, 'POST', Hook, Response, Done, true, Payloads.Files(Content))
    end
    return table.freeze(Result) :: Interaction
end

return table.freeze(Interactions)
