# SPDX-License-Identifier: GPL-2.0-or-later
# Optional presentation only; asset validation and activation stay in setup.
# Windows PowerShell 5.1. Keep this file ASCII.
# Every launcher and setup window shares one Windows 10/11 look whose palette,
# title and spacing follow the Linux launcher (tools/linux/PortableLauncherWindow.py).
if (-not (Get-Variable -Name NHLook -Scope Script -ErrorAction Ignore)) {
    $script:NHLook = @{Ready=$false; Native=$null; Icon=$null; IconFile=$null; Root=$PSScriptRoot; Serif=$null}
}
$script:NHLookColors = @{Window='#120e0a'; Text='#efe3c4'; Title='#e2c47c'; Version='#cbb98e'; Beta='#9fc6d6';
    Button='#2e2419'; ButtonText='#f0e3c3'; Border='#a8884f'; Frame='#8c7446'; Hover='#463826'; Pressed='#5a4630';
    Play='#c8973f'; PlayLight='#f3d58a'; PlayDark='#b5832f'; PlayText='#2a1a08'; PlayOff='#6f6352';
    DisabledText='#7d7466'; DisabledBorder='#4f4536'; Field='#1c1610'; Panel='#1b150e'; Section='#d8b867';
    Link='#e6d3a3'; Ready='#7fb24a'; Busy='#d9a441'; Offer='#e3c060'; Error='#d0614a'}

function Get-NHLookColor([string]$Name) { return [Drawing.ColorTranslator]::FromHtml($script:NHLookColors[$Name]) }

function Add-NHNativeMethod($Type, [string]$Library, [string]$Name, [Type]$Return, [Type[]]$Parameters) {
    $attributes = [Reflection.MethodAttributes]'Public,Static,HideBySig,PinvokeImpl'
    $method = $Type.DefinePInvokeMethod($Name, $Library, $attributes, 'Standard', $Return, $Parameters, 'Winapi', 'Unicode')
    $method.SetImplementationFlags('PreserveSig')
}

function Get-NHNativeLook {
    # Win32 entry points defined in memory with Reflection.Emit; Add-Type
    # would start the C# compiler on every launch.
    if ($null -ne $script:NHLook.Native) { return $script:NHLook.Native }
    $name = New-Object Reflection.AssemblyName 'NHNativeLook'
    $assembly = [Reflection.Emit.AssemblyBuilder]::DefineDynamicAssembly($name, 'Run')
    $type = $assembly.DefineDynamicModule('NHNativeLook').DefineType('NHNativeLook', 'Public,Abstract,Sealed')
    Add-NHNativeMethod $type 'user32.dll' 'SetProcessDPIAware' ([bool]) @()
    Add-NHNativeMethod $type 'dwmapi.dll' 'DwmSetWindowAttribute' ([int]) @([IntPtr], [int], [int].MakeByRefType(), [int])
    Add-NHNativeMethod $type 'uxtheme.dll' 'SetWindowTheme' ([int]) @([IntPtr], [string], [string])
    Add-NHNativeMethod $type 'shell32.dll' 'SHGetPropertyStoreForWindow' ([int]) @([IntPtr], [Guid].MakeByRefType(), [IntPtr].MakeByRefType())
    Add-NHNativeMethod $type 'shell32.dll' 'SHChangeNotify' ([void]) @([int], [uint32], [string], [string])
    $script:NHLook.Native = $type.CreateType()
    return $script:NHLook.Native
}

function Initialize-NHWindowsLook {
    # Before this process creates its first window. powershell.exe declares no
    # DPI awareness, so Windows would stretch every window as a blurry bitmap;
    # the EXE's manifest cannot help because the windows belong to this process.
    # Without visual styles WinForms draws Windows 2000 controls.
    if ($script:NHLook.Ready) { return }
    $script:NHLook.Ready = $true
    try { $null = (Get-NHNativeLook)::SetProcessDPIAware() } catch { } # Optional: Windows then scales the window.
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.Application]::EnableVisualStyles()
    # GDI text as in native dialogs; refused once any window exists.
    try { [Windows.Forms.Application]::SetCompatibleTextRenderingDefault($false) } catch { }
}

function New-NHLookFont([string]$Family, [single]$Size, [Drawing.FontStyle]$Style = 'Regular') {
    # Segoe UI is the Windows 10/11 interface font; a missing family falls back
    # to the system message font instead of Microsoft Sans Serif.
    $font = New-Object Drawing.Font($Family, $Size, $Style)
    if ($font.Name -ceq $Family) { return $font }
    $font.Dispose()
    return New-Object Drawing.Font([Drawing.SystemFonts]::MessageBoxFont.FontFamily, $Size, $Style)
}

function Write-NHLookFault($Record) {
    # Drawing failures never reach the player; the window smoke reads the last one.
    try { $script:NHLook['Fault'] = [string]$Record } catch { }
}

function Get-NHLookSerifFamily([bool]$Bold) {
    # The game's own serif (Noto Serif, SIL Open Font License) from this package,
    # private to this process; $null when it is missing keeps the fallback font.
    if ($null -eq $script:NHLook['Serif']) {
        $script:NHLook['Serif'] = $false
        try {
            $fonts = New-Object Drawing.Text.PrivateFontCollection
            foreach ($name in @('NotoSerif-Medium.ttf', 'NotoSerif-Bold.ttf')) {
                $path = Join-Path $script:NHLook.Root ('Mods\vcmi\Content\Data\' + $name)
                if ([IO.File]::Exists($path)) { $fonts.AddFontFile($path) }
            }
            if ($fonts.Families.Count -gt 0) { $script:NHLook['Serif'] = $fonts }
        } catch { }
    }
    if (-not $script:NHLook['Serif']) { return $null }
    $style = [Drawing.FontStyle]::Regular
    if ($Bold) { $style = [Drawing.FontStyle]::Bold }
    foreach ($family in $script:NHLook['Serif'].Families) { if ($family.IsStyleAvailable($style)) { return $family } }
    return $null
}

function New-NHLookSerif([single]$Size, [bool]$Bold = $false) {
    # Controls drawing it set UseCompatibleTextRendering: GDI does not see private fonts.
    $style = [Drawing.FontStyle]::Regular
    if ($Bold) { $style = [Drawing.FontStyle]::Bold }
    try {
        $family = Get-NHLookSerifFamily $Bold
        if ($null -ne $family) { return New-Object Drawing.Font($family, $Size, $style, [Drawing.GraphicsUnit]::Point) }
    } catch { }
    return New-NHLookFont 'Georgia' $Size $style
}

function Get-NHLookIcon {
    # The game icon embedded in new-horizons.exe beside these scripts. A setup run
    # names Setup.exe in IconFile; packages without it keep the game icon.
    if ($null -eq $script:NHLook.Icon) {
        $script:NHLook.Icon = $false
        try {
            $exe = $script:NHLook['IconFile']
            if (-not $exe -or -not [IO.File]::Exists($exe)) { $exe = Join-Path $script:NHLook.Root 'new-horizons.exe' }
            if ([IO.File]::Exists($exe)) { $script:NHLook.Icon = [Drawing.Icon]::ExtractAssociatedIcon($exe) }
        } catch { }
    }
    if ($script:NHLook.Icon) { return $script:NHLook.Icon }
    return $null
}

function Get-NHPropertyStoreType {
    # propsys.h IPropertyStore, in memory like the calls above. COM calls the methods
    # by position, so all five stay in the header's order.
    if ($null -ne $script:NHLook['PropertyStore']) { return $script:NHLook['PropertyStore'] }
    $name = New-Object Reflection.AssemblyName 'NHPropertyStore'
    $assembly = [Reflection.Emit.AssemblyBuilder]::DefineDynamicAssembly($name, 'Run')
    $type = $assembly.DefineDynamicModule('NHPropertyStore').DefineType('NHPropertyStore', 'Public,Interface,Abstract,Import')
    $guid = [Runtime.InteropServices.GuidAttribute].GetConstructor([Type[]]@([string]))
    $type.SetCustomAttribute((New-Object Reflection.Emit.CustomAttributeBuilder($guid,
        [object[]]@('886d8eeb-8cf2-4446-8d02-cdba1dbdcf99'))))
    $kind = [Runtime.InteropServices.InterfaceTypeAttribute].GetConstructor([Type[]]@([Runtime.InteropServices.ComInterfaceType]))
    $type.SetCustomAttribute((New-Object Reflection.Emit.CustomAttributeBuilder($kind,
        [object[]]@([Runtime.InteropServices.ComInterfaceType]::InterfaceIsIUnknown))))
    $attributes = [Reflection.MethodAttributes]'Public,HideBySig,NewSlot,Abstract,Virtual'
    $null = $type.DefineMethod('GetCount', $attributes, [void], [Type[]]@([IntPtr]))
    $null = $type.DefineMethod('GetAt', $attributes, [void], [Type[]]@([int], [IntPtr]))
    $null = $type.DefineMethod('GetValue', $attributes, [void], [Type[]]@([IntPtr], [IntPtr]))
    $null = $type.DefineMethod('SetValue', $attributes, [void], [Type[]]@([IntPtr], [IntPtr]))
    $null = $type.DefineMethod('Commit', $attributes, [void], [Type[]]@())
    $script:NHLook['PropertyStore'] = $type.CreateType()
    return $script:NHLook['PropertyStore']
}

function Set-NHWindowProperties([IntPtr]$Window, $Properties) {
    # System.AppUserModel.* window properties, written in the given order; a $null
    # Text removes the property. A failed call throws.
    $type = Get-NHPropertyStoreType
    $marshal = [Runtime.InteropServices.Marshal]
    [Guid]$iid = $type.GUID
    [IntPtr]$pointer = [IntPtr]::Zero
    $marshal::ThrowExceptionForHR((Get-NHNativeLook)::SHGetPropertyStoreForWindow($Window, [ref]$iid, [ref]$pointer))
    $store = $null
    $key = [IntPtr]::Zero
    $value = [IntPtr]::Zero
    try {
        $store = $marshal::GetObjectForIUnknown($pointer)
        $key = $marshal::AllocCoTaskMem(20)   # PROPERTYKEY: format GUID, then the property number.
        $value = $marshal::AllocCoTaskMem(24) # PROPVARIANT: 24 bytes on x64, 16 on x86.
        $marshal::Copy(([Guid]'9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3').ToByteArray(), 0, $key, 16)
        foreach ($property in $Properties) {
            $text = [IntPtr]::Zero
            try {
                $marshal::WriteInt32($key, 16, [int]$property.Id)
                $marshal::Copy((New-Object 'byte[]' 24), 0, $value, 24) # All zero is VT_EMPTY.
                if ($null -ne $property.Text) {
                    $text = $marshal::StringToCoTaskMemUni([string]$property.Text)
                    $marshal::WriteInt16($value, 0, [int16]31) # VT_LPWSTR
                    $marshal::WriteIntPtr($value, 8, $text)
                }
                $null = $type.GetMethod('SetValue').Invoke($store, [object[]]@($key, $value))
            } finally { $marshal::FreeCoTaskMem($text) } # An [in] argument stays the caller's to free.
        }
    } finally {
        $marshal::FreeCoTaskMem($value)
        $marshal::FreeCoTaskMem($key)
        if ($null -ne $store) { $null = $marshal::ReleaseComObject($store) }
        if ($pointer -ne [IntPtr]::Zero) { $null = $marshal::Release($pointer) }
    }
}

function Get-NHTaskbarIdentity {
    # The EXE the player opened: Setup.exe in a setup run, else the installation's
    # new-horizons.exe. The launcher names it in NH_LAUNCHER_ENTRY, because the running
    # scripts may belong to an update whose folder a later update replaces.
    $setup = $script:NHLook['IconFile']
    if ($setup -and [IO.File]::Exists($setup)) {
        return @{Id='NewHorizons.Game.Setup'; Name='New Horizons Setup'; Exe=$setup}
    }
    $own = Join-Path (Split-Path -Parent $script:NHLook.Root) 'new-horizons.exe'
    foreach ($exe in @($env:NH_LAUNCHER_ENTRY, $own)) {
        if ($exe -and [IO.Path]::IsPathRooted($exe) -and [IO.Path]::GetFileName($exe) -ieq 'new-horizons.exe' -and [IO.File]::Exists($exe)) {
            return @{Id='NewHorizons.Game.Launcher'; Name='New Horizons'; Exe=$exe}
        }
    }
    return $null
}

function Set-NHTaskbarIdentity($Form) {
    # Without an identity of its own the taskbar treats the window as part of
    # powershell.exe: its icon, its group, and PowerShell when pinned.
    try {
        $identity = Get-NHTaskbarIdentity
        if ($null -eq $identity) { return }
        Set-NHWindowProperties $Form.Handle @(
            @{Id=2; Text=('"' + $identity.Exe + '"')} # RelaunchCommand
            @{Id=4; Text=$identity.Name}              # RelaunchDisplayNameResource
            @{Id=3; Text=($identity.Exe + ',0')}      # RelaunchIconResource: the EXE's only icon
            @{Id=5; Text=$identity.Id})               # ID last: setting it refreshes the taskbar
    } catch { Write-NHLookFault $_ } # Presentation only: the window then groups with PowerShell.
}

function Clear-NHTaskbarIdentity($Form) {
    # Windows keeps the memory of properties still set when a window closes.
    try {
        if ($null -eq (Get-NHTaskbarIdentity)) { return }
        Set-NHWindowProperties $Form.Handle @(foreach ($id in @(2, 4, 3, 5)) { @{Id=$id; Text=$null} })
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Set-NHDarkTitleBar($Form) {
    # Windows 10 20H1+ and 11 draw a dark caption; Windows 11 also takes the window colour.
    try {
        $native = Get-NHNativeLook
        $dark = 1
        if ($native::DwmSetWindowAttribute($Form.Handle, 20, [ref]$dark, 4) -ne 0) {
            $null = $native::DwmSetWindowAttribute($Form.Handle, 19, [ref]$dark, 4)
        }
        $caption = 0x000A0E12 # COLORREF (0x00BBGGRR) of the Window colour.
        $null = $native::DwmSetWindowAttribute($Form.Handle, 35, [ref]$caption, 4)
    } catch { } # Older Windows keeps its standard caption.
}

function Set-NHControlTheme($Control, [string]$Theme) {
    # Windows 10 1809+ and 11 draw dark scroll bars (DarkMode_Explorer) and dark
    # combo box frames (DarkMode_CFD). Elsewhere an unknown theme leaves the
    # standard look. A null list keeps the class name; an empty one would
    # switch the control's visual styles off.
    try { $null = (Get-NHNativeLook)::SetWindowTheme($Control.Handle, $Theme, [NullString]::Value) } catch { }
}

function Start-NHFormLook($Form, [int]$Width, [int]$Height) {
    # Layout is written in 96-DPI pixels; Complete-NHFormLook scales it to the display.
    Initialize-NHWindowsLook
    $Form.SuspendLayout()
    $Form.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)
    $Form.AutoScaleMode = 'Dpi'
    $Form.Font = New-NHLookFont 'Segoe UI' 9
    $Form.BackColor = Get-NHLookColor 'Window'
    $Form.ForeColor = Get-NHLookColor 'Text'
    $Form.ClientSize = New-Object Drawing.Size($Width, $Height)
    $icon = Get-NHLookIcon
    if ($null -ne $icon) { $Form.Icon = $icon } else { $Form.ShowIcon = $false }
    $Form.add_HandleCreated({ param($sender, $e) Set-NHDarkTitleBar $sender; Set-NHTaskbarIdentity $sender })
    $Form.add_HandleDestroyed({ param($sender, $e) Clear-NHTaskbarIdentity $sender })
}

function Complete-NHFormLook($Form) {
    $Form.ResumeLayout($false)
    $Form.PerformLayout()
}

function New-NHDialogOwner([string]$Title) {
    # Windows' own folder dialog and message box carry no icon or identity of ours.
    # Owned by this invisible window they use its taskbar button. $null on failure.
    $form = $null
    try {
        Initialize-NHWindowsLook
        $form = New-Object Windows.Forms.Form
        Start-NHFormLook $form 1 1
        $form.Text = $Title
        $form.FormBorderStyle = 'None'
        $form.StartPosition = 'CenterScreen'
        $form.Opacity = 0
        Complete-NHFormLook $form
        $form.Show()
        $form.Activate()
        return $form
    } catch {
        Write-NHLookFault $_
        if ($null -ne $form) { $form.Dispose() }
        return $null
    }
}

function Write-NHDisabledButton($Button, $Paint) {
    # Flat WinForms buttons dim disabled text to almost the dark face colour.
    if ($Button.Enabled) { return }
    try {
        $bounds = $Button.ClientRectangle
        $Paint.Graphics.Clear($Button.BackColor)
        $pen = New-Object Drawing.Pen((Get-NHLookColor 'DisabledBorder'))
        try { $Paint.Graphics.DrawRectangle($pen, 0, 0, $bounds.Width - 1, $bounds.Height - 1) } finally { $pen.Dispose() }
        # GDI+ text: the launcher's serif is private to this process.
        $format = New-Object Drawing.StringFormat
        $brush = New-Object Drawing.SolidBrush((Get-NHLookColor 'DisabledText'))
        try {
            $format.Alignment = 'Center'
            $format.LineAlignment = 'Center'
            $Paint.Graphics.DrawString($Button.Text, $Button.Font, $brush, [Drawing.RectangleF]$bounds, $format)
        } finally { $brush.Dispose(); $format.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Set-NHButtonLook($Button, [string]$Face = 'Button') {
    $Button.FlatStyle = 'Flat'
    $Button.UseCompatibleTextRendering = $true
    $Button.Font = New-NHLookSerif 10
    $Button.UseVisualStyleBackColor = $false
    $Button.BackColor = Get-NHLookColor $Face
    $Button.ForeColor = Get-NHLookColor 'ButtonText'
    $Button.FlatAppearance.BorderColor = Get-NHLookColor 'Border'
    $Button.FlatAppearance.MouseOverBackColor = Get-NHLookColor 'Hover'
    $Button.FlatAppearance.MouseDownBackColor = Get-NHLookColor 'Pressed'
    $Button.add_Paint({ param($sender, $e) Write-NHDisabledButton $sender $e })
}

function New-NHGradient($Bounds, $Colors, $Positions, [single]$Angle) {
    # A gradient brush repeats from its first color at the far edge by default, which
    # paints a hard line of that color there. Mirroring it keeps the last color instead.
    $brush = New-Object Drawing.Drawing2D.LinearGradientBrush([Drawing.RectangleF]$Bounds, [Drawing.Color]::Black, [Drawing.Color]::Black, $Angle)
    $blend = New-Object Drawing.Drawing2D.ColorBlend(@($Colors).Count)
    $blend.Colors = [Drawing.Color[]]@($Colors)
    $blend.Positions = [single[]]@($Positions)
    $brush.InterpolationColors = $blend
    $brush.WrapMode = [Drawing.Drawing2D.WrapMode]::TileFlipXY
    return $brush
}

function Write-NHPlayButton($Button, $Paint) {
    # The large gold Play button of the Linux launcher, drawn here in full.
    try {
        $graphics = $Paint.Graphics
        $graphics.SmoothingMode = 'AntiAlias'
        $graphics.TextRenderingHint = 'AntiAliasGridFit'
        $bounds = $Button.ClientRectangle
        if ($bounds.Width -lt 8 -or $bounds.Height -lt 8) { return }
        $graphics.Clear((Get-NHLookColor 'Panel'))
        $face = New-Object Drawing.Rectangle(1, 1, ($bounds.Width - 3), ($bounds.Height - 3))
        $hot = $Button.Enabled -and $Button.ClientRectangle.Contains($Button.PointToClient([Windows.Forms.Control]::MousePosition))
        $names = @('PlayLight', 'Play', 'PlayDark', 'Play')
        if (-not $Button.Enabled) { $names = @('PlayOff', 'PlayOff', 'DisabledBorder', 'DisabledBorder') }
        $colors = @($names | ForEach-Object { Get-NHLookColor $_ })
        if ($hot) { $colors = @($colors | ForEach-Object { [Windows.Forms.ControlPaint]::Light($_, [single]0.25) }) }
        $brush = New-NHGradient $face $colors @(0, 0.46, 0.54, 1) 90
        try { $graphics.FillRectangle($brush, $face) } finally { $brush.Dispose() }
        $outer = New-Object Drawing.Pen((Get-NHLookColor 'Window'))
        $inner = New-Object Drawing.Pen([Drawing.Color]::FromArgb(230, 246, 226, 166))
        try {
            $graphics.DrawRectangle($outer, 0, 0, ($bounds.Width - 1), ($bounds.Height - 1))
            $graphics.DrawRectangle($inner, 1, 1, ($bounds.Width - 3), ($bounds.Height - 3))
        } finally { $outer.Dispose(); $inner.Dispose() }
        $ink = Get-NHLookColor 'PlayText'
        if (-not $Button.Enabled) { $ink = Get-NHLookColor 'Window' }
        $font = New-NHLookSerif 20 $true
        $text = New-Object Drawing.SolidBrush($ink)
        try {
            $size = $graphics.MeasureString('PLAY', $font)
            $mark = [single]($size.Height * 0.42)
            $left = [single](($bounds.Width - $size.Width - $mark * 1.6) / 2)
            $top = [single](($bounds.Height - $size.Height) / 2)
            $middle = [single]($bounds.Height / 2)
            $graphics.FillPolygon($text, [Drawing.PointF[]]@((New-Object Drawing.PointF($left, ($middle - $mark / 2))),
                (New-Object Drawing.PointF(($left + $mark * 0.9), $middle)), (New-Object Drawing.PointF($left, ($middle + $mark / 2)))))
            $graphics.DrawString('PLAY', $font, $text, ($left + $mark * 1.6), $top)
        } finally { $text.Dispose(); $font.Dispose() }
        if ($Button.Focused) {
            [Windows.Forms.ControlPaint]::DrawFocusRectangle($graphics, (New-Object Drawing.Rectangle(4, 4, ($bounds.Width - 8), ($bounds.Height - 8))))
        }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Set-NHPlayButtonLook($Button) {
    $Button.FlatStyle = 'Flat'
    $Button.UseVisualStyleBackColor = $false
    $Button.FlatAppearance.BorderSize = 0
    $Button.BackColor = Get-NHLookColor 'Play'
    $Button.ForeColor = Get-NHLookColor 'PlayText'
    $Button.add_Paint({ param($sender, $e) Write-NHPlayButton $sender $e })
    $Button.add_MouseEnter({ param($sender, $e) $sender.Invalidate() })
    $Button.add_MouseLeave({ param($sender, $e) $sender.Invalidate() })
    $Button.add_EnabledChanged({ param($sender, $e) $sender.Invalidate() })
}

function Write-NHLinkButton($Button, $Paint) {
    # An underlined text link; dimmed while the launcher is busy, dotted when focused.
    try {
        $graphics = $Paint.Graphics
        $graphics.TextRenderingHint = 'AntiAliasGridFit'
        $graphics.Clear($Button.BackColor)
        $color = Get-NHLookColor 'Link'
        if (-not $Button.Enabled) { $color = Get-NHLookColor 'DisabledText' }
        elseif ($Button.ClientRectangle.Contains($Button.PointToClient([Windows.Forms.Control]::MousePosition))) { $color = Get-NHLookColor 'Title' }
        $format = New-Object Drawing.StringFormat
        $brush = New-Object Drawing.SolidBrush($color)
        try {
            $format.Alignment = 'Center'
            $format.LineAlignment = 'Center'
            $format.HotkeyPrefix = 'None'
            $format.FormatFlags = [Drawing.StringFormatFlags]::NoWrap
            $graphics.DrawString($Button.Text, $Button.Font, $brush, [Drawing.RectangleF]$Button.ClientRectangle, $format)
        } finally { $brush.Dispose(); $format.Dispose() }
        if ($Button.Focused) { [Windows.Forms.ControlPaint]::DrawFocusRectangle($graphics, $Button.ClientRectangle) }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Set-NHLinkButtonLook($Button, [string]$Face = 'Panel') {
    # A button drawn as a text link keeps keyboard activation and its accessible name.
    $Button.FlatStyle = 'Flat'
    $Button.UseVisualStyleBackColor = $false
    $Button.FlatAppearance.BorderSize = 0
    $Button.BackColor = Get-NHLookColor $Face
    $Button.FlatAppearance.MouseOverBackColor = Get-NHLookColor $Face
    $Button.FlatAppearance.MouseDownBackColor = Get-NHLookColor $Face
    $Button.ForeColor = Get-NHLookColor 'Link'
    $Button.Cursor = [Windows.Forms.Cursors]::Hand
    $Button.Font = New-Object Drawing.Font($Button.Font, [Drawing.FontStyle]::Underline)
    $Button.add_Paint({ param($sender, $e) Write-NHLinkButton $sender $e })
    $Button.add_MouseEnter({ param($sender, $e) $sender.Invalidate() })
    $Button.add_MouseLeave({ param($sender, $e) $sender.Invalidate() })
}

function Write-NHStatusDot($Label, $Paint) {
    # A filled circle in the label's colour; a glyph could be missing from the serif.
    try {
        $graphics = $Paint.Graphics
        $graphics.SmoothingMode = 'AntiAlias'
        $side = [single][Math]::Min(10, [Math]::Min($Label.ClientSize.Width, $Label.ClientSize.Height) - 2)
        $brush = New-Object Drawing.SolidBrush($Label.ForeColor)
        try { $graphics.FillEllipse($brush, [single]1, [single](($Label.ClientSize.Height - $side) / 2), $side, $side) } finally { $brush.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Write-NHComboItem($Combo, $Item) {
    # Rows in the launcher colours instead of a white box and the blue system list.
    if ($Item.Index -lt 0) { return }
    try {
        $edit = ($Item.State -band [Windows.Forms.DrawItemState]::ComboBoxEdit) -ne 0
        $face = 'Field'
        if ($edit) { $face = 'Button' }
        elseif (($Item.State -band [Windows.Forms.DrawItemState]::Selected) -ne 0) { $face = 'Hover' }
        $brush = New-Object Drawing.SolidBrush((Get-NHLookColor $face))
        try { $Item.Graphics.FillRectangle($brush, $Item.Bounds) } finally { $brush.Dispose() }
        $text = 'DisabledText'
        if ($Combo.Enabled) { $text = 'ButtonText' }
        $row = $Item.Bounds
        $bounds = New-Object Drawing.Rectangle(($row.X + 4), $row.Y, [Math]::Max(0, $row.Width - 8), $row.Height)
        # GDI+ drawing: GDI's TextRenderer does not see the launcher's private font.
        $format = New-Object Drawing.StringFormat([Drawing.StringFormatFlags]::NoWrap)
        $format.LineAlignment = [Drawing.StringAlignment]::Center
        $format.Trimming = [Drawing.StringTrimming]::EllipsisCharacter
        $ink = New-Object Drawing.SolidBrush((Get-NHLookColor $text))
        try {
            $Item.Graphics.DrawString([string]$Combo.Items[$Item.Index], $Combo.Font, $ink, [Drawing.RectangleF]$bounds, $format)
        } finally { $ink.Dispose(); $format.Dispose() }
    } catch { Write-NHLookFault $_ } # Presentation only.
}

function Set-NHComboLook($Combo) {
    # Owner-drawn rows; the dark Windows theme draws the frame and arrow, and
    # older Windows keeps its standard frame around the dark rows.
    $Combo.DropDownStyle = 'DropDownList'
    $Combo.FlatStyle = 'Standard'
    $Combo.DrawMode = 'OwnerDrawFixed'
    $Combo.BackColor = Get-NHLookColor 'Field'
    $Combo.ForeColor = Get-NHLookColor 'ButtonText'
    $Combo.add_DrawItem({ param($sender, $e) Write-NHComboItem $sender $e })
    $Combo.add_HandleCreated({ param($sender, $e) Set-NHControlTheme $sender 'DarkMode_CFD' })
}

function Show-AssetImportProgress([int]$Files, [long]$Bytes, [switch]$StartingGame) {
    if ($env:NH_WINDOWS_BOOTSTRAP_UI -ne '1') { return $null }
    Initialize-NHWindowsLook
    $form = New-Object Windows.Forms.Form
    Start-NHFormLook $form 520 128
    $form.Text = if ($StartingGame) { 'New Horizons - starting game' } else { 'New Horizons - preparing original game assets' }
    $form.StartPosition = 'CenterScreen'
    $form.FormBorderStyle = 'FixedDialog'
    $form.ControlBox = $false
    $form.add_FormClosing({ param($sender, $event) if (-not $sender.Tag) { $event.Cancel = $true } })
    $label = New-Object Windows.Forms.Label
    $label.Location = New-Object Drawing.Point(22, 20)
    $label.Size = New-Object Drawing.Size(476, 52)
    $label.Text = if ($StartingGame) { 'Preparing game artwork and starting New Horizons...' } else { 'Copying and verifying assets. Please keep this window open.' }
    $bar = New-Object Windows.Forms.ProgressBar
    $bar.Location = New-Object Drawing.Point(22, 86)
    $bar.Size = New-Object Drawing.Size(476, 16)
    $bar.Maximum = 1000
    if ($StartingGame) {
        $bar.Style = 'Marquee'
        $bar.MarqueeAnimationSpeed = 30
    }
    $form.Controls.Add($label)
    $form.Controls.Add($bar)
    Complete-NHFormLook $form
    $form.Show()
    $form.Refresh()
    [Windows.Forms.Application]::DoEvents()
    return [PSCustomObject]@{ Form = $form; Label = $label; Bar = $bar; Files = $Files; Bytes = $Bytes }
}

function Update-AssetImportProgress($Progress, [int]$Completed, [long]$Bytes, [string]$Phase) {
    if ($null -eq $Progress) { return }
    $Progress.Label.Text = ('{0}' + "`r`n" + '{1}/{2} files verified; {3:N1}/{4:N1} MiB') -f
        $Phase, $Completed, $Progress.Files, ($Bytes / 1MB), ($Progress.Bytes / 1MB)
    $fraction = if ($Progress.Bytes -gt 0) { $Bytes / [double]$Progress.Bytes } else { 0 }
    $Progress.Bar.Value = [Math]::Min(1000, [Math]::Max(0, [int](1000 * $fraction)))
    $Progress.Form.Refresh()
    [Windows.Forms.Application]::DoEvents()
}

function Close-AssetImportProgress($Progress) {
    if ($null -ne $Progress) {
        try {
            if (-not $Progress.Form.IsDisposed) {
                $Progress.Form.Tag = $true
                $Progress.Form.Close()
                $Progress.Form.Dispose()
            }
        } catch {
            # Optional presentation must not interrupt the owned game process.
        }
    }
}

function Show-GameStartupProgress($Progress, [AllowEmptyCollection()][string[]]$Arguments = @()) {
    # The ordinary double-click entry sets this flag. Command-line and report
    # invocations keep their terminal/automation contract, including headless.
    if ($env:NH_WINDOWS_BOOTSTRAP_UI -cne '1' -or $Arguments.Count -ne 0) {
        Close-AssetImportProgress $Progress
        return $null
    }
    try {
        if ($null -eq $Progress) { $Progress = Show-AssetImportProgress 0 0 -StartingGame }
        if ($null -eq $Progress) { return $null }
        $Progress.Form.Text = 'New Horizons - starting game'
        $Progress.Label.Text = 'Preparing game artwork and starting New Horizons...'
        $Progress.Bar.Style = 'Marquee'
        $Progress.Bar.MarqueeAnimationSpeed = 30
        Update-GameStartupProgress $Progress
        return $Progress
    } catch {
        Close-AssetImportProgress $Progress
        return $null
    }
}

function Update-GameStartupProgress($Progress) {
    if ($null -eq $Progress) { return }
    $Progress.Form.Refresh()
    [Windows.Forms.Application]::DoEvents()
}
