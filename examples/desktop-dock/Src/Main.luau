--!strict
local Groups = require("./Groups")
local Json = require("@Json/Json")
local Preferences = require("@LuiWorkbench/Preferences")
local Desktop = app:GetService("DesktopWindows")
type ExternalWindow = Groups.Window
type Update = {
    Revision: number,
    Status: string,
    Reset: boolean,
    Upsert: {ExternalWindow},
    Removed: {string},
}
type Row = {Button: TextButton, Run: () -> (), Seen: number, Group: string?}
type Drag = {Id: string, Pointer: number, Start: Vector2}

local Model = Groups.New()
local Windows: {[string]: ExternalWindow} = {}
local CollapsedApps: {[string]: boolean} = {}
local Rows: {[string]: Row} = {}
local Revision, Pass = 0, 0
local Status, Result = "Starting", ""
local SelectedWindow: string? = nil
local SelectedGroup = Groups.Inbox
local PendingDrag: Drag? = nil
local Settings = Preferences.New(app:GetService("StorageService"), "dock_groups")
local SettingsReady, Saving, SaveAgain = false, false, false
local Save: () -> ()

local Dock = Instance.new("Window", {Title = "Desktop Dock", Size = UDim2.fromOffset(760, 560)})
local Root = Instance.new("Frame", {Parent = Dock, Size = UDim2.fromScale(1, 1)})
local Name = Instance.new("TextBox", {Parent = Root, Position = UDim2.fromOffset(10, 10),
    Size = UDim2.new(1, -20, 0, 32), PlaceholderText = "Group name", AccessibilityLabel = "Group name"})
local Summary = Instance.new("TextLabel", {Parent = Root, Position = UDim2.fromOffset(10, 122),
    Size = UDim2.new(1, -20, 0, 46), TextXAlignment = "Left", TextWrapped = true})
local List = Instance.new("ScrollingFrame", {Parent = Root, Position = UDim2.fromOffset(10, 174),
    Size = UDim2.new(1, -20, 1, -222), AccessibilityLabel = "Window groups"})
local Footer = Instance.new("TextLabel", {Parent = Root, Position = UDim2.new(0, 10, 1, -39),
    Size = UDim2.new(1, -20, 0, 30), TextXAlignment = "Left"})

local function Label(Window: ExternalWindow): string
    return Window.Title or Window.Application or Window.Class or ("Window " .. Window.Id)
end

local function Contains(Target: Frame | TextButton, X: number, Y: number): boolean
    local Position, Size = Target.AbsolutePosition, Target.AbsoluteSize
    return X >= Position.X and X < Position.X + Size.X
        and Y >= Position.Y and Y < Position.Y + Size.Y
end

local function Render()
    Pass += 1
    local Y = 0
    local LiveApps: {string} = {}
    local AppNames: {[string]: string} = {}
    local Members: {[string]: {ExternalWindow}} = {}
    local Children: {[string]: {Groups.Group}} = {}
    local Total = 0
    for _, Group in Model.Groups do
        if not Children[Group.Parent] then Children[Group.Parent] = {} end
        table.insert(Children[Group.Parent], Group)
    end
    for _, Window in Windows do
        Total += 1
        local Id, App = Groups.Place(Model, Window)
        if not Members[Id] then Members[Id] = {} end
        table.insert(Members[Id], Window)
        if App and not AppNames[Id] then
            AppNames[Id] = App
            table.insert(LiveApps, Id)
        end
    end
    for _, Items in Members do
        table.sort(Items, function(A, B)
            local Left, Right = Label(A), Label(B)
            return if Left == Right then A.Id < B.Id else Left < Right
        end)
    end
    table.sort(LiveApps)
    for Id in CollapsedApps do
        if not AppNames[Id] then CollapsedApps[Id] = nil end
    end

    local function Put(Key: string, Text: string, Depth: number, Run: () -> (), GroupId: string?, WindowId: string?)
        local Indent = math.min(Depth, 10) * 14
        local Row = Rows[Key]
        if not Row then
            local Button = Instance.new("TextButton", {Parent = List, TextXAlignment = "Left"})
            local Created: Row = {Button = Button, Run = Run, Seen = Pass, Group = GroupId}
            Button.Activated:Connect(function() Created.Run() end)
            if WindowId then
                local Id = WindowId
                Button.InputBegan:Connect(function(Input)
                    if Input.Device == "Mouse" and Input.Button == "Left" and not Input.IsCanceled then
                        local At = Button.AbsolutePosition
                        PendingDrag = {Id = Id, Pointer = Input.PointerId,
                            Start = Vector2.new(At.X + Input.Position.X, At.Y + Input.Position.Y)}
                    end
                end)
                Button.InputEnded:Connect(function(Input)
                    if Input.Device ~= "Mouse" then return end
                    local Drag = PendingDrag
                    if not Drag or Drag.Id ~= Id or Drag.Pointer ~= Input.PointerId then return end
                    PendingDrag = nil
                    if Input.IsCanceled or Input.Button ~= "Left" or not Windows[Id] then return end
                    local At = Button.AbsolutePosition
                    local X, Y = At.X + Input.Position.X, At.Y + Input.Position.Y
                    if math.abs(Drag.Start.X - X) + math.abs(Drag.Start.Y - Y) < 6 or not Contains(List, X, Y) then return end
                    for _, Target in Rows do
                        if Target.Group ~= nil and Contains(Target.Button, X, Y) then
                            if Groups.Assign(Model, Id, Target.Group) then
                                SelectedWindow, SelectedGroup = Id, Target.Group
                                Result = "Window assigned"
                                Render()
                            end
                            return
                        end
                    end
                end)
                Button.FocusLost:Connect(function()
                    if PendingDrag and PendingDrag.Id == Id then PendingDrag = nil end
                end)
            end
            Rows[Key] = Created
            Row = Created
        end
        Row.Run, Row.Seen = Run, Pass
        if Row.Button.Text ~= Text then Row.Button.Text = Text end
        local Position = UDim2.fromOffset(Indent, Y)
        local Size = UDim2.new(1, -Indent - 4, 0, 30)
        if Row.Button.Position ~= Position then Row.Button.Position = Position end
        if Row.Button.Size ~= Size then Row.Button.Size = Size end
        Y += 32
    end

    local function PutMembers(Id: string, Depth: number)
        for _, Window in Members[Id] or {} do
            local State = if Window.Active then " · Active" elseif Window.Minimized then " · Minimized" else ""
            Put("Window:" .. Window.Id, (if SelectedWindow == Window.Id then "✓ " else "")
                .. Label(Window) .. State, Depth, function()
                SelectedWindow = Window.Id
                Result = ""
                Render()
            end, nil, Window.Id)
        end
    end

    local Counts: {[string]: number} = {}
    for I = #Model.Groups, 1, -1 do
        local Group = Model.Groups[I]
        local Count = (Counts[Group.Id] or 0) + #(Members[Group.Id] or {})
        Counts[Group.Id] = Count
        Counts[Group.Parent] = (Counts[Group.Parent] or 0) + Count
    end
    local function PutGroups(Parent: string, Depth: number)
        for _, Group in Children[Parent] or {} do
            local Prefix = if Group.Collapsed then "▸ " else "▾ "
            local Kind = if Group.Temporary then " · Temporary" else ""
            Put(Group.Id, Prefix .. (if SelectedGroup == Group.Id then "✓ " else "")
                .. Group.Name .. Kind .. " · " .. tostring(Counts[Group.Id]), Depth, function()
                if SelectedGroup == Group.Id then
                    Group.Collapsed = not Group.Collapsed
                    if not Group.Temporary then Save() end
                end
                SelectedGroup = Group.Id
                Render()
            end, Group.Id, nil)
            if not Group.Collapsed then
                PutMembers(Group.Id, Depth + 1)
                PutGroups(Group.Id, Depth + 1)
            end
        end
    end

    Put("Inbox", (if SelectedGroup == Groups.Inbox then "✓ " else "") .. "Inbox · "
        .. tostring(#(Members[Groups.Inbox] or {})), 0, function()
        SelectedGroup = Groups.Inbox
        Render()
    end, Groups.Inbox, nil)
    PutMembers(Groups.Inbox, 1)
    PutGroups(Groups.Inbox, 0)
    for _, Id in LiveApps do
        local Prefix = if CollapsedApps[Id] then "▸ " else "▾ "
        Put(Id, Prefix .. AppNames[Id] .. " · " .. tostring(#Members[Id]), 0, function()
            CollapsedApps[Id] = not CollapsedApps[Id]
            Render()
        end, nil, nil)
        if not CollapsedApps[Id] then PutMembers(Id, 1) end
    end
    for Key, Row in Rows do
        if Row.Seen ~= Pass then
            Row.Button:Destroy()
            Rows[Key] = nil
        end
    end
    List.CanvasSize = UDim2.new(1, 0, 0, Y)

    local Window = if SelectedWindow then Windows[SelectedWindow] else nil
    local Target = Model.ById[SelectedGroup]
    Summary.Text = "Group: " .. (if Target then Target.Name else "Inbox")
        .. "\nWindow: " .. (if Window then Label(Window) else "Select a window")
    local Inventory = if Status == "Available" or Status == "Partial" then
        tostring(Total) .. " windows" .. (if Status == "Partial" then " shown (partial inventory)" else "")
        elseif Status == "Denied" then "Window access requires --allow-native"
        else "Window inventory " .. string.lower(Status)
    Footer.Text = if Result == "" then Inventory else Inventory .. " · " .. Result
end

Save = function()
    if not SettingsReady then return end
    if Saving then SaveAgain = true; return end
    local Ok, Encoded = pcall(function() return Json.Encode(Groups.Save(Model), {MaxBytes = 8192}) end)
    if not Ok then Result = "Group settings exceed storage limit"; return end
    Saving = true
    Settings:Write(buffer.fromstring(Encoded), function(_, Error)
        Saving = false
        if Error then Result = "Could not save group settings"; Render() end
        if SaveAgain then SaveAgain = false; Save() end
    end)
end

local function AddAction(Title: string, Column: number, Y: number, Run: () -> ()): TextButton
    local Button = Instance.new("TextButton", {Parent = Root, Text = Title,
        Position = UDim2.new(Column / 5, 10, 0, Y), Size = UDim2.new(1 / 5, -14, 0, 30)})
    Button.Activated:Connect(Run)
    return Button
end

local function NewGroup(Parent: string, Temporary: boolean)
    if not SettingsReady then Result = "Loading group settings"; Render(); return end
    local Group = Groups.Add(Model, Name.Text, Parent, Temporary)
    if not Group then Result = "Enter a group name of 1–48 bytes (up to 48 groups)"
    else
        SelectedGroup = Group.Id
        Name.Text = ""
        Result = ""
        local Owner = Model.ById[Parent]
        if Owner then Owner.Collapsed = false end
        if not Group.Temporary then Save() end
    end
    Render()
end

AddAction("New group", 0, 48, function() NewGroup(Groups.Inbox, false) end)
AddAction("New subgroup", 1, 48, function() NewGroup(SelectedGroup, false) end)
AddAction("Temporary group", 2, 48, function() NewGroup(SelectedGroup, true) end)
AddAction("Remove group", 3, 48, function()
    if not SettingsReady then return end
    local Target = Model.ById[SelectedGroup]
    SelectedGroup = Groups.Remove(Model, SelectedGroup)
    if Target and not Target.Temporary then Save() end
    Render()
end)
local Automatic: TextButton
Automatic = AddAction("Auto grouping on", 4, 48, function()
    if not SettingsReady then return end
    Model.Automatic = not Model.Automatic
    Automatic.Text = if Model.Automatic then "Auto grouping on" else "Auto grouping off"
    Save()
    Render()
end)

AddAction("Assign to group", 0, 84, function()
    if SelectedWindow and Groups.Assign(Model, SelectedWindow, SelectedGroup) then Result = "Window assigned"
    else Result = "Select a window to assign" end
    Render()
end)
AddAction("Clear assignment", 1, 84, function()
    if SelectedWindow then Model.Manual[SelectedWindow] = nil end
    Result = ""
    Render()
end)

local function Request(Action: string)
    local Id = SelectedWindow
    if not Id or not Windows[Id] then Result = "Select a window"
    else
        local Ok, Outcome = pcall(function() return Desktop:Request(Id, Action) end)
        local Message = if Outcome == "RestoreFirst" then "Restore the window before activating it"
            elseif Outcome == "Requested" then Action .. " requested"
            elseif Outcome == "Unchanged" then "Window already in the requested state"
            else Action .. " · " .. tostring(Outcome)
        Result = if Ok then Message else "Window action unavailable"
    end
    Render()
end

AddAction("Activate", 2, 84, function() Request("Activate") end)
AddAction("Minimize", 3, 84, function() Request("Minimize") end)
AddAction("Restore", 4, 84, function() Request("Restore") end)

local function Sync()
    local Ok, Value = pcall(function(): Update
        return Json.Decode(Desktop:Read(Revision))
    end)
    if not Ok then
        Status, Result = "Unavailable", "Could not read window inventory"
        Render()
        return
    end
    local Data = Value :: Update
    local Retired: {[string]: boolean} = {}
    if Data.Reset then
        for Id in Windows do Retired[Id] = true end
        table.clear(Windows)
    end
    for _, Id in Data.Removed do
        Windows[Id] = nil
        Retired[Id] = true
    end
    for _, Window in Data.Upsert do
        Windows[Window.Id] = Window
        Retired[Window.Id] = nil
    end
    for Id in Retired do Model.Manual[Id] = nil end
    if SelectedWindow and not Windows[SelectedWindow] then SelectedWindow = nil end
    Revision, Status = Data.Revision, Data.Status
    Render()
end

local Connection = Desktop.Changed:Connect(Sync)
Dock.Destroying:Connect(function()
    Connection:Disconnect()
    Settings:Dispose()
end)
Settings:Read(function(Bytes, Error)
    SettingsReady = true
    if Bytes and buffer.len(Bytes) > 0 then
        local Ok, Saved = pcall(function() return Json.Decode(buffer.tostring(Bytes)) end)
        local Loaded = if Ok then Groups.Load(Saved) else nil
        if Loaded then
            -- The inbox selection may have been used while settings loaded.
            Loaded.Manual = Model.Manual
            Model = Loaded
            Automatic.Text = if Model.Automatic then "Auto grouping on" else "Auto grouping off"
        else Result = "Could not load group settings" end
    elseif Error and Error ~= "NotFound" then Result = "Group settings unavailable" end
    Render()
end)
Sync()
