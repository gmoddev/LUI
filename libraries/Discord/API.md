# Bot API guide

Start with [setup, sharding and warnings](README.md). The public [Luau types](Discord.luau) define the exact options, callback types and event records. Examples below assume `Bot` and `Discord` are already in scope.

## Command handlers

`Command` binds a definition to a handler and takes a snapshot for later publication. Chat commands, user context menus and message context menus have separate namespaces. `OnCommand`, `OnUserCommand` and `OnMessageCommand` attach handlers without adding a definition to the publication list.

```luau
Bot:Command({
    Name = 'review',
    Description = 'Review an attachment',
    Options = {{Name = 'file', Description = 'Choose a file', Type = 'Attachment', Required = true}},
}, function(Event)
    local File = Event:GetAttachment('file')
    if not File then Event:Reply('Attachment unavailable.', true); return end
    Event:Reply(string.format('Received %s (%d bytes).', File.Name, File.Size), true)
end)

Bot:Command({Name = 'Inspect', Type = 'Message'}, function(Event)
    local Target = Event.TargetMessage
    Event:Reply(if Target then 'Message ' .. Target.Id else 'Message unavailable.', true)
end)
```

Use `PublishGuildCommands(GuildId, Done?)` or `PublishGlobalCommands(Done?)` after Ready during setup. Each definition is upserted separately. Publishing can replace the matching name and type in its scope. Unrelated commands are left alone. On partial failure the callback receives the successful results plus an error. For one definition use `CreateGlobalCommand(Definition, Done?)` or the simple `CreateGuildCommand(GuildId, Name, Description, Done?)`.

| Interaction | Useful fields and methods |
| --- | --- |
| Chat command | `Group`, `Subcommand`, `Options`, `GetString`, `GetInteger`, `GetNumber`, `GetBoolean`, `GetId`, `GetUser`, `GetAttachment` |
| Context menu | `TargetId`, `TargetUser`, `TargetMessage` |
| Autocomplete | `OnAutocomplete`, `GetFocused()`, `RespondChoices` |
| Button or select | `OnButton`, `OnSelect`, `CustomId`, `Values`, `MessageId`, `Update`, `DeferUpdate` |
| Modal | `ShowModal`, `OnModal`, `GetField` |
| Initial response | `Reply(Body, Ephemeral?, Done?)`, `Defer(Ephemeral?, Done?)` |
| Acknowledged response | `EditReply`, `DeleteReply`, `FollowUp` |

Acknowledge each interaction once within Discord's [initial response window](https://docs.discord.com/developers/interactions/receiving-and-responding). The visibility boolean selects an ephemeral response. Wait for the acknowledgement callback before editing or following up. For example, a slow lookup can start after `Defer`.

```luau
Bot:OnCommand('lookup', function(Event)
    local Id = Event:GetId('user')
    if not Id then Event:Reply('Choose a user.', true); return end
    Event:Defer(true, function(_, Failure)
        if Failure then return end
        Bot:FetchUser(Id, function(User, Problem)
            if Problem or not User then Event:EditReply('User unavailable.'); return end
            Event:EditReply(User.DisplayName)
        end)
    end)
end)
```

A trailing colon in a button, select or modal route matches a namespace such as `edit:123`. Exact handlers win. Validate the acting user, guild and resource permissions on every invocation. A custom ID alone never authorizes an action.

## Messages, components and polls

`Bot:GetChannel(Id)` is synchronous. It returns a cached snapshot or a lightweight reference. `FetchChannel(Id, Done)` gets current data over REST. `Channel:Send` and `FetchMessage` return typed `Message` objects through callbacks. The lower-level `Bot:SendMessage`, `EditMessage`, `DeleteMessage` and `Message:Reply` pass through decoded API results. The message methods suppress automatic mentions and reply pings.

```luau
local Channel = Bot:GetChannel(ChannelId)
Channel:Send({
    Embeds = {{Title = 'Build ready', Color = 0x3080d1}},
    Buttons = {Discord.Button('view', 'View', 'Primary'), Discord.Link('Guide', 'https://example.com')},
    Files = {{Name = 'summary.txt', Data = 'All checks passed.'}},
}, function(Message, Failure)
    if not Failure and Message then Message:React('✅') end
end)

Bot:OnButton('view', function(Event)
    Event:Reply('The checks passed.', true)
end)
```

`Buttons` creates one row. Use `Rows` to combine multiple button rows or string, user, role, channel and mentionable select menus. Use `Components` for [Components V2](https://docs.discord.com/developers/components/reference) instead of mixing it with `Content`, `Poll`, `Embeds`, `Rows` or `Buttons`. The library sets the required flag automatically.

```luau
Channel:Send({
    Components = {{Type = 'Container', AccentColor = 0x3080d1, Components = {
        {Type = 'TextDisplay', Content = 'Weekly notes'},
        {Type = 'Separator'},
        {Type = 'Section', Text = {'Choose a room'}, Button = Discord.Button('room', 'Choose')},
        {Type = 'File', Name = 'notes.txt'},
    }}},
    Files = {{Name = 'notes.txt', Data = 'Notes go here.'}},
})
```

`MediaGallery`, section thumbnails and `ActionRow` are also supported. Uploads accept buffers and strings, with up to ten files on a new message. The encoded body, including multipart overhead, must fit the host's 1 MiB request limit. Uploads on edits are unsupported. On classic edits `Rows = {}` and `Embeds = {}` explicitly clear those fields.

```luau
Channel:Send({Poll = {
    Question = 'When should we meet?',
    Answers = {'Today', {Text = 'Tomorrow', Emoji = '📅'}},
    DurationHours = 12,
}}, function(Message, Failure)
    if Failure or not Message then return end
    print('[Discord:Poll] Opened ' .. Message.Id)
end)
```

Use `Message:FetchPollVoters(AnswerId, Options, Done)` and `Message:EndPoll(Done?)`. Subscribe to `PollVoteAdded` and `PollVoteRemoved` with the appropriate `GuildMessagePolls` or `DirectMessagePolls` intent. [Polls](https://docs.discord.com/developers/resources/poll) require two through ten answers and cannot be sent as ephemeral responses.

| Resource | Operations |
| --- | --- |
| `Bot` | `FetchUser`, `OpenDM`, `GetMe`, `GetUser`, `GetChannel`, `GetCachedChannel`, `FetchChannel` |
| `Message` | `Reply`, `Edit`, `Delete`, `React`, `Unreact`, `Pin`, `Unpin`, `StartThread`, `EndPoll`, `FetchPollVoters` |
| `Channel` | `Send`, `SendTyping`, `FetchMessage`, `FetchMessages`, `Edit`, `Delete`, `SetOverwrite`, `DeleteOverwrite` |
| Threads and forums | `StartThread`, `CreatePost`, `JoinThread`, `LeaveThread`, `AddThreadMember`, `RemoveThreadMember` |
| Event signals | `MessageReceived`, `MessageUpdated`, `MessageDeleted`, `ReactionAdded`, `ReactionRemoved`, `ChannelCreated`, `ChannelUpdated`, `ChannelDeleted` |

Messages expose `AuthorId`, `AuthorUsername`, `AuthorIsBot` and `ChannelId` directly. Use `Message:GetAttachment()` for the first file or pass a one-based index. It builds only the requested attachment and returns `nil` for a missing file. Each returned attachment is frozen.

```luau
Bot.MessageReceived:Connect(function(Message)
    local File = Message:GetAttachment()
    if File then
        print('[Discord:Upload]', Message.AuthorUsername, Message.ChannelId, File.Name, File.Size)
    end
end)
```

`Author`, `Channel` and the full `Attachments` list are still built on access. `Raw` is the underlying Discord payload. Treat it as read-only and untrusted. The cache retains no message history. Request history with `FetchMessages({Limit = 50, Before = Cursor}, Done)` and choose only one cursor among `Before`, `After` and `Around`.

## Guilds, members and permissions

Enable only the caches your bot needs. Counts are client-wide LRU capacities shared by all local shards. Defaults are zero. The current maxima are 1,024 guilds, 10,000 members and 1,024 channels. Large guilds can have substantial role and overwrite data. Size caches for the application's memory budget.

```luau
local Bot = Discord.CreateBot(Token, {
    Intents = Discord.Intents.Guilds + Discord.Intents.GuildMembers,
    Cache = {Guilds = 16, Members = 500, Channels = 128},
})
```

The Guild Members intent is privileged. `GetGuild` returns a cached guild or an ID reference. `GetCachedGuild`, `GetCachedChannel` and `Guild:GetMember` return nil on a miss. `Fetch` methods perform network I/O. Cached values are immutable snapshots. An older REST response is returned to its caller but cannot replace a more recent Gateway update. A fresh session clears affected cache entries. Raw REST mutations do not update caches. Fetch current data when a decision depends on it.

| Resource | Operations |
| --- | --- |
| `Guild` | `GetRole`, `GetMember`, `FetchMember`, `FetchMembers`, `FetchRoles`, `FetchChannels`, `CreateRole`, `CreateChannel`, `Ban`, `Unban`, `PermissionsFor`, `Can` |
| `Member` | `HasRole`, `IsTimedOut`, `AddRole`, `RemoveRole`, `SetNickname`, `Kick`, `Ban`, `Timeout`, `ClearTimeout` |
| `Role` | `Edit`, `Delete` |
| Event signals | `GuildAvailable`, `GuildUpdated`, `GuildRemoved`, `MemberAdded`, `MemberUpdated`, `MemberRemoved` |

Use the typed methods on complete guild, member and channel snapshots. `PermissionsFor` computes the actual role and overwrite mask, including owner, administrator and timeout rules. `Guild:Can(Member, 'AttachFiles', Channel)` additionally checks implicit denials, including visibility and the ability to send messages. For a thread supply `{Parent = ParentChannel}` as the fourth argument. For the connected-user exception to `SetVoiceChannelStatus` supply `{Connected = true}`.

For manual calculations, `Discord.Permissions` exposes `Bits`, `Validate`, `Resolve`, `Has` and `Can`. Pass decimal strings, including for high bits. These helpers cannot decide role hierarchy, private-thread membership, stage speaker state, archived-thread restrictions or changes on the server since the last event. Discord remains authoritative. See [Permissions](https://docs.discord.com/developers/topics/permissions).

## Scheduled events, audit logs and stickers

Use `Guild:FetchScheduledEvents(Done)`, `Guild:FetchScheduledEvent(Id, Done)` or `Guild:CreateScheduledEvent(Options, Done?)`. For `Voice` and `Stage` events provide `ChannelId`. For `External` events provide `Location` and `EndAt`. Supply ISO 8601 timestamps with a timezone. Use an actual future date for the variables below.

```luau
Guild:CreateScheduledEvent({
    Type = 'External', Name = 'Game night', Location = 'Community center',
    StartAt = StartTime, EndAt = EndTime, Reason = 'Community calendar',
}, function(Event, Failure)
    if not Event or Failure then return end
    print('[Discord:Calendar] Created ' .. Event.Id)
end)
```

An event exposes `Edit`, `Start`, `End`, `Cancel`, `Delete` and `FetchUsers`. Subscribe to `ScheduledEventCreated`, `ScheduledEventUpdated`, `ScheduledEventDeleted`, `ScheduledEventUserAdded` and `ScheduledEventUserRemoved` with the `GuildScheduledEvents` intent. Use raw REST for recurrence rules, cover images or changing the event type.

```luau
Guild:FetchAuditLog({Limit = 10, Action = 11}, function(Log, Failure)
    if not Log or Failure then return end
    for _, Entry in Log.Entries do
        local Actor = if Entry.User then Entry.User.DisplayName else 'Unknown'
        print('[Discord:Audit] Channel update by ' .. Actor)
    end
end)
```

Audit queries also accept `UserId` and a `Before` or `After` cursor. Entries carry a numeric action, target, reason and the changed fields. A Gateway `AuditEntryCreated` event can have a user ID without the corresponding user. Enable `GuildModeration` and authorize the bot to view the audit log. Do not infer an actor solely from the most recent entry.

`Bot:FetchSticker` looks up a sticker by ID. Guild objects expose `FetchStickers`, `FetchSticker` and `CreateSticker`. For uploads provide `Name`, `Tags`, optionally `Description` and a `File` with a name and data. The server validates the media. The upload limit is 512 KiB. Guild stickers expose `Edit` and `Delete`. Send up to three sticker IDs with `Channel:Send({StickerIds = {Sticker.Id}})` and read received sticker metadata from `Message.Stickers`.

See Discord's [Guild Scheduled Event](https://docs.discord.com/developers/resources/guild-scheduled-event), [Audit Logs Resource](https://docs.discord.com/developers/resources/audit-log) and [Sticker Resource](https://docs.discord.com/developers/resources/sticker).

## Webhooks and raw REST

Manage hooks through `Channel:CreateWebhook`, `Channel:FetchWebhooks`, `Bot:FetchGuildWebhooks` and `Bot:FetchWebhook`. A returned hook has `CanSend`, `Edit` and `Delete`. A token-bearing hook also has `Send`, `SendToThread`, `FetchMessage`, `EditMessage` and `DeleteMessage`. To use a known credential, call `Bot:GetWebhook(WebhookId, WebhookToken)`. The typed webhook keeps the credential in a closure. Token routes omit bot authorization. Use only with credentials you control.

For uncovered endpoints, `Bot:Request` accepts a method, a relative API path, an optional query table, a JSON body and an audit-log reason. It uses the same bounded queue. Query values and path segments are encoded separately. Do not put credentials or untrusted URLs in logs. Raw responses can contain sensitive fields.

```luau
Bot:Request({
    Path = '/guilds/' .. GuildId .. '/invites',
}, function(Data, Failure)
    if not Failure then print('[Discord:Guild] Invites ' .. tostring(#Data)) end
end)
```

`SetPresence` accepts status and activities and coalesces rapid changes. For encrypted voice playback see [DiscordVoice](../DiscordVoice/README.md). Specialized endpoints such as Auto Moderation rules and invites currently use raw REST. This library implements a subset of Discord's API.
