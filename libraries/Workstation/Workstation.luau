--!strict
local Json = require("@Json/Json")

export type Completion = (Value: any?, Handle: NativeHandle?, Error: string?) -> ()
local Empty = buffer.fromstring("{}")
local function Finish(Complete: Completion): (buffer?, NativeHandle?, string?) -> ()
    return function(Data: buffer?, Handle: NativeHandle?, Error: string?)
        Complete(if Data then Json.Decode(buffer.tostring(Data)) else nil, Handle, Error)
    end
end

local Workstation = {}
function Workstation.Inspect(Context: NativeHandle, Complete: Completion): NativeRequest
    return app:GetService("Workstation"):Inspect(Empty, Context, Finish(Complete))
end
function Workstation.CaptureOutput(Context: NativeHandle, Complete: Completion): NativeRequest
    return app:GetService("Workstation"):CaptureOutput(Empty, Context, Finish(Complete))
end
function Workstation.BeginAuthorityChange(Complete: Completion): NativeRequest
    return app:GetService("Workstation"):BeginAuthorityChange(Empty, nil, Finish(Complete))
end
function Workstation.CompleteAuthorityChange(Change: NativeHandle, Complete: Completion): NativeRequest
    return app:GetService("Workstation"):CompleteAuthorityChange(Empty, Change, Finish(Complete))
end
function Workstation.ObserveRelease(Context: NativeHandle, Complete: Completion): NativeRequest
    return app:GetService("Workstation"):ObserveRelease(Empty, Context, Finish(Complete))
end
function Workstation.Stats(Complete: Completion): NativeRequest
    return app:GetService("Workstation"):Stats(Empty, nil, Finish(Complete))
end
return table.freeze(Workstation)
