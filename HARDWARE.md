# PhobOS hardware boot

PhobOS can boot as an x86-64 UEFI application from an EFI System Partition.
Secure Boot must be disabled: the EFI loader is not signed. The loader uses
UEFI GOP for graphics and loads the kernel and `STORAGE.IMG` from the same
boot volume. The FAT32 storage image is copied to RAM and remains writable
only until power-off or reboot.
Verified HTTPS additionally requires a correctly configured UEFI real-time
clock; certificate checks fail closed if firmware time is unavailable or invalid.

## Create boot media

Run from the project directory:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_media.ps1
```

The script builds the normal image and creates a bootable UEFI ISO plus a
GPT-partitioned USB disk image under `dist`. No external ISO tool is required.
To create only the USB image:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_media.ps1 -UsbOnly
```

Write the generated `*-usb.img` to a spare USB drive with a raw-image writer
such as Rufus in DD mode or balenaEtcher. This erases the selected drive;
check the device carefully before writing. The ISO can be burned to DVD or
written to USB with a tool that preserves UEFI boot support. On first boot,
select the USB/DVD's UEFI entry in firmware setup and disable Secure Boot.

## Check boot without an IDE disk

The RAM-disk path can be tested independently of QEMU's IDE storage device:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -NoRun -PythonTest
py tools/test_boot.py --ramdisk
```

The test requires the EFI loader to report `[EFI] storage image loaded` and
the guest to complete its Python and audio smoke tests. To test interactive
shell input with the ordinary IDE-backed test path, use
`py tools/test_boot.py --shell`.

After creating media, the same guest test can boot either generated artifact
directly:

```powershell
py tools/test_boot.py --shell --media-image dist\PhobOS-...-usb.img
py tools/test_boot.py --shell --iso-image dist\PhobOS-...iso
```

## Hardware scope and limits

This is an early hardware-boot path, not a claim of broad PC compatibility.
It requires x86-64, UEFI, a usable GOP pixel format, and sufficient RAM for
the kernel, heap, stack, storage image, and low-memory DMA pool. The kernel's
direct-disk fallback supports a raw FAT32 volume on the primary legacy ATA
channel; it does not read partition tables. The ATA PIO driver probes the
primary-channel master and slave with IDENTIFY DEVICE, skips absent and ATAPI
devices, reports the model/addressing mode in `sysinfo`, and uses LBA28 or
LBA48 commands as supported by the selected disk. FAT32 is currently limited
to 32-bit sector numbers and still mounts only a raw FAT32 volume at sector 0.
Secondary IDE channels, AHCI, NVMe and GPT boot-disk mounting are not covered.

An experimental, read-only xHCI/Bulk-Only USB mass-storage path is available
for one 512-byte-sector device connected at boot. The Disk Manager shows its
inquiry strings, capacity, and MBR/GPT partitions with a best-effort
filesystem signature. The QEMU `qemu-xhci`/`usb-storage` path is verified by
the boot test; physical hardware has not yet been verified. It does not mount
external volumes in File Explorer, write or format media, support hotplug, or
support UAS. AHCI, NVMe, xHCI input, Wi-Fi, HDA audio, ACPI-based resource
discovery, and Secure Boot are not implemented. The existing RTL8139, AC97,
and PS/2 drivers have only been verified in QEMU.

The generated ISO/USB image boots with a RAM-backed FAT32 volume, so it does
not require a supported internal hard drive. Files written to that volume are
not persistent across restarts. QEMU tests validate the UEFI handoff and
guest behavior, but do not substitute for testing on the intended PC; make
backups and use non-critical hardware first.

## PS/2 mouse wheel

The PS/2 mouse driver negotiates IntelliMouse (ID 3) and Explorer (ID 4)
extensions and queries the resulting device ID before enabling streaming.
Standard devices retain ID 0 and three-byte packets. Wheel modes use four
bytes; ID 3 has a signed eight-bit wheel delta, while ID 4 has a signed
four-bit delta plus two additional button bits. The layouts and negotiation
follow [Microsoft's PS/2 mouse protocol documentation](https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/keyboard-and-mouse-hid-client-drivers#activating-buttons-4-5-and-wheel-on-ps2-mice).

`mouseinfo` reports the negotiated protocol and cumulative wheel counter.
The GUI sends wheel input to the topmost window under the pointer without
changing keyboard focus. The additional buttons are exposed in `MouseState`
but currently have no desktop action. This adds PS/2 support, not USB HID,
Bluetooth, touchpad gestures or hotplug. Physical mice remain unverified.

`py tools/test_apps_model.py` covers all three packet formats, both wheel
directions, button masks, invalid headers and overflow. The QEMU test
`py tools/test_apps_drivers.py` exercises Explorer-mode negotiation and
actual wheel events in Browser and File Explorer; standard and ID 3 formats
are checked by model tests, not separate hardware runs.

## Real-time clock

`drivers/rtc.c` reads the CMOS RTC through ports `0x70`/`0x71`. It waits for
the update-in-progress flag to clear, retries until two consecutive second
reads agree, and validates the resulting date and time. BCD and binary
registers plus 12- and 24-hour modes are decoded. A two-digit year of 00-69
maps to 2000-2069 and 70-99 to 1970-1999.

The value is local time. PhobOS does not apply a time zone or daylight
saving, and it does not write to the RTC. If the CMOS battery is dead or the
firmware leaves the clock unprogrammed, `rtc_read` fails closed: the Clock
app shows an unavailable message and the taskbar keeps its last valid time.
The calendar helpers are covered by host model tests; the CMOS read path is
checked by the `clocktest` shell command, which performs two reads, validates
both values and their consistency, and prints `CLOCK RTC PASS`.
`py tools/test_boot.py --shell` invokes it in the QEMU guest.

`py tools/test_clock_model.py` compares the pure calendar helpers in
`drivers/rtc_calendar.c` with Python's calendar module for 1970-2199, including
timestamp distances across midnight and year boundaries.

## Screenshots

`drivers/screenshot.c` reads the current double-buffered GOP framebuffer and
writes a 24-bit BMP with a bottom-up pixel order. It uses `fat32_create_file`,
so files are create-only: existing names are never overwritten. The auto-naming
path tries `SNAP0001.BMP` through `SNAP9999.BMP` and uses the first free name.
The temporary BMP buffer is allocated from the kernel heap and released again
after the write.

PrintScreen triggers the same path from the desktop and shows a short
notification. The `screenshottest` shell command captures the screen, opens the
new file, compares its size with the current resolution and verifies the `BM`
signature. `py tools/test_boot.py --shell` runs it and expects
`SCREENSHOT PASS`. There is no screen-copy clipboard; the file on FAT32 is the
result.
