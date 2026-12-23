--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {
    Intents = Discord.Intents.Guilds + Discord.Intents.GuildScheduledEvents + Discord.Intents.GuildModeration,
})
local Guild = Bot:GetGuild('19')
local Required = {
    'Audit', 'AuditEvent', 'Create', 'Update', 'Delete', 'Join', 'Leave', 'List', 'Fetch', 'Users', 'Plan',
    'External', 'Edit', 'Start', 'End', 'Cancel', 'Remove', 'Sticker', 'GuildSticker', 'Stickers',
    'Upload', 'Rename', 'Send', 'DeleteSticker',
}
local Seen: {[string]: boolean} = {}
local function Pass(Name: string)
    assert(not Seen[Name])
    Seen[Name] = true
end
local function Done(Name: string)
    return function(_: any, Failure: string?) assert(not Failure); Pass(Name) end
end
local function Reject(Call: () -> ())
    local Ok, Reason = pcall(Call)
    assert(not Ok and string.find(tostring(Reason), '[Discord:', 1, true))
end
local Start = '2029-02-18T16:00:00Z'
local End = '2029-02-18T17:00:00Z'
Reject(function() Guild:CreateScheduledEvent({Type = 'External', Name = 'Demo', StartAt = Start, Location = 'Park'}) end)
Reject(function() Guild:CreateScheduledEvent({Type = 'Stage', Name = 'Demo', StartAt = Start}) end)
Reject(function() Guild:CreateScheduledEvent({Type = 'Voice', Name = 'Demo', StartAt = 'bad', ChannelId = '18'}) end)
Reject(function() Guild:FetchAuditLog({Before = '1', After = '2'}, function() end) end)
Reject(function() Guild:CreateSticker({Name = 'Test', Tags = 'a', File = {Name = 'test.png', Data = buffer.create(524289)}}) end)
Reject(function() Guild:CreateSticker({Name = 'Test', Tags = 'a', File = {Name = 'test.txt', Data = 'x'}}) end)
Reject(function() Bot:SendMessage('18', {StickerIds = {'1', '2', '3', '4'}}) end)
Reject(function() Bot:EditMessage('18', '20', {StickerIds = {'1'}}) end)
Bot.Error:Connect(function(Code)
    print('[Discord:Events] Failed ' .. Code)
    Bot:Stop()
end)
Bot.AuditEntryCreated:Connect(function(Entry)
    assert(Entry.GuildId == '19' and Entry.Action == 11 and Entry.UserId == '43' and not Entry.User)
    Pass('AuditEvent')
end)
Bot.ScheduledEventCreated:Connect(function(Item) assert(Item.Type == 'Voice' and Item.Id == '51'); Pass('Create') end)
Bot.ScheduledEventUpdated:Connect(function(Item) assert(Item.Status == 'Active'); Pass('Update') end)
Bot.ScheduledEventDeleted:Connect(function(Item) assert(Item.Id == '52'); Pass('Delete') end)
Bot.ScheduledEventUserAdded:Connect(function(Item) assert(Item.EventId == '51' and Item.UserId == '43'); Pass('Join') end)
Bot.ScheduledEventUserRemoved:Connect(function(Item) assert(Item.GuildId == '19'); Pass('Leave') end)
Bot.Ready:Once(function()
    Guild:FetchAuditLog({Limit = 4, UserId = '43', Action = 11, Before = '65'}, function(Log, Failure)
        assert(Log and not Failure and Log.Users['43'].Username == 'Local')
        local Entry = Log.Entries[1]
        assert(Entry.User == Log.Users['43'] and Entry.TargetId == '18' and Entry.Reason == 'Rename')
        assert(Entry.Changes[1].Key == 'name' and Entry.Changes[1].Old == 'From' and Entry.Changes[1].New == 'To')
        Pass('Audit')
    end)
    Guild:FetchScheduledEvents(function(Events, Failure)
        assert(Events and #Events == 2 and not Failure and Events[1].UserCount == 3 and Events[2].Type == 'Stage')
        Events[2]:Delete('Cleanup', Done('Remove'))
        Pass('List')
    end)
    Guild:FetchScheduledEvent('51', function(Event, Failure)
        assert(Event and not Failure and Event.ChannelId == '18' and Event.StartAt == Start)
        Pass('Fetch')
        Event:FetchUsers({After = '22', Limit = 2}, function(Users, Error)
            assert(Users and not Error and Users[1].Id == '43')
            Pass('Users')
        end)
    end)
    Guild:CreateScheduledEvent({Name = 'Demo', Type = 'Voice', ChannelId = '18', StartAt = Start}, function(Event, Failure)
        assert(Event and not Failure and Event.Type == 'Voice' and Event.Status == 'Scheduled')
        Pass('Plan')
        Event:Start('Manual', function(Active, Error)
            assert(Active and not Error and Active.Status == 'Active')
            Pass('Start')
            Active:End(nil, function(Final, Issue)
                assert(Final and not Issue and Final.Status == 'Completed')
                Pass('End')
            end)
        end)
    end)
    Guild:CreateScheduledEvent({Name = 'Walk', Type = 'External', Location = 'Park', StartAt = Start,
        EndAt = End, Description = 'Afternoon'}, function(Event, Failure)
        assert(Event and not Failure and Event.Location == 'Park' and Event.EndAt == End and not Event.ChannelId)
        Pass('External')
        Event:Edit({Location = 'Lake', Description = ''}, function(Edited, Error)
            assert(Edited and not Error and Edited.Location == 'Lake' and Edited.Description == nil)
            Pass('Edit')
            Edited:Cancel(nil, function(Canceled, Issue)
                assert(Canceled and not Issue and Canceled.Status == 'Canceled')
                Pass('Cancel')
            end)
        end)
    end)
    Bot:FetchSticker('70', function(Item, Failure)
        assert(Item and not Failure and Item.PackId == '85' and Item.Format == 1)
        local Standard = Item
        Reject(function() Standard:Delete(nil) end)
        Pass('Sticker')
    end)
    Guild:FetchSticker('71', function(Item, Failure)
        assert(Item and not Failure and Item.Available and Item.GuildId == '19')
        Pass('GuildSticker')
    end)
    Guild:FetchStickers(function(Items, Failure)
        assert(Items and #Items == 1 and Items[1].Name == 'Test' and not Failure)
        Pass('Stickers')
    end)
    local Data = buffer.fromstring('local\0sample')
    Guild:CreateSticker({File = {Name = 'test.png', Data = Data}, Name = 'Example', Tags = 'wave',
        Reason = 'Test upload'}, function(Item, Failure)
        assert(Item and Item.Id == '72' and not Failure)
        Pass('Upload')
        Item:Edit({Name = 'Wave', Description = ''}, function(Edited, Error)
            assert(Edited and not Error and Edited.Name == 'Wave')
            Pass('Rename')
            Bot:GetChannel('18'):Send({StickerIds = {Edited.Id}}, function(Message, Issue)
                assert(Message and not Issue and Message.Stickers[1].Id == '72')
                Pass('Send')
                Edited:Delete('Cleanup', Done('DeleteSticker'))
            end)
        end)
    end)
    buffer.writeu8(Data, 0, 255)
end)
local Began = os.clock()
local function Check()
    local Stats = Bot:GetStats()
    if Stats.State == 'Closed' then return end
    for _, Key in Required do
        if Seen[Key] then continue end
        if os.clock() - Began > 6 then print('[Discord:Events] Missing ' .. Key); Bot:Stop(); return end
        task.delay(0.01, Check)
        return
    end
    assert(Stats.HandlerErrors == 0 and Stats.Pending == 0 and Stats.PendingBytes == 0)
    Bot:Stop()
    print('[Discord:Events] Passed ' .. tostring(#Required))
end
Bot:Start()
Check()
