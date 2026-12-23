--!strict
local Json = require('@Json/Json')
local Payloads = require('./Payloads')

export type Activity = {
    Name: string, Type: ('Playing' | 'Streaming' | 'Listening' | 'Watching' | 'Custom' | 'Competing')?,
    State: string?, Url: string?,
}
export type Options = {
    Status: ('Online' | 'Idle' | 'DoNotDisturb' | 'Invisible' | 'Offline')?,
    Activities: {Activity}?, Afk: boolean?, Since: number?,
}

local States: {[string]: string} = {Online = 'online', Idle = 'idle', DoNotDisturb = 'dnd', Invisible = 'invisible', Offline = 'offline'}
local Types: {[string]: number} = {Playing = 0, Streaming = 1, Listening = 2, Watching = 3, Custom = 4, Competing = 5}
table.freeze(States)
table.freeze(Types)

local function Encode(Input: Options): any
    local Status = assert(States[Input.Status or 'Online'], '[Discord:Presence] InvalidStatus')
    local Since = Input.Since
    assert(not Since or (Since >= 0 and Since < 2^53 and Since % 1 == 0 and Status == 'idle'), '[Discord:Presence] InvalidSince')
    local Activities = Json.Array()
    if Input.Activities then
        Payloads.Array(Input.Activities, 0, 5)
        for _, Item in Input.Activities do
            local Kind = assert(Types[Item.Type or 'Playing'], '[Discord:Presence] InvalidActivity')
            local Url = Item.Url
            if Kind == 1 then
                assert(Url and (string.match(Url, '^https://twitch%.tv/%S+$') or string.match(Url, '^https://youtube%.com/%S+$')),
                    '[Discord:Presence] InvalidStreamingUrl')
                Payloads.Text(Url, 512)
            else
                assert(not Url, '[Discord:Presence] UnexpectedUrl')
            end
            local State = if Item.State then Payloads.Text(Item.State, 128) else nil
            if Kind == 4 and not State then State = Item.Name end
            table.insert(Activities, {type = Kind, name = Payloads.Text(Item.Name, 128), state = State, url = Url})
        end
    end
    local Value = {status = Status, activities = Activities, afk = Input.Afk == true,
        since = if Status == 'idle' then Since or os.time() * 1000 else Json.Null}
    assert(#Json.Encode(Value) <= 3000, '[Discord:Presence] TooLarge')
    return Value
end

local function Shard(Id: number?, Count: number?): {number}?
    if Id == nil and Count == nil then return nil end
    assert(Id and Count and Id >= 0 and Id < Count and Count <= 2147483647 and Count % 1 == 0 and Id % 1 == 0,
        '[Discord:Gateway] InvalidShard')
    return {Id, Count}
end

return table.freeze({Encode = Encode, Shard = Shard})
