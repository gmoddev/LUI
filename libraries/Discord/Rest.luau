--!strict
local Capacity = require('./Capacity')
local Json = require('@Json/Json')
local Payloads = require('./Payloads')

export type Callback = (Result: any, Failure: string?) -> ()
export type Limits = {
    MaxConcurrent: number?, MaxPending: number?, MaxQueuedBytes: number?,
    RequestsPerSecond: number?, InteractionReserve: number?,
}
export type Settings = {
    MaxConcurrent: number, MaxPending: number, MaxQueuedBytes: number, RequestsPerSecond: number,
    InteractionReserve: number, HardMaxPending: number, HardMaxQueuedBytes: number,
}
export type Request = {
    Path: string, Method: ('GET' | 'POST' | 'PATCH' | 'PUT' | 'DELETE')?,
    Body: any?, Query: {[string]: string | boolean | number}?, Reason: string?,
}
export type Submit = (Lane: string, Method: string, Path: string, Data: any, Done: Callback?,
    Anonymous: boolean?, Files: {Payloads.File}?, Reason: string?, Form: Payloads.Form?) -> ()
type Job = {
    Lane: string, Method: string, Path: string, Body: string?,
    Done: Callback, Pool: number, Attempts: number, HostWaits: number, Anonymous: boolean, ContentType: string, Reason: string?,
}
type Lane = {First: number, Last: number, Items: {[number]: Job}, Active: boolean}
local Version = '0.5.0'
local Api = 'https://discord.com/api/v10'
local Agent = 'DiscordBot (https://github.com/gmoddev/LUI, ' .. Version .. ')'

local function Encode(Value: string): string
    return (string.gsub(Value, '[^%w_%.~%-]', function(Byte)
        return string.format('%%%02X', string.byte(Byte))
    end))
end

local function Request(Submit: Submit, Input: Request, Done: Callback?)
    local Method = Input.Method or 'GET'
    assert(Method == 'GET' or Method == 'POST' or Method == 'PATCH' or Method == 'PUT' or Method == 'DELETE',
        '[Discord:Rest] InvalidMethod')
    assert(Method ~= 'GET' or Input.Body == nil, '[Discord:Rest] GetWithBody')
    -- Treat every path component as data. Neither authority, version, headers
    -- nor credential policy can be replaced through the public interface.
    local Path = Payloads.Text(Input.Path, 2048)
    assert(string.match(Path, '^/[a-z]') and not string.find(Path, '[%z\1-\32\127\\?#%%]')
        and not string.find(Path, '//', 1, true) and string.sub(Path, -1) ~= '/', '[Discord:Rest] InvalidPath')
    local Pieces: {string} = {}
    for Part in string.gmatch(Path, '[^/]+') do
        assert(Part ~= '.' and Part ~= '..', '[Discord:Rest] InvalidPath')
        table.insert(Pieces, if string.match(Part, '^@[%w_%-]+$') then Part else Encode(Part))
    end
    Path = '/' .. table.concat(Pieces, '/')
    if Input.Query then
        local Fields: {string} = {}
        for Key, Value in Input.Query do
            assert(type(Value) == 'string' or type(Value) == 'boolean' or
                (type(Value) == 'number' and math.abs(Value) < math.huge), '[Discord:Rest] InvalidQuery')
            assert(#Fields < 64, '[Discord:Rest] TooManyFields')
            table.insert(Fields, Encode(Payloads.Text(Key, 128)) .. '=' .. Encode(Payloads.Text(tostring(Value), 2048, true)))
        end
        if #Fields > 0 then table.sort(Fields); Path ..= '?' .. table.concat(Fields, '&') end
    end
    assert(#Path <= 8000, '[Discord:Rest] PathTooLong')
    local Root, Major = Pieces[1], Pieces[2]
    local Lane = 'Raw:' .. Root
    if Root == 'channels' and Major then Lane = Major
    elseif Root == 'guilds' and Major then Lane = 'Guild' .. Major
    elseif Root == 'users' then Lane = if Major == '@me' then 'Me' else 'Users'
    elseif Root == 'webhooks' and Major then Lane = 'Webhook' .. Major
    elseif Root == 'interactions' and Major then Lane = 'Interaction' .. Major
    end
    local Anonymous = Root == 'interactions' or (Root == 'webhooks' and #Pieces >= 3)
    Submit(Lane, Method, Path, Input.Body, Done, Anonymous, nil, Input.Reason)
end

local function Settings(Options: Limits?, Policy: Capacity.Policy): Settings
    local Input: Limits = Options or {}
    local Parallel = Policy.Setting('MaxConcurrent', Input.MaxConcurrent or 8, 1, 8)
    local Pending = Policy.Setting('MaxPending', Input.MaxPending or 256, 1, 4096)
    local Bytes = Policy.Setting('MaxQueuedBytes', Input.MaxQueuedBytes or 16777216, 1, 33554432)
    local Result = {
        MaxConcurrent = Parallel, MaxPending = Pending, MaxQueuedBytes = Bytes,
        RequestsPerSecond = Policy.Setting('RequestsPerSecond', Input.RequestsPerSecond or 50, 1, 50),
        InteractionReserve = Policy.Setting('InteractionReserve', Input.InteractionReserve or math.min(1, Parallel - 1), 0, Parallel - 1),
        HardMaxPending = if Policy.Strict then Pending else 4096,
        HardMaxQueuedBytes = if Policy.Strict then Bytes else 33554432,
    }
    return Result
end

local function Open(Token: string, Stats: any, Report: (string) -> (), Options: Limits?, Policy: Capacity.Policy)
    local Limits = Settings(Options, Policy)
    local Http = app:GetService('HttpService')
    local Cancel = Http:CreateCancellationToken()
    local Lanes: {[string]: Lane} = {}
    local Runnable: {Lane} = {}
    local Reset: {[string]: number} = {}
    local Running, Regular, Wake, Closed = 0, 0, false, false
    -- Separate bot, unauthenticated webhook and interaction budgets.
    local Auth, Webhook, Interaction = 1, 2, 3
    local Global = {0, 0, 0}
    local Reserved = {0, 0, 0}
    local WarnAt = {0, 0, 0}
    local Congested = false
    local Starts: {{number}} = {{}, {}, {}}
    local Ready: {() -> ()} = {}
    -- The headless scheduler snapshots tasks once per pump. A request
    -- admitted inside a deferred event can start on that same task after
    -- every listener returns. The scheduled fallback also handles callers
    -- outside an event, and listeners that yield. Each job is claimed once.
    local function StartOne()
        if Ready[1] then
            local Begin = table.remove(Ready, 1)
            if Begin then Begin() end
        end
    end

    local function Complete(Job: Job, Result: any, Failure: string?)
        Stats.Pending -= 1
        if Job.Body then Stats.PendingBytes -= #Job.Body end
        if not pcall(Job.Done, Result, Failure) then Report('CallbackFailed') end
    end

    local function Execute(Job: Job): (any, string?)
        local Fields: {HttpHeader} = {{Name = 'User-Agent', Value = Agent}}
        if not Job.Anonymous then table.insert(Fields, {Name = 'Authorization', Value = 'Bot ' .. Token}) end
        if Job.Body then table.insert(Fields, {Name = 'Content-Type', Value = Job.ContentType}) end
        if Job.Reason then table.insert(Fields, {Name = 'X-Audit-Log-Reason', Value = Job.Reason}) end
        Stats.Requests += 1
        Job.Attempts += 1
        local Response = Http:RequestAsync({
            Url = Api .. Job.Path, Method = Job.Method, Headers = Fields, Body = Job.Body,
            TimeoutMs = 10000, CancellationToken = Cancel,
        })
        local Headers: {[string]: string} = {}
        for _, Field in Response.Headers do Headers[string.lower(Field.Name)] = Field.Value end
        local Now = os.clock()
        local After = tonumber(Headers['x-ratelimit-reset-after'])
        if Headers['x-ratelimit-remaining'] == '0' and After then Reset[Job.Lane] = math.max(Reset[Job.Lane] or 0, Now + After) end
        if Response.StatusCode == 429 then
            Stats.RateLimits += 1
            local Valid, Payload = pcall(Json.Decode, Response.Body, nil, nil)
            local Data = if Valid and type(Payload) == 'table' then Payload else {}
            local Wait = tonumber(Data.retry_after) or tonumber(Headers['retry-after']) or 1
            local Until = Now + math.max(0.05, Wait)
            if Data.global == true or Headers['x-ratelimit-global'] == 'true' then
                Global[Job.Pool] = math.max(Global[Job.Pool], Until)
            else
                Reset[Job.Lane] = math.max(Reset[Job.Lane] or 0, Until)
            end
            if Job.Attempts < 3 then
                Policy.Warn('RateLimited', Job.Attempts, 3, 'Retrying', Until - Now, nil)
                return nil, 'Retry'
            end
            Policy.Warn('RateLimited', Job.Attempts, 3, 'Rejected', Until - Now, nil)
        end
        if not Response.Success then return nil, 'Http' .. tostring(Response.StatusCode) end
        return if Response.Body == '' then nil else Json.Decode(Response.Body), nil
    end

    -- One FIFO per major resource. Only the head is eligible to run, and
    -- completing a job moves the next one to the back of the ready list.
    -- A long channel backlog never has to be rescanned for every submission.
    local function Pump()
        if Closed or Running >= Limits.MaxConcurrent then return end
        local Now = os.clock()
        for _, Times in Starts do
            while Times[1] and Times[1] + 1 <= Now do table.remove(Times, 1) end
        end
        for Key, Until in Reset do
            if Until <= Now then Reset[Key] = nil end
        end
        local NextWake = math.huge
        local Index = 1
        while Index <= #Runnable and Running < Limits.MaxConcurrent do
            local Lane = Runnable[Index]
            local Item = Lane.Items[Lane.First]
            local Pool = Item.Pool
            if Pool ~= Interaction and Regular >= Limits.MaxConcurrent - Limits.InteractionReserve then
                Index += 1
                continue
            end
            local Until = math.max(Reset[Item.Lane] or 0, Global[Pool])
            if Pool ~= Interaction and #Starts[Pool] + Reserved[Pool] >= Limits.RequestsPerSecond then
                Until = math.max(Until, (Starts[Pool][1] or Now) + 1)
                if WarnAt[Pool] <= Now then
                    WarnAt[Pool] = Now + 1
                    Policy.Warn('RequestsPerSecond', #Starts[Pool] + Reserved[Pool] + 1, Limits.RequestsPerSecond,
                        'Queued', Until - Now, nil)
                end
            end
            if Until > Now then
                NextWake = math.min(NextWake, Until)
                Index += 1
                continue
            end
            table.remove(Runnable, Index)
            Running += 1
            Stats.InFlight = Running
            Stats.PeakInFlight = math.max(Stats.PeakInFlight, Running)
            if Pool ~= Interaction then
                Regular += 1
                Reserved[Pool] += 1
            end
            Lane.Active = true
            table.insert(Ready, function()
                local Ok, Result, Failure = true, nil :: any, nil :: string?
                local At = os.clock()
                if Pool ~= Interaction then Reserved[Pool] -= 1 end
                if Closed then
                    Failure = 'Closed'
                elseif Global[Pool] > At then
                    Failure = 'Retry'
                else
                    if Pool ~= Interaction then table.insert(Starts[Pool], At) end
                    Ok, Result, Failure = pcall(Execute, Item)
                    -- The host can be shared with another HTTP client. This
                    -- specific rejection occurs before scheduling network I/O.
                    -- Never replay a write after an ambiguous transport error.
                    if not Ok and type(Result) == 'string' and string.match(Result, '%[LUI:Http%] TooManyRequests$') then
                        Stats.Requests -= 1
                        Item.Attempts -= 1
                        Item.HostWaits += 1
                        if Item.HostWaits <= 8 then
                            local Delay = math.min(0.5, 0.02 * 2 ^ (Item.HostWaits - 1))
                            Reset[Item.Lane] = os.clock() + Delay
                            if Item.HostWaits == 1 then Policy.Warn('HostBusy', Running, Limits.MaxConcurrent, 'Queued', Delay, nil) end
                            Ok, Failure = true, 'Retry'
                        else
                            Policy.Warn('HostBusy', Item.HostWaits, 8, 'Rejected', nil, nil)
                            Ok, Failure = true, 'HostBusy'
                        end
                    end
                end
                Running -= 1
                Stats.InFlight = Running
                if Pool ~= Interaction then Regular -= 1 end
                Lane.Active = false
                if Closed then
                    Complete(Item, nil, 'Closed')
                elseif Ok and Failure == 'Retry' then
                    table.insert(Runnable, Lane)
                else
                    Lane.Items[Lane.First] = nil
                    Lane.First += 1
                    if Lane.First <= Lane.Last then table.insert(Runnable, Lane)
                    else Lanes[Item.Lane] = nil end
                    if Ok then Complete(Item, Result, Failure)
                    else Complete(Item, nil, 'TransportOrDecodeFailed') end
                end
                Pump()
            end)
            task.spawn(StartOne)
        end
        if #Runnable == 0 then Congested = false end
        if NextWake < math.huge and not Wake then
            Wake = true
            task.delay(math.clamp(NextWake - Now, 0.002, 0.25), function()
                Wake = false
                Pump()
            end)
        end
    end

    local function Default(_: any, Failure: string?)
        if Failure and Failure ~= 'Closed' then Report(Failure) end
    end
    local function Submit(Lane: string, Method: string, Path: string, Data: any, Done: Callback?,
            Anonymous: boolean?, Files: {Payloads.File}?, Reason: string?, Form: Payloads.Form?)
        if Closed then error('[Discord:Rest] Closed', 0) end
        local Pending = Stats.Pending
        if Pending >= Limits.HardMaxPending then
            Policy.Warn('MaxPending', Pending + 1, Limits.HardMaxPending, 'Rejected', nil, nil)
            error('[Discord:Rest] QueueFull', 0)
        end
        local Audit = if Reason then Encode(Payloads.Text(Reason, 512)) else nil
        if Audit then assert(#Audit <= 512, '[Discord:Rest] ReasonTooLong') end
        local Body = if Data ~= nil then Json.Encode(Data, {MaxBytes = 1048576}) else nil
        local ContentType = 'application/json'
        if Form then Body, ContentType = Payloads.FormData(Form)
        elseif Body and Files then Body, ContentType = Payloads.Multipart(Body, Files) end
        local Bytes = if Body then #Body else 0
        Policy.Admit('MaxQueuedBytes', Stats.PendingBytes, Stats.PendingBytes + Bytes,
            Limits.MaxQueuedBytes, Limits.HardMaxQueuedBytes, '[Discord:Rest] QueueBytesExceeded')
        if Pending == Limits.MaxPending then Policy.Warn('MaxPending', Pending + 1, Limits.MaxPending, 'Accepted', nil, nil) end
        local Set = Lanes[Lane]
        if not Set then
            Set = {First = 1, Last = 0, Items = {}, Active = false}
            Lanes[Lane] = Set
            table.insert(Runnable, Set)
        end
        local Pool = if not Anonymous then Auth elseif string.sub(Lane, 1, 11) == 'Interaction' then Interaction else Webhook
        Set.Last += 1
        Set.Items[Set.Last] = {Lane = Lane, Method = Method, Path = Path, Body = Body, Pool = Pool,
            Done = Done or Default, Attempts = 0, HostWaits = 0, Anonymous = Anonymous == true, ContentType = ContentType, Reason = Audit}
        Stats.Pending += 1
        Stats.PendingBytes += Bytes
        Stats.PeakPending = math.max(Stats.PeakPending, Stats.Pending)
        Stats.PeakPendingBytes = math.max(Stats.PeakPendingBytes, Stats.PendingBytes)
        if Set.First == Set.Last then
            local Slots = if Pool == Interaction then Limits.MaxConcurrent else Limits.MaxConcurrent - Limits.InteractionReserve
            if Running >= Limits.MaxConcurrent or (Pool ~= Interaction and Regular >= Slots) then
                if not Congested then
                    Congested = true
                    Policy.Warn('MaxConcurrent', Slots + 1, Slots, 'Queued', nil, nil)
                end
            elseif Wake and Pool ~= Interaction and WarnAt[Pool] > os.clock()
                and #Starts[Pool] + Reserved[Pool] >= Limits.RequestsPerSecond
                and (not Starts[Pool][1] or Starts[Pool][1] + 1 > os.clock()) then
                -- A wakeup is already pending for this full start window.
                -- Avoid rescanning every waiting lane for each new channel.
                return
            else
                Pump()
            end
        end
    end

    local function Close()
        if Closed then return end
        Closed = true
        Cancel:Cancel()
        local Canceled: {Job} = {}
        for _, Lane in Lanes do
            local First = Lane.First + (if Lane.Active then 1 else 0)
            for Index = First, Lane.Last do table.insert(Canceled, Lane.Items[Index]) end
            table.clear(Lane.Items)
        end
        table.clear(Runnable)
        table.clear(Lanes)
        for _, Item in Canceled do Complete(Item, nil, 'Closed') end
    end
    return Submit, Close, StartOne, Limits
end

return table.freeze({Open = Open, Request = Request, Encode = Encode, Version = Version})
