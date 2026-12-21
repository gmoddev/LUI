"""Derive native qualification fixtures from the unchanged public examples."""
import argparse
import hashlib
import json
from pathlib import Path

Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument('--output', required=True, type=Path)
Options = Parser.parse_args()
Root = Path(__file__).resolve().parents[2]
Options.output.mkdir(parents=True, exist_ok=False)
Scroll = '''
local QualificationWindow = app:GetService('WindowService'):GetWindows()[1]
for _, Item in QualificationWindow:GetDescendants() do
    if Item.ClassName == 'ScrollingFrame' then
        local Scrolling = Item :: ScrollingFrame
        Scrolling.CanvasPosition = Vector2.new(0, 1e6)
    end
end
'''
Reset = '''
local QualificationWindow = app:GetService('WindowService'):GetWindows()[1]
local function FindOverride(): TextButton
    for _, Item in QualificationWindow:GetDescendants() do
        if Item.Name == 'Override' and Item.ClassName == 'TextButton' then return Item :: TextButton end
    end
    error('Missing qualification override')
end
local Override = FindOverride()
assert(Override.CornerRadius == 0 and Override.BorderSizePixel == 2)
local Count = #QualificationWindow:GetDescendants()
local Mode = QualificationWindow.ColorMode
assert(not pcall(function() QualificationWindow.ColorMode = 'InvalidQualificationMode' end))
assert(QualificationWindow.ColorMode == Mode)
assert(not pcall(function() Override.CornerRadius = math.huge end))
assert(Override.CornerRadius == 0)
local Theme = app:GetService('ThemeService')
assert(Theme:GetWindowTheme(QualificationWindow) == nil)
assert(not pcall(function() Theme:SetWindowTheme(QualificationWindow, {
    Version=1, Light={Accent=Color3.fromRGB(120,160,200), InvalidQualificationRole=Color3.new(0,0,0)}
}) end))
assert(Theme:GetWindowTheme(QualificationWindow) == nil)
QualificationWindow.AppearanceProfile = 'Native'
Override:ResetStyle('CornerRadius')
Override:ResetStyle('BorderSizePixel')
Override:ResetStyle('BorderColor3')
Override.Text = 'Theme / native defaults restored'
assert(#QualificationWindow:GetDescendants() == Count)
assert(Override.Parent and Override.Name == 'Override')
print('[LUI:AppearanceQualification] Explicit zero, invalid-set atomicity and reset passed')
'''
Entries = []
for Name, Relative, Added in [
    ('GalleryLower', 'examples/gallery/Main.luau', Scroll),
    ('GalleryResetLower', 'examples/gallery/Main.luau', Reset + Scroll),
    ('SettingsLower', 'examples/settings/Main.luau', Scroll),
]:
    Base = (Root / Relative).read_bytes()
    Data = Base + Added.encode('utf-8')
    (Options.output / (Name + '.luau')).write_bytes(Data)
    Entries.append({'Name': Name, 'Base': Relative, 'BaseSha256': hashlib.sha256(Base).hexdigest(),
                    'FixtureSha256': hashlib.sha256(Data).hexdigest(), 'PublicApiOnly': True,
                    'Scope': 'Native lower-content and reset/validation checks; not a real input, IME or human AT claim'})
(Options.output / 'Inputs.json').write_text(json.dumps(Entries, indent=2))
print('[LUI:AppearanceQualification] Three derived fixtures prepared; public examples unchanged')
