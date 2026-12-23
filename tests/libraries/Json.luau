--!strict
local Json = require("@Json/Json")
local function Reject(Callback: () -> any, Code: string?)
    local Ok, Error = pcall(Callback)
    assert(not Ok)
    if Code then assert(Error == "[LUI:Json] " .. Code) end
    assert(not string.find(tostring(Error), "SENSITIVE_RESPONSE_CANARY", 1, true))
end
assert(Json.Encode(-0.0) == "-0.0" and 1 / Json.Decode("-0.0") < 0)
assert(Json.Version == "0.1.0")
assert(#Json.RequiredCapabilities == 0 and table.isfrozen(Json.RequiredCapabilities))
assert(Json.Encode(Json.Array()) == "[]" and Json.Encode(Json.Object()) == "{}")
assert(Json.Encode(Json.Decode("[]")) == "[]" and Json.Encode(Json.Decode("{}")) == "{}")
assert(Json.Encode({B = 2, A = 1}) == '{"A":1,"B":2}')
assert(Json.Decode("null") == Json.Null and Json.Encode(Json.Null) == "null")
assert(Json.Decode("false") == false and Json.Decode("true") == true)
assert(Json.Decode(" \n\t\r[-0,1.5,2e2,-3E-2] ")[3] == 200)
local Text = "\0\b\f\n\r\t\"\\/" .. utf8.char(0x20ac, 0x1f642)
assert(Json.Decode(Json.Encode(Text)) == Text)
assert(Json.Decode('"\\u20ac\\ud83d\\ude42"') == utf8.char(0x20ac, 0x1f642))
assert(Json.Decode('"\\u0000"') == "\0")
for Byte = 0, 31 do
    local Raw = '"prefix' .. string.char(Byte) .. 'suffix"'
    Reject(function() return Json.Decode(Raw) end, "InvalidJson")
end
local Prefix = string.rep("ABC", 1024) .. utf8.char(0x1f642)
assert(Json.Decode('"' .. Prefix .. '\\nend"') == Prefix .. "\nend")
assert(Json.Decode('"' .. Prefix .. '"') == Prefix)
local function Compare(Input: string)
    local FastOk, Fast = pcall(Json.Decode, Input, nil, nil)
    local SlowOk, Slow = pcall(Json.Decode, Input, nil, function() end)
    assert(FastOk == SlowOk)
    if FastOk then assert(Json.Encode(Fast) == Json.Encode(Slow)) else assert(Fast == Slow) end
end
-- The native UTF-8 predicate and fast string scanner must agree with the
-- cooperative decoder on escaped boundaries, raw controls and truncated input.
for Byte = 0, 255 do
    local Value = string.char(Byte)
    Compare('"a\\tb' .. Value .. '末"')
    Compare('"' .. Value .. '\128\128"')
    Compare('{"a\\n": "' .. Value .. '\\u1234", "b": null}')
    if Byte < 128 then
        local Text = Value .. "𝄞" .. string.rep('\\"', Byte % 16) .. "\0"
        assert(Json.Decode(Json.Encode(Text)) == Text)
    end
end
for _, Value in {'\\', '\\uD83D\\uDE80', '\\t\\r\\n', '\\u0022', utf8.char(0x10ffff), 'Ω', '行'} do
    Compare('"\\"' .. Value .. Prefix .. '"')
    Compare('"' .. string.rep(Value, 300) .. '"')
    Compare('"\\"' .. Value .. Prefix)
end
-- Exercise compact input, escaped delimiters, repeated escapes and raw
-- controls after a long prefix. A literal tab is valid only between tokens.
for _, Size in {0, 200, 256, 4096} do
    local Start = '{"padding":"' .. string.rep('p', Size) .. '",'
    for _, Tail in {
        '"key":"a\\"b","b":"\\u0000","z":"\\\\", "end": "yes"}',
        '"x":0, "neg": -12345, "n":-15.5e3,"p":10E-3,"1":true,"2":false,"3":null}',
        '"x":1, "\\u0078":2}', '"x": 1e}', '"x": 1.}', '"x": 01}', '"x": -0}',
        '"x": "\\uffff", "bad": "\\ud800"}', '"x": "bad\\', '"x": "\\\\"" }',
        '"x": [0,1,\t2,3]}', '"x": 1' .. string.rep('2', 320) .. '}',
    } do
        Compare(Start .. Tail)
    end
    for Byte = 0, 31 do Compare(Start .. '"x":"y' .. string.char(Byte) .. 'z"}') end
end
-- Cross escaped quotes and backslashes repeatedly, including an escaped
-- closing quote at EOF and the non-compact scanner after a literal LF.
for _, Escape in {'\\n', '\\\\', '\\"', '\\u0061', '\\ud83d\\ude00'} do
    local Repeated = string.rep(Escape, 1024)
    Compare('{"a":"' .. Repeated .. '","b":1,"tail":"ok"}')
    Compare('[\n"' .. Repeated .. '",1,2,3]')
    Compare('"' .. Repeated .. '\\"')
end
for Value = 0, 9 do
    local Digit = tostring(Value)
    Compare('[' .. Digit .. ',{"k":' .. Digit .. '},' .. Digit .. ']')
    Compare('[' .. Digit .. '.,' .. Digit .. ']')
end
local Sample = Json.Decode('{"Name":"OK","Items":[1,true,null],"Empty":{},"Array":[]}')
assert(Sample.Name == "OK" and Sample.Items[3] == Json.Null)
assert(Json.Encode(Sample) == '{"Array":[],"Empty":{},"Items":[1,true,null],"Name":"OK"}')
for _, Invalid in {
    "", " ", "01", "-01", "+1", "1.", ".1", "1e", "1e+", "1e9999", "NaN", "Infinity", "0x10",
    "true false", "nullx", "[1,]", "[,1]", "{,}", '{"A":}', '{"A":1,}', "[", "{", '"',
    '"\\x41"', '"\\u123"', '"\\uZZZZ"', '"\\ud800"', '"\\udc00"', '"\\ud800\\u1234"',
    '"\n"', '"\0"', '{1:2}', '"SENSITIVE_RESPONSE_CANARY\\q"',
} do Reject(function() return Json.Decode(Invalid) end, "InvalidJson") end
Reject(function() return Json.Decode('{"A":1,"\\u0041":2}') end, "DuplicateKey")
for _, Invalid in {
    string.char(0xc0, 0xaf), string.char(0xed, 0xa0, 0x80), string.char(0xf4, 0x90, 0x80, 0x80),
    string.char(0x80), string.char(0xc2), string.char(0xf5, 0x80, 0x80, 0x80),
} do
    Reject(function() return Json.Decode('"' .. Invalid .. '"') end, "InvalidUtf8")
    Reject(function() return Json.Encode(Invalid) end, "InvalidUtf8")
end
for _, Value in { math.huge, -math.huge, 0 / 0, function() end, { [0] = 1 }, { [2] = 1 }, { [1] = 1, A = 2 } } do
    Reject(function() return Json.Encode(Value) end, "InvalidValue")
end
Reject(function() return Json.Encode(nil) end, "InvalidValue")
Reject(function() return Json.Array("SENSITIVE_RESPONSE_CANARY" :: any) end, "InvalidValue")
Reject(function() return Json.Object(7 :: any) end, "InvalidValue")
Reject(function() return Json.Decode(7 :: any) end, "InvalidValue")
local Cycle: any = {}; Cycle.Self = Cycle
Reject(function() return Json.Encode(Cycle) end, "Cycle")
Reject(function() return Json.Encode(setmetatable({}, { __index = function() error("UNEXPECTED") end })) end, "InvalidValue")
Reject(function() return Json.Encode(Json.Array({ A = 1 } :: any)) end, "InvalidValue")
Reject(function() return Json.Encode(Json.Object({ [1] = 1 } :: any)) end, "InvalidValue")
assert(Json.Encode({1, 2, 3}) == "[1,2,3]")
local Shared = {A=1}; assert(Json.Encode({Shared, Shared}) == '[{"A":1},{"A":1}]')
assert(Json.Decode('"123"', {MaxBytes=5}) == "123")
assert(Json.Encode("123", {MaxBytes=5}) == '"123"')
Reject(function() return Json.Decode('"123"', {MaxBytes=4}) end, "LimitExceeded")
Reject(function() return Json.Encode("123", {MaxBytes=4}) end, "LimitExceeded")
assert(Json.Decode("[1]", {MaxDepth=2})[1] == 1)
assert(Json.Encode({1}, {MaxDepth=2}) == "[1]")
Reject(function() return Json.Decode("[1]", {MaxDepth=1}) end, "LimitExceeded")
Reject(function() return Json.Encode({1}, {MaxDepth=1}) end, "LimitExceeded")
assert(Json.Decode('{"A":1}', {MaxNodes=3}).A == 1)
assert(Json.Encode({A=1}, {MaxNodes=3}) == '{"A":1}')
Reject(function() return Json.Decode('{"A":1}', {MaxNodes=2}) end, "LimitExceeded")
Reject(function() return Json.Encode({A=1}, {MaxNodes=2}) end, "LimitExceeded")
for _, Options in { {MaxBytes=0}, {MaxDepth=65}, {MaxNodes=100001}, {MaxBytes=1.5}, {MaxDepth=0/0}, {Other=1} } do
    Reject(function() return Json.Decode("null", Options :: any) end, "InvalidOptions")
    Reject(function() return Json.Encode(Json.Null, Options :: any) end, "InvalidOptions")
end
local Boundary = string.rep("a", 1048574)
assert(#Json.Encode(Boundary) == 1048576)
assert(#Json.Decode('"' .. Boundary .. '"') == 1048574)
Reject(function() return Json.Encode(Boundary .. "a") end, "LimitExceeded")
Reject(function() return Json.Decode('"' .. Boundary .. 'a"') end, "LimitExceeded")
local Deep = string.rep("[", 63) .. "0" .. string.rep("]", 63)
assert(Json.Decode(Deep))
Reject(function() return Json.Decode("[" .. Deep .. "]") end, "LimitExceeded")
for Index = 1, 100 do
    local Number = (Index - 50) / 7
    assert(Json.Decode(Json.Encode(Number)) == Number)
    local Source = {Number = Number, Word = "Test\n" .. tostring(Index), Items = {true, Json.Null, Index}}
    assert(Json.Encode(Json.Decode(Json.Encode(Source))) == Json.Encode(Source))
end
print("LIBRARY_JSON_PASS")
local Checkpoints = 0
local LongText = string.rep(utf8.char(0x1f642), 1000) .. string.rep(" ", 1000)
local EncodedLong = Json.Encode({Text=LongText,Items={1,2,3}})
local function DecodeInterleaved(Expected: string)
    local Result=Json.Decode(Json.Encode({Text=Expected}),nil,function()
        Checkpoints+=1;coroutine.yield()
    end)
    assert(Result.Text==Expected)
end
local First=coroutine.create(function()DecodeInterleaved(LongText)end)
local Second=coroutine.create(function()DecodeInterleaved(string.rep("other",400))end)
while coroutine.status(First)~="dead" or coroutine.status(Second)~="dead" do
    for _,Thread in {First,Second}do
        if coroutine.status(Thread)~="dead" then local Ok,Problem=coroutine.resume(Thread);assert(Ok,tostring(Problem))end
    end
end
assert(Checkpoints>10)
assert(Json.Decode(EncodedLong,nil,function()Checkpoints+=1 end).Text==LongText)
Reject(function()return Json.Decode(EncodedLong,{MaxBytes=20},function()error("must not run")end)end,"LimitExceeded")
Reject(function()return Json.Decode("null",nil,7 :: any)end,"InvalidOptions")
local Cancelled=pcall(function()Json.Decode(EncodedLong,nil,function()error("cancelled",0)end)end)
assert(not Cancelled)
local BadAfterYield='"'..string.rep("a",1000)..'\\q"'
Reject(function()return Json.Decode(BadAfterYield,nil,function()Checkpoints+=1 end)end,"InvalidJson")
print("LIBRARY_JSON_COOPERATIVE_PASS")
