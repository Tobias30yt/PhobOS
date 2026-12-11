# Hardware und Treiber

## Boot

- x86-64 UEFI, Secure Boot muss ausgeschaltet sein
- UEFI GOP für die Anzeige
- Kernel und Bootdaten von der EFI-Systempartition
- USB-/ISO-Boot kann das Datenimage als flüchtige RAM-Disk laden

Der EFI-Loader ist nicht signiert. Secure Boot wird nicht unterstützt.

## Treiberübersicht

| Gerät | Stand |
| --- | --- |
| PCI | Enumeration und Geräteklassenabfrage |
| ATA PIO | Primärer IDE-Kanal, Master/Slave, IDENTIFY, LBA28/LBA48 |
| xHCI USB Mass Storage | Ein Gerät, Bulk-Only, lesender Diagnosepfad |
| RTL8139 Ethernet | QEMU verifiziert; weitere Adapter fehlen |
| PS/2 Tastatur/Maus | QEMU verifiziert; Mausrad und zusätzliche Tasten |
| AC’97 | QEMU-Audioausgabe getestet |
| CMOS RTC | Lesen und Plausibilitätsprüfung |
| GOP | Framebufferanzeige und Softwarekomposition |

## Noch offen

AHCI, NVMe, USB-HID-Tastatur/Maus, WLAN, Bluetooth, Touchpad, Secure Boot, ACPI-basierte Ressourcenermittlung und umfassende Tests auf echten Rechnern.

Die Kompatibilität ist begrenzt. QEMU-Tests ersetzen keinen Hardwaretest.
