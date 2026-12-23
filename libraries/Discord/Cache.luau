--!strict
-- Client-local LRU. Entries are compact immutable projections, never the
-- GUILD_CREATE packet (which can itself contain thousands of members).
export type Options = {Guilds: number?, Members: number?, Channels: number?}
type Entry = {Key: string, Value: any, Older: Entry?, Newer: Entry?}

local function Open(Max: number)
    local Map: {[string]: Entry} = {}
    local First: Entry? = nil
    local Last: Entry? = nil
    local Count = 0
    local function Unlink(Item: Entry)
        local Before, After = Item.Older, Item.Newer
        if Before then Before.Newer = After else First = After end
        if After then After.Older = Before else Last = Before end
        Item.Older, Item.Newer = nil, nil
    end
    local function Append(Item: Entry)
        Item.Older = Last
        if Last then Last.Newer = Item else First = Item end
        Last = Item
    end
    local function Get(Key: string): any
        local Item = Map[Key]
        if not Item then return nil end
        if Item ~= Last then Unlink(Item); Append(Item) end
        return Item.Value
    end
    local function Remove(Key: string)
        local Item = Map[Key]
        if not Item then return end
        Unlink(Item)
        Map[Key] = nil
        Count -= 1
    end
    local function Put(Key: string, Value: any)
        if Max == 0 then return end
        local Item = Map[Key]
        if Item then
            Item.Value = Value
            Unlink(Item)
            Append(Item)
        else
            if Count == Max and First then Remove(First.Key) end
            local New: Entry = {Key = Key, Value = Value}
            Map[Key] = New
            Append(New)
            Count += 1
        end
    end
    local function Clear(Prefix: string?)
        if Prefix then
            for Key in Map do
                if string.sub(Key, 1, #Prefix) == Prefix then Remove(Key) end
            end
        else
            table.clear(Map)
            First, Last, Count = nil, nil, 0
        end
    end
    local function RemoveWhere(Match: (string, any) -> boolean)
        for Key, Entry in Map do
            if Match(Key, Entry.Value) then Remove(Key) end
        end
    end
    return table.freeze({Get = Get, Put = Put, Remove = Remove, Clear = Clear, RemoveWhere = RemoveWhere, Enabled = Max > 0})
end

return table.freeze({Open = Open})
