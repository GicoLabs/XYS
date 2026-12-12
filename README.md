# XYS — Universal System

**An independent x86-64 operating system built from the ground up in freestanding C++20.**

[Project website](https://gicolabs.github.io/XYS/) · [Source repository](https://github.com/GicoLabs/XYS) · [Build 0013 downloads](https://gicolabs.github.io/XYS/#build)

XYS is an experimental operating system. After the UEFI handoff, its own kernel takes control of CPU descriptors, memory management, device access, networking and the graphical shell. The current development target is QEMU with an Intel E1000 network adapter.

## Current milestone — BUILD 0013

The current build boots into the forest-green XYS interface and verifies its kernel foundations, network path and cryptographic primitives in QEMU.

### Implemented

- Versioned UEFI BootInfo v3 handoff and GOP framebuffer discovery.
- XYS-owned GDT and IDT, CPU exception entry stubs and serial fatal diagnostics.
- Physical frame allocator and XYS-owned page tables with a 16 GiB identity map.
- ACPI RSDP/root-table checksum validation and table inventory.
- XYS System Manager service registry and keyboard-driven graphical shell.
- PCI enumeration and Intel 82540EM / QEMU E1000 driver with MMIO and DMA rings.
- Ethernet, ARP, DHCP, DNS, IPv4, a bounded polling TCP client and HTTP/1.1 GET.
- BROWZER navigation with bounded remote text extraction from plain HTTP responses.
- SHA-256, HMAC-SHA256, HKDF-SHA256, AES-128-GCM, HMAC-DRBG and X25519.
- TLS 1.3 ClientHello/SNI construction, ServerHello parsing, key schedule, Finished and protected-record primitives with deterministic tests.

## BROWZER

- Press F10 to open BROWZER.
- Enter a hostname such as example.com or an http://host/path URL, then press Enter.
- Search the built-in six-entry local catalog.
- Press Escape to return or go back.

BROWZER currently fetches plain HTTP only. It is not a full modern browser.

## Build and run

The current build scripts target the Windows x64 development environment used by the project:

- LLVM/Clang + LLD 23.1.5 at D:\GicoLabs\Toolchains\LLVM-23.1.5\bin
- QEMU 11.1.0 and EDK2 x86-64 firmware at the paths configured in run.ps1
- PowerShell

Run .\build.ps1 and then .\run.ps1.

The kernel is compiled as a freestanding C++20 subset with -Wall -Wextra -Werror, no hosted C++ runtime, exceptions or RTTI.

## Build 0013 verification

| Item | Result |
|---|---|
| Translation units | 15 |
| EFI image | 107,008 bytes |
| EFI SHA-256 | 1710F66C6A0E9B829A599CB1053AC8B1112B9E4CFC095947E9DFA6499762EECD |
| Build | PASS (-Werror) |
| QEMU | PASS |
| Network regression | DHCP, DNS and HTTP 200 |
| Cryptographic tests | Known-answer and protocol primitive tests pass |

## Downloads

- [BUILD 0013 UEFI package (.zip)](https://gicolabs.github.io/XYS/downloads/XYS-BUILD-0013-UEFI.zip)
- [Standalone UEFI image](https://gicolabs.github.io/XYS/downloads/BOOTX64.EFI)
- [Build information](dist/XYS-BUILD-0013/BUILD_INFO.txt)

The ZIP package contains EFI/BOOT/BOOTX64.EFI, project documentation, build information and selected QEMU screenshots.

## Current limitations

This is an experimental development build, not a production-ready operating system.

- QEMU E1000 is the only validated NIC; no physical-hardware validation.
- IPv4 only; no IPv6, Wi-Fi or VLAN.
- TCP is polling-based and lacks retransmission timers, congestion control, receive-window management, out-of-order buffering and complete connection teardown.
- HTTP is plain HTTP/1.1 on port 80. TLS is not connected to TCP; HTTPS is not supported.
- X.509 parsing, trust anchors, certificate-chain and hostname validation are not implemented.
- BROWZER extracts bounded text; no full DOM, CSS layout, images, JavaScript, compression or live search provider.
- No scheduler, user mode, process isolation, dynamic VMM, kernel heap, IRQ routing or USB HID.
- The current font is a temporary bitmap font; XYS SHRIPT is not implemented.

See PROJECT_STATE.md and docs/ARCHITECTURE.md for detailed implementation state and test evidence.

## Project principles

- XYS owns hardware and system behavior after ExitBootServices.
- UEFI is the firmware interface, not the operating system.
- No fake subsystem success states.
- Every milestone must compile and be verified in QEMU.
- The planned mathematical XYS language is deferred until its specification is provided.

---
Gico Labs · XYS · BUILD 0013 · 2026
