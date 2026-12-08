-- Existing Preview.5 APIs only. This is the legacy appearance baseline.
local Gallery = {}
Gallery.Window = Instance.new("Window", {
    Name = "GalleryWindow", Title = "LUI Gallery - appearance baseline",
    Size = UDim2.fromOffset(780, 760),
})
local Canvas = Instance.new("ScrollingFrame", {
    Parent = Gallery.Window, Name = "GalleryCanvas", Size = UDim2.fromScale(1, 1),
    CanvasSize = UDim2.new(1, 0, 0, 960),
})
Instance.new("UIPadding", {Parent = Canvas,
    PaddingTop = UDim.new(0, 20), PaddingBottom = UDim.new(0, 20),
    PaddingLeft = UDim.new(0, 20), PaddingRight = UDim.new(0, 20)})
Instance.new("UIListLayout", {Parent = Canvas, Padding = UDim.new(0, 10)})
local Order = 0
local function Label(Name, Text, Height, Size)
    Order += 1
    return Instance.new("TextLabel", {Parent = Canvas, Name = Name, Text = Text,
        LayoutOrder = Order, Size = UDim2.new(1, 0, 0, Height), TextSize = Size})
end
Label("Title", "LUI Gallery", 38, 28)
Label("Introduction", "Current native controls and explicit overrides. The left column has no authored appearance overrides.", 48, 14)
Label("Columns", "Unassigned appearance                                      Explicit appearance", 28, 14)

local function Pair<Control>(CreateControl: ({[string]: any}) -> Control, Name: string, Properties: {[string]: any}): (Control, Control)
    Order += 1
    local Row = Instance.new("Frame", {Parent = Canvas, Name = Name .. "Row",
        LayoutOrder = Order, Size = UDim2.new(1, 0, 0, 48)})
    local Controls: {Control} = {}
    for Index = 1, 2 do
        local Props: {[string]: any} = {Parent = Row, Name = Name .. (if Index == 1 then "Default" else "Explicit"),
            Position = UDim2.new(if Index == 1 then 0 else 0.5, if Index == 1 then 0 else 6, 0, 0),
            Size = UDim2.new(0.5, -6, 1, 0), AccessibilityLabel = Name}
        for Key, Value in Properties do Props[Key] = Value end
        if Index == 2 then
            Props.BackgroundColor3 = Color3.fromRGB(36, 54, 76)
            Props.TextColor3 = Color3.fromRGB(245, 248, 252)
            Props.BorderColor3 = Color3.fromRGB(108, 149, 192)
            Props.BorderSizePixel = 1
            Props.CornerRadius = 6
            Props.TextXAlignment = "Center"
            Props.TextYAlignment = "Center"
        end
        Controls[Index] = CreateControl(Props)
    end
    return Controls[1], Controls[2]
end

local function Button(Props) return Instance.new("TextButton", Props) end
local function Input(Props) return Instance.new("TextBox", Props) end
local function Check(Props) return Instance.new("CheckBox", Props) end
local function Slider(Props) return Instance.new("Slider", Props) end
local function Progress(Props) return Instance.new("ProgressBar", Props) end
Gallery.Save, Gallery.StyledSave = Pair(Button, "Save", {Text = "Save changes"})
Pair(Button, "Disabled", {Text = "Unavailable", Enabled = false})
Gallery.Input, Gallery.StyledInput = Pair(Input, "Input", {PlaceholderText = "Enter a synthetic workspace name"})
Gallery.Check, Gallery.StyledCheck = Pair(Check, "Notifications", {Text = "Enable notifications", Checked = true})
Gallery.Slider = Pair(Slider, "Level", {Minimum = 0, Maximum = 100, Value = 40})
Gallery.Progress = Pair(Progress, "Progress", {Minimum = 0, Maximum = 100, Value = 40})
Label("TypographyTitle", "Typography and wrapping", 30, 20)
Label("Body", "Body text, 14 logical units. Longer translated labels and larger fonts require manual sizing in this profile.", 48, 14)
Label("Caption", "Caption text, 12 logical units. Font weights currently support Normal and Bold.", 34, 12)
Order += 1
local Inheritance = Instance.new("Frame", {Parent = Canvas, Name = "Inheritance",
    LayoutOrder = Order, Size = UDim2.new(1, 0, 0, 42), TextSize = 18, FontWeight = "Bold"})
Instance.new("TextLabel", {Parent = Inheritance, Name = "InheritedLabel", Text = "Inherited size and weight; child getters remain nil."})
Gallery.Status = Label("Status", "Ready. Tab through controls; try editing, activation, resizing and scrolling.", 56, 14)
local Theme = app:GetService("ThemeService")
local ThemeLabel = Label("Theme", "System theme: " .. Theme.CurrentTheme, 28, 14)
Theme.ThemeChanged:Connect(function(Value) ThemeLabel.Text = "System theme: " .. Value end)
Gallery.Saves = 0
local function Save()
    Gallery.Saves += 1
    Gallery.Status.Text = "Saved synthetic workspace (" .. tostring(Gallery.Saves) .. ")."
end
Gallery.Save.Activated:Connect(Save)
Gallery.StyledSave.Activated:Connect(Save)
Gallery.Check.CheckedChanged:Connect(function()
    Gallery.Status.Text = if Gallery.Check.Checked then "Notifications enabled." else "Notifications disabled."
end)
Gallery.Slider.ValueChanged:Connect(function() Gallery.Progress.Value = Gallery.Slider.Value end)
Gallery.Window.Visible = true
