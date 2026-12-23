--!strict
local Check = {}

function Check.Id(Value: string): string
    assert(type(Value) == 'string' and #Value <= 20 and string.match(Value, '^%d+$'), '[Discord:Client] InvalidId')
    return Value
end

function Check.Text(Value: string, Limit: number, AllowEmpty: boolean?): string
    assert(type(Value) == 'string' and #Value <= Limit * 4 and (AllowEmpty or #Value > 0), '[Discord:Payload] InvalidText')
    local Length = utf8.len(Value)
    assert(Length and Length <= Limit, '[Discord:Payload] InvalidText')
    return Value
end

function Check.Integer(Value: number, Min: number, Max: number): number
    assert(Value % 1 == 0 and Value >= Min and Value <= Max, '[Discord:Payload] InvalidNumber')
    return Value
end

function Check.Array(Values: {any}, Min: number, Max: number)
    local Count = #Values
    assert(Count >= Min and Count <= Max, '[Discord:Payload] InvalidCount')
    local Found = 0
    for Key in Values do
        assert(type(Key) == 'number' and Key >= 1 and Key <= Count and Key % 1 == 0, '[Discord:Payload] InvalidArray')
        Found += 1
    end
    assert(Count == Found, '[Discord:Payload] InvalidArray')
end
return table.freeze(Check)
