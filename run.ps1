$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root
$Qemu = "C:\Program Files\qemu\qemu-system-x86_64.exe"
$Firmware = "C:\Program Files\qemu\share\edk2-x86_64-code.fd"
$Esp = Join-Path $Root "esp"
$Image = Join-Path $Esp "EFI\BOOT\BOOTX64.EFI"
foreach ($Path in @($Qemu,$Firmware,$Image)) { if (-not (Test-Path $Path)) { throw "Required boot component not found: $Path" } }
Write-Host "Starting XYS in QEMU (Q35 / UEFI / 256 MiB / Intel E1000 / user-mode network)"
$QemuArgs = @(
    "-machine","q35","-cpu","max","-m","256M",
    "-netdev","user,id=xysnet",
    "-device","e1000,netdev=xysnet",
    "-drive","if=pflash,format=raw,unit=0,readonly=on,file=$Firmware",
    "-drive","format=raw,file=fat:rw:$Esp",
    "-serial","stdio","-display","sdl",
    "-monitor","tcp:127.0.0.1:4444,server,nowait",
    "-no-reboot","-no-shutdown"
)
& $Qemu @QemuArgs