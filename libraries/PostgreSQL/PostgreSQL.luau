--!strict
local Json = require("@Json/Json")
local PostgreSQL = {}
PostgreSQL.Null = Json.Null
export type Parameter = { Value: string, Oid: number } | typeof(Json.Null)
export type Completion = (Result: any?, Failure: string?) -> ()
export type Transaction = {
    Query: (Self: Transaction, Sql: string, Parameters: {Parameter}, Complete: Completion) -> NativeRequest,
    Commit: (Self: Transaction, Complete: Completion) -> NativeRequest,
    Rollback: (Self: Transaction, Complete: Completion) -> NativeRequest,
    Close: (Self: Transaction) -> (),
}
export type Pool = {
    Query: (Self: Pool, Sql: string, Parameters: {Parameter}, Complete: Completion) -> NativeRequest,
    Begin: (Self: Pool, Options: {Isolation: string?, ReadOnly: boolean?}?, Complete: (Transaction?, any?, string?) -> ()) -> NativeRequest,
    GetStats: (Self: Pool, Complete: Completion) -> NativeRequest,
    Close: (Self: Pool) -> (),
}
local function Packet(Value: any): buffer
    return buffer.fromstring(Json.Encode(Value))
end
local function Decode(Bytes: buffer?, Failure: string?): (any?, string?)
    if Failure or not Bytes then return nil, Failure or "ProviderFailure" end
    local Ok, Decoded = pcall(function() return Json.Decode(buffer.tostring(Bytes)) end)
    local Result: any = Decoded
    if not Ok or type(Result) ~= "table" or type(Result.Ok) ~= "boolean" then return nil, "InvalidResult" end
    return Result, nil
end
local function QueryPacket(Sql: string, Parameters: {Parameter}): buffer
    assert(#Sql > 0 and #Sql <= 65536 and #Parameters <= 64, "[LUI:PostgreSQL] InvalidQuery")
    return Packet({Sql = Sql, Parameters = Json.Array(Parameters)})
end
local function WrapTransaction(Handle: NativeHandle, ServiceName: string): Transaction
    local Owned: NativeHandle? = Handle
    local function Invoke(Method: string, Data: buffer, Complete: Completion, Terminal: boolean): NativeRequest
        local Current = assert(Owned, "[LUI:PostgreSQL] Closed")
        if Terminal then Owned = nil end
        local function Finish(Bytes: buffer?, _Handle: NativeHandle?, Failure: string?)
            if Terminal then Current:Close() end
            local Result, Error = Decode(Bytes, Failure)
            -- Native cancellation/deadline/delivery failure cannot prove whether
            -- COMMIT reached the server. Preserve the failure channel and make
            -- uncertainty explicit; never turn it into a retry instruction.
            if Method == "Commit" and Error then
                Result = {Ok = false, Code = Error, Outcome = "Unknown", SqlState = ""}
            end
            Complete(Result, Error)
        end
        local Native = app:GetService(ServiceName)
        if Method == "TransactionQuery" then return Native:TransactionQuery(Data, Current, Finish)
        elseif Method == "Commit" then return Native:Commit(Data, Current, Finish)
        else return Native:Rollback(Data, Current, Finish) end
    end
    return table.freeze({
        Query = function(_Self: Transaction, Sql: string, Parameters: {Parameter}, Complete: Completion): NativeRequest
            return Invoke("TransactionQuery", QueryPacket(Sql, Parameters), Complete, false)
        end,
        Commit = function(_Self: Transaction, Complete: Completion): NativeRequest return Invoke("Commit", buffer.fromstring("{}"), Complete, true) end,
        Rollback = function(_Self: Transaction, Complete: Completion): NativeRequest return Invoke("Rollback", buffer.fromstring("{}"), Complete, true) end,
        Close = function(_Self: Transaction) local Current = Owned; Owned = nil; if Current then Current:Close() end end,
    }) :: Transaction
end
local function WrapPool(Handle: NativeHandle, ServiceName: string): Pool
    local Owned: NativeHandle? = Handle
    return table.freeze({
        Query = function(_Self: Pool, Sql: string, Parameters: {Parameter}, Complete: Completion): NativeRequest
            return app:GetService(ServiceName):Query(QueryPacket(Sql, Parameters), assert(Owned, "[LUI:PostgreSQL] Closed"), function(Bytes, _, Failure)
                local Result, Error = Decode(Bytes, Failure); Complete(Result, Error)
            end)
        end,
        Begin = function(_Self: Pool, Options: {Isolation: string?, ReadOnly: boolean?}?, Complete: (Transaction?, any?, string?) -> ()): NativeRequest
            return app:GetService(ServiceName):Begin(Packet(Options or Json.Object({})), assert(Owned, "[LUI:PostgreSQL] Closed"), function(Bytes, Opened, Failure)
                local Result, Error = Decode(Bytes, Failure)
                if Result and Result.Ok and Opened then Complete(WrapTransaction(Opened, ServiceName), Result, nil)
                else if Opened then Opened:Close() end; Complete(nil, Result, Error) end
            end)
        end,
        GetStats = function(_Self: Pool, Complete: Completion): NativeRequest
            return app:GetService(ServiceName):Stats(buffer.fromstring("{}"), assert(Owned, "[LUI:PostgreSQL] Closed"), function(Bytes, _, Failure)
                local Result, Error = Decode(Bytes, Failure); Complete(Result, Error)
            end)
        end,
        Close = function(_Self: Pool) local Current = Owned; Owned = nil; if Current then Current:Close() end end,
    }) :: Pool
end
function PostgreSQL.Open(Profile: string, Complete: (Pool?, string?) -> (), CapturedServiceName: string?): NativeRequest
    -- Trusted composition selects once. Pool/transaction methods retain this
    -- provider; workstation JSON never chooses a service, profile or credential.
    local ServiceName = CapturedServiceName or "PostgreSQL"
    return app:GetService(ServiceName):OpenPool(Packet({Profile = Profile}), nil, function(Bytes, Opened, Failure)
        local Result, Error = Decode(Bytes, Failure)
        if Result and Result.Ok and Opened then Complete(WrapPool(Opened, ServiceName), nil)
        else if Opened then Opened:Close() end; Complete(nil, Error or "ProviderFailure") end
    end)
end
return table.freeze(PostgreSQL)
