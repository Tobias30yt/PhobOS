# Desktop und Apps

Der Desktop bietet Fenster, Startmenü, Taskleiste und Tastatur-/Mausbedienung. Im Startmenü stehen folgende Apps:

| App | Verwendung |
| --- | --- |
| Terminal | Shell-Befehle im Desktopfenster |
| File Explorer | FAT32-Dateien ansehen, Ordner und einfache Textdateien erstellen |
| Settings | Personalisierung und Anzeigeoptionen |
| Media Player | Unterstützte WAV-/MP3-Dateien abspielen |
| Browser | Webseiten mit begrenzter HTML/CSS/JavaScript-Unterstützung ansehen |
| Disk Manager | Erkannte USB-Speicherinformationen und Partitionen ansehen |
| Calculator | Grundrechenarten, Klammern, `ans` und Verlauf |
| System Monitor | Laufzeit, Kernel-Heap, Netzwerk und erkannte Geräte |
| Clock | Uhr, Monatskalender, Stoppuhr und Countdown |

## Fenster und Tastatur

| Tastenkürzel | Aktion |
| --- | --- |
| Windows-Taste / `Ctrl+Esc` | Startmenü öffnen |
| `Win+E` / `Win+B` | Dateimanager / Browser öffnen |
| `Win+Tab` oder `Alt+Tab` | Zwischen Fenstern wechseln |
| `Win+Links` / `Win+Rechts` | Fenster an Bildschirmhälfte andocken |
| `Win+Oben` / `Win+Unten` | Maximieren / vorherige Größe wiederherstellen oder minimieren |
| `Win+D` | Desktop anzeigen oder Fenster zurückholen |
| `Alt+F4` | Aktives Fenster schließen |
| `Ctrl+Shift+Esc` | Systemmonitor öffnen |

Fenster lassen sich an der unteren rechten Ecke skalieren. Doppelklick auf die
Titelleiste schaltet zwischen maximiert und normal um. Laufende Apps sind über
ihre Taskleistensymbole erreichbar.

## Dateien erstellen

Win+E öffnet den Dateimanager. `Ctrl+N` erstellt eine Textdatei; `Ctrl+Shift+N` einen Ordner. Der einfache Editor unterstützt ASCII und Dateien bis 2 KiB. FAT-Dateinamen folgen dem 8.3-Format. Bestehende Dateien können nicht überschrieben werden.

Pfeiltasten wählen Einträge aus, Enter öffnet sie, Backspace geht eine Ebene zurück. `Esc` fragt bei einem ungespeicherten Entwurf nach.

Der Editor unterstützt Cursorbewegung und Löschen; `Ctrl+S` oder **Save** speichert.
Dateien sind auf 2 KiB ASCII und FAT-Kurznamen begrenzt. Überschreiben,
Umbenennen, Löschen und Unicode-Bearbeitung fehlen. Ein Fehler beim Schreiben
lässt den Entwurf zur Wiederholung geöffnet. Auf dem normalen QEMU-IDE-Datenträger
bleiben gespeicherte Dateien nach einem Neustart erhalten; die RAM-Disk des
USB-/ISO-Bootpfads ist flüchtig.

## Weitere Bedienhinweise

- **Calculator:** `calculator (2+3)*4` berechnet direkt in der Shell. Die App
  unterstützt Grundrechenarten, Klammern, `ans` und die letzten zwölf Ergebnisse.
- **System Monitor:** zeigt Laufzeit, Kernel-Heap, offene Fenster, Auflösung,
  Speicherpfad, erkannte USB-Geräte und Netzwerkzähler. `P` pausiert, `R`
  aktualisiert.
- **Clock:** `clock` öffnet die App, `date` zeigt Datum und Uhrzeit. `Tab`
  wechselt Kalender, Stoppuhr und Countdown. Die CMOS-Zeit wird als lokale Zeit
  ohne Zeitzonen- oder Sommerzeitumrechnung gelesen.
- **Screenshots:** `PrintScreen` speichert ein BMP auf FAT32. Die Shell-Befehle
  `screenshot [DATEI.BMP]` und `screenshottest` sind ebenfalls verfügbar.
- **Mausrad:** scrollt das Fenster unter dem Mauszeiger. USB-Mäuse und
  Touchpads werden nicht unterstützt.

Der [Browser](Browser) hat eigene Bedienhinweise und dokumentierte Weblimits.

## Clock

`Tab` wechselt zwischen Kalender, Stoppuhr und Countdown. Die Stoppuhr unterstützt Start/Pause, Zwischenzeiten und Zurücksetzen. Im Countdown Sekunden eingeben und mit `S` oder Enter starten.
