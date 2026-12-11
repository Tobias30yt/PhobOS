# Überblick

PhobOS ist ein eigenständiges x86-64-Betriebssystem. Der Kernel wird in C und Assembly entwickelt. UEFI lädt den Kernel; die grafische Oberfläche nutzt den GOP-Framebuffer.

## Aktueller Funktionsumfang

- UEFI-Bootloader und ELF64-Kernel
- Desktop mit Fenstern, Taskleiste, Startmenü und Tastatur-/Mausbedienung
- Interaktive Shell und FAT32-Dateisystem
- Dateimanager mit einfacher Textdatei- und Ordnererstellung; neu angelegte Dateien können gespeichert werden
- Terminal, Einstellungen, Medien-App, Browser, Disk Manager, Rechner, Systemmonitor und Uhr mit Kalender, Stoppuhr und Countdown
- CPython 3.13.11 als integrierte Laufzeit
- RTL8139-Netzwerk, lwIP, TCP/UDP-APIs und HTTPS mit Zertifikatsprüfung
- Browser mit Lexbor-HTML/CSS-Verarbeitung, QuickJS und begrenzter DOM-API
- PS/2-Tastatur und Maus, AC’97-Audio sowie CMOS-RTC

Details und Einschränkungen stehen auf den Themenseiten. AHCI, NVMe, WLAN, USB-HID und Secure Boot sind nicht implementiert. Die Anwendungen laufen im Kernel; die Ressourcenlimits des Browsers sind keine Prozessisolation.

## Stand richtig einordnen

Ein erfolgreicher QEMU-Test belegt das Verhalten in der emulierten Umgebung. Er bestätigt nicht automatisch die Funktion auf realer Hardware.
