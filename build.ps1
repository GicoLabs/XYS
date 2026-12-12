$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root
$Llvm = "D:\GicoLabs\Toolchains\LLVM-23.1.5\bin"
$ClangXX = Join-Path $Llvm "clang++.exe"
$Linker = Join-Path $Llvm "lld-link.exe"
foreach ($Tool in @($ClangXX, $Linker)) { if (-not (Test-Path $Tool)) { throw "Required tool not found: $Tool" } }
New-Item -ItemType Directory -Force -Path "build", "esp\EFI\BOOT" | Out-Null
$Common = @("--target=x86_64-pc-windows-msvc","-std=c++20","-ffreestanding","-fno-exceptions","-fno-rtti","-fno-stack-protector","-fno-pic","-fno-pie","-fno-threadsafe-statics","-mno-red-zone","-fno-builtin","-O2","-Wall","-Wextra","-Werror","-Iinclude","-c")
$Units = @(
    @{ Name = "UEFI entry and boot handoff"; Source = "src/boot/uefi_main.cpp"; Output = "build/uefi_main.obj" },
    @{ Name = "XYS kernel entry"; Source = "src/kernel/kernel.cpp"; Output = "build/kernel.obj" },
    @{ Name = "XYS graphical shell and input"; Source = "src/ui/ui.cpp"; Output = "build/ui.obj" },
    @{ Name = "XYS System Manager"; Source = "src/system/system_manager.cpp"; Output = "build/system_manager.obj" },
    @{ Name = "x86-64 GDT and IDT"; Source = "src/arch/x86_64/descriptors.cpp"; Output = "build/descriptors.obj" },
    @{ Name = "x86-64 virtual memory"; Source = "src/arch/x86_64/vmm.cpp"; Output = "build/vmm.obj" },
    @{ Name = "physical memory manager"; Source = "src/memory/pmm.cpp"; Output = "build/pmm.obj" },
    @{ Name = "ACPI firmware discovery"; Source = "src/firmware/acpi.cpp"; Output = "build/acpi.obj" },
    @{ Name = "XYS BROWZER catalog and navigation core"; Source = "src/browser/browser.cpp"; Output = "build/browser.obj" },
    @{ Name = "SHA-256, HMAC-SHA256 and HKDF-SHA256"; Source = "src/crypto/sha256.cpp"; Output = "build/sha256.obj" },
    @{ Name = "AES-128-GCM authenticated encryption"; Source = "src/crypto/aes_gcm.cpp"; Output = "build/aes_gcm.obj" },
    @{ Name = "UEFI-seeded HMAC-DRBG entropy service"; Source = "src/crypto/entropy.cpp"; Output = "build/entropy.obj" },
    @{ Name = "X25519 Curve25519 key agreement"; Source = "src/crypto/x25519.cpp"; Output = "build/x25519.obj" },
    @{ Name = "TLS 1.3 HKDF labels and AEAD record layer"; Source = "src/crypto/tls13.cpp"; Output = "build/tls13.obj" },
    @{ Name = "PCI and Intel E1000 network adapter"; Source = "src/net/network.cpp"; Output = "build/network.obj" }
)
foreach ($Unit in $Units) {
    Write-Host "[COMPILE] $($Unit.Name)"
    & $ClangXX @Common $Unit.Source -o $Unit.Output
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $($Unit.Name)" }
}
Write-Host "[LINK] x86-64 UEFI application"
$Objects = @($Units | ForEach-Object { $_.Output })
& $Linker /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /filealign:512 /out:"esp\EFI\BOOT\BOOTX64.EFI" @Objects
if ($LASTEXITCODE -ne 0) { throw "UEFI link failed ($LASTEXITCODE)" }
$Image = Get-Item "esp\EFI\BOOT\BOOTX64.EFI"
$Hash = (Get-FileHash $Image.FullName -Algorithm SHA256).Hash
Write-Host ("BUILD SUCCESS: {0} bytes" -f $Image.Length)
Write-Host ("SHA256: {0}" -f $Hash)