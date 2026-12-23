--!strict
-- Single bot per pair of anonymous OS pipes. No TCP listener, ports, token
-- files or child-process grants. Only compact control packets travel upstream.
local Stdio = require('@Stdio/Stdio')
local Json = require('@Json/Json')
local Discord = require('@Discord/Discord')
local Wave = require('./Wave')

local function IsId(Value: any): boolean
    return type(Value) == 'string' and #Value <= 20 and string.match(Value, '^%d+$') ~= nil
end

-- Fetch a current state on demand without keeping a guild-wide voice cache.
-- The caller decides who may initiate a join. Never move an existing session.
local function JoinMember(Bot: Discord.Client, GuildId: string, UserId: string,
        Done: (Discord.VoiceConnection?, string?) -> ())
    assert(IsId(GuildId) and IsId(UserId), '[Discord:Voice] InvalidId')
    assert(type(Done) == 'function', '[Discord:Voice] CallbackRequired')
    Bot:Request({Path = '/guilds/' .. GuildId .. '/voice-states/' .. UserId}, function(State, Failure)
        if Failure then Done(nil, Failure); return end
        if type(State) ~= 'table' or State.user_id ~= UserId or (State.guild_id and State.guild_id ~= GuildId) then
            Done(nil, 'InvalidVoiceState')
            return
        end
        local ChannelId = State.channel_id
        if not ChannelId or ChannelId == Json.Null then Done(nil, 'MemberNotConnected'); return end
        if not IsId(ChannelId) then Done(nil, 'InvalidVoiceState'); return end
        local Current = Bot:GetVoiceConnection(GuildId)
        if Current and Current.ChannelId ~= ChannelId then Done(nil, 'AlreadyInGuild'); return end
        local Ok, Connection = pcall(function() return Bot:JoinVoice(GuildId, ChannelId) end)
        if Ok then Done(Connection, nil) else Done(nil, 'VoiceUnavailable') end
    end)
end

local function Open(): Discord.VoiceAdapter
    local Queue: {string} = {}
    local Bytes, First, Last = 0, 1, 0
    local Read: number? = nil
    local Writing, Started, Closed = false, false, false
    local function Reset()
        table.clear(Queue)
        First, Last = 1, 0
    end
    local Notify: (any) -> ()
    local Failed: () -> ()
    local function Failure()
        if Closed then return end
        Closed = true
        if Read then Stdio.Cancel(Read) end
        Reset()
        Failed()
    end
    local function Listen()
        if Closed then return end
        Read = Stdio.ReadLine(8192, function(Status, Line)
            Read = nil
            if Closed then return end
            if Status ~= 'Ok' or string.sub(Line, -1) ~= '\n' then Failure(); return end
            local Ok, Packet = pcall(function()
                return Json.Decode(Line, {MaxBytes = 8192, MaxNodes = 64, MaxDepth = 4})
            end)
            if not Ok or type(Packet) ~= 'table' or type(Packet.Op) ~= 'string'
                or type(Packet.GuildId) ~= 'string' or type(Packet.Id) ~= 'number' then
                Failure()
                return
            end
            if not pcall(Notify, Packet) then Failure(); return end
            Listen()
        end)
    end
    local function Pump()
        if Writing or First > Last then return end
        -- A headless Stdio write costs a worker dispatch. Coalesce the
        -- outstanding credit window into one write up to the host's 64 KiB.
        local End = First
        local Size = #Queue[First]
        while End < Last and Size + #Queue[End + 1] <= 65536 do
            End += 1
            Size += #Queue[End]
        end
        local Frame = if End == First then Queue[First] else table.concat(Queue, '', First, End)
        if End == Last then Reset()
        else
            for Index = First, End do Queue[Index] = '' end
            First = End + 1
        end
        Writing = true
        Stdio.Write(Frame, function(Status, _)
            Bytes -= Size
            Writing = false
            if Status ~= 'Ok' then Failure(); return end
            Pump()
        end)
    end
    local function Start(Receive: (any) -> (), Error: () -> ())
        assert(not Closed and not Started, '[Discord:Voice] AdapterInUse')
        Notify, Failed = Receive, Error
        Started = true
        Listen()
    end
    local function Send(Packet: any, Audio: string?): boolean
        if not Started or Closed then return false end
        if Audio then Packet.Size = #Audio end
        local Header = Json.Encode(Packet, {MaxBytes = 8192, MaxDepth = 4, MaxNodes = 64})
        local Frame = Header .. '\n' .. (Audio or '')
        if Last - First + 1 >= 512 or Bytes + #Frame > 2097152 then return false end
        Last += 1
        Queue[Last] = Frame
        Bytes += #Frame
        Pump()
        return true
    end
    local function Close()
        if Closed then return end
        Closed = true
        Reset()
        if Read then Stdio.Cancel(Read) end
        -- A bot may stop while its parent program continues to run. Retire
        -- every audio session without waiting for the process to close stdin.
        Last = 1
        Queue[1] = '{"Op":"Shutdown"}\n'
        Bytes += #Queue[1]
        Pump()
    end
    return table.freeze({Start = Start, Send = Send, Close = Close})
end

return table.freeze({Open = Open, Wav = Wave.Wav, JoinMember = JoinMember, Version = Discord.Version})
