# Shell

`help` zeigt Befehle des aktuellen Builds. Beispiele:

| Befehl | Zweck |
| --- | --- |
| `sysinfo` | Kernel-, Anzeige- und erkannte IDE-Informationen |
| `ls [PFAD]` | FAT32-Inhalt auflisten |
| `cat PFAD` | Textdatei ausgeben |
| `mkdir PFAD` | Ordner erstellen |
| `write PFAD TEXT` | Textdatei erstellen |
| `clock` / `date` | Uhr/Kalender öffnen / Datum anzeigen |
| `calculator [AUSDRUCK]` | Rechner öffnen oder Ausdruck berechnen |
| `monitor` | Systemmonitor öffnen |
| `screenshot [DATEI.BMP]` | Bildschirm als BMP auf FAT32 speichern |
| `netinfo [wait]` | Netzwerkstatus anzeigen |
| `nslookup HOST` | DNS-Anfrage |
| `httpget URL` | HTTP-/HTTPS-GET |
| `python -c CODE` | Python-Ausdruck ausführen |
| `browser [URL]` | Desktopbrowser öffnen |
| `desktop` | Grafischen Desktop öffnen |

`python` startet CPython 3.13.11; `python -c "print(6 * 7)"` führt einen kurzen Ausdruck aus. `help` im Gast zeigt die Befehle des jeweiligen Builds.

## Diagnostik

`clocktest` prüft die CMOS-RTC, `screenshottest` prüft einen gespeicherten BMP-
Screenshot und `browsertest` führt Browser-Parser- und Layoutprüfungen aus.
`httpget` unterstützt HTTP und HTTPS. Für Details und Grenzen siehe die Seiten
[Browser](Browser) und [Netzwerk](Networking).
