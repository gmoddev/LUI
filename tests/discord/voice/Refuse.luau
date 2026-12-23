--!strict
local Discord = require('@Discord/Discord')
local Voice = require('@DiscordVoice/DiscordVoice')
local Stdio = require('@Stdio/Stdio')
local Bot = Discord.CreateBot('CANARY_TEST_TOKEN', {Voice = Voice.Open()})
local Guild = '9223372036854775807'
Stdio.SetExitStatus(1)
local Rejected = false
Bot.Error:Connect(function(Code)
    assert(Code == 'EncryptionRequired')
    Rejected = true
end)
Bot.Ready:Once(function()
    local Connection = Bot:JoinVoice(Guild, '927310423890473011')
    Connection:Play(buffer.create(3840 * 4))
end)
Bot.VoiceStateChanged:Connect(function(Info)
    if not Info.ChannelId then
        assert(Rejected and not Bot:GetVoiceConnection(Guild))
        Bot:Stop()
        Stdio.WriteError('[Discord:Voice] Passed\n', function() Stdio.SetExitStatus(0) end)
    end
end)
Bot:Start()
