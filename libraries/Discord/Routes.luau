--!strict
local Capacity = require('./Capacity')
local Commands = require('./Commands')
local Interactions = require('./Interactions')
local Payloads = require('./Payloads')
local Resources = require('./Resources')
local Rest = require('./Rest')
local Signals = require('./Signals')

type Handler = (Interactions.Interaction) -> ()
type Entry = {Call: Handler, Connected: boolean, Definition: any}
local function Open(Submit: Rest.Submit, Report: (string) -> (), Policy: Capacity.Policy)
    local Registry: {[string]: {[string]: Entry}} = {Command = {}, UserCommand = {}, MessageCommand = {},
        Button = {}, Select = {}, Modal = {}, Autocomplete = {}}
    local ApplicationId: string? = nil
    local Closed, Count = false, 0
    local Routes = {}
    function Routes.Ready(Key: string) ApplicationId = Resources.Id(Key) end
    function Routes.Connect(Kind: Interactions.Kind, Key: string, Call: Handler, Definition: any?): Signals.Connection
        Payloads.Text(Key, if Kind == 'Button' or Kind == 'Select' or Kind == 'Modal' then 100 else 32)
        local Entries = Registry[Kind]
        assert(not Closed and type(Call) == 'function', '[Discord:Routes] InvalidSubscription')
        assert(not Entries[Key], '[Discord:Routes] AlreadyBound')
        Policy.Admit('Routes', Count, Count + 1, 512, 4096, '[Discord:Routes] TooManyRoutes')
        local Entry = {Call = Call, Connected = true, Definition = Definition}
        Entries[Key] = Entry
        Count += 1
        return table.freeze({Disconnect = function()
            if not Entry.Connected then return end
            Entry.Connected = false
            Entries[Key] = nil
            Count -= 1
        end}) :: any
    end
    function Routes.Lookup(Value: Interactions.Interaction): Entry?
        local Entries = Registry[Value.Kind]
        local Key = Value.CustomId or Value.Name
        local Exact = Entries[Key]
        if Exact or not Value.CustomId then return Exact end
        -- A trailing colon explicitly opts a route into matching an ID namespace.
        local Namespace = string.match(Key, '^[^:]+:')
        return if Namespace then Entries[Namespace] else nil
    end
    function Routes.Any(): boolean return Count > 0 end
    local function Path(Guild: string?): (string, string)
        local App = assert(ApplicationId, '[Discord:Client] NotReady')
        if not Guild then return '/applications/' .. App .. '/commands', 'Commands' .. App end
        return '/applications/' .. App .. '/guilds/' .. Resources.Id(Guild) .. '/commands', 'Guild' .. Guild
    end
    function Routes.Create(Guild: string?, Definition: Commands.Definition, Done: Rest.Callback?)
        local Target, Lane = Path(Guild)
        Submit(Lane, 'POST', Target, Commands.Encode(Definition), Done)
    end
    function Routes.Publish(Guild: string?, Done: Rest.Callback?)
        local Target, Lane = Path(Guild)
        local Definitions: {any} = {}
        for _, Kind in {'Command', 'UserCommand', 'MessageCommand'} do
            local Start = #Definitions
            for _, Entry in Registry[Kind] do
                if Entry.Definition then table.insert(Definitions, Entry.Definition) end
            end
            assert(#Definitions - Start <= (if Kind == 'Command' then 100 else 15), '[Discord:Routes] TooManyCommands')
        end
        table.sort(Definitions, function(A: any, B: any)
            return if A.type == B.type then A.name < B.name else A.type < B.type
        end)
        -- Only upsert explicit definitions. A bulk overwrite would also delete
        -- unrelated commands registered in the same scope.
        local Results: {any} = {}
        local Index = 0
        local function NextCommand(Value: any, Failure: string?)
            if Index > 0 and not Failure then
                if type(Value) == 'table' and Value.name == Definitions[Index].name
                    and (Value.type or 1) == Definitions[Index].type then
                    table.insert(Results, Value)
                else
                    Failure = 'InvalidCommandResponse'
                end
            end
            if Failure or Index == #Definitions then
                if Done then Done(Results, Failure) elseif Failure then Report(Failure) end
                return
            end
            Index += 1
            local Ok = pcall(Submit, Lane, 'POST', Target, Definitions[Index], NextCommand)
            if not Ok then NextCommand(nil, if Closed then 'Closed' else 'CommandAdmissionFailed') end
        end
        NextCommand(nil, nil)
    end
    function Routes.Close()
        Closed, Count = true, 0
        for _, Entries in Registry do
            for _, Entry in Entries do Entry.Connected = false end
            table.clear(Entries)
        end
    end
    return table.freeze(Routes)
end

return table.freeze({Open = Open})
