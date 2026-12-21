-- Stage 2 public API Gallery. Legacy.luau is the immutable Stage 0 fixture.
local Window = Instance.new("Window", {
    Name = "AppearanceGallery", Title = "LUI Gallery - appearance",
    AppearanceProfile = "Portable", Size = UDim2.fromOffset(900, 820),
})
local Canvas = Instance.new("ScrollingFrame", {
    Parent = Window, Size = UDim2.fromScale(1, 1), CanvasSize = UDim2.new(1, 0, 0, 1240),
    TypographyRole = "Body",
})
Instance.new("UIPadding", {Parent = Canvas,
    PaddingTop = UDim.new(0, 24), PaddingBottom = UDim.new(0, 24),
    PaddingLeft = UDim.new(0, 24), PaddingRight = UDim.new(0, 24)})
Instance.new("UIListLayout", {Parent = Canvas, Padding = UDim.new(0, 12)})
local Order = 0
local function Row(Name: string, Height: number)
    Order += 1
    return Instance.new("Frame", {Parent = Canvas, Name = Name, LayoutOrder = Order,
        Size = UDim2.new(1, 0, 0, Height)})
end
local function Label(Name: string, Text: string, Role: string, Height: number)
    local Parent = Row(Name .. "Row", Height)
    return Instance.new("TextLabel", {Parent = Parent, Name = Name, Text = Text, TypographyRole = Role,
        TextWrapped = true, TextXAlignment = "Left", TextYAlignment = "Top"})
end
Label("Title", "Appearance, with intent", "Title", 44)
Label("Introduction", "Switch appearance without replacing controls. Edit the input, keep a selection, then try the profile and color controls.", "Body", 56)
local Status = Label("Status", "Portable appearance · System colors · Comfortable density", "Caption", 32)
local function UpdateStatus()
    Status.Text = Window.AppearanceProfile .. " appearance · " .. Window.ColorMode .. " colors · " .. Window.Density .. " density"
end
local function Buttons(Name: string, Items: {string}, OnSelected: (string) -> ())
    local Parent = Row(Name, 44)
    for Index, Text in Items do
        local Button = Instance.new("TextButton", {Parent = Parent, Text = Text, AccessibilityLabel = Name .. " " .. Text,
            Position = UDim2.new((Index - 1) / #Items, 0, 0, 0), Size = UDim2.new(1 / #Items, -8, 1, 0)})
        Button.Activated:Connect(function() OnSelected(Text) end)
    end
end
Label("ProfileHeading", "Appearance policy", "Subtitle", 32)
Buttons("Profile", {"Legacy", "Native", "Portable"}, function(Value) Window.AppearanceProfile = Value; UpdateStatus() end)
Buttons("Color mode", {"System", "Light", "Dark"}, function(Value) Window.ColorMode = Value; UpdateStatus() end)
Buttons("Density", {"Comfortable", "Compact"}, function(Value) Window.Density = Value; UpdateStatus() end)
Label("VariantsHeading", "Buttons express intent", "Subtitle", 32)
local Variants = Row("Variants", 48)
for Index, Variant in {"Standard", "Primary", "Secondary", "Destructive", "Ghost", "Outline"} do
    local Button = Instance.new("TextButton", {Parent = Variants, Name = "Variant" .. Variant, Text = Variant, Variant = Variant,
        Position = UDim2.new((Index - 1) / 6, 0, 0, 0), Size = UDim2.new(1 / 6, -8, 1, 0)})
    Button.Activated:Connect(function() Status.Text = Variant .. " activated." end)
end
Label("States", "Native interaction states", "Subtitle", 32)
Label("StatesDescription", "Hover and press buttons, use Tab and Shift+Tab, then activate with Space or Enter. Focus is separate from hover and disabled state.", "Body", 52)
local StateRow = Row("StateExamples", 44)
Instance.new("TextButton", {Parent = StateRow, Text = "Keyboard focus", Size = UDim2.new(0.5, -8, 1, 0), Variant = "Primary"})
Instance.new("TextButton", {Parent = StateRow, Text = "Unavailable", Position = UDim2.fromScale(0.5, 0),
    Size = UDim2.new(0.5, -8, 1, 0), Variant = "Primary", Enabled = false})
local InputRow = Row("InputRow", 48)
Instance.new("TextBox", {Parent = InputRow, Name = "RetainedInput", Text = "Edit and select this synthetic text",
    AccessibilityLabel = "Appearance retention example", Size = UDim2.fromScale(1, 1)})
Label("TypographyHeading", "Semantic typography", "Subtitle", 32)
Label("Display", "Display", "Display", 52)
Label("Subtitle", "A section title", "Subtitle", 34)
Label("Body", "Body text inherits through the existing Instance tree.", "Body", 32)
local Secondary = Label("Caption", "Supporting information uses a semantic color role.", "Caption", 28)
Secondary.TextRole = "TextSecondary"
Label("Code", "127.0.0.1:8080  ·  synthetic example", "Code", 32)
Label("OverrideHeading", "Explicit overrides and reset", "Subtitle", 32)
local OverrideRow = Row("OverrideRow", 44)
local Override = Instance.new("TextButton", {Parent = OverrideRow, Name = "Override", Text = "Explicit square corners",
    CornerRadius = 0, BorderSizePixel = 2, BorderRole = "Accent", Size = UDim2.new(0.6, -8, 1, 0)})
local Reset = Instance.new("TextButton", {Parent = OverrideRow, Text = "Reset appearance", Position = UDim2.fromScale(0.6, 0),
    Size = UDim2.new(0.4, -8, 1, 0)})
Reset.Activated:Connect(function()
    Override:ResetStyle("CornerRadius")
    Override:ResetStyle("BorderSizePixel")
    Override:ResetStyle("BorderColor3")
    Override.Text = "Theme / native defaults restored"
end)
Label("Limits", "Layout baseline: row heights and canvas extent are explicit. Narrow windows and large text may clip; intrinsic measurement and automatic canvas sizing belong to Stage 3.", "Caption", 60)
Window.Visible = true
