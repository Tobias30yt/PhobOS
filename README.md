# PhobOS

PhobOS ist mein eigenes x86-64-Betriebssystem, benannt nach dem Geometry-Dash-Level **Phobos**. Ich entwickle den Kernel in **C und Assembly**, ohne Linux als Basis. Langfristig soll man Programme direkt in PhobOS schreiben, kompilieren und starten können.

## Was schon läuft

- **Boot:** x86-64-UEFI-Bootloader und eigener ELF64-Kernel.
- **Oberfläche:** Framebuffer-Konsole mit TrueType-Schrift und interaktiver Shell.
- **Dateien:** FAT32, Shell-Befehle wie `ls` und `cat` sowie ein grafischer Dateimanager zum Anlegen von Ordnern und Textdateien. Tastaturnavigation, Textvorschau und Speicherung über einen QEMU-Neustart hinweg sind getestet.
- **Python:** CPython 3.13.11 läuft laut QEMU-Testbericht nativ über den Shell-Befehl `python`. Getestet wurden Berechnungen, Unicode, JSON, Dateizugriff und Skripte. Nach einem Python-Fehler kehrt man zur Shell zurück.
- **Audio:** Der AC’97-Treiber gibt Audio per DMA aus. Im QEMU-Test wurde ein Ton von rund 441 Hz bei angeforderten 440 Hz aufgezeichnet.
- **Desktop-Apps:** Rechner mit Mausbedienung und Verlauf, Systemmonitor für Laufzeit, Kernel-Heap, Netzwerk und erkannte Geräte sowie eine Uhr mit Monatskalender.

Der Entwicklungsstand bezieht sich auf QEMU. Ein Test auf echter Hardware ist noch nicht bestätigt.

## In Arbeit

- **FFmpeg:** Erste Originalmodule kompilieren im Build-Probe; der vollständige Port läuft noch nicht. Das erste Ziel ist, eine lokale Audiodatei zu dekodieren und über AC’97 abzuspielen.
- **Netzwerk:** RTL8139 und lwIP sind integriert. Lokale HTTP-Verbindungen und Browser-Navigation sind in QEMU getestet; weitere Netzwerkadapter und WLAN bleiben offen. Details stehen in [NETWORK.md](NETWORK.md).
- **Anwendungen:** Ein erster Loader ist im Projekt. Langfristig soll ein nativer C++-Compiler Apps direkt auf PhobOS bauen können.

## Entwickeln und testen

- **Host:** Windows mit PowerShell
- **Toolchain:** LLVM/Clang, LLD und NASM
- **Testumgebung:** QEMU mit OVMF für UEFI
- **Build-Skript:** [`tools/build.ps1`](tools/build.ps1). Aus dem Projektordner mit den für den aktuellen Checkout vorgesehenen Optionen starten.

Nach dem Booten in der Shell beispielsweise `sysinfo`, `ls` und `python` ausprobieren. Für einen kurzen Python-Test genügt `print(6 * 7)`. Datum und Uhrzeit zeigt `date`; `clock` öffnet Uhr und Kalender.

## Dateien auf dem Desktop erstellen

`desktop` startet die Oberfläche. **Win+E** öffnet den Dateimanager.
Die Werkzeugleiste bietet **Up**, **Folder +**, **Text +** und **Refresh**.
Ordner stehen vor Dateien; innerhalb dieser Gruppen wird nach Namen sortiert.

- **Pfeiltasten / Home / End:** Eintrag auswählen; **Enter** öffnet ihn.
- **Backspace:** übergeordneter Ordner; in der Vorschau zurück zur Dateiliste.
- **Ctrl+Shift+N:** Ordner anlegen. **Ctrl+N:** neue Textdatei schreiben.
- Nach dem Dateinamen mit **Enter** zum Text wechseln. **Ctrl+S** oder **Save** speichert.
- Im Text bewegen Pfeiltasten sowie Home/End den Cursor; Backspace/Delete löschen Zeichen.
- **Esc / Cancel** fragt bei einem Entwurf vor dem Verwerfen nach. **Enter** setzt die Bearbeitung fort.
- **Page Up/Down** blättert auch durch lange Dateivorschauen. **Esc** schließt zunächst die Vorschau, danach den Desktop.

Der erste Schreibablauf unterstützt ASCII-Text bis 2 KiB und FAT-Kurznamen
mit bis zu acht Zeichen plus optionaler dreistelliger Erweiterung (`NOTIZ.TXT`).
Bestehende Dateien bleiben schreibgeschützt; Überschreiben, Umbenennen,
Löschen und Unicode-Bearbeitung folgen später. Pro Ordner werden höchstens
62 Einträge angezeigt; bei mehr Einträgen erscheint ein Hinweis.
Ein Schreibfehler erhält den Entwurf für einen erneuten Versuch.

Auf dem normalen QEMU-ATA-Datenträger bleiben gespeicherte Dateien nach
einem Neustart erhalten. Der USB-/ISO-Bootpfad verwendet weiterhin eine
flüchtige RAM-Disk; siehe [HARDWARE.md](HARDWARE.md).

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1 -CompileOnly
py tools/test_explorer_model.py
py tools/test_desktop.py
```

Der Modelltest verwendet die echte Dateimanager-Logik, den FAT32-Treiber und
eine RAM-Kopie des Datenträgers. Er prüft Eingabegrenzen, Cursorbewegung,
lange Vorschauen und simulierte Schreibfehler. Der Desktop-Test bedient
QEMU per Maus und Tastatur, kontrolliert die geschriebenen FAT32-Daten
unabhängig und liest sie nach einem zweiten Boot erneut. Er verändert nur
`build/desktop-test/storage.img`; Screenshots und Bericht liegen daneben.

## Rechner, Systemmonitor und Mausrad

Die neuen integrierten Apps lassen sich über das Startmenü (Windows-Taste)
oder direkt aus der Shell öffnen:

```text
calculator
calculator (2+3)*4
monitor
```

**Calculator** unterstützt `+`, `-`, `*`, `/`, Klammern, Vorzeichen und
Dezimalpunkt oder Dezimalkomma. `ans` verwendet das letzte erfolgreiche
Ergebnis. Enter oder `=` berechnet, `C` leert die Eingabe; Pfeiltasten,
Home/End und Backspace/Delete bearbeiten sie. Nach einem Ergebnis startet
eine Ziffer eine neue Rechnung; ein Operator rechnet mit `ans` weiter.
Die letzten zwölf Rechnungen bleiben während der Sitzung im Verlauf
(sichtbar in einem mindestens 720 Pixel breiten Fenster).
Die Rechnung verwendet Gleitkommazahlen und zeigt höchstens sechs
Nachkommastellen; der Wertebereich ist ±1 Billion. Ausdrücke sind auf
95 Zeichen und 16 Verschachtelungsebenen begrenzt. Dies ist ein einfacher
Alltagsrechner, keine beliebig genaue oder wissenschaftliche Rechenumgebung.

**System Monitor** aktualisiert sich etwa einmal pro Gastsekunde. `P`
pausiert die Anzeige, `R` aktualisiert sie auch im pausierten Zustand.
Er zeigt den Kernel-Heap (nicht den gesamten physischen RAM), Laufzeit,
Anzahl offener Fenster, Grafikauflösung, Speicherpfad, USB-Gerätezahl,
PS/2-Mausmodus sowie Netzwerkstatus, IPv4-Adresse und Paketzähler.
CPU-Auslastung und Statistiken je Prozess sind noch nicht verfügbar.

**Win+Tab** oder **Alt+Tab** wechseln zwischen geöffneten Fenstern und
erhalten ihren Inhalt. Die vorhandenen fünf Taskleisten-Starter bleiben
erhalten; alle neun Apps sind über das Startmenü erreichbar.

**Fenster wie unter Windows:** **Win+Links/Rechts** dockt das aktive Fenster
an die linke bzw. rechte Bildschirmhälfte, **Win+Oben** maximiert und
**Win+Unten** stellt die vorherige Größe wieder her oder minimiert das
Fenster. Ein Doppelklick auf die Titelleiste schaltet zwischen maximiert und
normal um; an der unteren rechten Ecke lässt sich jedes Fenster mit der Maus
frei skalieren. Die Titelleisten-Schaltflächen minimieren, maximieren und
schließen das Fenster. **Alt+Tab** wechselt wie gewohnt zwischen Fenstern,
**Alt+F4** schließt das aktive Fenster und **Win+D** zeigt den Desktop bzw.
holt alle Fenster zurück. **Ctrl+Shift+Esc** öffnet den Systemmonitor,
**Ctrl+Esc** das Startmenü. Ein Klick auf ein laufendes Taskleisten-Symbol holt
ein minimiertes Fenster zurück oder minimiert das aktive; ein Klick auf Uhr
oder Datum öffnet die Uhr-App. Unter den Symbolen zeigt ein Strich laufende
Apps, ein kürzerer, gedämpfter Strich minimierte Fenster.

Der PS/2-Treiber handelt jetzt IntelliMouse-/Explorer-Pakete aus. Das
Mausrad scrollt das Fenster unter dem Mauszeiger, einschließlich Browser,
Dateiliste und langer Textvorschau. Außerhalb eines Fensters wird nicht
gescrollt. Standardmäuse ohne Rad verwenden weiterhin Drei-Byte-Pakete.
Die Zusatzknöpfe einer Fünf-Tasten-Maus sind in der Treiber-API verfügbar;
Zurück/Vorwärts-Aktionen sind ihnen noch nicht zugeordnet.
USB-HID-Mäuse und Touchpads benötigen weiterhin eigene Treiber.

```powershell
py tools/test_apps_model.py
py tools/test_apps_drivers.py
```

Die Modelltests prüfen Rechenfehler, Eingabegrenzen, Formatierung, Verlauf,
Monitor-Aktualisierung und signierte Mausraddaten. Der QEMU-Test prüft
Maus-/Tastaturbedienung, Startmenü, Fensterwechsel, Pause/Aktualisieren und
Scrollen über tatsächliche PS/2-Pakete. Er verwendet nur lokale HTTP-Fixtures
und eine eigene Datenträgerkopie unter `build/apps-drivers-test`.

## Uhr, Kalender und Echtzeituhr

Die Uhr ist über das Startmenü und den Shell-Befehl `clock` erreichbar.
Sie zeigt Wochentag, Datum, Uhrzeit und den Tag im Jahr.
Darunter steht ein Monatskalender; der heutige Tag ist mit `*` markiert.
Datum und Uhrzeit allein gibt der Befehl `date` aus.

```text
clock
date
```

- **Links/Rechts:** vorheriger bzw. nächster Monat.
- **Hoch/Runter:** vorheriges bzw. nächstes Jahr.
- **T:** zurück zum aktuellen Monat. **R:** Anzeige neu aufbauen.
- **Tab** schaltet zwischen Kalender, Stoppuhr und Countdown um. Die Stoppuhr nutzt **S/Enter** zum Starten und Pausieren, **L** für Zwischenzeiten und **R** zum Zurücksetzen. Im Countdown die Dauer in Sekunden eingeben, mit **S/Enter** starten oder pausieren; **R** setzt ihn zurück.
- Die Uhr aktualisiert die Sekundenanzeige etwa einmal pro Gastsekunde.

Der neue Treiber `drivers/rtc.c` liest die CMOS-Echtzeituhr. Er wartet auf
das Ende eines laufenden Updates, prüft den gelesenen Wert auf Stabilität und
akzeptiert nur plausible Datumswerte. BCD- und Binärmodus sowie 12- und
24-Stunden-Anzeige werden berücksichtigt. Die Uhr liefert lokale Zeit ohne
Zeitzonenumrechnung; die Sommerzeit wird nicht automatisch angepasst.
Auch die Uhrzeit in der Taskleiste kommt jetzt aus diesem Treiber.
Die reine Kalenderarithmetik liegt getrennt in `drivers/rtc_calendar.c`.

```powershell
py tools/test_clock_model.py
py tools/test_boot.py --shell
```

Der Modelltest vergleicht Schaltjahre, Monatslängen, Jahrestage und
Wochentage für die Jahre 1970 bis 2199 mit der Python-Standardbibliothek.
Im gebooteten System liest der Befehl `clocktest` die CMOS-Uhr zweimal,
prüft beide Werte und ihren Abstand und meldet `CLOCK RTC PASS`. Der
interaktive QEMU-Test führt diesen Befehl aus; QEMU liefert seine Uhrzeit
über die emulierte CMOS-RTC.

## Screenshots und Benachrichtigungen

**PrintScreen** speichert den aktuellen Bildschirm als 24-Bit-BMP auf die
FAT32-Datenplatte. Der Name wird automatisch als `SNAP0001.BMP`,
`SNAP0002.BMP` usw. gewählt; eine kurze Benachrichtigung unten rechts
bestätigt das Speichern. `screenshot [DATEI.BMP]` erledigt dasselbe über die
Shell, `screenshottest` speichert, liest die Datei erneut und prüft Dateigröße
und BMP-Kopf.

```text
screenshot
screenshot MEINBILD.BMP
screenshottest
```

`py tools/test_boot.py --shell` führt `screenshottest` aus und erwartet
`SCREENSHOT PASS`.

## Richtung: ein alltagstaugliches Desktop-System

Windows, macOS und Linux sind langfristige Vergleichsmaßstäbe. PhobOS ist
noch ein frühes eigenes Betriebssystem. Die nächsten größeren Arbeitsbereiche sind:

1. Dateibearbeitung und sichere Dateioperationen über den gesamten Desktop.
2. Prozessisolation, Multitasking und Wiederherstellung nach App-Abstürzen ausbauen.
3. Dauerhafte Installation und Speicher-/Eingabetreiber für echte Rechner.
4. Netzwerk, Browser und Audio für alltägliche Anwendungen erweitern.
5. Native Entwicklungswerkzeuge und ein konsistentes App-SDK.

Neue Funktionen sollen jeweils durch Tests im tatsächlich gebooteten System belegt werden.

## Nächste Meilensteine

- [ ] Eine Audiodatei mit FFmpeg dekodieren und abspielen.
- [x] Ein Netzwerkpaket in QEMU senden und die Antwort im Gast nachweisen (HTTP-Fixtures).
- [ ] Eine kleine eigenständige Anwendung über den Loader starten.
- [ ] Einen ersten Boot auf echter Hardware dokumentieren.
- [ ] Eine C++-App ohne Windows als Build-Host schreiben, kompilieren und starten.
