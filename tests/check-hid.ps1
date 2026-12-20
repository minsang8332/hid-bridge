param([Parameter(Mandatory)][string]$Port, [switch]$KeyboardOnly)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Name FocusCheck -Namespace HIDBridge -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();'
$serial = [IO.Ports.SerialPort]::new($Port,115200)
$serial.DtrEnable = $true
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
$form = [Windows.Forms.Form]::new()
$form.Text = 'HIDBridge | Mouse and keyboard test'
$form.ClientSize = [Drawing.Size]::new(800,400)
$form.StartPosition = 'CenterScreen'
$form.TopMost = $true
$form.BackColor = [Drawing.Color]::AliceBlue
$form.KeyPreview = $true
$form.ImeMode = [Windows.Forms.ImeMode]::Disable
if ($KeyboardOnly) {
    $target = [Windows.Forms.TextBox]::new()
    $target.Dock = "Top"
    $form.Controls.Add($target)
}
$events = [Collections.Generic.List[string]]::new()
$path = [Collections.Generic.List[int]]::new()
$form.Add_MouseDown({$events.Add("down $($_.Button)")})
$form.Add_MouseUp({$events.Add("up $($_.Button)")})
$form.Add_KeyDown({$events.Add("down $($_.KeyCode)")})
$form.Add_KeyUp({$events.Add("up $($_.KeyCode)")})
$form.Add_MouseMove({$path.Add($_.X)})
function Pump([int]$ms) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        [Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds 3
    } while ($timer.ElapsedMilliseconds -lt $ms)
}
function Request([string]$line,[string]$expected) {
    Pump 25
    $point = $form.PointToClient([Windows.Forms.Cursor]::Position)
    if ([HIDBridge.FocusCheck]::GetForegroundWindow() -ne $form.Handle -or !$form.ContainsFocus -or (!$KeyboardOnly -and !$form.ClientRectangle.Contains($point)) -or
        [Windows.Forms.Control]::ModifierKeys -ne 'None' -or
        [Windows.Forms.Control]::MouseButtons -ne 'None') {throw 'Test window not ready'}
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $serial.WriteLine($line)
    while (!$serial.BytesToRead -and $watch.ElapsedMilliseconds -lt 1000) {Pump 3}
    $answer = $serial.ReadLine()
    Write-Output "$line -> $answer ($($watch.ElapsedMilliseconds) ms)"
    if ($answer -cne $expected) {throw "Expected $expected"}
    Pump 65
}
$original = [Windows.Forms.Cursor]::Position
try {
    $serial.Open()
    $form.Show()
    $form.Activate()
    if ($KeyboardOnly) { [void]$target.Focus() }
    Pump 300
    if ([HIDBridge.FocusCheck]::GetForegroundWindow() -ne $form.Handle) {throw 'Test window not foreground'}
    if (!$KeyboardOnly) { [Windows.Forms.Cursor]::Position = $form.PointToScreen([Drawing.Point]::new(400,200)) }
    Pump 150
    Request '1 PING' '1 OK PONG'
    Request '2 VERSION' '2 OK VERSION 1'
    if ($KeyboardOnly) {
        Request '3 KEY A' '3 OK KEY A'
        Request '4 KEY SHIFT+B' '4 OK KEY SHIFT+B'
        Request '5 KEY Q' '5 OK KEY Q'
        Request '6 KEY W' '6 OK KEY W'
        "Events: $events"
        if (($events -join ',') -cne 'down A,up A,down ShiftKey,down B,up B,up ShiftKey,down Q,up Q,down W,up W') {throw 'Keyboard events mismatch'}
        return
    }
    $path.Clear()
    Request '3 MOVE 80 0' '3 OK MOVE'
    "Smooth X: $path"
    if (($path | Select-Object -Unique).Count -lt 4) {throw 'Insufficient intermediate positions'}
    $path.Clear()
    Request '4 MOVE -30 0 INSTANT' '4 OK MOVE'
    "Instant X: $path"
    if ($path.Count -ne 1) {throw 'Unexpected instant motion'}
    Request '5 CLICK LEFT' '5 OK CLICK LEFT'
    Request '5 CLICK LEFT' '5 OK CLICK LEFT'
    Request '6 CLICK RIGHT' '6 OK CLICK RIGHT'
    Request '7 KEY Q' '7 OK KEY Q'
    Request '8 KEY W' '8 OK KEY W'
    Request '9 RELEASE' '9 OK RELEASE'
    Request '10 KEY INVALID' '10 ERR BAD_ARGUMENT'
    Request '11 CLICK MIDDLE' '11 ERR BAD_ARGUMENT'
    Request '12 MOVE 20 0 FAST' '12 ERR BAD_ARGUMENT'
    Request '13 MOVE -20 10 SMOOTH' '13 OK MOVE'
    Request '14 KEY A' '14 OK KEY A'
    Request '15 KEY SHIFT+B' '15 OK KEY SHIFT+B'
    "Events: $events"
    if (($events -join ',') -cne 'down Left,up Left,down Right,up Right,down Q,up Q,down W,up W,down A,up A,down ShiftKey,down B,up B,up ShiftKey') {throw 'Events mismatch'}
} finally {
    $serial.Dispose()
    if (!$KeyboardOnly) { [Windows.Forms.Cursor]::Position = $original }
    $form.Dispose()
}
