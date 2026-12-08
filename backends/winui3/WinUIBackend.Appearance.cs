using System.Text.Json;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace Lui.WinUI;
internal sealed partial class WinUIBackend
{
    private static ushort FontWeightNumber(string? Name) => Name switch {
        "Thin"=>100,"ExtraLight"=>200,"Light"=>300,"Medium"=>500,"Semibold"=>600,
        "Bold"=>700,"ExtraBold"=>800,"Black"=>900,_=>400};

    private static Brush? AppearanceBrush(JsonElement Style, string Name, double Alpha = 1) {
        if (!Style.TryGetProperty(Name, out var Color) || Color.ValueKind != JsonValueKind.Array) return null;
        return new SolidColorBrush(Windows.UI.Color.FromArgb((byte)Math.Round(255*Alpha),
            (byte)Math.Round(255*Color[0].GetDouble()),(byte)Math.Round(255*Color[1].GetDouble()),(byte)Math.Round(255*Color[2].GetDouble())));
    }
    private static readonly string[] AppearanceStates = {"", "PointerOver", "Pressed", "Disabled", "Focused"};
    private static readonly string[] AppearanceChannels = {"Background", "Foreground", "BorderBrush"};
    private static void ClearAppearanceResources(Control Control) {
        string Prefix=Control is Button?"Button":"TextControl";
        foreach(string Channel in AppearanceChannels) foreach(string State in AppearanceStates)
            Control.Resources.Remove(Prefix+Channel+State);
        Control.ClearValue(Microsoft.UI.Xaml.Controls.Control.PaddingProperty);
        Control.ClearValue(FrameworkElement.FocusVisualPrimaryBrushProperty);
    }
    private void ApplyWindowAppearance(View Target, string Value) {
        using var Document=JsonDocument.Parse(Value);var Style=Document.RootElement;
        if(Target.Container is not {} Root) throw new InvalidOperationException("Missing appearance root");
        string? Mode=Style.GetProperty("_Mode").GetString();
        Root.RequestedTheme=Style.GetProperty("_RequestedMode").GetString()=="System"?ElementTheme.Default:Mode switch {"Light"=>ElementTheme.Light,"Dark"=>ElementTheme.Dark,_=>ElementTheme.Default};
        Root.Background=AppearanceBrush(Style,"BackgroundColor3");
        MarkPresentation();
    }
    private void ApplyAppearanceStyle(View Target, JsonElement Style) {
        bool Contrast=Style.GetProperty("HighContrast").GetBoolean();
        UIElement? Element=Target.Content??Target.Element;
        Brush? Background=Contrast?null:AppearanceBrush(Style,"BackgroundColor3",1-Style.GetProperty("BackgroundTransparency").GetDouble());
        Brush? Foreground=Contrast?null:AppearanceBrush(Style,"TextColor3");
        Brush? Border=Contrast?null:AppearanceBrush(Style,"BorderColor3");
        bool Transparent=Style.TryGetProperty("_TransparentBackground",out var TransparentValue)&&TransparentValue.GetBoolean();
        if(Transparent&&!Contrast) Background=new SolidColorBrush(Microsoft.UI.Colors.Transparent);
        if(Target.Element is {} Outer) Outer.Opacity=Style.GetProperty("Opacity").GetDouble();
        if(Target.Decoration is {} Decoration) {
            Decoration.Background=Background;Decoration.BorderBrush=Border;
            Decoration.BorderThickness=new Thickness(Style.GetProperty("BorderSizePixel").ValueKind==JsonValueKind.Number?Style.GetProperty("BorderSizePixel").GetDouble():0);
            Decoration.CornerRadius=new CornerRadius(Style.GetProperty("CornerRadius").ValueKind==JsonValueKind.Number?Style.GetProperty("CornerRadius").GetDouble():0);
        }
        void Assign(DependencyObject Object, DependencyProperty Property, string Name, Func<JsonElement,object> Convert) {
            var Value=Style.GetProperty(Name);
            if(Value.ValueKind==JsonValueKind.Null) Object.ClearValue(Property); else Object.SetValue(Property,Convert(Value));
        }
        FontFamily Family(JsonElement Value)=>new(Value.GetString() switch {"System"=>"Segoe UI","Monospace"=>"Consolas",var Name=>Name});
        if(Element is Control Control) {
            ClearAppearanceResources(Control);
            if(!Contrast && Style.TryGetProperty("_FocusColor",out var Focus) && Focus.ValueKind==JsonValueKind.Array)
                Control.FocusVisualPrimaryBrush=AppearanceBrush(Style,"_FocusColor");
            else Control.ClearValue(FrameworkElement.FocusVisualPrimaryBrushProperty);
            if(Background is null) Control.ClearValue(Microsoft.UI.Xaml.Controls.Control.BackgroundProperty);else Control.Background=Background;
            if(Foreground is null) Control.ClearValue(Microsoft.UI.Xaml.Controls.Control.ForegroundProperty);else Control.Foreground=Foreground;
            if(Border is null) Control.ClearValue(Microsoft.UI.Xaml.Controls.Control.BorderBrushProperty);else Control.BorderBrush=Border;
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.BorderThicknessProperty,"BorderSizePixel",Value=>new Thickness(Value.GetDouble()));
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.CornerRadiusProperty,"CornerRadius",Value=>new CornerRadius(Value.GetDouble()));
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.FontFamilyProperty,"FontFamily",Value=>Family(Value));
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.FontSizeProperty,"TextSize",Value=>Value.GetDouble());
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.FontWeightProperty,"FontWeight",Value=>new Windows.UI.Text.FontWeight{Weight=FontWeightNumber(Value.GetString())});
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.HorizontalContentAlignmentProperty,"TextXAlignment",Value=>Value.GetString() switch {"Center"=>HorizontalAlignment.Center,"Right"=>HorizontalAlignment.Right,_=>HorizontalAlignment.Left});
            Assign(Control,Microsoft.UI.Xaml.Controls.Control.VerticalContentAlignmentProperty,"TextYAlignment",Value=>Value.GetString() switch {"Center"=>VerticalAlignment.Center,"Bottom"=>VerticalAlignment.Bottom,_=>VerticalAlignment.Top});
            if(Style.TryGetProperty("_Padding",out var Padding)) Control.Padding=new Thickness(Padding[0].GetDouble(),Padding[1].GetDouble(),Padding[2].GetDouble(),Padding[3].GetDouble());
            if(Control is TextBox Input) {
                var Wrapped=Style.GetProperty("TextWrapped");
                if(Wrapped.ValueKind==JsonValueKind.Null) Input.ClearValue(TextBox.TextWrappingProperty);
                else Input.TextWrapping=Target.Multiline&&Wrapped.GetBoolean()?TextWrapping.Wrap:TextWrapping.NoWrap;
            }
            // Retained native template resources own pointer, pressed, disabled and
            // focused feedback. No application handlers or per-frame style writes.
            if(!Contrast && (Control is Button || Control is TextBox)) {
                string Prefix=Control is Button?"Button":"TextControl";
                var States=Style.TryGetProperty("_States",out var Resolved)?Resolved:default;
                foreach(string State in AppearanceStates) {
                    string Shared=State switch {"PointerOver"=>"Hover","Pressed"=>"Pressed","Disabled"=>"Disabled",_=>"Base"};
                    var Colors=States.ValueKind==JsonValueKind.Object?States.GetProperty(Shared):Style;
                    for(int Index=0;Index<3;Index++) {
                        string Channel=AppearanceChannels[Index];string Name=Index==0?"BackgroundColor3":Index==1?"TextColor3":"BorderColor3";
                        Brush? Brush=AppearanceBrush(Colors,Name,Index==0?1-Style.GetProperty("BackgroundTransparency").GetDouble():1);
                        if(Transparent&&Index==0&&Shared=="Base") Brush=new SolidColorBrush(Microsoft.UI.Colors.Transparent);
                        if(Brush is not null) Control.Resources[Prefix+Channel+State]=Brush;
                    }
                }
            }
        } else if(Element is TextBlock Text) {
            if(Foreground is null) Text.ClearValue(TextBlock.ForegroundProperty);else Text.Foreground=Foreground;
            Assign(Text,TextBlock.FontFamilyProperty,"FontFamily",Value=>Family(Value));
            Assign(Text,TextBlock.FontSizeProperty,"TextSize",Value=>Value.GetDouble());
            Assign(Text,TextBlock.FontWeightProperty,"FontWeight",Value=>new Windows.UI.Text.FontWeight{Weight=FontWeightNumber(Value.GetString())});
            Assign(Text,TextBlock.TextWrappingProperty,"TextWrapped",Value=>Value.GetBoolean()?TextWrapping.Wrap:TextWrapping.NoWrap);
            Assign(Text,TextBlock.TextAlignmentProperty,"TextXAlignment",Value=>Value.GetString() switch {"Center"=>TextAlignment.Center,"Right"=>TextAlignment.Right,_=>TextAlignment.Left});
            Assign(Text,FrameworkElement.VerticalAlignmentProperty,"TextYAlignment",Value=>Value.GetString() switch {"Center"=>VerticalAlignment.Center,"Bottom"=>VerticalAlignment.Bottom,_=>VerticalAlignment.Top});
        }
        Target.AppearanceApplied=true;
    }
}
