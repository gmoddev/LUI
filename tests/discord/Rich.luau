--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Intents = bit32.bor(Discord.Intents.Guilds, Discord.Intents.GuildMessagePolls)})
local Channel = Bot:GetChannel('18')
local Passed: {[string]: boolean} = {}
local Required = {
    'Layout', 'Poll', 'Voters', 'Ended', 'Added', 'Removed', 'Attachment', 'Select', 'Create', 'Fetch',
    'GuildHooks', 'ChannelHooks', 'Edit', 'Execute', 'Thread', 'Message', 'EditMessage', 'DeleteMessage',
    'Delete', 'TokenEdit', 'TokenDelete', 'Denied',
}
local function Mark(Name: string)
    assert(not Passed[Name], Name)
    Passed[Name] = true
end
local function Done(Name: string)
    return function(_: any, Failure: string?)
        assert(not Failure, Failure)
        Mark(Name)
    end
end
local function Reject(Call: () -> ())
    local Ok, Reason = pcall(Call)
    assert(not Ok and string.find(tostring(Reason), '[Discord:', 1, true))
end
local function Hidden(Hook: Discord.Webhook)
    assert(table.isfrozen(Hook))
    for _, Value in (Hook :: any) do
        if type(Value) == 'string' then assert(not string.find(Value, 'CANARY_', 1, true)) end
    end
end
Bot.Error:Connect(function(Code)
    print('[Discord:Rich] Failed ' .. Code)
    Bot:Stop()
end)
local Layout: {Discord.Component} = {{Type = 'Container', AccentColor = 0x3080d1, Components = {
    {Type = 'TextDisplay', Content = 'Schedule'},
    {Type = 'Separator', Spacing = 2, Divider = true},
    {Type = 'Section', Text = {'Weekly meeting', 'Wednesday'}, Button = Discord.Button('join', 'Join', 'Success')},
    {Type = 'Section', Text = {'Meet the team'}, Thumbnail = {Url = 'https://example.com/avatar.png'}},
    {Type = 'ActionRow', Select = {Type = 'Channel', CustomId = 'room', Min = 0, Max = 2, ChannelTypes = {0, 2}}},
    {Type = 'ActionRow', Select = {Type = 'User', CustomId = 'users'}},
    {Type = 'ActionRow', Select = {Type = 'Role', CustomId = 'roles'}},
    {Type = 'ActionRow', Select = {Type = 'Mentionable', CustomId = 'mentions'}},
    {Type = 'MediaGallery', Items = {{Url = 'https://example.com/photo.png', Description = 'Photo'}}},
    {Type = 'File', Name = 'agenda.txt', Spoiler = true},
}}}
local Poll: Discord.Poll = {Question = 'When?', Answers = {'Now', {Text = 'Later', Emoji = '⏳'},
    {Text = 'Tomorrow', EmojiId = '85'}}, DurationHours = 2, AllowMultiple = true}
Reject(function() Channel:Send({Components = Layout, Content = 'mixed'}) end)
Reject(function() Channel:Send({Components = Layout}) end)
Reject(function() Channel:Send({Components = {{Type = 'Container', Components = Layout}}}) end)
Reject(function() Channel:Send({Components = {{Type = 'Section', Text = {'Missing accessory'}}}}) end)
Reject(function() Channel:Send({Rows = {{Select = {Type = 'Role', CustomId = 'role', ChannelTypes = {0}}}}}) end)
Reject(function() Channel:Send({Poll = {Question = 'Q', Answers = {'A'}}}) end)
Reject(function() Channel:Send({Poll = {Question = 'Q', Answers = {'A', 'B'}, DurationHours = 769}}) end)
Reject(function() Bot:EditMessage('18', '201', {Poll = Poll}) end)
Reject(function() Bot:GetWebhook('80', '../escape') end)
Reject(function() Channel:CreateWebhook({Name = 'Clyde'}, function() end) end)
Reject(function() Bot:JoinVoice('19', '18') end)

Bot:OnCommand('inspect', function(Event)
    local File = assert(Event:GetAttachment('upload'))
    assert(File.Name == 'test.png' and File.ContentType == 'image/png' and File.Ephemeral)
    assert(File.Size == 14 and File.Width == 3 and File.Height == 2 and not Event:GetAttachment('missing'))
    Reject(function() Event:Reply({Poll = Poll}, true) end)
    Event:Reply({Components = {{Type = 'TextDisplay', Content = File.Name}}}, true, Done('Attachment'))
end)
Bot:OnSelect('room', function(Event)
    assert(Event.Values[1] == '18' and Event.Values[2] == '20' and Event.MessageId == '205')
    Event:Update({Components = {{Type = 'TextDisplay', Content = 'Selected'}}}, Done('Select'))
end)
Bot.PollVoteAdded:Connect(function(Vote)
    assert(Vote.MessageId == '201' and Vote.UserId == '123' and Vote.GuildId == '19' and Vote.AnswerId == 1)
    Mark('Added')
end)
Bot.PollVoteRemoved:Connect(function(Vote)
    assert(Vote.ChannelId == '18' and Vote.AnswerId == 2)
    Mark('Removed')
end)
Bot.Ready:Once(function()
    Channel:Send({Components = Layout, Files = {{Name = 'agenda.txt', Data = 'Agenda'}}}, function(Message, Failure)
        assert(Message and not Failure and Message.Attachments[1].Name == 'agenda.txt')
        local File = assert(Message:GetAttachment())
        assert(File.Name == 'agenda.txt' and File.Size == 6 and File.Id == '65')
        assert(table.isfrozen(File) and table.isfrozen(Message.Attachments))
        assert(assert(Message:GetAttachment(1)).Id == File.Id)
        assert(not Message:GetAttachment(0) and not Message:GetAttachment(3))
        local Second = assert(Message:GetAttachment(2))
        assert(Second.Name == 'readme.md' and Second.Width == 12 and Second.Ephemeral)
        assert(Second.Url == Message.Attachments[2].Url and Message.AuthorUsername == Message.Author.Username)
        Mark('Layout')
    end)
    Channel:Send({Poll = Poll}, function(Msg, Failure)
        local Message = assert(Msg)
        assert(Message.Id == '201' and not Failure)
        Mark('Poll')
        Reject(function() Message:FetchPollVoters(0, nil, function() end) end)
        Message:FetchPollVoters(1, {After = '74', Limit = 5}, function(Users, Error)
            assert(Users and Users[1].Id == '123' and not Error)
            Mark('Voters')
        end)
        Message:EndPoll(function(Ended, Error)
            assert(Ended and Ended.Raw.poll.results.is_finalized and not Error)
            Mark('Ended')
        end)
    end)
    Channel:CreateWebhook({Name = 'Release', Reason = 'Test setup'}, function(Value, Failure)
        local Hook = assert(Value)
        assert(not Failure and Hook.Id == '80' and Hook.CanSend and Hook.Name == 'Release' and Hook.ChannelId == '18')
        Hidden(Hook)
        Mark('Create')
        Hook:Edit({Name = 'Build', ChannelId = '20'}, function(Edited, Error)
            assert(Edited and not Error and Edited.Name == 'Build' and Edited.ChannelId == '20')
            Hidden(Edited)
            Mark('Edit')
        end)
        Hook:Send({Content = 'Result', Files = {{Name = 'log.txt', Data = 'OK'}}}, Done('Execute'))
        Hook:SendToThread('201', 'Thread', Done('Thread'))
        Hook:FetchMessage('321', function(Data, Error)
            assert(Data.id == '321' and not Error)
            Mark('Message')
        end)
        Hook:EditMessage('321', 'Updated', Done('EditMessage'))
        Hook:DeleteMessage('321', Done('DeleteMessage'))
        Hook:Delete('Cleanup', Done('Delete'))
    end)
    Bot:FetchWebhook('81', function(Value, Failure)
        assert(Value and not Failure and not Value.CanSend)
        Hidden(Value)
        local Managed = Value
        Reject(function() Managed:Send('No token') end)
        Mark('Fetch')
    end)
    Bot:FetchGuildWebhooks('19', function(Hooks, Failure)
        assert(Hooks and not Failure and #Hooks == 2 and Hooks[1].CanSend and not Hooks[2].CanSend)
        Hidden(Hooks[1])
        Mark('GuildHooks')
    end)
    Channel:FetchWebhooks(function(Hooks, Failure)
        assert(Hooks and not Failure and #Hooks == 1 and Hooks[1].GuildId == '19')
        Mark('ChannelHooks')
    end)
    local Token = Bot:GetWebhook('82', 'CANARY_HOOK')
    Hidden(Token)
    Reject(function() Token:Edit({ChannelId = '25'}) end)
    Token:Edit({Name = 'Token'}, function(Edited, Failure)
        assert(Edited and not Failure and Edited.CanSend)
        Hidden(Edited)
        Mark('TokenEdit')
    end)
    Token:Delete(nil, Done('TokenDelete'))
    Bot:GetWebhook('83', 'CANARY_HOOK'):Send('Denied', function(Result, Failure)
        assert(not Result and Failure == 'Http403')
        Mark('Denied')
    end)
end)
local Start = os.clock()
local function Check()
    local Status = Bot:GetStats()
    if Status.State == 'Closed' then return end
    for _, Key in Required do
        if not Passed[Key] then
            if os.clock() - Start > 6 then print('[Discord:Rich] Missing ' .. Key); Bot:Stop(); return end
            task.delay(0.01, Check)
            return
        end
    end
    assert(Status.Pending == 0 and Status.PendingBytes == 0 and Status.HandlerErrors == 0 and Status.Dropped == 0)
    Bot:Stop()
    print('[Discord:Rich] Passed ' .. tostring(#Required))
end
Bot:Start()
Check()
