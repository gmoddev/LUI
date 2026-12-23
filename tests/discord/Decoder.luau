--!strict
-- A codec mismatch would change arbitrary Message.Raw content, even when the
-- application only reads a few top-level fields.
local Json = require('@Json/Json')
local Sockets = app:GetService('WebSocketService')
local Bind: ((WebSocketService, any, any, any) -> (string) -> any)? = (Sockets :: any).GetJsonDecoder
local Array, Object = getmetatable(Json.Array()), getmetatable(Json.Object())
local function Reference(Text: string): any
    return Json.Decode(Text, nil, function() end)
end
local function Portable(Text: string): any
    return Json.Decode(Text)
end
local Decode = if Bind then Bind(Sockets, Json.Null, Array, Object) else Portable
local Cases = 0
local function Compare(Text: string)
    Cases += 1
    local Ok, Expected = pcall(Reference, Text)
    local Success, Result = pcall(Decode, Text)
    assert(Ok == Success, 'Outcome mismatch at ' .. tostring(Cases))
    if Ok then
        assert(Json.Encode(Expected) == Json.Encode(Result), 'Value mismatch at ' .. tostring(Cases))
    else
        assert(Expected == Result, 'Error mismatch at ' .. tostring(Cases))
    end
end

if Bind then
    for _, Marker in {{}, table.freeze({Unexpected = 1}), table.freeze(setmetatable({}, {})), Json.Null, Object} do
        local Ok, Error = pcall(Bind, Sockets, Json.Null, Marker, Object)
        assert(not Ok and tostring(Error) == '[LUI:Json] InvalidOptions')
    end
    assert(not pcall(Decode, 123 :: any))
    local OtherNull = table.freeze({})
    local Other = Bind(Sockets, OtherNull, Array, Object)
    assert(Other('null') == OtherNull and Decode('null') == Json.Null)
end
local Start = '{"a":null,"b":[],"c":{},"d":[{"k":"123"}],"e":false,"snowflake":"18446744073709551615"}'
local One = Decode(Start)
assert(getmetatable(One) == Object and getmetatable(One.b) == Array and getmetatable(One.c) == Object)
assert(One.a == Json.Null and One.e == false and One.snowflake == '18446744073709551615')
One.d[1].k = false
assert(Decode(Start).d[1].k == '123')
for _, Text in {
    '', ' ', '0', '-0', '-0.0', '1e02', '1e-999', '1.7976931348623157e308', '5e-324',
    '1.7976931348623159e308', '18446744073709551615', '9007199254740993', '-123456789012345.7',
    '001', '0xA', '-.', '1.,', '1e2x', '1e-', '+3', 'NaN', '-Infinity', 'nullx', 'true false',
    '"\\u0000"', '"\\ud83d\\ude80"', '"\\uD800\\uDC00\\udbff\\udfff"', '"\\udc00"', '"\\uD800\\ud8ff"',
    '"\\uD800"', '"\\u12"', '"\\uD800\\u0zz0"', '"\\uD800\\\\uDC00"', '"\\x00"', '"\\/"', '"\\\\"',
    '["\\u0001","\\u007f","\\u0080","\\u07ff","\\u0800","\\uffff","\\u20ac","€","\\b\\t\\r\\f\\n"]',
    '{"a":null,"a":0}', '{"a":0,"\\u0061":1}', '{"a\\u0000":1,"a":2}',
    '{"\\u0061":null,"a":false}', '{"a\\u0000":0,"\\u0061\\u0000":1}',
    '{"\\ud83d\\ude80":false,"🚀":1}', '{"abz":1,"acz":2,"adz":3,"aez":4}',
    '{"abz":1,"acz":2,"adz":3,"aez":4,"a\\u0063z":null}',
    '{"\\u0061":{"a":1},"a":', '{"abz":null,"acz":"abc","abz":0}',
    '{"":false,"":true}', '{"a":1,}', '{,}', '{"x":1 "y":2}', '{"e" : }', '[,]', '[1,]', '[""]\0',
    '["\237\160\128"]', '[1]\255', '"\244\144\128\128"', '"\192\128"', '"\224\128\128"', '"a\\',
    ' \t\r\n[ true, false, null, { "a" : [ ], "b" : -0.5E+2 }, 1.5 ] ', Start,
    string.rep('{"k":', 63) .. '0' .. string.rep('}', 63),
    string.rep('[', 64) .. 'null' .. string.rep(']', 64),
    '"' .. string.rep('x', 8192) .. '\\t' .. string.rep('\\"', 256) .. '"',
} do Compare(Text) end

-- Alternate widths and nest similar keys to exercise capacity predictions.
-- All these keys have the same length and endpoints, so comparisons must
-- resolve collisions exactly even when the key is escaped.
local Fields: {string} = {}
for Index = 1, 96 do Fields[Index] = string.format('"k%03dz":%d', Index, Index) end
for _, Count in {1, 4, 8, 16, 32, 64, 2, 96, 1} do
    local Body = table.concat(Fields, ',', 1, Count)
    Compare('{"k":{"k":{' .. Body .. '}},"keys":[{},0,null]}')
    Compare('{' .. Body .. ',"k00\\u0031z":false}')
    Compare('{' .. Body .. '}')
end

-- Force field-name replacement while earlier packets are still live. The
-- escaped duplicate is deliberately invalid after the second key, so a
-- translator that defers duplicate checks until after the value will fail.
local Retained: {any} = {}
local function Rotate(Index: number)
    local Key = string.format('f%05dx', Index)
    local Payload = string.format('{"%s":[{"%s":"%s"},null,{},[]],"more":%d}', Key, Key, Key, Index)
    Compare(Payload)
    Compare(string.sub(Payload, 1, -2) .. ',"\\u0066' .. string.sub(Key, 2) .. '":')
    local Result = Decode(Payload)
    local Slot = Index % 97 + 1
    local Old = Retained[Slot]
    if Old then
        local Prior = string.format('f%05dx', Index - 97)
        assert(Old.more == Index - 97 and Old[Prior][1][Prior] == Prior)
        assert(Old[Prior][2] == Json.Null and getmetatable(Old[Prior][3]) == Object and getmetatable(Old[Prior][4]) == Array)
    end
    Retained[Slot] = Result
end

-- Test a moving quote, control byte, non-ASCII lead or escape on both sides
-- of a scanner block. One task per chunk keeps the ordinary host budget.
local Step = 0
local function Next()
    for Byte = Step, math.min(255, Step + 15) do
        for Offset = 1, 4 do Rotate(Byte * 4 + Offset) end
        for _, Padding in {0, 7, 15, 16, 17, 31, 32, 64, 128} do
            local Input = string.rep('x', Padding) .. string.char(Byte)
            Compare('{"pad":"' .. Input .. 'suffix🌐","x":true}')
            Compare('{"pad":"\\t' .. Input .. 'z\\n","x":null}')
        end
        local Source = '{"payload":[true,false,null,"🌐","a\\nb","\\ud83e\\uddea",0.001e-3]}'
        local At = Byte % #Source + 1
        Compare(string.sub(Source, 1, At) .. string.char(Byte) .. string.sub(Source, At + 1))
        Compare(string.sub(Source, 1, At))
    end
    Step += 16
    if Step <= 255 then task.defer(Next); return end
    local Limit = '"' .. string.rep('z', 1048574) .. '"'
    assert(#Decode(Limit) == 1048574)
    local Ok, Error = pcall(Decode, Limit .. ' ')
    assert(not Ok and Error == '[LUI:Json] LimitExceeded')
    if Bind then
        local LimitNodes = '[' .. string.rep('0,', 99998) .. '0]'
        assert(#Decode(LimitNodes) == 99999)
        local Within, Reason = pcall(Decode, '[0,' .. string.sub(LimitNodes, 2))
        assert(not Within and Reason == '[LUI:Json] LimitExceeded')
    end
    print(string.format('[Discord:Decoder] Passed Path=%s Comparisons=%d', if Bind then 'Native' else 'Portable', Cases))
end
task.defer(Next)
