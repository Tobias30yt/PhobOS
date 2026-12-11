# PhobOS Wiki

PhobOS ist ein experimentelles x86-64-Betriebssystem mit eigenem Kernel, UEFI-Bootpfad und grafischem Desktop. Diese Wiki beschreibt den belegten Projektstand, die Bedienung und die Entwicklungsumgebung.

> **Status:** Frühes Entwicklungsprojekt. Die dokumentierten Funktionen sind überwiegend in QEMU/OVMF geprüft; ein breiter Test auf echter Hardware steht aus.

## Schnellstart

- [Was ist PhobOS?](Overview)
- [PhobOS in QEMU starten](Getting-Started)
- [Desktop und Apps verwenden](Desktop-and-Apps)
- [Shell-Befehle](Shell)
- [Hardware und Treiber](Hardware)
- [Entwickeln und bauen](Development)

## Themen

| Bereich | Inhalt |
| --- | --- |
| [Apps](Desktop-and-Apps) | Dateimanager, Browser, Rechner, Uhr, Monitor und weitere Apps |
| [Browser](Browser) | Unterstützte Webfunktionen, Bedienung und Ressourcenlimits |
| [Speicher](Storage) | FAT32, QEMU-Datenträger, USB-Speicher und Grenzen |
| [Netzwerk](Networking) | RTL8139, IP, DNS, HTTP/HTTPS und Browser |
| [Entwicklung](Development) | Toolchain, Quellcode, Build und App-SDK |
| [Tests](Testing) | Modell-, QEMU- und Hardwareprüfungen |
| [Roadmap](Roadmap) | Grenzen und geplante Arbeit |

## Dokumentationsregeln

- Beschreibe nur Funktionen, die im aktuellen Quellcode oder durch einen aktuellen Test belegt sind.
- Trenne QEMU-Ergebnisse klar von Ergebnissen auf echter Hardware.
- Nenne Treibergrenzen auf der jeweiligen Themenseite.
