--!strict
local Json = require('@Json/Json')
local Clock = app:GetService('PerformanceService')
local Packets: {string} = {} -- FIXTURES
local UseHostDecoder = true -- USE_HOST_DECODER
local Sockets = app:GetService('WebSocketService')
local Bind: ((WebSocketService, any, any, any) -> (string) -> any)? = (Sockets :: any).GetJsonDecoder
if not UseHostDecoder then Bind = nil end
local function Portable(Text: string): any
    return Json.Decode(Text)
end
local Decode: (string) -> any = if Bind
    then Bind(Sockets, Json.Null, getmetatable(Json.Array()), getmetatable(Json.Object()))
    else Portable
local Current = 1
local Iterations = 16
local Round = 0
local Samples: {number} = {}

local function Next()
    local Input = Packets[Current]
    local Start = Clock:GetTime()
    for _ = 1, Iterations do
        local Packet = Decode(Input)
        assert(Packet.d.content == 'Payload' and Packet.d.id == '10000' and Packet.s == 10002)
    end
    local Us = (Clock:GetTime() - Start) * 1000 / Iterations
    Round += 1
    if Round > 8 then table.insert(Samples, Us) end
    if Round == 109 then
        table.sort(Samples)
        print(string.format('[Bench:Decode] %d %d %.3f %.3f %s', Current, #Input, Samples[51], Samples[96],
            if Bind then 'Native' else 'Luau'))
        Round, Current = 0, Current + 1
        table.clear(Samples)
    end
    if Current <= #Packets then task.defer(Next) end
end
task.defer(Next)
