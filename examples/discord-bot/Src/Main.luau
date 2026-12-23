--!strict
local Discord = require('@Discord/Discord')
local Context = require('@Context/Context')

local Token = assert(Context.Get('DISCORD_BOT_TOKEN'), '[Discord:Example] MissingToken')
local Bot = Discord.CreateBot(Token, {Intents = Discord.Intents.Guilds + Discord.Intents.GuildMessages})
local Mention = ''

Bot.Ready:Connect(function(Ready)
    Mention = Ready.User.Mention .. ' ping'
    print(string.format('[Discord:Example] Ready in %d guilds on %d shards Decoder=%s',
        Ready.GuildCount, Ready.ShardCount, Bot:GetStats().GatewayDecoder or 'Unknown'))
end)
Bot.Warning:Connect(function(Info)
    print(string.format('[Discord:Limits] %s %s (%d / %d)', Info.Code, Info.Action, Info.Value, Info.Limit))
end)
Bot.Error:Connect(function(Code)
    print('[Discord:Example] ' .. Code)
end)
Bot.MessageReceived:Connect(function(Message)
    if Mention ~= '' and Message.Content == Mention then Message:Reply('Pong!') end
end)

local function Result(): Discord.MessageOptions
    local Ping = Bot:GetStats().PingMs
    local Status = if Ping then string.format('Gateway heartbeat %.1f ms', Ping) else 'Waiting for the first heartbeat'
    return {
        Embeds = {{Title = 'Pong!', Description = Status, Color = 0x339977}},
        Buttons = {Discord.Button('refresh-ping', 'Refresh')},
    }
end

Bot:Command({Name = 'ping', Description = 'Check the current Gateway heartbeat'}, function(Command)
    Command:Reply(Result(), true)
end)
Bot:OnButton('refresh-ping', function(Button)
    Button:Update(Result())
end)

-- Provisioning is off unless the operator explicitly exposes a guild ID.
local Setup = Context.Get('DISCORD_SETUP_GUILD')
if Setup then
    Bot.Ready:Once(function()
        Bot:PublishGuildCommands(Setup, function(_, Failure)
            print('[Discord:Setup] ' .. (Failure or 'Commands registered'))
        end)
    end)
end
Bot:Start()
