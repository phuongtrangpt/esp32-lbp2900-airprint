param([string]$EspIp, [switch]$Remove)

$ErrorActionPreference = 'Stop'
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run setup.ps1 from an elevated PowerShell window.'
}
$service = 'VietPhuongLBP2900Service'
$destination = Join-Path $env:ProgramFiles 'Viet Phuong\LBP2900 Service Alpha'
$serviceExe = Join-Path $destination 'lbp2900-service-host.exe'
$data = Join-Path $env:ProgramData 'VietPhuong\LBP2900-Service'

function Invoke-ServiceHost([string[]]$CommandArgs) {
    $result = Start-Process -FilePath $serviceExe -ArgumentList $CommandArgs -Wait -PassThru
    if ($result.ExitCode -ne 0) {
        throw "LBP2900 service command failed ($($result.ExitCode))"
    }
}

if ($Remove) {
    if (Test-Path $serviceExe) {
        Invoke-ServiceHost @('--remove-queue')
        if (Get-Service -Name $service -ErrorAction SilentlyContinue) {
            Invoke-ServiceHost @('--remove')
        }
        Remove-Item -LiteralPath $destination -Recurse -Force
    }
    exit 0
}

if ($EspIp) {
    $parsed = [Net.IPAddress]::Parse($EspIp)
    if ($parsed.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork) {
        throw 'Enter the IPv4 address of the Service Edition ESP.'
    }
    $EspIp = $parsed.IPAddressToString
}
if (Get-Service -Name $service -ErrorAction SilentlyContinue) {
    $stateFile = Join-Path $data 'status.json'
    if ((Test-Path $stateFile) -and (Get-Content -Raw $stateFile | ConvertFrom-Json).busy) {
        throw 'Wait until the active job finishes before upgrading.'
    }
    Invoke-ServiceHost @('--stop')
}
New-Item -ItemType Directory -Path $destination, $data -Force | Out-Null
& icacls.exe $data /inheritance:r /grant:r '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-18:(OI)(CI)F' '*S-1-5-19:(OI)(CI)M' | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Could not configure the service data permissions.' }
foreach ($item in @('helper', 'lbp2900-service-host.exe', 'install-printer.ps1')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $item) -Destination $destination -Recurse -Force
}
Invoke-ServiceHost @('--install')
if ($EspIp) { Invoke-ServiceHost @('--set-ip', $EspIp) }
Invoke-ServiceHost @('--install-queue')
Write-Output 'Installed Canon LBP2900 Service - Viet Phuong.'
