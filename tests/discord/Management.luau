--!strict
local Discord = require('@Discord/Discord')
local function Reject(Call: () -> ())
    local Ok, Why = pcall(Call)
    assert(not Ok and string.find(tostring(Why), '[Discord:', 1, true))
end
Reject(function() Discord.CreateBot('bad', {StrictLimits = true, Cache = {Members = 10001}}) end)
Reject(function() Discord.CreateBot('bad', {Cache = {Guilds = -1}}) end)
Reject(function() Discord.CreateBot('bad', {ShardId = 0}) end)
Reject(function() Discord.CreateBot('bad', {ShardId = 2, ShardCount = 2}) end)
Reject(function() Discord.CreateBot('bad', {ShardId = -1, ShardCount = 2}) end)
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Intents = 3, Cache = {Guilds = 1, Members = 2},
    ShardId = 1, ShardCount = 3, Presence = {Status = 'Idle', Since = 1000, Activities = {{Name = 'Test'}}}})
Reject(function() Bot:SetPresence({Activities = {{Name = 'No', Type = 'Streaming', Url = 'https://example.com'}}}) end)
Reject(function() Bot:SetPresence({Activities = {{Name = ''}}}) end)
local Passed: {[string]: boolean} = {}
local Required = {
    'Available', 'Joined', 'Changed', 'Left', 'Updated', 'Race', 'Member', 'Members', 'Guild', 'Channels',
    'Permissions', 'Roles', 'NewRole', 'EditRole', 'DeleteRole', 'AddRole', 'RemoveRole', 'Kick', 'Ban',
    'Unban', 'BanId', 'Timeout', 'ClearTimeout', 'Nickname', 'RemoveNickname', 'NewChannel', 'EditChannel',
    'SetOverwrite', 'DeleteOverwrite', 'DeleteChannel', 'Thread', 'MessageThread', 'Post', 'Join', 'Leave',
    'AddThreadMember', 'RemoveThreadMember', 'Archive', 'Trigger', 'Presence',
}
local function Mark(Key: string)
    assert(not Passed[Key], Key)
    Passed[Key] = true
end
local function Done(Key: string)
    return function(_: any, Error: string?)
        assert(not Error, Error)
        Mark(Key)
    end
end
Bot.Error:Connect(function(Code)
    print('[Discord:Management] Failed ' .. Code)
    Bot:Stop()
end)
Bot.Ready:Once(function()
    Bot:SetPresence({Status = 'Online'})
    local Last: Discord.Presence = {Status = 'DoNotDisturb', Activities = {{Name = 'Tickets', Type = 'Watching'}}}
    Bot:SetPresence(Last)
    Last.Status = 'Online'
    Mark('Presence')
end)

local GuildRef = Bot:GetGuild('19')
local Ref = Bot:GetChannel('18')
assert(not Bot:GetCachedGuild('19') and not GuildRef.Name and GuildRef.Id == '19' and not GuildRef:GetMember('123'))
Reject(function() GuildRef:FetchMembers({Limit = 1001}, function() end) end)
Reject(function() GuildRef:Ban('125', {DeleteMessageSeconds = 604801}) end)
Reject(function() GuildRef:CreateRole({Permissions = '000.2'}) end)
Reject(function() GuildRef:CreateRole({Color = 0xffffff + 1}) end)
Reject(function() GuildRef:CreateChannel({Name = '', Type = 'Text'}) end)
Reject(function() GuildRef:CreateChannel({Name = 'Bad', Slowmode = -1}) end)
Reject(function() GuildRef:CreateChannel({Name = 'Bad', Overwrites = {
    {Type = 'Role', Id = '19'}, {Type = 'Role', Id = '19'},
}}) end)
Reject(function() Ref:Edit({ParentId = '15', RemoveParent = true}) end)
Reject(function() Ref:StartThread({Name = 'Bad', AutoArchiveMinutes = 999}) end)
Reject(function() Ref:StartThread({Name = 'Bad', Invitable = true}) end)
Reject(function() Ref:CreatePost({Name = 'Bad', Tags = {'1','2','3','4','5','6'}, Message = 'x'}) end)
Reject(function() Ref:SetOverwrite({Type = 'Member', Id = 'Bad'}) end)
assert(Bot:GetStats().Pending == 0)

local function CheckModeration(Guild: Discord.Guild, Member: Discord.Member)
    assert(Member.DisplayName == 'Old' and not Member:IsTimedOut() and Member:HasRole('20') and Member:HasRole('19'))
    assert(Member.GuildId == Guild.Id and not Member:HasRole('21') and table.isfrozen(Member.RoleIds))
    Reject(function() Member:Timeout(2419201) end)
    Reject(function() Member:Timeout(0) end)
    Reject(function() Member:SetNickname(string.rep('x', 33)) end)
    Reject(function() Guild:PermissionsFor(Member, Ref) end)
    Member:AddRole('21', 'Case 1', function(_, Failure)
        assert(not Failure and not Guild:GetMember('123'))
        Mark('AddRole')
    end)
    Member:RemoveRole('21', nil, Done('RemoveRole'))
    Member:SetNickname('New', nil, Done('Nickname'))
    Member:SetNickname(nil, 'Clear', Done('RemoveNickname'))
    Member:Timeout(60, 'Reason', Done('Timeout'))
    Member:ClearTimeout(nil, Done('ClearTimeout'))
    Member:Kick('Case 2', Done('Kick'))
    Member:Ban({Reason = 'Case 3', DeleteMessageSeconds = 3600}, Done('Ban'))
    Guild:Unban(Member.Id, 'Case 4', Done('Unban'))
    Guild:Ban('555', nil, Done('BanId'))
end
local function CheckRoles(Guild: Discord.Guild)
    Guild:FetchRoles(function(Roles, Failure)
        assert(not Failure and Roles and #Roles == 2 and Roles[2].Name == 'Support')
        Mark('Roles')
    end)
    Guild:CreateRole({Name = 'Helpers', Permissions = Discord.Permissions.Bits({'ModerateMembers', 'KickMembers'}),
        Color = 0xabcdef, Hoist = true, Mentionable = false, Reason = 'Setup'}, function(Role, Failure)
        assert(not Failure and Role and Role.Mention == '<@&21>' and Role.Color == 0xabcdef)
        assert(not Bot:GetCachedGuild('19'))
        Mark('NewRole')
        Role:Edit({Name = 'Guides'}, function(New, Error)
            assert(not Error and New and New.Name == 'Guides' and Role.Name == 'Helpers')
            Mark('EditRole')
            New:Delete('Cleanup', Done('DeleteRole'))
        end)
    end)
end
local function CheckChannels(Guild: Discord.Guild, Member: Discord.Member)
    Guild:FetchChannels(function(Channels, Failure)
        assert(not Failure and Channels and Channels[1].Id == '18' and Channels[1].Type == 0)
        local Channel = Channels[1]
        assert(Channel.Topic == 'Test' and Channel.GuildId == Guild.Id and Channel.ParentId == '12')
        Mark('Channels')
        local Mask = Guild:PermissionsFor(Member, Channel)
        assert(Discord.Permissions.Has(Mask, 'SendMessages') and not Discord.Permissions.Has(Mask, 'AddReactions'))
        assert(Guild:Can(Member, 'SendMessages', Channel) and not Guild:Can(Member, 'AddReactions', Channel))
        Mark('Permissions')
        Channel:StartThread({Name = 'Discussion', AutoArchiveMinutes = 60, Private = true, Invitable = false}, function(Thread, Error)
            assert(not Error and Thread and Thread.Type == 12)
            local Child = Thread
            Reject(function() Guild:Can(Member, 'SendMessages', Child) end)
            assert(not Guild:Can(Member, 'SendMessages', Child, {Parent = Channel}))
            Mark('Thread')
            Thread:JoinThread(Done('Join'))
            Thread:AddThreadMember('123', Done('AddThreadMember'))
            Thread:RemoveThreadMember('123', Done('RemoveThreadMember'))
            Thread:LeaveThread(Done('Leave'))
            Thread:Edit({Archived = true, Locked = true}, function(Changed, Issue)
                assert(Changed and not Issue and Changed.Archived and Changed.Locked)
                Mark('Archive')
            end)
        end)
        Channel:FetchMessage('77', function(Message, Error)
            assert(not Error and Message)
            Reject(function() Message:StartThread({Name = 'Bad', Private = true}) end)
            Message:StartThread({Name = 'Public'}, Done('MessageThread'))
        end)
        Bot:GetChannel('26'):CreatePost({Name = 'Feature', Tags = {'5', '6'}, Message = 'Hello!'}, Done('Post'))
    end)
    Guild:CreateChannel({Name = 'ticket', ParentId = '12', Slowmode = 5, Type = 'Text', Reason = 'Case 1',
        Overwrites = {{Id = '19', Type = 'Role', Deny = '1024'}, {Id = '123', Type = 'Member', Allow = '1024'}}},
        function(Channel, Failure)
            assert(not Failure and Channel and Channel.Id == '25' and Channel.Name == 'ticket' and Channel.GuildId == '19')
            Mark('NewChannel')
            Channel:Edit({Name = 'support', RemoveParent = true, Slowmode = 0}, function(Changed, Error)
                assert(not Error and Changed and Changed.Name == 'support' and not Changed.ParentId)
                Mark('EditChannel')
            end)
            Channel:SetOverwrite({Type = 'Member', Id = '123', Allow = '2048'}, 'Allow', Done('SetOverwrite'))
            Channel:DeleteOverwrite('123', 'Revoke', Done('DeleteOverwrite'))
            Channel:Delete('Resolved', Done('DeleteChannel'))
        end)
end

Bot.GuildAvailable:Connect(function(Server)
    assert(Server == Bot:GetCachedGuild('19') and Server.Name == 'First' and Server.MemberCount == 2)
    assert(Server:GetMember('123') and Server:GetMember('124') and Server:GetMember('123'))
    Mark('Available')
    Server:FetchMember('123', function(Old, Problem)
        -- A later Gateway event arrived while this earlier request was in flight.
        local Cached = Server:GetMember('123')
        assert(Old and not Problem and Old.DisplayName == 'Old' and Cached and Cached.DisplayName == 'Gateway')
        Mark('Race')
        Bot:FetchGuild('19', function(Guild, Failure)
            assert(not Failure and Guild and Guild == Bot:GetGuild('19') and Guild.OwnerId == '777')
            local Support = Guild:GetRole('20')
            assert(Support and Support.Name == 'Support' and Support.Color == 255 and Guild.MemberCount == 2)
            Mark('Guild')
            Guild:FetchMembers({After = '99', Limit = 2}, function(Members, Issue)
                assert(not Issue and Members and #Members == 2 and Guild:GetMember('123') == Members[1])
                assert(Members[2]:IsTimedOut() and Members[2].DisplayName == 'Local')
                Mark('Members')
                Guild:FetchMember('123', function(Member, Error)
                    assert(not Error and Member and Guild:GetMember('123') == Member)
                    Mark('Member')
                    CheckModeration(Guild, Member)
                    CheckRoles(Guild)
                    CheckChannels(Guild, Member)
                end)
            end)
        end)
    end)
end)
Bot.MemberAdded:Connect(function(Member)
    assert(Member.Id == '125' and not GuildRef:GetMember('124'))
    Mark('Joined')
end)
Bot.MemberRemoved:Connect(function(Event)
    assert(Event.User.Id == '125' and not GuildRef:GetMember('125'))
    Mark('Left')
end)
Bot.GuildUpdated:Connect(function(Guild)
    assert(Guild.Name == 'Second' and Guild == Bot:GetCachedGuild('19'))
    Mark('Updated')
end)
Bot.MemberUpdated:Connect(function(Member)
    assert(Member.Id == '123' and Member.DisplayName == 'Gateway')
    Mark('Changed')
    Bot:GetMe(Done('Trigger'))
end)
local Finished, Finishing = false, false
Bot.GuildRemoved:Connect(function(Guild)
    assert(Guild.Id == '19' and Guild.Unavailable and not Bot:GetCachedGuild('19') and not GuildRef:GetMember('124'))
    Mark('Removed')
end)
local Start = os.clock()
local function Check()
    if Bot:GetStats().State == 'Closed' then return end
    for _, Key in Required do
        if not Passed[Key] then
            if os.clock() - Start > 7 then print('[Discord:Management] Missing ' .. Key); Bot:Stop(); return end
            task.delay(0.01, Check)
            return
        end
    end
    if not Finishing then
        Finishing = true
        Bot:FetchUser('999', function(User, Error)
            assert(not Error and User)
            Finished = true
        end)
    end
    if not Finished or not Passed.Removed then
        if os.clock() - Start > 8 then print('[Discord:Management] Missing removal'); Bot:Stop(); return end
        task.delay(0.01, Check)
        return
    end
    local Stats = Bot:GetStats()
    assert(Stats.HandlerErrors == 0 and Stats.Pending == 0 and Stats.PendingBytes == 0 and Stats.Dropped == 0)
    Bot:Stop()
    Reject(function() Bot:SetPresence({}) end)
    print('[Discord:Management] Passed ' .. tostring(#Required + 1))
end
Bot:Start()
Check()
