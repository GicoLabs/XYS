# XYS Architecture

## Platform
- Target: x86-64 long mode.
- Firmware: UEFI (EDK2 in QEMU).
- Kernel: freestanding C++20.
- Build: LLVM/Clang + LLD COFF/PE toolchain.
- Emulator: QEMU Q35.
- UEFI removable-media path: esp/EFI/BOOT/BOOTX64.EFI.

## Boot and ownership transition
1. UEFI starts the XYS EFI application.
2. XYS discovers GOP and ACPI RSDP while firmware services are available.
3. XYS allocates and captures the UEFI memory map.
4. XYS calls ExitBootServices, refreshing the map key once if required.
5. XYS passes the versioned BootInfo v3 structure to xys_kernel_main.
6. Kernel code no longer calls UEFI Boot Services.
7. Kernel orchestrates independent descriptor, VMM, PMM, ACPI, UI and System Manager modules.

## BootInfo v3
Fields include:
- Magic, ABI version and structure size.
- UEFI memory-map pointer, byte length, descriptor size and descriptor version.
- GOP framebuffer physical base, byte size, resolution, stride and pixel format.
- ACPI RSDP pointer.
- Firmware system-table revision.

The structure is shared between firmware entry and kernel. Changes require an explicit ABI version update.

## Source module boundaries

- src/boot/uefi_main.cpp — UEFI entry, GOP/ACPI discovery and BootInfo handoff.
- src/kernel/kernel.cpp — boot validation, initialization order and serial diagnostics.
- src/arch/x86_64/descriptors.cpp — GDT, IDT, exception stubs and fatal exception diagnostics.
- src/arch/x86_64/vmm.cpp — XYS-owned bootstrap page tables and CR3 activation.
- src/memory/pmm.cpp — physical frame bitmap allocator.
- src/firmware/acpi.cpp — RSDP/root SDT validation and firmware table inventory.
- src/ui/ui.cpp — GOP renderer, PS/2 input polling, console interpreter, panel controls and BROWZER presentation.
- src/browser/browser.cpp — local catalog, hostname/URL navigation and HTTP page state.
- src/net/network.cpp — PCI E1000 driver, DMA rings, Ethernet, ARP, DHCP, DNS, TCP and HTTP/1.1.
- src/system/system_manager.cpp — service registry and service state transitions.

## Kernel subsystems

### CPU architecture
- GDT: null, ring-0 code and ring-0 data descriptors.
- IDT: 256-entry table storage, exception gates installed for vectors 0–31.
- Fatal exception stubs normalize CPU error-code/no-error-code frames and report vector, error and RIP.
- Legacy PIC is masked until interrupt routing is implemented.

### Physical memory manager
- 16 GiB bitmap address ceiling.
- Separate managed bitmap and allocation bitmap.
- Only UEFI EfiConventionalMemory is marked managed/free.
- First MiB is reserved.
- Allocator returns 4 KiB physical frame addresses.
- Free rejects unmanaged frames and double frees.

### Virtual memory manager
- Own PML4, PDPT and 16 page directories.
- First 16 GiB identity mapped using 2 MiB pages.
- CR3 readback verifies activation.
- This is a bootstrap map, not a finished virtual address-space manager.

### ACPI
- RSDP signature and checksums validated.
- XSDT preferred, RSDT fallback.
- Root SDT checksum and bounds validated.
- Child table signatures inventoried for MADT, FADT, HPET and MCFG.
- Runtime topology parsing and interrupt routing remain future work.

### XYS System Manager
- Service registry tracks KERNEL, MEMORY, FIRMWARE, GRAPHICS, INPUT, BROWZER and NETWORK.
- Each service has a state and generation counter.
- Initial kernel, memory and firmware services are marked running after their initialization.
- Graphics and input services are transitioned after GOP and PS/2 setup.
- This is a service-lifecycle foundation; dependency graphs, process supervision, IPC and restart policies are not implemented.

### Network stack
- `src/net/network.cpp` owns PCI discovery and the QEMU Intel 82540EM/E1000 driver.
- PCI configuration mechanism #1 is used for configuration-space enumeration.
- The E1000 BAR0 MMIO window is accessed through the bootstrap identity map; PCI memory-space and bus mastering are enabled.
- RX/TX descriptor rings and packet buffers are allocated from PMM frames and programmed into E1000 registers.
- Ethernet frame TX/RX is polling-based. ARP resolves peers and caches MAC addresses.
- DHCP obtains an IPv4 lease; DNS performs A-record queries and caches host results.
- TCP uses a polling outbound handshake, validates IPv4/TCP checksums, tracks the next expected peer sequence number, ACKs in-order data and sends a duplicate ACK for unexpected sequence numbers.
- The receive path assembles an ordered response into a bounded 8 KiB buffer; it does not yet buffer out-of-order segments or implement retransmission timers/congestion control.
- HTTP/1.1 response parsing supports Content-Length and chunked transfer decoding; requests are plain HTTP on port 80 with Connection: close.
- `http_get()` exposes bounded host/path/body/status parameters to BROWZER.

### Cryptography foundation
- SHA-256 streaming hash, HMAC-SHA256 and HKDF-SHA256 are implemented without hosted runtime dependencies.
- AES-128-GCM supports 96-bit nonces, AAD, 128-bit tags, authenticated decryption and tag-tamper rejection.
- HMAC-DRBG is seeded from a 256-bit seed captured before ExitBootServices: UEFI RNG Protocol first, CPUID-gated RDRAND fallback second.
- If no supported entropy source is available, the kernel explicitly leaves secure entropy unavailable and TLS must remain disabled.
- Boot self-tests use SHA-256, HMAC, RFC 5869 HKDF and NIST AES-GCM known-answer vectors.
- X25519 is implemented and checked against RFC 7748 public-key/shared-secret vectors.
- TLS 1.3 ClientHello/SNI construction and ServerHello parsing are implemented, including supported_versions, TLS_AES_128_GCM_SHA256 and X25519 key_share.
- Transcript update, handshake traffic key schedule, Finished verify_data and protected-record seal/open are tested with deterministic vectors.
- EncryptedExtensions, Certificate/CertificateVerify, X.509 parsing, trust anchors, signature/chain validation, hostname verification and live HTTPS transport integration are not implemented.

### BROWZER
- Browser core is isolated in `src/browser/browser.cpp`.
- Six-entry local catalog remains for quick links; local search is not internet search.
- A hostname or HTTP URL can be passed to the live HTTP client.
- The UI displays bounded response text after stripping tags and basic head/style/script blocks.
- Plain HTTP only; HTTPS/TLS, certificate validation, redirects, robust TCP retransmission/out-of-order recovery, full HTML/CSS layout, images and JavaScript are not implemented. Content-Length and chunked response decoding are implemented.

### GOP and XYS Interface
- GOP discovered through LocateProtocol.
- Framebuffer metadata captured before ExitBootServices.
- RGB and BGR pixel formats supported with corrected little-endian channel packing.
- Renderer uses explicit integer pixel coordinates.
- XYS forest-green palette, white text, leaf-green active state, thick 3-pixel silver-gray outlines.
- Temporary 5x7 bitmap font is rasterized at 2x scale; XYS SHRIPT is pending.
- F1–F5 section selection, arrow navigation, console input and command execution are functional.
- F6/F7 toggle side panels; F8 cycles panel focus.
- Input currently polls PS/2 Set-1 scancodes. IRQ-driven input, mouse and USB HID are future work.
- Panel manager supports fixed-layout visibility/focus; movable/resizable windows and dirty-rectangle scheduling remain future work.

## Current verified build — BUILD 0013
- 15 freestanding C++ translation units.
- EFI image: 107,008 bytes.
- SHA-256: 1710F66C6A0E9B829A599CB1053AC8B1112B9E4CFC095947E9DFA6499762EECD.
- QEMU verified: SHA-256/HMAC/HKDF, AES-GCM, HMAC-DRBG, X25519 RFC 7748, TLS 1.3 ClientHello/ServerHello and key-schedule/record tests, DHCP lease, DNS lookup and HTTP 200 self-test.

- Cryptography translation units: src/crypto/sha256.cpp, src/crypto/aes_gcm.cpp, src/crypto/entropy.cpp, src/crypto/x25519.cpp and src/crypto/tls13.cpp.

## Build
    .\build.ps1

## Run
    .\run.ps1

## Design rules
- No hosted C++ runtime in kernel.
- No Python in kernel or boot path.
- No fake subsystem success states.
- Every hardware-facing milestone requires a build and QEMU boot.
- UEFI is firmware, not the XYS operating system.
- Keep existing GicOS_REAL separate from XYS.
- Mathematical language design waits for the user's specification.