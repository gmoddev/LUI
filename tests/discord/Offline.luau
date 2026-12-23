--!strict
local Discord = require('@Discord/Discord')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Intents = 513})
local Messages, Replies, Commands, Errors, Registered = 0, 0, 0, 0, false
local Start, Duration = 0, 0
local Detached = Bot.MessageReceived:Connect(function() error('Disconnected listener') end)
Detached:Disconnect()
Detached:Disconnect()
Bot.Error:Connect(function(Code)
    assert(Code == 'ListenerFailed', Code)
    Errors += 1
end)
Bot.Ready:Connect(function(Info)
    assert(Info.UserId == '9007199254740993' and Info.GuildCount == 1)
    assert(not pcall(function() Bot:SendMessage('../users', 'no') end))
    Bot:CreateGuildCommand('19', 'ping', 'Ping the bot', function(Value, Failure)
        assert(not Failure and Value.name == 'ping')
        Registered = true
    end)
    error('Listener error must be isolated')
end)
Bot.InteractionCreated:Connect(function(Command)
    if Command.Name == 'slow' then
        assert(not pcall(function() Command:EditReply('early') end))
        Command:Defer(true, function(_, Failure)
            assert(not Failure)
            Command:EditReply('Done', function(_, EditFailure)
                assert(not EditFailure)
                Command:FollowUp('More', true, function(_, FollowFailure)
                    assert(not FollowFailure)
                    Commands += 1
                end)
            end)
        end)
        return
    end
    assert(Command.Name == 'ping')
    Command:Reply('Pong!', true, function(_, Failure)
        assert(Failure == nil)
        Commands += 1
    end)
    assert(not pcall(function() Command:Reply('twice') end))
end)
Bot.MessageReceived:Connect(function(Message)
    assert(Message.AuthorId == '9007199254740994' and not Message.AuthorIsBot)
    Messages += 1
    if Messages == 1 then
        assert(Message.AuthorUsername == 'Test' and Message.AuthorUsername == Message.Author.Username)
        assert(not Message:GetAttachment() and #Message.Attachments == 0)
        assert(Message.Content == '!ping' and Message.Id == '9007199254740995')
        Message:Reply('Pong!', function(Data, Failure)
            assert(Failure == nil and Data.id == '9007199254740996')
            Replies += 1
        end)
    else
        if Messages == 2 then Start = os.clock() end
        assert(Message.Content == 'Payload' and Message.Id == tostring(Messages - 1))
        if Messages == 1025 then Duration = os.clock() - Start end
    end
end)
local function Check()
    local Stats = Bot:GetStats()
    if Stats.Reconnects > 1 then
        print(string.format('[Discord:Offline] Unexpected reconnect Events=%d Messages=%d HandlerErrors=%d Requests=%d', Stats.Events, Messages, Stats.HandlerErrors, Stats.Requests))
        Bot:Stop()
        return
    end
    if Messages == 1025 and Stats.Pending == 0 and Replies == 1 and Commands == 2 and Registered then
        local Expected = if (app:GetService('WebSocketService') :: any).GetJsonDecoder then 'Native' else 'Luau'
        assert(Stats.GatewayDecoder == Expected and Bot:GetShardStatistics()[1].GatewayDecoder == Expected)
        assert(Errors == 1 and Stats.HandlerErrors == 1 and Stats.Dropped == 0)
        assert(Stats.RateLimits == 1 and Stats.Resumes == 1 and Stats.Reconnects == 1)
        assert(Stats.Acks >= 1 and Stats.Requests == 8)
        print(string.format('[Discord:Offline] Passed Messages=%d DeliveryPerSecond=%.1f Dropped=%d', Messages - 1, 1023 / Duration, Stats.Dropped))
        Bot:Stop()
        Bot:Stop()
        assert(not pcall(function() Bot:Start() end))
        assert(not pcall(function() Bot:SendMessage('1', 'closed') end))
        return
    end
    task.delay(0.02, Check)
end
Bot:Start()
Check()
