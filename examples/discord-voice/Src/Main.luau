--!strict
local Context = require('@Context/Context')
local Discord = require('@Discord/Discord')
local DiscordVoice = require('@DiscordVoice/DiscordVoice')
local Stdio = require('@Stdio/Stdio')

local Guild = assert(Context.Get('DISCORD_VOICE_GUILD'))
local Channel = assert(Context.Get('DISCORD_VOICE_CHANNEL'))
local Operator = assert(Context.Get('DISCORD_VOICE_OPERATOR'))
local Bot = Discord.CreateBot(assert(Context.Get('DISCORD_BOT_TOKEN')), {Voice = DiscordVoice.Open()})

-- The adapter owns stdin and stdout. Serialize independent diagnostics on
-- stderr so two warnings in one scheduler tick cannot race for the stream.
local Messages: {string} = {}
local Writing = false
local function Flush()
    if Writing or #Messages == 0 then return end
    Writing = true
    local Lines = table.concat(Messages)
    table.clear(Messages)
    Stdio.WriteError(Lines, function(Status)
        Writing = false
        if Status == 'Ok' then Flush() end
    end)
end
local function Log(Text: string)
    if #Messages < 64 then table.insert(Messages, Text .. '\n') end
    Flush()
end

local function Chime(): buffer
    -- 400 ms, 48 kHz, signed 16-bit little-endian stereo, with short fades.
    local Data = buffer.create(19200 * 4)
    for Index = 0, 19199 do
        local Fade = math.min(1, Index / 480, (19199 - Index) / 960)
        local Sample = math.floor(2600 * Fade * math.sin(2 * math.pi * 523.25 * Index / 48000))
        buffer.writei16(Data, Index * 4, Sample)
        buffer.writei16(Data, Index * 4 + 2, Sample)
    end
    return Data
end

Bot:Command({Name = 'chime', Description = 'Play a short tone in the configured voice channel'}, function(Event)
    if Event.GuildId ~= Guild or Event.UserId ~= Operator then Event:Reply('Not authorized.', true); return end
    if Bot:GetVoiceConnection(Guild) then Event:Reply('Already playing.', true); return end
    Event:Defer(true, function(_, Failure)
        if Failure then return end
        -- A concurrent command may have joined while Discord acknowledged us.
        if Bot:GetVoiceConnection(Guild) then Event:EditReply('Already playing.'); return end
        local Ok, Connection = pcall(function() return Bot:JoinVoice(Guild, Channel) end)
        if not Ok then Event:EditReply('Voice is unavailable. Try again after the bot reconnects.'); return end
        Connection:Play(Chime(), function(Result, Problem)
            Connection:Disconnect()
            Event:EditReply(if Result then 'Played a 400 ms chime.' else 'Playback failed. ' .. (Problem or 'Unknown'))
        end)
        task.delay(20, function()
            if Bot:GetVoiceConnection(Guild) == Connection then Connection:Disconnect() end
        end)
    end)
end)
Bot.Error:Connect(function(Code)
    Log('[Discord:VoiceExample] ' .. Code)
end)
Bot.Warning:Connect(function(Notice)
    Log(string.format('[Discord:Limits] %s %s (%g / %g)', Notice.Code, Notice.Action, Notice.Value, Notice.Limit))
end)
if Context.Get('DISCORD_SETUP_GUILD') == Guild then
    Bot.Ready:Once(function() Bot:PublishGuildCommands(Guild) end)
end
Bot:Start()
