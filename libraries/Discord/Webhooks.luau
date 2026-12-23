--!strict
local Check = require('./Validation')
local Payloads = require('./Payloads')
local Rest = require('./Rest')

type Callback = Rest.Callback
export type Options = {Name: string, Reason: string?}
export type Edit = {Name: string?, ChannelId: string?, Reason: string?}
export type Webhook = {
    Id: string, Name: string?, ChannelId: string?, GuildId: string?, Type: number?, CanSend: boolean,
    Edit: (Self: Webhook, Changes: Edit, Done: ((Webhook?, string?) -> ())?) -> (),
    Delete: (Self: Webhook, Reason: string?, Done: Callback?) -> (),
    Send: (Self: Webhook, Body: Payloads.Body, Done: Callback?) -> (),
    SendToThread: (Self: Webhook, ThreadId: string, Body: Payloads.Body, Done: Callback?) -> (),
    FetchMessage: (Self: Webhook, MessageId: string, Done: Callback) -> (),
    EditMessage: (Self: Webhook, MessageId: string, Body: Payloads.Body, Done: Callback?) -> (),
    DeleteMessage: (Self: Webhook, MessageId: string, Done: Callback?) -> (),
}
type OnHook = (Webhook?, string?) -> ()
type OnList = ({Webhook}?, string?) -> ()
local Id = Check.Id

local function Name(Value: string): string
    local Lower = string.lower(Check.Text(Value, 80))
    assert(not string.find(Lower, 'discord', 1, true) and not string.find(Lower, 'clyde', 1, true),
        '[Discord:Webhook] InvalidName')
    return Value
end

local function Optional(Value: any): string?
    return if type(Value) == 'string' then Value else nil
end

local function Open(Submit: Rest.Submit)
    local Api = {}
    -- Tokens stay inside closures. Never expose a token, URL or raw webhook
    -- response as a property, including in the result of Edit.
    local function Project(Data: any, Explicit: string?): Webhook
        local Key = Id(Data.id)
        local Secret = Explicit or Optional(Data.token)
        if Secret then
            assert(#Secret <= 512 and Secret ~= '.' and Secret ~= '..' and string.match(Secret, '^[%w%._%-]+$'),
                '[Discord:Webhook] InvalidToken')
        end
        local Lane, Base = 'Webhook' .. Key, '/webhooks/' .. Key
        local Management = if Explicit then Base .. '/' .. Explicit else Base
        local function Execute(): string return Base .. '/' .. assert(Secret, '[Discord:Webhook] TokenRequired') end
        local Value: any = {Id = Key, Name = Optional(Data.name), ChannelId = Optional(Data.channel_id),
            GuildId = Optional(Data.guild_id), Type = Data.type, CanSend = Secret ~= nil}
        function Value:Edit(Input: Edit, Done: OnHook?)
            assert(Input.Name or Input.ChannelId, '[Discord:Webhook] EmptyEdit')
            assert(not Explicit or not Input.ChannelId, '[Discord:Webhook] CannotMoveWithToken')
            local Changes = {name = if Input.Name then Name(Input.Name) else nil,
                channel_id = if Input.ChannelId then Id(Input.ChannelId) else nil}
            Submit(Lane, 'PATCH', Management, Changes, if Done then function(Result, Failure)
                Done(if Failure then nil else Project(Result, Explicit), Failure)
            end else nil, Explicit ~= nil, nil, Input.Reason)
        end
        function Value:Delete(Reason: string?, Done: Callback?)
            Submit(Lane, 'DELETE', Management, nil, Done, Explicit ~= nil, nil, Reason)
        end
        local function Send(Body: Payloads.Body, Thread: string?, Done: Callback?)
            local Path = Execute() .. '?wait=true&with_components=true'
            if Thread then Path ..= '&thread_id=' .. Id(Thread) end
            Submit(Lane, 'POST', Path, Payloads.Message(Body), Done, true, Payloads.Files(Body))
        end
        function Value:Send(Body: Payloads.Body, Done: Callback?) Send(Body, nil, Done) end
        function Value:SendToThread(Thread: string, Body: Payloads.Body, Done: Callback?) Send(Body, Thread, Done) end
        function Value:FetchMessage(MessageId: string, Done: Callback)
            Submit(Lane, 'GET', Execute() .. '/messages/' .. Id(MessageId), nil, Done, true)
        end
        function Value:EditMessage(MessageId: string, Body: Payloads.Body, Done: Callback?)
            Submit(Lane, 'PATCH', Execute() .. '/messages/' .. Id(MessageId) .. '?with_components=true',
                Payloads.Message(Body, true), Done, true)
        end
        function Value:DeleteMessage(MessageId: string, Done: Callback?)
            Submit(Lane, 'DELETE', Execute() .. '/messages/' .. Id(MessageId), nil, Done, true)
        end
        return table.freeze(Value) :: Webhook
    end
    local function One(Done: OnHook): Callback
        return function(Data, Failure)
            Done(if Failure then nil else Project(Data, nil), Failure)
        end
    end
    function Api.Get(Key: string, Secret: string): Webhook
        assert(type(Secret) == 'string', '[Discord:Webhook] TokenRequired')
        return Project({id = Key}, Secret)
    end
    function Api.Fetch(Key: string, Done: OnHook)
        Submit('Webhook' .. Key, 'GET', '/webhooks/' .. Id(Key), nil, One(Done))
    end
    function Api.Create(Channel: string, Input: Options, Done: OnHook)
        Submit(Channel, 'POST', '/channels/' .. Id(Channel) .. '/webhooks', {name = Name(Input.Name)},
            One(Done), false, nil, Input.Reason)
    end
    function Api.List(Key: string, Guild: boolean, Done: OnList)
        local Source = if Guild then '/guilds/' else '/channels/'
        Submit(if Guild then 'Guild' .. Key else Key, 'GET', Source .. Id(Key) .. '/webhooks', nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Items: {Webhook} = {}
            for _, Item in Data do table.insert(Items, Project(Item, nil)) end
            Done(Items, nil)
        end)
    end
    return table.freeze(Api)
end

return table.freeze({Open = Open})
