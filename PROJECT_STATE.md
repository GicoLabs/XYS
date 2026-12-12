# XYS Project State

Last updated: 2026-12-12

## Current milestone: BUILD 0013 - TLS 1.3 CLIENTHELLO / SERVERHELLO + KEY SCHEDULE - VERIFIED IN QEMU

Project root: D:\GicoLabs\XYS

### Build environment
- Host: Windows x64.
- Compiler/linker: LLVM/Clang + LLD 23.1.5.
- Language: freestanding C++20 subset.
- Firmware: EDK2 x86-64 UEFI.
- Emulator: QEMU 11.1.0, Q35, 256 MiB.
- Build/run scripts: PowerShell.
- Strict compile flags include -Wall -Wextra -Werror, -ffreestanding, no exceptions, no RTTI, no stack protector, no PIC/PIE, no red zone, no hosted runtime.

### Implemented kernel foundations
- Versioned BootInfo v3 handoff.
- UEFI GOP discovery and framebuffer metadata capture.
- ACPI RSDP discovery from UEFI configuration tables.
- UEFI memory map capture and ExitBootServices with one stale-key retry.
- GDT and IDT moved into an independent x86-64 descriptors module; SGDT/SIDT readback verification.
- 32 CPU exception vector stubs; fatal exceptions print vector, error code and RIP over COM1.
- Legacy PIC masks set to 0xFF while interrupt routing is not yet enabled.
- VMM moved into its own x86-64 module: XYS-owned PML4/PDPT/16 page directories, 16 GiB identity map using 2 MiB pages, CR3 readback verification.
- PMM moved into its own memory module: 16 GiB bitmap, managed-frame bitmap, only UEFI EfiConventionalMemory frames allocatable, first MiB reserved.
- PMM allocate/free test plus rejection of double-free and freeing unmanaged frame zero.
- ACPI discovery moved into its own firmware module; RSDP and XSDT/RSDT checksum validation; inventory checks for MADT, FADT, HPET and MCFG signatures.
- UI and input moved into an independent graphical shell translation unit.
- XYS SM moved into an independent service-manager translation unit with a seven-service registry: kernel, memory, firmware, graphics, input, BROWZER and NETWORK.
- Existing GicOS_REAL project was not modified.

### XYS forest-green interface — BUILD 0005
- Deep forest-green system background, dark-green panels and subdued emerald construction grid.
- White primary text, pale-green secondary text and bright leaf-green active-state accents.
- 3-pixel silver-gray panel outlines; 2-pixel inspector dividers.
- Palette is native XYS green, intentionally distinct from both BIOS cobalt and terminal neon.
- Temporary 5x7 bitmap glyphs rasterized at 2x scale.
- 1280x800 GOP layout: system bar, top navigation, left navigation, central workspace/console, right inspector and bottom status.
- GOP RGB/BGR channel packing corrected and verified against QEMU framebuffer capture.
- Dynamic panel layout: F6 toggles inspector, F7 toggles navigation, F8 cycles panel focus.
- F1-F5 switch top-level sections; arrow keys navigate sections.
- PS/2 Set-1 keyboard input is polled from the i8042 controller.
- Console line buffer, cursor and basic command interpreter are active.
- Commands: help, version, mem, kernel, devices, storage, sm, browser, clear, overview, diagnostics, settings.
- F10 opens XYS BROWZER; Escape returns to XYS or backs out of a page preview.

### Network + BROWZER - BUILD 0008 baseline
- New independent network module: include/xys/net/network.hpp and src/net/network.cpp.
- PCI configuration-space enumeration discovers QEMU's Intel 82540EM (8086:100E) E1000 adapter.
- QEMU MMIO BAR0 is enabled; PCI memory-space and bus-master bits are set.
- E1000 controller reset, MAC address extraction and link-state detection.
- DMA-backed 16-entry RX and 8-entry TX descriptor rings; packet buffers use PMM-allocated identity-mapped frames.
- Ethernet frame TX/RX and ARP request/reply with an eight-entry MAC cache.
- DHCP Discover / Offer / Request / ACK; QEMU lease observed as 10.0.2.15/24, gateway 10.0.2.2, DNS 10.0.2.3.
- DNS A queries with transaction/source-port variation and an eight-entry hostname cache.
- TCP SYN/SYN-ACK/ACK with source/destination validation, IPv4 header checksum and TCP pseudo-header checksum verification.
- TCP receive path tracks the expected peer sequence number, ACKs in-order payload segments and re-ACKs the expected sequence when a segment is out of order or duplicated. It is still a bounded polling client, not a complete TCP implementation.
- HTTP/1.1 response headers are accumulated before parsing; Content-Length and chunked transfer bodies are decoded into a bounded 8 KiB receive buffer.
- HTTP routing chooses the destination itself for on-subnet peers and the configured gateway for off-subnet peers.
- Boot self-test resolves example.com and receives HTTP 200 from the remote endpoint.
- Interactive BROWZER test loads http://example.com and displays clean decoded body text; chunk framing bytes are absent.
- BROWZER accepts a hostname or HTTP URL, calls the live HTTP client and displays a bounded text extraction in the pixel UI.
- Six-entry local catalog remains available; this is not yet a live search provider.
- HTML tags are stripped for text display; basic head/style/script blocks are skipped.
- The current renderer is not a full HTML/CSS/JavaScript browser.

### Cryptography foundation - BUILD 0013
- New freestanding modules: include/xys/crypto/sha256.hpp, src/crypto/sha256.cpp, include/xys/crypto/aes_gcm.hpp and src/crypto/aes_gcm.cpp.
- SHA-256 known-answer test: SHA256("abc").
- HMAC-SHA256 known-answer test: RFC-compatible quick-brown-fox vector.
- HKDF-SHA256 known-answer test: RFC 5869 Test Case 1.
- AES-128-GCM NIST vector: zero key, 96-bit zero nonce and one zero plaintext block; encryption, decryption and tag-tamper rejection all pass.
- All cryptographic and protocol self-tests execute during kernel startup and fail-stop the boot if any vector or parser test fails.
- X25519 RFC 7748 Alice/Bob public-key and shared-secret test vectors pass at boot.
- TLS 1.3 ClientHello/SNI construction, ServerHello parsing, X25519 key agreement, transcript update, handshake traffic secrets, client/server AES-GCM keys and IVs, Finished verify_data and protected-record authentication pass deterministic tests.
- These are handshake building blocks only. EncryptedExtensions, Certificate/CertificateVerify, X.509 parsing, trust anchors, signature and chain validation, hostname verification, full live handshake and HTTPS/TCP integration are not implemented. HTTPS remains disabled.

- BootInfo ABI upgraded to version 3 and expanded to 128 bytes with a 256-bit firmware entropy seed field.
- UEFI RNG Protocol is attempted first; CPUID-gated RDRAND with retry checks is the fallback when firmware RNG is unavailable. The final QEMU run captured a 256-bit seed through UEFI RNG.
- QEMU is launched with -cpu max to expose RDRAND fallback; 256-bit seed capture and HMAC-DRBG seeding were observed in serial output.
- HMAC-DRBG deterministic known-answer test passes before the live seed is installed.

### Build verification
- Command: .\build.ps1
- Result: PASS with -Werror.
- Compiled translation units: 15.
- EFI artifact: esp\EFI\BOOT\BOOTX64.EFI
- Artifact size: 107,008 bytes.
- SHA-256: 1710F66C6A0E9B829A599CB1053AC8B1112B9E4CFC095947E9DFA6499762EECD.

### QEMU verification
- Command: .\run.ps1
- Result: PASS; UEFI starts the EFI image and kernel reaches the interactive polling loop.
- GOP mode: 1280 x 800.
- Serial evidence:
  - XYS: BOOTINFO V3 VALIDATED
  - XYS: GDT INSTALLED AND VERIFIED
  - XYS: IDT INSTALLED AND VERIFIED (32 CPU EXCEPTIONS)
  - XYS: VMM ACTIVE — XYS PML4 / 16 GiB IDENTITY MAP VERIFIED
  - XYS: PMM READY — ALLOC/FREE/DOUBLE-FREE GUARDS VERIFIED
  - XYS: SYSTEM MANAGER SERVICE REGISTRY INITIALIZED
  - XYS: ACPI XSDT VALID
  - XYS NET: INTEL 82540EM PCI DEVICE FOUND
  - XYS NET: MAC 52:54:00:12:34:56 / LINK UP
  - XYS NET: TX/RX DMA RINGS ONLINE
  - XYS NET: DHCP ACK / ADDRESS 10.0.2.15
  - XYS NET: DNS example.com resolved
  - XYS NET: HTTP RESPONSE 200 / TCP + HTTP TEST PASSED
  - XYS: GOP FRAMEBUFFER READY 1280 x 800
  - XYS: PIXEL-PRECISE GREEN SYSTEM INTERFACE RENDERED
  - XYS: PS/2 KEYBOARD POLLING ACTIVE
  - XYS: INTERACTIVE CONSOLE READY — TYPE HELP
  - XYS: BROWZER HTTP READY — F10 TO OPEN — LIVE NETWORK ACTIVE
- QEMU framebuffer captures verified: forest-green interface, BROWZER local catalog, live HTTP page view, HTTP 200 and decoded chunked response body (`logs\\xys-browzer-http-stream-final.png`).
- QEMU monitor is exposed on localhost TCP 4444 by run.ps1 for local test automation.

### Module layout
- src/boot/uefi_main.cpp — firmware entry and BootInfo handoff.
- src/kernel/kernel.cpp — kernel orchestration and serial diagnostics.
- src/arch/x86_64/descriptors.cpp — GDT, IDT and exception entry.
- src/arch/x86_64/vmm.cpp — bootstrap virtual memory.
- src/memory/pmm.cpp — physical frame allocator.
- src/firmware/acpi.cpp — ACPI discovery and validation.
- src/ui/ui.cpp — framebuffer renderer, PS/2 polling, console, panel controls and BROWZER view.
- src/browser/browser.cpp — local catalog, hostname/URL navigation and HTTP page state.
- src/net/network.cpp — PCI E1000 driver, DMA rings, Ethernet, ARP, DHCP, DNS, TCP and HTTP/1.1.
- src/system/system_manager.cpp — XYS SM service registry.

- src/crypto/sha256.cpp - SHA-256, HMAC-SHA256 and HKDF-SHA256.
- src/crypto/aes_gcm.cpp - AES-128-GCM authenticated encryption and decryption.
- src/crypto/entropy.cpp - HMAC-DRBG seeded from firmware RNG or CPU RDRAND.
- src/crypto/x25519.cpp - RFC 7748 X25519 Curve25519 Diffie-Hellman.
- src/crypto/tls13.cpp - TLS 1.3 ClientHello/SNI construction, ServerHello parsing, X25519 key agreement, HKDF key schedule, Finished verification and AEAD record seal/open.

- X25519 RFC 7748 Alice/Bob public-key and shared-secret test vectors pass at boot.
- TLS 1.3 HKDF label encoding, handshake traffic secrets, client/server AES-128-GCM keys and IVs, Finished verify_data and protected record round-trip/tamper rejection pass deterministic tests.
- ClientHello construction and ServerHello parsing now work in a deterministic handshake test, including SNI, TLS_AES_128_GCM_SHA256, supported_versions, X25519 key_share and transcript/key schedule update.
- EncryptedExtensions, Certificate/CertificateVerify, X.509 parsing, trust store, signature verification, chain validation and live TCP/HTTPS integration are not implemented. HTTPS remains disabled.

### Current limitations — important
- These are verified foundations, not a production-complete operating system.
- GDT has ring-0 code/data only; no TSS or user-mode segments.
- IDT currently installs CPU exceptions 0–31. IRQ stubs, APIC/IOAPIC routing, PIC remap, EOI handling and interrupt enabling are not implemented. Legacy PIC remains masked.
- Keyboard is polled; no keyboard IRQ path, mouse or USB HID yet.
- Console is a small built-in command interpreter, not a shell process or filesystem-backed command system.
- NETWORK/BROWZER is functional for the tested QEMU E1000 + user-mode network path, but it is an early polling implementation. It is not a production-complete network stack or browser.
- BROWZER can issue plain HTTP/1.1 GET requests and display bounded text extraction. It cannot load HTTPS sites, perform live search or render full modern webpages.
- Panel manager supports visibility and focus cycling, not freeform movable/resizable windows yet.
- XYS SM is currently a service-state registry, not a full service supervisor with dependency graphs, process isolation, restart policy or IPC.
- VMM currently identity maps 0–16 GiB with writable 2 MiB pages. No dynamic map/unmap, permission policy, NX policy, page-fault recovery or address-space isolation.
- PMM is a boot-time bitmap allocator. No locks, NUMA, reclaim, slab allocator or kernel heap yet.
- ACPI checksums and table inventory work, but MADT processor/IOAPIC topology is not yet parsed into runtime interrupt routing.
- Network stack supports only the QEMU E1000 path and IPv4. No IPv6, Wi-Fi, VLAN, or physical hardware validation.
- TCP is still polling-based and lacks retransmission timers/retries, congestion control, window scaling, receive-window management, out-of-order buffering and full connection teardown. It ACKs accepted in-order data and rejects unexpected sequence numbers, but is not RFC-complete.
- HTTP is plain HTTP/1.1 on port 80 only. TLS/HTTPS, certificate validation, redirects, persistent connections and compressed content are not implemented. Content-Length and chunked transfer decoding are implemented and tested.
- HTML support is text extraction only; no DOM, CSS layout, images, JavaScript or live search provider.
- GOP supports RGB/BGR modes only; bitmask pixel formats and mode switching are not implemented.
- Font is still a temporary 5x7 bitmap scaled 2x. XYS SHRIPT has not been created.
- No physical hardware validation; QEMU only.

### Next milestone
1. Add TCP retransmission timers, SYN/data retry, advertised receive-window handling, out-of-order buffering and proper FIN/RST teardown.
2. Implement TLS 1.2/1.3, cryptographic primitives and certificate-chain validation for HTTPS.
3. Add HTTP redirects, connection reuse, larger streaming buffers and more complete HTTP framing.
4. Build an HTML tokenizer/tree and constrained CSS layout/raster engine; then add image decoding.
5. Add a remote search provider and fetched 8x8 favicons.
6. Continue the kernel track: MADT/APIC/IOAPIC, IRQ/timer, dynamic VMM, heap, mouse/USB HID and XYS SHRIPT.

The mathematical XYS language remains intentionally deferred until its specification is provided.