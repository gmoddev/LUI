--!strict
local Cache = require('./Cache')
local Capacity = require('./Capacity')
local Rest = require('./Rest')
local Payloads = require('./Payloads')
local Permissions = require('./Permissions')
local Channels = require('./Channels')
local Check = require('./Validation')
local Webhooks = require('./Webhooks')
type Body = Payloads.Body
type Callback = Rest.Callback

export type User = {Id: string, Username: string, DisplayName: string, IsBot: boolean, Mention: string}
export type Attachment = {
    Id: string, Name: string, Size: number, Url: string, ProxyUrl: string?, ContentType: string?,
    Description: string?, Width: number?, Height: number?, Ephemeral: boolean,
}
export type StickerItem = {Id: string, Name: string, Format: number}
export type PollVote = {UserId: string, ChannelId: string, MessageId: string, GuildId: string?, AnswerId: number}
export type History = {Limit: number?, Before: string?, After: string?, Around: string?}
export type Channel = {
    Id: string, Name: string?, GuildId: string?, Mention: string,
    Type: number?, Topic: string?, ParentId: string?, Overwrites: {Permissions.Overwrite}?,
    Archived: boolean?, Locked: boolean?,
    Send: (Self: Channel, Content: Body, Done: ((Message?, string?) -> ())?) -> (),
    FetchMessage: (Self: Channel, MessageId: string, Done: (Message?, string?) -> ()) -> (),
    FetchMessages: (Self: Channel, Options: History?, Done: ({Message}?, string?) -> ()) -> (),
    SendTyping: (Self: Channel, Done: Callback?) -> (),
    Edit: (Self: Channel, Options: Channels.Edit, Done: ((Channel?, string?) -> ())?) -> (),
    Delete: (Self: Channel, Reason: string?, Done: Callback?) -> (),
    SetOverwrite: (Self: Channel, Entry: Permissions.Overwrite, Reason: string?, Done: Callback?) -> (),
    DeleteOverwrite: (Self: Channel, TargetId: string, Reason: string?, Done: Callback?) -> (),
    StartThread: (Self: Channel, Options: Channels.Thread, Done: ((Channel?, string?) -> ())?) -> (),
    CreatePost: (Self: Channel, Options: Channels.Post, Done: ((Channel?, string?) -> ())?) -> (),
    JoinThread: (Self: Channel, Done: Callback?) -> (),
    LeaveThread: (Self: Channel, Done: Callback?) -> (),
    AddThreadMember: (Self: Channel, UserId: string, Done: Callback?) -> (),
    RemoveThreadMember: (Self: Channel, UserId: string, Done: Callback?) -> (),
    CreateWebhook: (Self: Channel, Options: Webhooks.Options, Done: (Webhooks.Webhook?, string?) -> ()) -> (),
    FetchWebhooks: (Self: Channel, Done: ({Webhooks.Webhook}?, string?) -> ()) -> (),
}
export type Message = {
    Id: string, ChannelId: string, GuildId: string?, AuthorId: string, AuthorUsername: string, AuthorIsBot: boolean, Content: string,
    Author: User, Channel: Channel, Raw: any, Attachments: {Attachment}, Stickers: {StickerItem},
    GetAttachment: (Self: Message, Index: number?) -> Attachment?,
    Reply: (Self: Message, Content: Body, Done: Callback?) -> (),
    Edit: (Self: Message, Content: Body, Done: Callback?) -> (),
    Delete: (Self: Message, Done: Callback?) -> (),
    React: (Self: Message, Emoji: string, Done: Callback?) -> (),
    Unreact: (Self: Message, Emoji: string, Done: Callback?) -> (),
    Pin: (Self: Message, Done: Callback?) -> (),
    Unpin: (Self: Message, Done: Callback?) -> (),
    StartThread: (Self: Message, Options: Channels.Thread, Done: ((Channel?, string?) -> ())?) -> (),
    EndPoll: (Self: Message, Done: ((Message?, string?) -> ())?) -> (),
    FetchPollVoters: (Self: Message, AnswerId: number, Options: {After: string?, Limit: number?}?,
        Done: ({User}?, string?) -> ()) -> (),
}
export type Change = {Id: string, ChannelId: string, GuildId: string?, Content: string?, Raw: any}
export type Reaction = {
    ChannelId: string, MessageId: string, GuildId: string?, UserId: string,
    EmojiId: string?, EmojiName: string?,
}
local Resources = {}

Resources.Id = Check.Id

local Id = Resources.Id

function Resources.Optional(Value: any): string?
    return if type(Value) == 'string' then Value else nil
end

local Optional = Resources.Optional

function Resources.User(Data: any): User
    return table.freeze({Id = Data.id, Username = Data.username, DisplayName = Optional(Data.global_name) or Data.username,
        IsBot = Data.bot == true, Mention = '<@' .. Data.id .. '>'}) :: any
end

function Resources.Attachment(Data: any): Attachment
    return table.freeze({Id = Data.id, Name = Data.filename, Size = Data.size, Url = Data.url,
        ProxyUrl = Optional(Data.proxy_url), ContentType = Optional(Data.content_type), Description = Optional(Data.description),
        Width = if type(Data.width) == 'number' then Data.width else nil,
        Height = if type(Data.height) == 'number' then Data.height else nil, Ephemeral = Data.ephemeral == true}) :: any
end

local function EmojiPath(Emoji: string): string
    Payloads.Text(Emoji, 128)
    assert(Emoji ~= '.' and Emoji ~= '..', '[Discord:Client] InvalidEmoji')
    return (string.gsub(Emoji, '[^%w_%-]', function(Byte)
        return string.format('%%%02X', string.byte(Byte))
    end))
end

local function Messages(Channel: string): string
    return '/channels/' .. Id(Channel) .. '/messages'
end

function Resources.Open(Submit: Rest.Submit, Options: Cache.Options?, Policy: Capacity.Policy, Report: (string) -> ())
    local Saved = Cache.Open(Policy.Setting('ChannelCache', if Options then Options.Channels or 0 else 0, 0, 1024))
    local Revision = 0
    local Hooks = Webhooks.Open(Submit)
    local Api = {Webhooks = Hooks}
    local Methods = {}
    local ChannelMethods = {}
    local ChannelMeta = table.freeze({__index = ChannelMethods})

    local function Channel(Key: string, Name: string?, GuildId: string?, Data: any?): Channel
        local Value: any = setmetatable({Id = Key, Name = Name, GuildId = GuildId, Mention = '<#' .. Key .. '>'}, ChannelMeta)
        if Data then
            Value.Type = Data.type
            Value.Topic, Value.ParentId = Optional(Data.topic), Optional(Data.parent_id)
            Value.Overwrites = Channels.ReadOverwrites(Data.permission_overwrites)
            if Data.thread_metadata then
                Value.Archived, Value.Locked = Data.thread_metadata.archived, Data.thread_metadata.locked
            end
        end
        return table.freeze(Value) :: Channel
    end

    function Api.CachedChannel(Key: string): Channel?
        return Saved.Get(Id(Key))
    end
    function Api.GetChannel(Key: string, GuildId: string?): Channel
        local Valid = Id(Key)
        if Saved.Enabled then
            local Existing = Saved.Get(Valid)
            if Existing then return Existing end
        end
        return Channel(Valid, nil, GuildId)
    end
    local function ReadChannel(Data: any, GuildId: string?, Remember: boolean): Channel
        local Item = Channel(Id(Data.id), Optional(Data.name), Optional(Data.guild_id) or GuildId, Data)
        if Remember then Saved.Put(Item.Id, Item) end
        return Item
    end
    -- A Gateway update wins a race against any older in-flight fetch.
    function Api.CaptureChannels(): (any, string?) -> Channel
        local Stamp = Revision
        return function(Data: any, GuildId: string?): Channel
            return ReadChannel(Data, GuildId, Stamp == Revision)
        end
    end
    function Api.ClearChannels(Match: ((string?) -> boolean)?)
        if not Saved.Enabled then return end
        Revision += 1
        if Match then
            Saved.RemoveWhere(function(_: string, Value: Channel) return Match(Value.GuildId) end)
        else Saved.Clear() end
    end
    function Api.GuildChannels(Data: any)
        if not Saved.Enabled or not Data.channels then return end
        Api.ClearChannels(function(Id) return Id == Data.id end)
        for _, Value in Data.channels do ReadChannel(Value, Data.id, true) end
        for _, Value in Data.threads or {} do ReadChannel(Value, Data.id, true) end
    end
    function Api.ThreadSync(Data: any)
        if not Saved.Enabled then return end
        Revision += 1
        local Parents: {[string]: boolean} = {}
        for _, Key in Data.channel_ids or {} do Parents[Key] = true end
        Saved.RemoveWhere(function(_: string, Item: Channel)
            return Item.GuildId == Data.guild_id and Permissions.IsThread(Item.Type)
                and (Data.channel_ids == nil or (Item.ParentId ~= nil and Parents[Item.ParentId] == true))
        end)
        for _, Value in Data.threads do ReadChannel(Value, Data.guild_id, true) end
    end
    function Api.ChannelEvent(Data: any, Removed: boolean, Wanted: boolean): Channel?
        if not Wanted and not Saved.Enabled then return nil end
        Revision += 1
        if Removed then
            local Old = Saved.Get(Data.id)
            Saved.Remove(Data.id)
            if Old then return Old end
        end
        return ReadChannel(Data, nil, not Removed)
    end

    function Methods.GetAttachment(Self: Message, Index: number?): Attachment?
        local Files = Self.Raw.attachments
        local File = if Files then Files[Index or 1] else nil
        return if File then Resources.Attachment(File) else nil
    end

    -- Project richer resources only when read. No per-message closures or
    -- unbounded identity map. The captured API table belongs to one client.
    local MessageMeta = table.freeze({__index = function(Self: Message, Key: string): any
        if Key == 'Channel' then return Api.GetChannel(Self.ChannelId, Self.GuildId) end
        if Key == 'Author' then return Resources.User(Self.Raw.author) end
        if Key == 'Stickers' then
            local Result: {StickerItem} = {}
            for _, Item in Self.Raw.sticker_items or {} do
                table.insert(Result, {Id = Item.id, Name = Item.name, Format = Item.format_type})
            end
            return table.freeze(Result)
        end
        if Key == 'Attachments' then
            local Files = Self.Raw.attachments
            if not Files then return table.freeze({}) end
            local Result = table.create(#Files) :: {Attachment}
            for Index, File in Files do Result[Index] = Resources.Attachment(File) end
            return table.freeze(Result)
        end
        return (Methods :: any)[Key]
    end})

    function Api.Message(Data: any): Message
        local Author = Data.author
        local Object: any = setmetatable({Id = Data.id, ChannelId = Data.channel_id, GuildId = Optional(Data.guild_id),
            AuthorId = Author.id, AuthorUsername = Author.username, AuthorIsBot = Author.bot == true,
            Content = Data.content, Raw = Data}, MessageMeta)
        return table.freeze(Object) :: Message
    end

    function Api.Send(Key: string, Content: Body, Reference: string?, Done: Callback?)
        local Data = Payloads.Message(Content, false, false, true)
        if Reference then Data.message_reference = {message_id = Id(Reference), fail_if_not_exists = true} end
        Submit(Key, 'POST', Messages(Key), Data, Done, false, Payloads.Files(Content))
    end
    function Api.Edit(Key: string, MessageId: string, Content: Body, Done: Callback?)
        Submit(Key, 'PATCH', Messages(Key) .. '/' .. Id(MessageId), Payloads.Message(Content, true), Done)
    end
    function Api.Delete(Key: string, MessageId: string, Done: Callback?)
        Submit(Key, 'DELETE', Messages(Key) .. '/' .. Id(MessageId), nil, Done)
    end
    function Api.FetchUser(Key: string, Done: (User?, string?) -> ())
        Submit('Users', 'GET', '/users/' .. Id(Key), nil, function(Data, Failure)
            Done(if Failure then nil else Resources.User(Data), Failure)
        end)
    end
    local function Finish(Done: Callback?, Value: any, Failure: string?)
        if Done then Done(Value, Failure) elseif Failure and Failure ~= 'Closed' then Report(Failure) end
    end
    local function ChannelResult(Done: ((Channel?, string?) -> ())?): Callback
        local Project = Api.CaptureChannels()
        return function(Data, Failure)
            Finish(Done, if Failure then nil else Project(Data, nil), Failure)
        end
    end
    local function Invalidate(Key: string, Done: Callback?): Callback?
        if not Saved.Enabled then return Done end
        return function(Data, Failure)
            if not Failure then
                Revision += 1
                Saved.Remove(Key)
            end
            Finish(Done, Data, Failure)
        end
    end
    function Api.FetchChannel(Key: string, Done: (Channel?, string?) -> ())
        Submit(Key, 'GET', '/channels/' .. Id(Key), nil, ChannelResult(Done))
    end
    function Api.OpenDM(Key: string, Done: (Channel?, string?) -> ())
        Submit('Me', 'POST', '/users/@me/channels', {recipient_id = Id(Key)}, ChannelResult(Done))
    end
    local function MessageResult(Done: (Message?, string?) -> ()): Callback
        return function(Data, Failure)
            Done(if Failure then nil else Api.Message(Data), Failure)
        end
    end
    function ChannelMethods.Send(Self: Channel, Content: Body, Done: ((Message?, string?) -> ())?)
        Api.Send(Self.Id, Content, nil, if Done then MessageResult(Done) else nil)
    end
    function ChannelMethods.SendTyping(Self: Channel, Done: Callback?)
        Submit(Self.Id, 'POST', '/channels/' .. Id(Self.Id) .. '/typing', nil, Done)
    end
    function ChannelMethods.CreateWebhook(Self: Channel, Input: Webhooks.Options, Done: (Webhooks.Webhook?, string?) -> ())
        Hooks.Create(Self.Id, Input, Done)
    end
    function ChannelMethods.FetchWebhooks(Self: Channel, Done: ({Webhooks.Webhook}?, string?) -> ())
        Hooks.List(Self.Id, false, Done)
    end
    type OnChannel = (Channel?, string?) -> ()
    local function Path(Self: Channel): string return '/channels/' .. Id(Self.Id) end
    function ChannelMethods.Edit(Self: Channel, Options: Channels.Edit, Done: OnChannel?)
        local Handler = ChannelResult(Done)
        local Old = Saved.Get(Self.Id)
        Submit(Self.Id, 'PATCH', Path(Self), Channels.Edit(Options), function(Data, Failure)
            if not Failure and Old and Saved.Get(Self.Id) == Old then Saved.Remove(Self.Id) end
            Handler(Data, Failure)
        end,
            false, nil, Options.Reason)
    end
    function ChannelMethods.Delete(Self: Channel, Reason: string?, Done: Callback?)
        Submit(Self.Id, 'DELETE', Path(Self), nil, Invalidate(Self.Id, Done), false, nil, Reason)
    end
    function ChannelMethods.SetOverwrite(Self: Channel, Entry: Permissions.Overwrite, Reason: string?, Done: Callback?)
        Submit(Self.Id, 'PUT', Path(Self) .. '/permissions/' .. Id(Entry.Id), Channels.Overwrite(Entry, false),
            Invalidate(Self.Id, Done), false, nil, Reason)
    end
    function ChannelMethods.DeleteOverwrite(Self: Channel, TargetId: string, Reason: string?, Done: Callback?)
        Submit(Self.Id, 'DELETE', Path(Self) .. '/permissions/' .. Id(TargetId), nil, Invalidate(Self.Id, Done), false, nil, Reason)
    end
    function ChannelMethods.StartThread(Self: Channel, Options: Channels.Thread, Done: OnChannel?)
        Submit(Self.Id, 'POST', Path(Self) .. '/threads', Channels.Thread(Options, false),
            ChannelResult(Done), false, nil, Options.Reason)
    end
    function Methods.StartThread(Self: Message, Options: Channels.Thread, Done: OnChannel?)
        Submit(Self.ChannelId, 'POST', Messages(Self.ChannelId) .. '/' .. Id(Self.Id) .. '/threads',
            Channels.Thread(Options, true), ChannelResult(Done), false, nil, Options.Reason)
    end
    function ChannelMethods.CreatePost(Self: Channel, Options: Channels.Post, Done: OnChannel?)
        Submit(Self.Id, 'POST', Path(Self) .. '/threads', Channels.Post(Options),
            ChannelResult(Done), false, Payloads.Files(Options.Message), Options.Reason)
    end
    local function Membership(Self: Channel, Method: string, Key: string, Done: Callback?)
        Submit(Self.Id, Method, Path(Self) .. '/thread-members/' .. Key, nil, Done)
    end
    function ChannelMethods.JoinThread(Self: Channel, Done: Callback?) Membership(Self, 'PUT', '@me', Done) end
    function ChannelMethods.LeaveThread(Self: Channel, Done: Callback?) Membership(Self, 'DELETE', '@me', Done) end
    function ChannelMethods.AddThreadMember(Self: Channel, Key: string, Done: Callback?) Membership(Self, 'PUT', Id(Key), Done) end
    function ChannelMethods.RemoveThreadMember(Self: Channel, Key: string, Done: Callback?) Membership(Self, 'DELETE', Id(Key), Done) end
    function ChannelMethods.FetchMessage(Self: Channel, MessageId: string, Done: (Message?, string?) -> ())
        Submit(Self.Id, 'GET', Messages(Self.Id) .. '/' .. Id(MessageId), nil, MessageResult(Done))
    end
    function ChannelMethods.FetchMessages(Self: Channel, Options: History?, Done: ({Message}?, string?) -> ())
        local Settings: History = Options or {}
        local Limit = Settings.Limit or 50
        assert(Limit >= 1 and Limit <= 100 and Limit % 1 == 0, '[Discord:Channel] InvalidLimit')
        local Query = '?limit=' .. tostring(Limit)
        local Cursor = false
        for _, Key in {'Before', 'After', 'Around'} do
            local Value = (Settings :: any)[Key]
            if Value then
                assert(not Cursor, '[Discord:Channel] ConflictingCursors')
                Query ..= '&' .. string.lower(Key) .. '=' .. Id(Value)
                Cursor = true
            end
        end
        Submit(Self.Id, 'GET', Messages(Self.Id) .. Query, nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Result: {Message} = {}
            for _, Item in Data do table.insert(Result, Api.Message(Item)) end
            Done(Result, nil)
        end)
    end

    function Methods.Reply(Self: Message, Content: Body, Done: Callback?)
        Api.Send(Self.ChannelId, Content, Self.Id, Done)
    end
    function Methods.Edit(Self: Message, Content: Body, Done: Callback?)
        Api.Edit(Self.ChannelId, Self.Id, Content, Done)
    end
    function Methods.Delete(Self: Message, Done: Callback?)
        Api.Delete(Self.ChannelId, Self.Id, Done)
    end
    local function React(Self: Message, Method: string, Emoji: string, Done: Callback?)
        local Path = Messages(Self.ChannelId) .. '/' .. Id(Self.Id) .. '/reactions/' .. EmojiPath(Emoji) .. '/@me'
        Submit(Self.ChannelId, Method, Path, nil, Done)
    end
    function Methods.React(Self: Message, Emoji: string, Done: Callback?) React(Self, 'PUT', Emoji, Done) end
    function Methods.Unreact(Self: Message, Emoji: string, Done: Callback?) React(Self, 'DELETE', Emoji, Done) end
    function Methods.Pin(Self: Message, Done: Callback?)
        Submit(Self.ChannelId, 'PUT', Messages(Self.ChannelId) .. '/pins/' .. Id(Self.Id), nil, Done)
    end
    function Methods.Unpin(Self: Message, Done: Callback?)
        Submit(Self.ChannelId, 'DELETE', Messages(Self.ChannelId) .. '/pins/' .. Id(Self.Id), nil, Done)
    end
    local function Poll(Self: Message): string return '/channels/' .. Id(Self.ChannelId) .. '/polls/' .. Id(Self.Id) end
    function Methods.EndPoll(Self: Message, Done: ((Message?, string?) -> ())?)
        Submit(Self.ChannelId, 'POST', Poll(Self) .. '/expire', nil, if Done then MessageResult(Done) else nil)
    end
    function Methods.FetchPollVoters(Self: Message, AnswerId: number, Options: {After: string?, Limit: number?}?,
            Done: ({User}?, string?) -> ())
        local Limit = if Options then Options.Limit or 25 else 25
        local Url = Poll(Self) .. '/answers/' .. tostring(Check.Integer(AnswerId, 1, 2147483647))
            .. '?limit=' .. tostring(Check.Integer(Limit, 1, 100))
        if Options and Options.After then Url ..= '&after=' .. Id(Options.After) end
        Submit(Self.ChannelId, 'GET', Url, nil, function(Data, Failure)
            if Failure then Done(nil, Failure); return end
            local Result: {User} = {}
            for _, Item in Data.users do table.insert(Result, Resources.User(Item)) end
            Done(Result, nil)
        end)
    end
    table.freeze(Methods)
    table.freeze(ChannelMethods)
    return table.freeze(Api)
end

return table.freeze(Resources)
