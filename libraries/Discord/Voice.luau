--!strict
-- Only the optional adapter handles codec and encrypted voice transport.
-- Gateway credentials and REST authorization never enter the audio process.
local Capacity = require('./Capacity')
local Check = require('./Validation')
local Signals = require('./Signals')

export type Adapter = {
    read Start: (Receive: (any) -> (), Failed: () -> ()) -> (),
    read Send: (Packet: any, Audio: string?) -> boolean,
    read Close: () -> (),
}
export type StateUpdate = {
    GuildId: string, UserId: string, ChannelId: string?, SelfMute: boolean, SelfDeaf: boolean, Mute: boolean, Deaf: boolean,
}
export type Source = {Format: 'PCM' | 'Opus', Read: () -> (buffer | string)?}
export type Audio = buffer | string | Source
export type Playback = {Frames: number, DurationMs: number, Underruns: number}
export type Done = (Playback?, string?) -> ()
export type Connection = {
    GuildId: string, ChannelId: string,
    Ready: Signals.Signal<Connection>, Disconnected: Signals.Signal<string>, Error: Signals.Signal<string>,
    GetState: (Self: Connection) -> string,
    Play: (Self: Connection, Input: Audio, Done: Done?) -> (),
    Stop: (Self: Connection) -> (), Pause: (Self: Connection) -> (), Resume: (Self: Connection) -> (),
    Disconnect: (Self: Connection) -> (),
}
type SendState = (Guild: string, Channel: string?, Muted: boolean, Deaf: boolean) -> boolean
type Slot = {Connection: Connection, Receive: (any) -> (), Send: (any) -> (), Close: (string, boolean) -> ()}
local FrameBytes = 3840 -- 20 ms of 48 kHz stereo 16-bit signed little-endian PCM

-- The voice transport advances by exactly 960 samples on each RTP packet.
-- Inspect the Opus TOC (RFC 6716 section 3) without decoding or re-encoding.
local SilkSamples = table.freeze({480, 960, 1920, 2880})
local function CheckOpus(Packet: string)
    local Toc = string.byte(Packet, 1)
    local Config, Framing = bit32.rshift(Toc, 3), bit32.band(Toc, 3)
    local Samples = if Config < 12 then SilkSamples[Config % 4 + 1]
        elseif Config < 16 then bit32.lshift(480, Config % 2) else bit32.lshift(120, Config % 4)
    local Count = 1
    if Framing == 3 then
        assert(#Packet >= 2, '[Discord:Voice] InvalidOpusHeader')
        Count = bit32.band(string.byte(Packet, 2), 63)
    elseif Framing ~= 0 then
        assert(if Framing == 1 then #Packet % 2 == 1 else #Packet >= 2, '[Discord:Voice] InvalidOpusHeader')
        Count = 2
    end
    assert(Samples * Count == 960, '[Discord:Voice] Expected20MsOpus')
end

local function Reader(Input: Audio): (string, () -> string?)
    if type(Input) == 'table' then
        assert((Input.Format == 'PCM' or Input.Format == 'Opus') and type(Input.Read) == 'function', '[Discord:Voice] InvalidSource')
        local Read, Format = Input.Read, Input.Format
        return Format, function(): string?
            local Data = Read()
            if Data == nil then return nil end
            local Size = if type(Data) == 'buffer' then buffer.len(Data) else #Data
            assert(if Format == 'Opus' then Size >= 1 and Size <= 1275 else Size == FrameBytes, '[Discord:Voice] InvalidFrame')
            local Packet = if type(Data) == 'buffer' then buffer.tostring(Data) else Data
            if Format == 'Opus' then CheckOpus(Packet) end
            return Packet
        end
    end
    local Size = if type(Input) == 'buffer' then buffer.len(Input) else #Input
    assert(Size > 0 and Size % 4 == 0, '[Discord:Voice] InvalidPcm')
    local Offset = 0
    return 'PCM', function(): string?
        if Offset >= Size then return nil end
        local Count = math.min(Size - Offset, FrameBytes)
        local Bytes = if type(Input) == 'buffer' then buffer.readstring(Input, Offset, Count)
            else string.sub(Input, Offset + 1, Offset + Count)
        Offset += Count
        if Count < FrameBytes then return Bytes .. string.rep('\0', FrameBytes - Count) end
        return Bytes
    end
end

local function Open(Adapter: Adapter?, Change: SendState, Owns: (string) -> boolean, Stats: any,
        Report: (string) -> (), StartOne: () -> (), Policy: Capacity.Policy)
    local Active: {[string]: Slot} = {}
    local Started, Closed = false, false
    local NextId, Count = 0, 0
    local Api = {}
    local function Failed()
        if Closed then return end
        Closed = true
        local WasEmpty = Count == 0
        for _, Entry in Active do Entry.Close('VoiceAdapterFailed', true) end
        if Started and Adapter then Adapter.Close() end
        if WasEmpty then Report('VoiceAdapterFailed') end
    end
    local function Receive(Packet: any)
        if Closed then return end
        local Entry = Active[Packet.GuildId]
        if Entry then Entry.Receive(Packet) end
    end

    function Api.Get(Guild: string): Connection?
        local Slot = Active[Check.Id(Guild)]
        return if Slot then Slot.Connection else nil
    end
    function Api.Join(Guild: string, Channel: string): Connection
        Check.Id(Guild)
        Check.Id(Channel)
        local Bridge = assert(Adapter, '[Discord:Voice] AdapterRequired')
        assert(not Closed and Stats.State ~= 'Closed', '[Discord:Voice] Closed')
        assert(Owns(Guild), '[Discord:Voice] ShardNotReadyOrNotOwned')
        local Prior = Active[Guild]
        if Prior then
            assert(Prior.Connection.ChannelId == Channel, '[Discord:Voice] AlreadyInGuild')
            return Prior.Connection
        end
        Policy.Admit('VoiceConnections', Count, Count + 1, 8, 32, '[Discord:Voice] TooManyConnections')
        if not Started then
            Bridge.Start(Receive, Failed)
            Started = true
        end
        NextId += 1
        local Id = NextId
        local NewSignal, Errors, Problem, Clear = Signals.Open(Stats, StartOne, Policy)
        local Ready, OnReady = NewSignal()
        local Disconnected, OnDisconnected = NewSignal()
        local Connection: any = {GuildId = Guild, ChannelId = Channel, Ready = Ready, Disconnected = Disconnected, Error = Errors}
        local State, Track = 'Connecting', 0
        local Playing, Finished = false, false
        local Source: (() -> string?)? = nil
        local Complete: Done? = nil
        local function Send(Packet: any, Audio: string?): boolean
            Packet.Id, Packet.GuildId = Id, Guild
            if not Bridge.Send(Packet, Audio) then Failed(); return false end
            return true
        end
        local function End(Value: Playback?, Reason: string?)
            local Handler = Complete
            Playing, Source, Complete = false, nil, nil
            if Handler then
                task.defer(function()
                    if not pcall(Handler, Value, Reason) then Report('CallbackFailed') end
                end)
            end
        end
        local function Close(Reason: string, Leave: boolean)
            if State == 'Closed' then return end
            State = 'Closed'
            Active[Guild] = nil
            Count -= 1
            if Leave then Change(Guild, nil, false, true) end
            if not Closed then Send({Op = 'Leave'}, nil) end
            End(nil, Reason)
            if Reason ~= 'Disconnected' and Reason ~= 'Closed' then Problem(Reason); Report(Reason) end
            OnDisconnected(Reason)
            task.defer(Clear)
        end
        local function Pull(Generation: number, Count: number)
            if Generation ~= Track or not Playing or Finished then return end
            local Read = Source
            if not Read then return end
            for _ = 1, Count do
                local Ok, Bytes = pcall(Read)
                if Generation ~= Track or not Playing then return end
                if not Ok then
                    Send({Op = 'Stop', Track = Track}, nil)
                    End(nil, 'InvalidAudio')
                    Problem('InvalidAudio')
                    Report('InvalidAudio')
                    return
                elseif not Bytes then
                    Finished = true
                    Source = nil
                    Send({Op = 'Finish', Track = Track}, nil)
                    return
                elseif not Send({Op = 'Frame', Track = Track}, Bytes) then return end
            end
        end
        local function Event(Packet: any)
            if Packet.Id ~= Id or State == 'Closed' then return end
            local Op = Packet.Op
            if Op == 'State' then
                if Packet.ChannelId ~= Channel or not Change(Guild, Channel, false, true) then
                    Close('VoiceStateFailed', true)
                end
            elseif Op == 'Ready' then
                if State ~= 'Ready' then State = 'Ready'; OnReady(Connection) end
            elseif Op == 'WaitingForPeers' or Op == 'Connecting' then
                State = Op
            elseif Op == 'Need' and Packet.Track == Track and Playing then
                local Count = Check.Integer(Packet.Count, 1, 16)
                local Generation = Track
                task.defer(function() Pull(Generation, Count) end)
            elseif Op == 'Ended' and Packet.Track == Track and Playing then
                End({Frames = Packet.Frames, DurationMs = Packet.Frames * 20, Underruns = Packet.Underruns}, nil)
            elseif Op == 'Error' then
                local Reason = if Packet.Reason == 'EncryptionRequired' then 'EncryptionRequired'
                    elseif Packet.Reason == 'VoiceTimeout' then 'VoiceTimeout' else 'VoiceTransportFailed'
                Close(Reason, true)
            end
        end
        function Connection:GetState(): string return State end
        function Connection:Play(Input: Audio, Done: Done?)
            assert(State ~= 'Closed', '[Discord:Voice] Closed')
            local Format, Read = Reader(Input)
            if Playing then End(nil, 'Replaced') end
            Track += 1
            Playing, Finished, Source, Complete = true, false, Read, Done
            Send({Op = 'Play', Track = Track, Format = Format}, nil)
        end
        function Connection:Stop()
            if not Playing then return end
            Send({Op = 'Stop', Track = Track}, nil)
            End(nil, 'Stopped')
        end
        function Connection:Pause() if Playing then Send({Op = 'Pause', Track = Track}, nil) end end
        function Connection:Resume() if Playing then Send({Op = 'Resume', Track = Track}, nil) end end
        function Connection:Disconnect() Close('Disconnected', true) end
        table.freeze(Connection)
        Count += 1
        Active[Guild] = {Connection = Connection, Receive = Event, Close = Close, Send = function(Packet)
            Send(Packet, nil)
        end}
        Send({Op = 'Join', ChannelId = Channel}, nil)
        return Connection :: Connection
    end

    function Api.Update(Name: string, Data: any, BotId: string)
        local Entry = Active[Data.guild_id]
        if not Entry then return end
        if Name == 'VOICE_STATE_UPDATE' then
            if Data.user_id ~= BotId then return end
            if type(Data.channel_id) ~= 'string' then Entry.Close('Disconnected', false); return end
            if Data.channel_id ~= Entry.Connection.ChannelId then Entry.Close('VoiceMoved', true); return end
            Entry.Send({Op = 'VoiceState', ChannelId = Data.channel_id, UserId = BotId, SessionId = Data.session_id})
        elseif Name == 'VOICE_SERVER_UPDATE' then
            -- A null endpoint denotes a handoff. Wait for the replacement.
            Entry.Send({Op = 'VoiceServer', Endpoint = Data.endpoint, Token = Data.token})
        end
    end
    function Api.Rejoin(Match: (string) -> boolean)
        for Guild, Entry in Active do
            if Match(Guild) then Entry.Send({Op = 'Rejoin'}) end
        end
    end
    function Api.Close()
        for _, Entry in Active do Entry.Close('Closed', false) end
        Closed = true
        if Started and Adapter then Adapter.Close() end
    end
    return table.freeze(Api)
end

return table.freeze({Open = Open})
