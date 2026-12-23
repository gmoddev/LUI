--!strict
local Json = require('@Json/Json')
local Payloads = require('./Payloads')
local Permissions = require('./Permissions')

export type Choice = {Name: string, Value: string | number}
export type OptionKind = 'Subcommand' | 'Group' | 'String' | 'Integer' | 'Boolean' | 'User'
    | 'Channel' | 'Role' | 'Mentionable' | 'Number' | 'Attachment'
export type Option = {
    Name: string, Description: string, Type: OptionKind, Required: boolean?, Options: {Option}?,
    Choices: {Choice}?, Autocomplete: boolean?, Min: number?, Max: number?,
}
export type Definition = {
    Name: string, Type: ('ChatInput' | 'User' | 'Message')?, Description: string?, Options: {Option}?,
    DefaultMemberPermissions: string?, Nsfw: boolean?,
}

local Commands = {}
local Types: {[string]: number} = {Subcommand = 1, Group = 2, String = 3, Integer = 4, Boolean = 5, User = 6,
    Channel = 7, Role = 8, Mentionable = 9, Number = 10, Attachment = 11}
table.freeze(Types)

local function Name(Value: string): string
    Payloads.Text(Value, 32)
    -- Reject invalid ASCII here. Discord validates the Unicode name rules.
    assert(string.match(Value, '^[a-z0-9_%-\128-\255]+$'), '[Discord:Command] InvalidName')
    return Value
end

function Commands.Choices(Values: {Choice}, Kind: number?): {any}
    Payloads.Array(Values, 0, 25)
    local Result = Json.Array()
    for _, Input in Values do
        local Value = Input.Value
        if type(Value) == 'string' then
            assert(Kind == nil or Kind == 3, '[Discord:Command] ExpectedNumber')
            Payloads.Text(Value, 100)
        else
            assert(Kind ~= 3 and math.abs(Value) <= 2^53 and (Kind ~= 4 or Value % 1 == 0),
                '[Discord:Command] InvalidChoice')
        end
        table.insert(Result, {name = Payloads.Text(Input.Name, 100), value = Value})
    end
    return Result
end

local function Options(Values: {Option}, Parent: number): {any}
    Payloads.Array(Values, if Parent == 2 then 1 else 0, 25)
    local Result = Json.Array()
    local Seen: {[string]: boolean} = {}
    local Optional, Nested = false, nil :: boolean?
    for _, Input in Values do
        local Key, Kind = Name(Input.Name), assert(Types[Input.Type], '[Discord:Command] InvalidType')
        assert(not Seen[Key], '[Discord:Command] DuplicateOption')
        Seen[Key] = true
        local Item: any = {name = Key, description = Payloads.Text(Input.Description, 100), type = Kind}
        assert(Nested == nil or Nested == (Kind <= 2), '[Discord:Command] MixedOptions')
        Nested = Kind <= 2
        if Kind <= 2 then
            assert(Parent == 0 or (Parent == 2 and Kind == 1), '[Discord:Command] InvalidNesting')
            assert(not Input.Required and not Input.Autocomplete and not Input.Choices and not Input.Min and not Input.Max,
                '[Discord:Command] InvalidSubcommand')
            Item.options = Options(Input.Options or {}, Kind)
        else
            assert(Parent ~= 2 and not Input.Options, '[Discord:Command] InvalidNesting')
            assert(not Optional or not Input.Required, '[Discord:Command] RequiredAfterOptional')
            if not Input.Required then Optional = true end
            Item.required = Input.Required
            if Input.Autocomplete or Input.Choices or Input.Min or Input.Max then
                assert(Kind == 3 or Kind == 4 or Kind == 10, '[Discord:Command] UnsupportedOptions')
                assert(not (Input.Autocomplete and Input.Choices), '[Discord:Command] ConflictingChoices')
                Item.autocomplete = Input.Autocomplete
                if Input.Choices then Item.choices = Commands.Choices(Input.Choices, Kind) end
                local Min, Max = Input.Min, Input.Max
                assert(not Min or not Max or Min <= Max, '[Discord:Command] ReversedRange')
                if Kind == 3 then
                    assert(not Min or (Min >= 0 and Min % 1 == 0 and Min <= 6000), '[Discord:Command] InvalidMin')
                    assert(not Max or (Max >= 1 and Max % 1 == 0 and Max <= 6000), '[Discord:Command] InvalidMax')
                    Item.min_length, Item.max_length = Min, Max
                else
                    assert((not Min or math.abs(Min) <= 2^53) and (not Max or math.abs(Max) <= 2^53),
                        '[Discord:Command] InvalidRange')
                    assert(Kind ~= 4 or ((not Min or Min % 1 == 0) and (not Max or Max % 1 == 0)),
                        '[Discord:Command] InvalidInteger')
                    Item.min_value, Item.max_value = Min, Max
                end
            end
        end
        table.insert(Result, Item)
    end
    return Result
end

function Commands.Encode(Input: Definition): any
    local Permission = Input.DefaultMemberPermissions
    if Permission then Permission = Permissions.Validate(Permission) end
    if Input.Type and Input.Type ~= 'ChatInput' then
        assert((Input.Type == 'User' or Input.Type == 'Message') and not Input.Options and not Input.Description,
            '[Discord:Command] InvalidContextCommand')
        return {type = if Input.Type == 'User' then 2 else 3, name = Payloads.Text(Input.Name, 32),
            default_member_permissions = Permission, nsfw = Input.Nsfw}
    end
    return {type = 1, name = Name(Input.Name), description = Payloads.Text(Input.Description or '', 100),
        options = Options(Input.Options or {}, 0), default_member_permissions = Permission, nsfw = Input.Nsfw}
end

return table.freeze(Commands)
