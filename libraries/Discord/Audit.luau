--!strict
local Resources = require('./Resources')
local Rest = require('./Rest')
local Check = require('./Validation')

export type Options = {Action: number?, UserId: string?, Before: string?, After: string?, Limit: number?}
export type Change = {Key: string, Old: any?, New: any?}
export type Entry = {
    GuildId: string, Id: string, Action: number, UserId: string?, User: Resources.User?,
    TargetId: string?, Reason: string?, Changes: {Change},
}
export type Log = {Entries: {Entry}, Users: {[string]: Resources.User}}
export type Done = (Log?, string?) -> ()

local function Entry(GuildId: string, Data: any, Users: {[string]: Resources.User}?): Entry
    local Changes: {Change} = {}
    for _, Item in Data.changes or {} do
        local Delta: Change = {Key = Item.key, Old = Item.old_value, New = Item.new_value}
        table.insert(Changes, table.freeze(Delta) :: Change)
    end
    local Actor = Resources.Optional(Data.user_id)
    return table.freeze({
        GuildId = GuildId, Id = Data.id, Action = Data.action_type, UserId = Actor,
        User = if Users and Actor then Users[Actor] else nil, TargetId = Resources.Optional(Data.target_id),
        Reason = Resources.Optional(Data.reason), Changes = table.freeze(Changes),
    }) :: any
end

local function Fetch(Submit: Rest.Submit, GuildId: string, Options: Options?, Done: Done)
    local Input: Options = Options or {}
    assert(not (Input.Before and Input.After), '[Discord:Audit] ConflictingCursors')
    local Query = '?limit=' .. tostring(Check.Integer(Input.Limit or 50, 1, 100))
    if Input.UserId then Query ..= '&user_id=' .. Check.Id(Input.UserId) end
    if Input.Action then Query ..= '&action_type=' .. tostring(Check.Integer(Input.Action, 1, 65535)) end
    if Input.Before then Query ..= '&before=' .. Check.Id(Input.Before) end
    if Input.After then Query ..= '&after=' .. Check.Id(Input.After) end
    Submit('Guild' .. GuildId, 'GET', '/guilds/' .. Check.Id(GuildId) .. '/audit-logs' .. Query, nil, function(Data, Failure)
        if Failure then Done(nil, Failure); return end
        local Users: {[string]: Resources.User} = {}
        local Entries: {Entry} = {}
        for _, User in Data.users do Users[User.id] = Resources.User(User) end
        for _, Item in Data.audit_log_entries do table.insert(Entries, Entry(GuildId, Item, Users)) end
        Done({Entries = Entries, Users = Users}, nil)
    end)
end

return table.freeze({Entry = Entry, Fetch = Fetch})
