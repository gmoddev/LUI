--!strict
local Capacity = require('./Capacity')
local Json = require('@Json/Json')
local Default = 'wss://gateway.discord.gg'
local Fatal = {[4004] = true, [4010] = true, [4011] = true, [4012] = true, [4013] = true, [4014] = true}
export type Permit = {
    Reserve: (Id: number) -> number,
    Identify: (Id: number) -> (),
    Release: (Id: number) -> (),
}
export type Session = {
    read Start: () -> (), read Stop: () -> (), read SetPresence: (any) -> (),
    read VoiceState: (Guild: string, Channel: string?, Muted: boolean, Deaf: boolean) -> boolean,
}

-- A READY payload must never redirect a subsequent token to another origin.
local function ResumeUrl(Value: any): string
    if type(Value) == 'string' and string.match(Value, '^wss://gateway[%w%-]*%.discord%.gg/?$') then
        return (string.gsub(Value, '/$', ''))
    end
    return Default
end

type Decoder = (Text: string) -> any
local function GetDecoder(Sockets: WebSocketService): (Decoder, 'Native' | 'Luau')
    -- Bind the codec once per shard. Older hosts keep the portable Luau path.
    local Bind: ((WebSocketService, any, any, any) -> Decoder)? = (Sockets :: any).GetJsonDecoder
    if Bind then return Bind(Sockets, Json.Null, getmetatable(Json.Array()), getmetatable(Json.Object())), 'Native' end
    return function(Text: string) return Json.Decode(Text) end, 'Luau'
end

local function Open(Token: string, Intents: number, Stats: any, Dispatch: (string, any) -> (), Report: (string) -> (),
        Shard: {number}, InitialPresence: any, Permit: Permit, Changed: () -> (), Policy: Capacity.Policy): Session
    local Id = Shard[1]
    local Sockets = app:GetService('WebSocketService')
    local Decode, DecoderName = GetDecoder(Sockets)
    Stats.GatewayDecoder = DecoderName
    local Cancel = app:GetService('HttpService'):CreateCancellationToken()
    local Session: string? = nil
    local Sequence: number? = nil
    local Endpoint = Default
    local Current: WebSocket? = nil
    local Stopped, Started = false, false
    local Attempts, LastIdentify = 0, -math.huge
    local SocketWaits = 0
    local Status = InitialPresence
    local Revision, Applied, NextUpdate = 0, 0, 0
    local Scheduled = false

    -- Only the latest presence matters. Space updates across reconnects,
    -- wake in short steps so Stop never leaves a long-running timer behind.
    local function Flush()
        Scheduled = false
        local Socket = Current
        if Stopped or not Socket or Stats.State ~= 'Ready' or Revision == Applied then return end
        local Wait = NextUpdate - os.clock()
        if Wait > 0 then
            Scheduled = true
            task.delay(math.clamp(Wait, 0.002, 0.5), Flush)
            return
        end
        local Sending = Revision
        NextUpdate = os.clock() + 4.1
        local Ok = pcall(function() Socket:SendAsync(Json.Encode({op = 3, d = Status})) end)
        if Stopped or Current ~= Socket then return end
        if Ok then Applied = Sending else Socket:Cancel() end
    end
    local function Schedule()
        if Scheduled or Revision == Applied or Stats.State ~= 'Ready' then return end
        Scheduled = true
        task.defer(Flush)
    end
    local function SetPresence(Input: any)
        assert(not Stopped, '[Discord:Gateway] Closed')
        Status = Input
        Revision += 1
        Schedule()
    end

    -- Keep Gateway voice commands ordered, with room for heartbeats and
    -- presence updates in Discord's per-connection command budget.
    local Voice: {string} = {}
    local VoiceTimes: {number} = {}
    local SendingVoice, Delayed = false, false
    local function SendVoice()
        local Socket = Current
        while Socket and Current == Socket and not Stopped and Stats.State == 'Ready' and Voice[1] do
            local Now = os.clock()
            while VoiceTimes[1] and VoiceTimes[1] + 60 <= Now do table.remove(VoiceTimes, 1) end
            if #VoiceTimes >= 96 then
                if not Delayed then Policy.Warn('VoiceRate', 97, 96, 'Queued', VoiceTimes[1] + 60 - Now, Id) end
                Delayed = true
                task.delay(0.25, SendVoice)
                return
            end
            Delayed = false
            local Frame = Voice[1]
            table.insert(VoiceTimes, Now)
            if not pcall(function() Socket:SendAsync(Frame) end) then
                if not Stopped and Current == Socket then Socket:Cancel() end
                break
            end
            table.remove(Voice, 1)
        end
        SendingVoice = false
    end
    local function ScheduleVoice()
        if not SendingVoice and Voice[1] and Stats.State == 'Ready' then
            SendingVoice = true
            task.defer(SendVoice)
        end
    end
    local function VoiceState(Guild: string, Channel: string?, Muted: boolean, Deaf: boolean): boolean
        if Stopped or Stats.State == 'Failed' then return false end
        local Maximum = if Policy.Strict then 32 else 128
        if #Voice >= Maximum then
            Policy.Warn('VoiceOperations', #Voice + 1, Maximum, 'Rejected', nil, Id)
            return false
        end
        if #Voice == 32 then Policy.Warn('VoiceOperations', 33, 32, 'Queued', nil, Id) end
        table.insert(Voice, Json.Encode({op = 4, d = {guild_id = Guild, channel_id = Channel or Json.Null,
            self_mute = Muted, self_deaf = Deaf}}))
        ScheduleVoice()
        return true
    end

    local function Forget()
        Session, Sequence, Endpoint = nil, nil, Default
    end

    local function Run(Socket: WebSocket)
        local Interval, NextBeat = 0, 0
        local Sent: number? = nil
        local function Beat()
            Sent = os.clock()
            Stats.Heartbeats += 1
            Socket:SendAsync(if Sequence then string.format('{"op":1,"d":%.0f}', Sequence) else '{"op":1,"d":null}')
        end
        -- task.delay cannot be canceled. Bound shutdown latency and make
        -- callbacks from retired sockets inert, even during a resume.
        local function Tick()
            if Stopped or Current ~= Socket then return end
            if os.clock() >= NextBeat then
                if (Sent and os.clock() - Sent >= Interval) or not pcall(Beat) then
                    Socket:Cancel()
                    return
                end
                NextBeat = os.clock() + Interval
            end
            task.delay(math.clamp(NextBeat - os.clock(), 0.002, 0.5), Tick)
        end
        local Receive = Socket.ReceiveAsync
        local ReceiveJson: ((WebSocket, Decoder) -> any)? =
            if DecoderName == 'Native' then (Socket :: any).ReceiveJsonAsync else nil
        while not Stopped do
            local Packet: any
            if ReceiveJson then
                Packet = ReceiveJson(Socket, Decode)
                if Packet == nil then return end
            else
                local Frame = Receive(Socket)
                if not Frame then return end
                if Frame.Binary then error('Binary') end
                Packet = Decode(Frame.Data)
            end
            local Op, Data = Packet.op, Packet.d
            if Op == 10 and Interval == 0 then
                Interval = Data.heartbeat_interval / 1000
                assert(Interval >= 0.01 and Interval <= 120)
                NextBeat = os.clock() + math.random() * Interval
                if Session and Sequence then
                    Socket:SendAsync(Json.Encode({op = 6, d = {token = Token, session_id = Session, seq = Sequence}}))
                else
                    Permit.Identify(Id)
                    LastIdentify = os.clock()
                    local Sending = Revision
                    Socket:SendAsync(Json.Encode({op = 2, d = {token = Token, intents = Intents,
                        shard = Shard, presence = Status,
                        properties = {os = 'LUI', browser = 'LuiDiscord', device = 'LuiDiscord'}}}))
                    Applied = Sending
                end
                Tick()
            elseif Interval == 0 then
                error('MissingHello')
            elseif Op == 11 then
                if Sent then Stats.PingMs = (os.clock() - Sent) * 1000 end
                Stats.Acks += 1
                Sent = nil
            elseif Op == 1 then
                Beat()
            elseif Op == 7 then
                return
            elseif Op == 9 then
                if Data ~= true then Forget() end
                return
            elseif Op == 0 then
                assert(type(Packet.s) == 'number' and Packet.s >= 0 and Packet.s < 2^53 and Packet.s % 1 == 0
                    and type(Packet.t) == 'string')
                Sequence = Packet.s
                if Packet.t == 'READY' then
                    assert(type(Data.session_id) == 'string' and #Data.session_id > 0)
                    if Data.shard then assert(Data.shard[1] == Id and Data.shard[2] == Shard[2]) end
                    Session = Data.session_id
                    Endpoint = ResumeUrl(Data.resume_gateway_url)
                    Attempts = 0
                    Stats.State = 'Ready'
                    Schedule()
                    ScheduleVoice()
                elseif Packet.t == 'RESUMED' then
                    Attempts = 0
                    Stats.Resumes += 1
                    Stats.State = 'Ready'
                    Schedule()
                    ScheduleVoice()
                end
                Stats.Events += 1
                Dispatch(Packet.t, Data)
            end
        end
    end

    local function Connect()
        if Stopped then return end
        if not Session then
            local Wait = Permit.Reserve(Id)
            if Wait > 0 then
                if Stats.State ~= 'Waiting' then Stats.State = 'Waiting'; Changed() end
                task.delay(math.clamp(Wait, 0.002, 0.5), Connect)
                return
            end
        end
        Stats.State = 'Connecting'
        Changed()
        local Ok, Failure = pcall(function()
            local Socket = Sockets:ConnectAsync(Endpoint .. '/?v=10&encoding=json',
                {ConnectTimeoutMs = 10000, IdleTimeoutMs = 90000, CloseTimeoutMs = 1000, CancellationToken = Cancel})
            if Stopped then Socket:Cancel(); return end
            SocketWaits = 0
            Current = Socket
            Run(Socket)
        end)
        Permit.Release(Id)
        local Old = Current
        Current = nil
        local Code = if Old then Old.CloseCode else nil
        if Old and Old.State == 'Open' then Old:Cancel() end
        if Stopped then return end
        if not Ok and not Old and type(Failure) == 'string' and string.find(Failure, '[LUI:WebSocket] ResourceExhausted', 1, true) then
            -- LUI may still be retiring the previous socket. No IDENTIFY
            -- was sent. Keep any resume state and put the permit back.
            Stats.State = 'Waiting'
            Changed()
            SocketWaits += 1
            if SocketWaits == 1 then Policy.Warn('GatewaySocket', 1, 0, 'Queued', 0.1, Id) end
            task.delay(if SocketWaits < 50 then 0.1 else 0.5, Connect)
            return
        end
        Stats.LastCloseCode = Code
        if Code and Fatal[Code] then
            Stats.State = 'Failed'
            Changed()
            Dispatch('SHARD_DISCONNECTED', {Code = Code, WillResume = false, Fatal = true})
            Report('Gateway' .. tostring(Code))
            return
        end
        -- Exact-origin hosts may deny a regional resume URL. Recover with
        -- a fresh identify at the original endpoint instead of looping there.
        if Code == 4007 or Code == 4009 or (not Old and Endpoint ~= Default) then Forget() end
        if not Ok then Report('GatewayDisconnected') end
        Attempts += 1
        Stats.Reconnects += 1
        Stats.State = 'Reconnecting'
        Changed()
        Dispatch('SHARD_DISCONNECTED', {Code = Code, WillResume = Session ~= nil, Fatal = false})
        local Delay = math.min(30, 2 ^ math.min(Attempts - 1, 5)) + math.random()
        if not Session then Delay = math.max(Delay, LastIdentify + 5.1 - os.clock()) end
        local At = os.clock() + Delay
        local function Retry()
            if Stopped then return end
            local Remaining = At - os.clock()
            if Remaining <= 0 then Connect() else task.delay(math.clamp(Remaining, 0.002, 0.5), Retry) end
        end
        Retry()
    end

    local function Start()
        if Started or Stopped then error('[Discord:Gateway] AlreadyStartedOrClosed', 0) end
        Started = true
        task.spawn(Connect)
    end

    local function Stop()
        if Stopped then return end
        Stopped = true
        Permit.Release(Id)
        Stats.State = 'Closed'
        local Socket = Current
        if Socket and Socket.State == 'Open' then Socket:Close(1000, 'Stopped') else Cancel:Cancel() end
    end
    local Api: Session = {Start = Start, Stop = Stop, SetPresence = SetPresence, VoiceState = VoiceState}
    table.freeze(Api)
    return Api
end

return table.freeze({Open = Open, Origin = Default})
