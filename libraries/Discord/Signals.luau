--!strict
local Capacity = require('./Capacity')
export type Connection = {Disconnect: (Self: Connection) -> ()}
export type Signal<T> = {
    Connect: (Self: Signal<T>, Listener: (T) -> ()) -> Connection,
    Once: (Self: Signal<T>, Listener: (T) -> ()) -> Connection,
}
type Handler = (any) -> ()

local function Open(Stats: any, After: () -> (), Policy: Capacity.Policy)
    local Pending, Closed, Overloaded = 0, false, false
    local Maximum = if Policy.Strict then 64 else 256
    local Diagnostics = 0
    local Clear: {() -> ()} = {}
    local Report: (string) -> ()

    local function Signal(IsError: boolean?, Diagnostic: boolean?)
        local Listeners: {any} = {}
        local function Subscribe(Listener: Handler, Once: boolean)
            assert(not Closed and type(Listener) == 'function', '[Discord:Signal] InvalidSubscription')
            Policy.Admit('Listeners', #Listeners, #Listeners + 1, 32, 1024, '[Discord:Signal] TooManyListeners')
            local Entry: any = {Call = Listener, Connected = true, Once = Once}
            local Next = table.clone(Listeners)
            table.insert(Next, Entry)
            Listeners = Next
            local function Disconnect()
                if not Entry.Connected then return end
                Entry.Connected = false
                local Copy = table.clone(Listeners)
                table.remove(Copy, table.find(Copy, Entry))
                Listeners = Copy
            end
            Entry.Disconnect = Disconnect
            return table.freeze({Disconnect = Disconnect})
        end
        table.insert(Clear, function()
            for _, Entry in Listeners do Entry.Connected = false end
            Listeners = {}
        end)

        local function Deliver(Call: Handler, Value: any)
            if not pcall(Call, Value) then
                Stats.HandlerErrors += 1
                if not IsError then Report('ListenerFailed') end
            end
        end
        local function Fire(Value: any, Route: any?)
            if Closed or (#Listeners == 0 and not Route) then return end
            if Diagnostic then
                if Diagnostics >= 32 then Stats.Dropped += 1; return end
                Diagnostics += 1
            elseif Pending >= Maximum then
                Stats.Dropped += 1
                if not Overloaded then
                    Overloaded = true
                    Policy.Warn('EventBacklog', Pending + 1, Maximum, 'Dropped', nil, nil)
                end
                return
            else
                Pending += 1
                if Pending == 65 and not IsError then
                    Policy.Warn('EventBacklog', Pending, 64, 'Accepted', nil, nil)
                end
            end
            -- Snapshot by reference. Only subscriptions and disconnections copy.
            local Snapshot = Listeners
            task.defer(function()
                if Route and Route.Connected and not Closed then Deliver(Route.Call, Value) end
                for _, Entry in Snapshot do
                    if Entry.Connected and not Closed then
                        if Entry.Once then Entry.Disconnect() end
                        Deliver(Entry.Call, Value)
                    end
                end
                if Diagnostic then Diagnostics -= 1
                else Pending -= 1; Overloaded = false end
                if not Closed and Stats.Pending > 0 then After() end
            end)
        end
        local Public = {
            Connect = function(_: any, Listener: Handler) return Subscribe(Listener, false) end,
            Once = function(_: any, Listener: Handler) return Subscribe(Listener, true) end,
        }
        return table.freeze(Public), Fire, function() return #Listeners > 0 end
    end
    local Errors, OnError = Signal(true)
    Report = function(Code: string) OnError(Code, nil) end
    local function Close()
        Closed = true
        for _, Reset in Clear do Reset() end
        table.clear(Clear)
    end
    return Signal, Errors, Report, Close
end

return table.freeze({Open = Open})
