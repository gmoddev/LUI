-- Initial Settings reference: public appearance APIs and existing layouts only.
local Window = Instance.new("Window", {Title = "Workspace preferences", Name = "SettingsReference",
    AppearanceProfile = "Portable", Size = UDim2.fromOffset(780, 760)})
local Canvas = Instance.new("ScrollingFrame", {Parent = Window, Size = UDim2.fromScale(1, 1),
    CanvasSize = UDim2.new(1, 0, 0, 880), TypographyRole = "Body"})
Instance.new("UIPadding", {Parent = Canvas, PaddingTop = UDim.new(0, 28), PaddingBottom = UDim.new(0, 28),
    PaddingLeft = UDim.new(0, 28), PaddingRight = UDim.new(0, 28)})
Instance.new("UIListLayout", {Parent = Canvas, Padding = UDim.new(0, 14)})
local Order = 0
local function Row(Name: string, Height: number)
    Order += 1
    return Instance.new("Frame", {Parent = Canvas, Name = Name, LayoutOrder = Order, Size = UDim2.new(1, 0, 0, Height)})
end
local function Text(Name: string, Content: string, Role: string, Height: number)
    return Instance.new("TextLabel", {Parent = Row(Name .. "Row", Height), Name = Name, Text = Content, TypographyRole = Role,
        TextWrapped = true, TextXAlignment = "Left", TextYAlignment = "Top"})
end
Text("Title", "Workspace preferences", "Title", 44)
local Description = Text("Description", "Choose an appearance and configure this synthetic workspace.", "Body", 44)
Description.TextRole = "TextSecondary"
Text("AppearanceHeading", "Appearance", "Subtitle", 32)
Text("ColorLabel", "Application color mode", "Body", 28)
local ModeRow = Row("ColorModes", 44)
for Index, Mode in {"System", "Light", "Dark"} do
    local Button = Instance.new("TextButton", {Parent = ModeRow, Text = Mode,
        AccessibilityLabel = Mode .. " color mode", Position = UDim2.new((Index - 1) / 3, 0, 0, 0),
        Size = UDim2.new(1 / 3, -8, 1, 0)})
    Button.Activated:Connect(function() Window.ColorMode = Mode end)
end
local Compact = Instance.new("CheckBox", {Parent = Row("Density", 40), Text = "Compact control spacing",
    AccessibilityDescription = "Explicit row dimensions remain unchanged in this layout."})
Compact.CheckedChanged:Connect(function() Window.Density = if Compact.Checked then "Compact" else "Comfortable" end)
Text("WorkspaceHeading", "Workspace", "Subtitle", 32)
Text("NameLabel", "Workspace name", "Body", 28)
local Name = Instance.new("TextBox", {Parent = Row("Name", 44), Name = "WorkspaceName",
    Text = "My workspace", AccessibilityLabel = "Workspace name", MaxLength = 80})
Text("ConnectionLabel", "Connection address", "Body", 28)
local Address = Instance.new("TextBox", {Parent = Row("Address", 44), Name = "ConnectionAddress",
    Text = "127.0.0.1:8080", AccessibilityLabel = "Connection address", MaxLength = 160})
local Notifications = Instance.new("CheckBox", {Parent = Row("Notifications", 40), Text = "Enable workspace notifications", Checked = true})
local Feedback = Text("Feedback", "Changes apply to this example session. No network connection or file write is performed.", "Caption", 52)
Feedback.TextRole = "TextSecondary"
local Actions = Row("Actions", 44)
local Save = Instance.new("TextButton", {Parent = Actions, Text = "Apply changes", Variant = "Primary", Size = UDim2.new(0.5, -8, 1, 0)})
local Reset = Instance.new("TextButton", {Parent = Actions, Text = "Restore defaults", Variant = "Secondary",
    Position = UDim2.fromScale(0.5, 0), Size = UDim2.new(0.5, -8, 1, 0)})
Save.Activated:Connect(function()
    if Name.Text == "" or Address.Text == "" then
        Feedback.Text = "Enter a workspace name and connection address."
        Feedback.TextRole = "Danger"
        if Name.Text == "" then Name:Focus() else Address:Focus() end
        return
    end
    Feedback.Text = "Preferences applied for this session."
    Feedback.TextRole = "Success"
end)
Reset.Activated:Connect(function()
    Window.ColorMode = "System"
    Compact.Checked = false
    Notifications.Checked = true
    Name.Text = "My workspace"
    Address.Text = "127.0.0.1:8080"
    Feedback.Text = "Default preferences restored for this session."
    Feedback.TextRole = "TextSecondary"
end)
local Limits = Text("Limits", "This reference uses explicit row heights and scroll extent. Content-driven sizing, wrapping layout and text-scale adaptation remain Stage 3 work.", "Caption", 56)
Limits.TextRole = "TextSecondary"
Window.Visible = true
