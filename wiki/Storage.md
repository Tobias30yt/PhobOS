# Dateisystem und Speicher

PhobOS verwendet FAT32. Der Kernel unterstützt FAT32 auf einem rohen Volume ab Sektor 0; Partitionssuche und Mounten beliebiger Partitionen gehören nicht zum Dateisystempfad.

## QEMU

Der normale QEMU-Build verwendet `build/compiled/bin/storage.img`. Änderungen auf diesem IDE-Datenträger bleiben in der Datei gespeichert. Automatisierte Tests verwenden eigene Kopien, wenn sie Schreibvorgänge prüfen.

## USB-Bootmedium

Der UEFI-Bootpfad kann `STORAGE.IMG` von der EFI-Partition in eine RAM-Disk laden. Änderungen dort gehen beim Ausschalten verloren. Das USB-/ISO-Medium ist kein persistentes Installationssystem.

## USB-Massenspeicher

Ein experimenteller xHCI/Bulk-Only-Treiber erkennt ein einzelnes Gerät und liest Geräte-/Partitionsinformationen. Externe Partitionen in File Explorer mounten, schreiben, Hotplug und UAS werden nicht unterstützt.

## IDE

Der ATA-PIO-Treiber erkennt Master und Slave am primären IDE-Kanal und unterstützt IDENTIFY sowie LBA28/LBA48. FAT32 beschränkt den aktuellen Dateisystempfad weiterhin auf 32-Bit-Sektornummern. AHCI, NVMe und sekundäre IDE-Kanäle sind nicht implementiert.
