--!strict
-- Application thresholds are advisory by default. Bounds from Discord,
-- the LUI host and the sandbox memory budget are enforced independently.
local Check = require('./Validation')

export type Action = 'Accepted' | 'Queued' | 'Clamped' | 'Rejected' | 'Dropped' | 'Retrying'
export type Warning = {
    read Code: string, read Action: Action, read Value: number, read Limit: number, read RetryAfter: number?, read ShardId: number?,
}
export type Policy = {
    read Strict: boolean,
    read Bind: (Deliver: (Warning) -> boolean) -> (),
    read Warn: (Code: string, Value: number, Limit: number, Action: Action, RetryAfter: number?, ShardId: number?) -> (),
    read Setting: (Code: string, Value: number, Min: number, Max: number) -> number,
    read Admit: (Code: string, Previous: number, Value: number, Soft: number, Hard: number, Failure: string) -> (),
}

local function Open(Stats: any, Strict: boolean): Policy
    local Listener: ((Warning) -> boolean)? = nil
    local function Bind(Deliver: (Warning) -> boolean)
        Listener = Deliver
    end
    local function Warn(Code: string, Value: number, Limit: number, Action: Action, RetryAfter: number?, ShardId: number?)
        local Notice: Warning = {Code = Code, Action = Action, Value = Value, Limit = Limit,
            RetryAfter = RetryAfter, ShardId = ShardId}
        table.freeze(Notice)
        Stats.Warnings += 1
        Stats.LastWarning = Notice
        local Send = Listener
        if not Send or not Send(Notice) then
            -- No URLs, user content or tokens. In --stdio mode inspect the
            -- Warning signal or GetStats(), since the host suppresses print.
            print(string.format('[Discord:Limits] %s %s (value %g, limit %g)', Code, Action, Value, Limit))
        end
    end
    local function Setting(Code: string, Value: number, Min: number, Max: number): number
        Check.Integer(Value, Min, if Strict then Max else 9007199254740991)
        if Value <= Max then return Value end
        -- A caller can connect to Bot.Warning immediately after CreateBot.
        task.defer(function() Warn(Code, Value, Max, 'Clamped', nil, nil) end)
        return Max
    end
    local function Admit(Code: string, Previous: number, Value: number, Soft: number, Hard: number, Failure: string)
        if Value <= Soft then return end
        if Strict or Value > Hard then
            Warn(Code, Value, if Strict then Soft else Hard, 'Rejected', nil, nil)
            error(Failure, 0)
        end
        -- Re-arm as soon as the resource drops back to or below its mark.
        if Previous <= Soft then Warn(Code, Value, Soft, 'Accepted', nil, nil) end
    end
    return table.freeze({Strict = Strict, Warn = Warn, Setting = Setting, Admit = Admit, Bind = Bind})
end

return table.freeze({Open = Open})
