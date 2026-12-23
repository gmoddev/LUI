--!strict
local Discord = require('@Discord/Discord')
local Voice = require('@DiscordVoice/DiscordVoice')
local Stdio = require('@Stdio/Stdio')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Voice = Voice.Open()})
local Guild, Channel = '9223372036854775807', '927310423890473011'
local Packet = '' -- OPUS_PACKET
local Replaced, Canceled, BadFrame = false, false, false
local Ready, Joined, Played, Left, Stopped = false, false, false, false, false
Stdio.SetExitStatus(1)

local function Wave(Channels: number, Samples: number): buffer
    local Bytes = Channels * Samples * 2
    local Data = buffer.create(56 + Bytes)
    buffer.writestring(Data, 0, 'RIFF')
    buffer.writeu32(Data, 4, buffer.len(Data) - 8)
    buffer.writestring(Data, 8, 'WAVEfmt ')
    buffer.writeu32(Data, 16, 16)
    buffer.writeu16(Data, 20, 1)
    buffer.writeu16(Data, 22, Channels)
    buffer.writeu32(Data, 24, 48000)
    buffer.writeu32(Data, 28, 48000 * 2 * Channels)
    buffer.writeu16(Data, 32, 2 * Channels)
    buffer.writeu16(Data, 34, 16)
    buffer.writestring(Data, 36, 'JUNK')
    buffer.writeu32(Data, 40, 3)
    buffer.writestring(Data, 44, 'pad')
    buffer.writestring(Data, 48, 'data')
    buffer.writeu32(Data, 52, Bytes)
    return Data
end
local function TestWav()
    for Channels = 1, 2 do
        local File = Wave(Channels, 961)
        buffer.writei16(File, 56, -123)
        if Channels == 2 then buffer.writei16(File, 58, 456) end
        buffer.writei16(File, 56 + 960 * Channels * 2, 77)
        local Source = Voice.Wav(File)
        local First, Last = Source.Read(), Source.Read()
        assert(typeof(First) == 'buffer' and typeof(Last) == 'buffer' and Source.Read() == nil)
        assert(buffer.len(First) == 3840 and buffer.len(Last) == 3840)
        assert(buffer.readi16(First, 0) == -123 and buffer.readi16(First, 2) == (if Channels == 1 then -123 else 456))
        assert(buffer.readi16(Last, 0) == 77 and buffer.readi16(Last, 4) == 0)
    end
    for _, Offset in {0, 4, 8, 16, 20, 22, 24, 28, 32, 34, 40, 48, 52} do
        local File = Wave(2, 10)
        buffer.writeu32(File, Offset, 4294967295)
        assert(not pcall(Voice.Wav, File))
    end
    assert(not pcall(Voice.Wav, Wave(2, 0)))
    assert(not pcall(Voice.Wav, buffer.create(0)))
end
TestWav()

local function Fail(Code: string)
    if Stopped then return end
    Stopped = true
    Stdio.WriteError('[Discord:Voice] Failed ' .. Code .. '\n', function() end)
    Bot:Stop()
end
Bot.Error:Connect(function(Code)
    if Code == 'InvalidAudio' then BadFrame = true else Fail(Code) end
end)
local Protected = false
local function Play(Connection: Discord.VoiceConnection)
    assert(Bot:GetVoiceConnection(Guild) == Connection and Bot:JoinVoice(Guild, Channel) == Connection)
    assert(not pcall(function() Bot:JoinVoice(Guild, '22') end))
    Voice.JoinMember(Bot, Guild, '5', function(Other, Failure)
        assert(not Other and Failure == 'AlreadyInGuild' and Bot:GetVoiceConnection(Guild) == Connection)
        Protected = true
    end)
    assert(not pcall(function() Connection:Play('abc') end))
    Connection.Error:Connect(function(Code) if Code ~= 'InvalidAudio' then Fail(Code) end end)
    Connection.Ready:Once(function()
        assert(Connection:GetState() == 'Ready')
        Ready = true
        task.delay(0.05, function() Connection:Resume() end)
    end)
    Connection.Disconnected:Once(function(Reason)
        assert(Reason == 'Disconnected' and Connection:GetState() == 'Closed')
        Left = true
    end)
    local Pcm = buffer.create(3840 * 16)
    for Index = 0, 960 * 16 - 1 do
        local Value = math.floor(2000 * math.sin(2 * math.pi * Index / 100))
        buffer.writei16(Pcm, Index * 4, Value)
        buffer.writei16(Pcm, Index * 4 + 2, Value)
    end
    -- Retired callbacks must never receive audio from the next track.
    Connection:Play(Pcm, function(Data, Failure)
        assert(not Data and Failure == 'Replaced')
        Replaced = true
    end)
    Connection:Play(Pcm, function(Data, Failure)
        assert(not Data and Failure == 'Stopped')
        Canceled = true
    end)
    Connection:Stop()
    local File = Wave(2, 960 * 16)
    buffer.copy(File, 56, Pcm)
    Connection:Play(Voice.Wav(File), function(Result, Failure)
        assert(Ready and Joined and not Failure and Result and Result.Frames == 16 and Result.DurationMs == 320)
        assert(Result.Underruns == 0)
        local Remaining = 3
        Connection:Play({Format = 'Opus', Read = function()
            if Remaining == 0 then return nil end
            Remaining -= 1
            return Packet
        end}, function(Next, Error)
            assert(not Error and Next and Next.Frames == 3 and Next.DurationMs == 60)
            Connection:Play({Format = 'Opus', Read = function() return '\0' end}, function(Bad, Failure)
                assert(not Bad and Failure == 'InvalidAudio')
                Played = true
                Bot:LeaveVoice(Guild)
                assert(not Bot:GetVoiceConnection(Guild))
                Connection:Disconnect()
            end)
        end)
    end)
    Connection:Pause()
end

Bot.Ready:Once(function()
    assert(Bot:GetShardCount() == 2 and Bot:GetShardForGuild(Guild) == 1)
    assert(not pcall(function() Voice.JoinMember(Bot, Guild, '../other', function() end) end))
    local Cases = {'Http403', 'MemberNotConnected', 'InvalidVoiceState'}
    local function Next(Index: number)
        Voice.JoinMember(Bot, Guild, tostring(Index), function(Connection, Failure)
            if Index <= #Cases then
                assert(not Connection and Failure == Cases[Index] and not Bot:GetVoiceConnection(Guild))
                Next(Index + 1)
            else
                assert(not Failure and Connection and Connection.ChannelId == Channel)
                Play(Connection)
            end
        end)
    end
    Next(1)
end)
Bot.VoiceStateChanged:Connect(function(Info)
    local Me = Bot:GetUser()
    if not Me or Info.UserId ~= Me.Id then return end
    if Info.ChannelId == Channel then
        assert(Info.SelfDeaf and Info.GuildId == Guild)
        Joined = true
    elseif not Info.ChannelId then
        assert(Ready and Played and Joined and Left and Replaced and Canceled and BadFrame and Protected)
        Stopped = true
        Bot:Stop()
        Stdio.WriteError('[Discord:Voice] Passed\n', function() Stdio.SetExitStatus(0) end)
    end
end)
Bot:Start()
