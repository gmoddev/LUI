--!strict
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')
local Token = assert(Context.Get('DISCORD_BOT_TOKEN'))
local Expected = assert(Context.Get('DISCORD_BOT_ID'))
local Channel = Context.Get('DISCORD_TEST_CHANNEL')
local Started = os.clock()
local Bot = Discord.CreateBot(Token, {Intents = 513, IncludeBots = true})
local Sent, Replied, Deleted, Received = false, false, 0, 0
local First, Second = '', ''
local Seen: {[string]: Discord.Message} = {}
local PostAt = 0
local Failed = false
local function Log(Value: string) print('[Discord:Live] ' .. Value) end
local function Fail(Code: string)
    if Failed then return end
    Failed = true
    Log('Failed ' .. Code)
    -- Only remove IDs returned by this probe, never other bot messages.
    if Channel then
        for _, Key in {Second, First} do
            if Key ~= '' then Bot:DeleteMessage(Channel, Key, function() end) end
        end
    end
    local function Drain()
        if Bot:GetStats().Pending == 0 then Bot:Stop() else task.delay(0.05, Drain) end
    end
    Drain()
end
Bot.Error:Connect(Fail)
local function Check()
    local Status = Bot:GetStats()
    if Failed or Status.State == 'Closed' then return end
    if Status.Acks > 0 and (not Channel or (Deleted == 2 and Received == 2)) then
        Log(string.format('Passed Acks=%d PingMs=%.2f Events=%d Received=%d Deleted=%d', Status.Acks,
            Status.PingMs or -1, Status.Events, Received, Deleted))
        Bot:Stop()
    elseif os.clock() - Started > 60 then Fail('Timeout')
    else task.delay(0.1, Check) end
end
local function Match()
    if Failed then return end
    if First ~= '' and Seen[First] and not Replied then
        Replied = true
        Received += 1
        Log(string.format('MessageEventMs=%.2f', (os.clock() - PostAt) * 1000))
        PostAt = os.clock()
        Seen[First]:Reply('Pong! (temporary LUI check)', function(Data, Failure)
            if Failure then Fail(Failure); return end
            Second = Data.id
            if Failed then Bot:DeleteMessage(Data.channel_id, Second); return end
            if not Data.message_reference or Data.message_reference.message_id ~= First then Fail('Reference'); return end
            Match()
        end)
    elseif Second ~= '' and Seen[Second] and Received == 1 then
        Received += 1
        Log(string.format('ReplyEventMs=%.2f', (os.clock() - PostAt) * 1000))
        for _, Key in {Second, First} do
            Seen[Key]:Delete(function(_, Failure)
                if Failure then Fail(Failure); return end
                Deleted += 1
            end)
        end
    end
end
Bot.MessageReceived:Connect(function(Message)
    if Message.ChannelId ~= Channel or Message.AuthorId ~= Expected then return end
    Seen[Message.Id] = Message
    Match()
end)
Bot.Ready:Connect(function(Info)
    if Info.UserId ~= Expected then Fail('Identity'); return end
    Log(string.format('ReadyMs=%.2f Guilds=%d', (os.clock() - Started) * 1000, Info.GuildCount))
    if Channel and not Sent then
        Sent = true
        PostAt = os.clock()
        Bot:SendMessage(Channel, 'Ping (temporary LUI check)', function(Data, Failure)
            if Failure then Fail(Failure); return end
            First = Data.id
            if Failed then Bot:DeleteMessage(Data.channel_id, First); return end
            Match()
        end)
    end
end)
Bot:GetMe(function(Me, Failure)
    if Failure or not Me.bot or Me.id ~= Expected then Fail(Failure or 'Identity'); return end
    Log(string.format('GetMeMs=%.2f', (os.clock() - Started) * 1000))
    Bot:Start()
    Check()
end)
