param([Parameter(Mandatory)][string]$Port)
$ErrorActionPreference = 'Stop'
$serial = [IO.Ports.SerialPort]::new($Port,115200)
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
$serial.DtrEnable = $true
function Assert-Reply([string]$expected) {
    $actual = $serial.ReadLine()
    if ($actual -cne $expected) { throw "Expected '$expected', received '$actual'" }
    Write-Output "PASS $actual"
}
try {
    $serial.Open()
    $serial.Write("1 PI")
    Start-Sleep -Milliseconds 100
    if ($serial.BytesToRead) { throw 'Premature response' }
    $serial.Write("NG`r`n2 VERSION`n2 VERSION`n2 PING`n")
    Assert-Reply '1 OK PONG'
    Assert-Reply '2 OK VERSION 1'
    Assert-Reply '2 OK VERSION 1'
    Assert-Reply '2 ERR ID_CONFLICT'
    $serial.Write("`n4 PING`n3 BAD`n4  PING`n5 VERSION X`n0 PING`n")
    Assert-Reply '4 ERR OUT_OF_SEQUENCE'
    Assert-Reply '3 ERR UNKNOWN_COMMAND'
    Assert-Reply '4 ERR BAD_FORMAT'
    Assert-Reply '5 ERR BAD_ARGUMENT'
    Assert-Reply '0 ERR BAD_FORMAT'
    $serial.Write(('X' * 129) + "`n6 " + ('A' * 126) + "`r`n7 PING`n8 PI")
    Assert-Reply '0 ERR LINE_TOO_LONG'
    Assert-Reply '6 ERR UNKNOWN_COMMAND'
    Assert-Reply '7 OK PONG'
    Start-Sleep -Milliseconds 100
    $serial.DtrEnable = $false
    $serial.Close()
    Start-Sleep -Milliseconds 200
    $serial.DtrEnable = $true
    $serial.Open()
    $serial.Write("1 PING`n2 RELEASE`n")
    Assert-Reply '1 OK PONG'
    Assert-Reply '2 OK RELEASE'
    $serial.Write("3 FW_VERSION`n4 KEY ALT++TAB`n5 KEY CTRL+CTRL+A`n")
    Assert-Reply '3 OK FW_VERSION 1.0.0'
    Assert-Reply '4 ERR BAD_ARGUMENT'
    Assert-Reply '5 ERR BAD_ARGUMENT'
} finally {
    $serial.Dispose()
}
