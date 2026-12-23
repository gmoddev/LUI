--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Intents = 1537})
local Channel = Bot:GetChannel('18')
local Passed: {[string]: boolean} = {}
local Required = {
    'Ready', 'Publish', 'User', 'Channel', 'History', 'DM', 'Fetch', 'Typed', 'Send', 'Edit',
    'Once', 'Reaction', 'Undo', 'Pin', 'Unpin', 'Update', 'Delete', 'Added', 'Removed',
    'Command', 'Auto', 'Button', 'Dynamic', 'Select', 'Modal', 'ResponseDelete', 'Upload',
    'UserCommand', 'MessageCommand', 'Global', 'Raw', 'Audit', 'RawError', 'Webhook', 'Permissions',
}

local function Mark(Key: string)
    assert(not Passed[Key], Key)
    Passed[Key] = true
end
local function Done(Key: string)
    return function(_: any, Failure: string?)
        assert(not Failure, Failure)
        Mark(Key)
    end
end
local function Reject(Call: () -> ())
    local Ok, Reason = pcall(Call)
    assert(not Ok and string.find(tostring(Reason), '[Discord:', 1, true))
end
Bot.Error:Connect(function(Code)
    print('[Discord:Api] Failed ' .. Code)
    Bot:Stop()
end)
local Permissions = Discord.Permissions
assert(Permissions.Bits({'BypassSlowmode', 'CreateInstantInvite'}) == '4503599627370497')
assert(Permissions.Bits({'UseApplicationCommands', 'RequestToSpeak'}) == '6442450944')
assert(Permissions.Validate('18446744073709551615') == '18446744073709551615')
assert(Permissions.Validate('00000000000000000001') == '1')
Reject(function() Permissions.Validate('18446744073709551616') end)
Reject(function() Permissions.Validate('1e12') end)
Reject(function() Permissions.Bits({'Bad'}) end)
local Input: Discord.PermissionInput = {GuildId = '19', UserId = '123', OwnerId = '777', RoleIds = {'20', '21'},
    Roles = {{Id = '19', Permissions = '1024'}, {Id = '20', Permissions = '9223372036854775809'},
        {Id = '21', Permissions = '2048'}, {Id = '22', Permissions = '8'}},
    Overwrites = {{Id = '123', Type = 'Member', Deny = '1'}, {Id = '19', Type = 'Role', Deny = '2048'},
        {Id = '20', Type = 'Role', Allow = '2049'}, {Id = '21', Type = 'Role', Deny = '2048'},
        {Id = '22', Type = 'Role', Allow = '8'}},
}
local Mask = Permissions.Resolve(Input)
assert(Mask == '9223372036854778880' and Permissions.Has(Mask, 'SendMessages'))
assert(not Permissions.Has(Mask, 'CreateInstantInvite') and not Permissions.Has(Mask, 'Administrator'))
Input.TimedOut = true
assert(Permissions.Resolve(Input) == '1024')
Input.RoleIds = {'22'}
assert(Permissions.Has(Permissions.Resolve(Input), 'ManageGuild', false))
Input.RoleIds = {'99'}
Reject(function() Permissions.Resolve(Input) end)
Input.UserId = '777'
assert(Permissions.Has(Permissions.Resolve(Input), 'ModerateMembers', false))
local Hidden = Permissions.Bits({'SendMessages', 'MentionEveryone', 'BanMembers'})
assert(not Permissions.Can(Hidden, 'SendMessages', 0) and Permissions.Can(Hidden, 'BanMembers', 0))
local Thread = Permissions.Bits({'ViewChannel', 'SendMessagesInThreads', 'AttachFiles'})
assert(Permissions.Can(Thread, 'SendMessages', 12) and Permissions.Can(Thread, 'AttachFiles', 12))
assert(not Permissions.Can(Thread, 'AttachFiles', 0))
local Voice = Permissions.Bits({'ViewChannel', 'Speak', 'ManageChannels', 'SetVoiceChannelStatus'})
assert(not Permissions.Can(Voice, 'Speak', 2) and not Permissions.Can(Voice, 'ManageChannels', 13))
assert(not Permissions.Can(Voice, 'SetVoiceChannelStatus', 2) and Permissions.Can(Voice, 'SetVoiceChannelStatus', 2, true))
assert(Permissions.Can('8', 'Speak', 2))
Mark('Permissions')
Reject(function() Channel:Send({Content = string.rep('a', 2001)}) end)
Reject(function() Channel:Send({Embeds = {{Description = string.rep('x', 4000)}, {Description = string.rep('x', 3000)}}}) end)
Reject(function() Channel:Send({Buttons = {Discord.Button('x', 'A'), Discord.Button('x', 'B')}}) end)
Reject(function() Bot:SendMessage('18', {Content = 'no', Ephemeral = true}) end)
Reject(function() Channel:Send({Files = {{Name = 'invalid\r\n.txt', Data = 'no'}}}) end)
Reject(function() Channel:Send({Files = {{Name = 'too-big.txt', Data = string.rep('a', 1048576)}}}) end)
Reject(function() Channel:FetchMessages({After = '12', Before = '10'}, function() end) end)
Reject(function() Bot:Command({Name = 'bad name', Description = 'Invalid command'}, function() end) end)
Reject(function() Bot:Command({Name = 'bad'}, function() end) end)
Reject(function() Bot:Command({Name = 'Bad', Type = 'User', Options = {}}, function() end) end)
Reject(function() Bot:PublishGlobalCommands() end)
for _, Path in {'https://example.com', '//example.com', '/users/..', '/users/%2e', '/users/a?b', '/users/a#x',
    '/a/./b', '/a//b', '/a\\b', '/users/a\r\nHeader', '/users/'} do
    Reject(function() Bot:Request({Path = Path}) end)
end
Reject(function() Bot:Request({Path = '/users/@me', Body = {}}) end)
Reject(function() Bot:Request({Path = '/guilds/19', Reason = string.rep(' ', 171)}) end)
Reject(function() Bot:Command({Name = 'bad', Description = 'Invalid order', Options = {
    {Name = 'first', Type = 'String', Description = 'Optional'},
    {Name = 'last', Type = 'String', Description = 'Required', Required = true},
}}, function() end) end)
assert(Bot:GetStats().Pending == 0 and not Bot:IsReady() and Bot:GetUser() == nil)

local Temporary = Bot:OnCommand('assign', function() error('Disconnected') end)
Temporary:Disconnect()
local Definition: Discord.Command = {Name = 'assign', Description = 'Assign owner', Options = {
    {Name = 'issue', Type = 'Group', Description = 'Issues', Options = {
        {Name = 'to', Type = 'Subcommand', Description = 'Choose owner', Options = {
            {Name = 'target', Type = 'User', Description = 'Owner', Required = true},
            {Name = 'task', Type = 'String', Description = 'Task name', Autocomplete = true, Min = 1, Max = 50},
            {Name = 'notify', Type = 'Boolean', Description = 'Notify?'},
            {Name = 'priority', Type = 'Integer', Description = 'Priority', Choices = {{Name = 'High', Value = 3}}},
        }},
    }},
}}
Bot:Command(Definition, function(Event)
    assert(Event.Group == 'issue' and Event.Subcommand == 'to' and Event.UserId == '123')
    local Target = Event:GetUser('target')
    assert(Event:GetId('target') == '333' and Target and Target.Mention == '<@333>')
    assert(Event:GetBoolean('notify') == false and Event:GetString('task') == 'Check code')
    assert(Event:GetInteger('priority') == 3 and Event:GetNumber('priority') == nil)
    assert(Event:GetString('missing') == nil and Event.User and Event.User.DisplayName == 'Owner')
    Event:Reply({Ephemeral = true, Content = 'Assigned', Buttons = {
        Discord.Button('confirm', 'Confirm', 'Success'), Discord.Link('Open', 'https://example.com'),
    }}, nil, Done('Command'))
    Reject(function() Event:Defer() end)
end)
Definition.Description = 'Should never be sent'
Reject(function() Bot:OnCommand('assign', function() end) end)
Bot:Command({Name = 'alpha', Description = 'First'}, function() end)
Bot:Command({Name = 'Inspect item', Type = 'User'}, function(Event)
    assert(Event.TargetId == '333' and Event.TargetUser and Event.TargetUser.Id == '333' and not Event.TargetMessage)
    Event:Reply('User', true, Done('UserCommand'))
end)
Bot:Command({Name = 'Inspect item', Type = 'Message'}, function(Event)
    assert(Event.TargetId == '201' and Event.TargetMessage and Event.TargetMessage.Content == 'Hello' and not Event.TargetUser)
    Event:Reply('Message', true, Done('MessageCommand'))
end)
Bot:OnAutocomplete('assign', function(Event)
    local Key, Value = Event:GetFocused()
    assert(Key == 'task' and Value == 'Ch')
    Reject(function() Event:Reply('Invalid') end)
    Event:RespondChoices({{Name = 'Check code', Value = 'Check code'}}, Done('Auto'))
end)
Bot:OnButton('confirm', function(Event)
    assert(Event.Kind == 'Button' and Event.MessageId == '205')
    Event:Update({Content = 'Done', Rows = {}, Embeds = {}}, Done('Button'))
end)
Bot:OnButton('edit:', function(Event)
    assert(Event.CustomId == 'edit:123')
    Event:ShowModal({CustomId = 'feedback', Title = 'Feedback', Fields = {
        {CustomId = 'note', Label = 'Type a note', Paragraph = true, Max = 100},
    }}, Done('Dynamic'))
end)
Bot:OnSelect('region', function(Event)
    assert(Event.Values[1] == 'us')
    Event:DeferUpdate(function(_, Failure)
        assert(not Failure)
        Mark('Select')
        Event:DeleteReply(Done('ResponseDelete'))
    end)
end)
Bot:OnModal('feedback', function(Event)
    assert(Event:GetField('note') == 'Looks good' and Event:GetField('old') == 'Legacy')
    Reject(function() Event:ShowModal({CustomId = 'no', Title = 'No', Fields = {{Label = 'Field', CustomId = 'a'}}}) end)
    Event:Reply({Content = 'Thanks!', Files = {{Name = 'note.txt', Data = 'Hi!'}}}, true, Done('Modal'))
end)

Bot.Ready:Once(function(Ready)
    assert(Bot:IsReady() and Bot:GetUser() == Ready.User)
    Mark('Ready')
    Bot:PublishGuildCommands('19', function(Results, Failure)
        assert(not Failure and #Results == 4 and Results[1].name == 'alpha' and Results[2].name == 'assign')
        assert(Results[3].type == 2 and Results[4].type == 3)
        Mark('Publish')
        Bot:PublishGlobalCommands(function(Global, Error)
            assert(not Error and #Global == 4 and Global[4].name == 'Inspect item')
            Mark('Global')
        end)
    end)
    Bot:Request({Path = '/users/@me', Query = {WithCounts = true, Key = 'a /+?&', Limit = 5}}, function(Result, Failure)
        assert(not Failure and Result.id == '123')
        Mark('Raw')
    end)
    Bot:Request({Path = '/guilds/19', Method = 'PATCH', Body = {name = 'A'}, Reason = 'a & b/+'}, Done('Audit'))
    Bot:Request({Path = '/webhooks/91/test_hook'}, Done('Webhook'))
    Bot:Request({Path = '/users/999'}, function(Result, Failure)
        assert(not Result and Failure == 'Http404')
        Mark('RawError')
    end)
    Bot:FetchUser('123', function(User, Failure)
        assert(User and not Failure and User.Mention == '<@123>')
        Mark('User')
    end)
    Bot:FetchChannel('18', function(Found, Failure)
        assert(Found and not Failure and Found.Name == 'testing' and Found.GuildId == '19')
        Mark('Channel')
    end)
    Bot:OpenDM('123', function(DM, Failure)
        assert(DM and not Failure and DM.Id == '99' and DM.GuildId == nil)
        Mark('DM')
    end)
    Channel:FetchMessages({Limit = 2, Before = '230'}, function(History, Failure)
        assert(History and not Failure and #History == 2 and History[2].Id == '202')
        Mark('History')
    end)
    Channel:FetchMessage('201', function(Message, Failure)
        assert(Message and not Failure and Message.Channel.Id == '18' and Message.Author.Username == 'Local')
        Mark('Fetch')
    end)
    Channel:SendTyping(Done('Typed'))
    local Original = buffer.fromstring('\0binary\255')
    Channel:Send({Files = {{Name = 'test.bin', Data = Original, Description = 'Bytes'},
        {Name = 'text.txt', Data = 'LuiDiscordUpload1Boundary'}}}, Done('Upload'))
    buffer.writeu8(Original, 0, 100)
    Channel:Send({Embeds = {{Title = 'Build', Color = 0x0099ff, Description = 'Results',
        Fields = {{Name = 'Status', Value = 'OK', Inline = true}}, Footer = {Text = 'Local'}}},
        Rows = {{Select = {CustomId = 'region', Options = {{Label = 'US', Value = 'us'}}}}}},
        function(Sent, Failure)
            assert(Sent and not Failure and Sent.Id == '205')
            Mark('Send')
            Sent:Edit({Content = 'Updated', Rows = {}}, Done('Edit'))
        end)
end)
Bot.MessageReceived:Once(function(Message)
    assert(Message.Channel.Mention == '<#18>' and Message.Author.DisplayName == 'Owner')
    Mark('Once')
    Message:React('🧪', Done('Reaction'))
    Message:Unreact('custom:333', Done('Undo'))
    Message:Pin(Done('Pin'))
    Message:Unpin(Done('Unpin'))
end)
Bot.MessageUpdated:Connect(function(Change) assert(Change.Content == 'Changed'); Mark('Update') end)
Bot.MessageDeleted:Connect(function(Change) assert(Change.Content == nil); Mark('Delete') end)
Bot.ReactionAdded:Connect(function(Reaction) assert(Reaction.EmojiId == nil and Reaction.EmojiName == '🧪'); Mark('Added') end)
Bot.ReactionRemoved:Connect(function(Reaction) assert(Reaction.EmojiId == '333'); Mark('Removed') end)
local Observed = 0
Bot.InteractionCreated:Connect(function() Observed += 1 end)
local Start = os.clock()
local function Check()
    local Status = Bot:GetStats()
    if Status.State == 'Closed' then return end
    for _, Key in Required do
        if not Passed[Key] then
            if os.clock() - Start > 6 then print('[Discord:Api] Missing ' .. Key); Bot:Stop(); return end
            task.delay(0.01, Check)
            return
        end
    end
    assert(Status.HandlerErrors == 0 and Status.Pending == 0 and Status.PendingBytes == 0 and Observed == 8 and Status.Dropped == 0)
    Bot:Stop()
    print('[Discord:Api] Passed ' .. tostring(#Required))
end
Bot:Start()
Check()
