param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$name = 'Canon LBP2900 Service - Viet Phuong'
$printer = Get-Printer -Name $name -ErrorAction SilentlyContinue
if ($Remove) {
    if ($printer -and $printer.DriverName -eq 'Microsoft IPP Class Driver') {
        Remove-Printer -Name $name
    }
    exit 0
}
Start-Service Spooler
$deadline = (Get-Date).AddSeconds(75)
do {
    $client = New-Object Net.Sockets.TcpClient
    try {
        $client.Connect('127.0.0.1', 8633)
        $ready = $true
    } catch {
        Start-Sleep -Milliseconds 500
    } finally {
        $client.Dispose()
    }
} until ($ready -or (Get-Date) -ge $deadline)
if (-not $ready) { throw 'The LBP2900 local print service did not start.' }
if (-not $printer) {
    Add-Printer -Name $name -IppURL 'http://127.0.0.1:8633/ipp/print'
    $printer = Get-Printer -Name $name
}
if ($printer.DriverName -ne 'Microsoft IPP Class Driver') {
    throw 'A different driver already uses the LBP2900 Service queue name.'
}
