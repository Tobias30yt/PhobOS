# PhobOS 0.0.51: eingebautes CPython und AC97

CPython 3.13.11 ist statisch in den PhobOS-Kernel eingebaut. Python-Code läuft
auf der Gast-CPU in PhobOS. Der Windows-Interpreter wird nur beim Bauen für
Werkzeuge und die Erzeugung passender Frozen-Module verwendet.

## Starten und benutzen

Im Projektordner unter Windows:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1
```

Das baut Kernel, EFI-Loader und Apps, installiert PYTHON.ZIP und HELLO.PY
auf das FAT32-Abbild und startet QEMU mit einer Intel-AC97-Soundkarte.
`-NoRun` baut alles ohne QEMU-Start. `-CompileOnly` erstellt die Builddateien,
ohne das vorhandene Datenträgerabbild zu verändern.

In der **PhobOS-Shell**, nicht in PowerShell:

```text
python -c print(6*7)
python HELLO.PY
python -c import json;print(json.dumps([1,2,3]))
audio
python -c import phobos;phobos.tone(440,500)
```

`python` zeigt die Benutzung an. Es gibt noch keine interaktive Python-REPL
und kein `input()`. Skripte werden bis 1 MiB eingelesen. `sys.argv[0]` und
`__file__` werden auf den Skriptnamen gesetzt; zusätzliche Skriptargumente
unterstützt dieser Shell-Befehl noch nicht. Der Interpreter bleibt zwischen
Aufrufen initialisiert, einschließlich des gemeinsamen `__main__`-Namensraums.
Normale Python-Ausnahmen und `SystemExit` kehren zur PhobOS-Shell zurück.

## Verifizierter Stand, 2026-12-06

| Prüfung | Ergebnis |
| --- | --- |
| Ursprünglicher CPython-Probe | 4/4 Originaldateien kompiliert |
| Interpreter, SDK, Einbettung und ausgewählte musl-Funktionen | 214/214 Übersetzungseinheiten kompiliert |
| Vollständiger Kernel-Link mit CPython | Erfolgreich, keine undefinierten Symbole |
| Buildwarnungen | Kernel, lwIP und Apps mit `-Wall -Wextra -Werror`; vollständiger Build ohne Warnungen |
| Start im QEMU-Gast | CPython 3.13.11 initialisiert |
| Python-Ausführung | Generatoren, große Integer, Float-Potenz/Modulo, UTF-8-Codecs, JSON, Exceptions, Rekursionsgrenze und OOM-`MemoryError` |
| FAT32/Standardbibliothek | JSON aus PYTHON.ZIP importiert, Verzeichnis gelistet, Dateien gelesen |
| Shell-Integration | python -c, python HELLO.PY, Rückkehr nach `RecursionError`, `MemoryError`, Ausnahme und `SystemExit` |
| Audio | AC97-DMA; aufgezeichnetes Stereo-PCM, rund 0,495 s und 440,5 Hz für 440 Hz/500 ms |
| Media-Player | WAV im QEMU-Gast getestet; MP3 Layer III via minimp3 dekodiert und über AC97 ausgegeben, rund 5,65 s Testaudio |
| Desktop Media Player | Windows+M oeffnet die App; Enter spielt die ausgewaehlte WAV-Datei im QEMU-Gast tatsaechlich ab |
| SDK-Hosttest | Runtime-, Datei-, Verzeichnis-, Environment-, Locale-, Signal- und Kalendertests; 2.010 Binary64-Fälle |

Der Gasttest prüft echte Ergebnisse und beendet QEMU mit einem überprüften
Status. Der Tastaturtest startet das normale Image und sendet PS/2-Tasten über
QMP; er prüft Ausgabe, Shell-Erholung nach Rekursions-/Speicherfehlern, startet
den Desktop-Media-Player mit Windows+M und prüft die tatsächlich aufgezeichnete
Audioausgabe.
Die Testlaufwerke verwenden Snapshots bzw. eine Kopie des ESP.

```powershell
py tools/test_sdk.py
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -NoRun -PythonTest
py tools/test_boot.py
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -NoRun
py tools/test_boot.py --shell
```

**Nach einem -PythonTest-Build wieder normal bauen:** Das Testimage führt den
Selbsttest aus und beendet den Emulator. Das normale Image öffnet die Shell.
Logs und WAV-Aufnahmen liegen in `build/boot-test` bzw. `build/shell-test`.
Erfolgreiche Läufe schreiben `result.json` mit dem SHA-256 des getesteten
EFI-Images. `build/cpython/integration.json` dokumentiert den finalen
Kernel-Link und dessen Hash. Ein Hosttest allein belegt keine Gastausführung.

## Aufbau und Symbolanalyse

- `tools/cpython_build.py` liest die Original-Objektlisten aus CPythons Makefile
  und die Bootstrap-Module aus Modules/Setup.bootstrap.in. Ziel: x86-64 ELF,
  LP64, GIL, Single-Thread. Die Upstream-Quellen bleiben unverändert.
- `tools/prepare_cpython.py` verwendet exakt CPython 3.13.11 zur Erzeugung
  der Frozen-Module. Import-Bootstrap und Encodings sind eingebettet; weitere
  Python-Quellen liegen im unkomprimierten PYTHON.ZIP auf FAT32.
- `port/cpython/embed.c` initialisiert den Interpreter bei der ersten Nutzung
  und implementiert den Shell-Befehl. Suchpfade sind /PYTHON.ZIP und /.
- `kernel/runtime/tls.c` und linker.ld initialisieren ELF-TLS und FS.base.
- Der UEFI-Loader stellt 8 MiB Kernelstack bereit. CPython verwendet pymalloc;
  größere Allokationen verwenden den 64-MiB-Kernelheap.
- CPython startet mit einer Rekursionstiefe von 512. Ein fehlgeschlagener
  Interpreterstart wird als dauerhaft fehlgeschlagen markiert, statt einen
  möglicherweise teilweise initialisierten Runtime-Zustand erneut zu starten.
- `kernel/runtime/native.c` hält das schreibgeschützte Standardbibliotheks-ZIP
  einmal im Speicher; verschiedene Dateideskriptoren haben getrennte Cursor.
- `sdk/src` implementiert die verwendete libc/POSIX-Teilmenge. Ausgewählte
  unveränderte musl-1.2.5-libm-Quellen ergänzen Float-Potenz und Trigonometrie.
  Die Originallizenzen liegen in den jeweiligen vendor-Verzeichnissen.

```powershell
powershell -ExecutionPolicy Bypass -File tools/probe_cpython.ps1
powershell -ExecutionPolicy Bypass -File tools/build_cpython.ps1
```

`build/cpython/report.json` enthält Quellmanifest, Compilerbefehle und Fehler.
`missing-symbols.txt` nennt Referenzen außerhalb dieses Teilmanifests. Derzeit
sind es 53 Kernel-/Konsolen-/Dateisystem-/Audio- und Shell-Referenzen. Der
vollständige Build löst sie auf und prüft das finale ELF mit llvm-nm zusätzlich.

`tools/build_cpython.ps1 -Link` bleibt ein **isolierter Diagnose-Link** ohne
Kernelobjekte: Er scheitert erwartungsgemäß an diesen Referenzen. Sein
Py_BytesMain-Einstieg ist kein bootbares PhobOS-Programm. Für das lauffähige
Ergebnis immer `tools/build.ps1` verwenden.

## Aktuelle Grenzen

Dies ist ein eingebetteter Interpreter im Kernelkontext, kein isolierter
Ring-3-Python-Prozess. Native Threads, subprocess, Netzwerk, dynamische
Extension-Module, pip und viele optionale C-Module (z. B. math, _socket, _ssl)
sind noch nicht verfügbar. Das ZIP enthält auch Bibliotheksquellen, deren
optionale Abhängigkeiten deshalb noch nicht importierbar sind.

Dateideskriptoren unterstützen derzeit Lesen, Seek und Metadaten; Schreiben,
Löschen und Umbenennen sind nicht allgemein implementiert. FAT32 verwendet
kurze Namen. mkdir und Verzeichnisauflistung funktionieren. Realtime-/CPU-
Zeitabfragen sind nicht implementiert; time.monotonic() und Sleep verwenden
den PIT. Der Millisekundenzähler läuft nach etwa 49,7 Tagen über.

Locale ist C/POSIX; Unicode-Objekte und UTF-8-Codecs funktionieren in CPython.
Die Framebuffer-Konsole ist noch keine vollständige Unicode-/ANSI-Terminal-
Implementierung. Standard-Input-Lesen, vollständige libc und asynchrone
Prozesssignale fehlen. Der synchrone Interpreter kann bei endlosem Python-Code
die Shell blockieren; ein KeyboardInterrupt-Abbruch ist noch nicht angebunden.
Die Rekursionsgrenze ist kein Speicherschutz: Der Interpreter läuft weiterhin
im Kernel-Adressraum. Ein Fehler im nativen CPython-/Kernelcode kann daher das
gesamte System anhalten.

## Audio

`drivers/audio.c` unterstützt Intel ICH AC97 (PCI 8086:2415), getestet mit
QEMUs AC97-Gerät. PCI-I/O und Bus-Mastering werden aktiviert, Codec und
PCM-Out zurückgesetzt, anschließend spielen DMA-Deskriptoren den Puffer ab.
Die Wiedergabe wird auf Abschluss, FIFO-Fehler und Timeout geprüft.

`phobos.tone(hz, milliseconds)` unterstützt 20–12000 Hz und 1–1000 ms.
`phobos.play_pcm(data)` nimmt interleavtes Stereo-PCM mit 48000 Hz und
vorzeichenbehafteten 16-Bit-Little-Endian-Samples entgegen; längere Daten
werden blockweise abgespielt. Lückenlose Wiedergabe zwischen Blöcken ist noch
nicht garantiert. Fehlende Hardware oder DMA-Fehler werden als OSError gemeldet.
HDA, USB-Audio, Aufnahme und allgemeine Hardwareunterstützung fehlen noch.

## Projekt als ZIP exportieren

```powershell
powershell -ExecutionPolicy Bypass -File tools/pack.ps1
```

Der Export erscheint unter dist/PhobOS-<Zeitstempel>.zip. Er enthält Quellen,
SDK, **alle Tools**, Assets, Python-Beispiel und vendorte Quellen samt Lizenzen.
Ausgenommen sind insbesondere build, dist, Git-Metadaten, lokale venvs,
Caches und alte Exporte. Das Archiv enthält daher keine fertige EFI-Datei,
keine Disk-Images und keine generierten Hostwerkzeuge. Diese werden neu gebaut
bzw. heruntergeladen. Mit `-OutputPath C:\Pfad\PhobOS.zip` lässt sich das Ziel
festlegen; vorhandene Archive werden nicht überschrieben.

## FFmpeg- und Media-Player-Status

```powershell
powershell -ExecutionPolicy Bypass -File tools/probe_ffmpeg.ps1
```

FFmpeg 8.0.1 liegt als Quellcode unter `vendor/ffmpeg-8.0.1`. Der Probe
kompiliert sechs unveränderte libavutil-Dateien für PhobOS, linkt sie aber
nicht in den Kernel ein. Das ist **kein ausführbares FFmpeg**; weder
libavcodec noch libavformat oder HEVC sind in PhobOS eingebunden.

Der Shell-Befehl `media DATEI.WAV` ist ein eigener, begrenzter WAV-Player.
`media DATEI.MP3` dekodiert MPEG Layer III mit dem eingebetteten
CC0-Projekt minimp3 (Revision `48e3a085f0e1a99446b34614e1e7f17f09dc2e82`);
dies ist kein FFmpeg-Code. Der Lizenztext liegt in `vendor/minimp3/LICENSE`.
`ffmpeg` und `ffplay` sind aus Kompatibilitätsgründen Aliasnamen für `media`,
keine echten FFmpeg-Programme:

```text
media DATEI.WAV
media DATEI.MP3
```

Das **Media Player**-Symbol ist direkt an die Taskleiste angeheftet; Windows+M
oeffnet die App ebenfalls. Die Dateiliste zeigt
WAV- und MP3-Dateien im FAT32-Stammverzeichnis. Ein einfacher Klick markiert
einen Titel; Enter oder Doppelklick startet die Wiedergabe. Pfeiltasten waehlen
Titel aus. Die Wiedergabe ist synchron und blockiert die Desktop-Bedienung bis
zum Ende des Titels; Pause, Seek und Wiedergabelisten sind noch nicht
implementiert.

Das Taskleistenbild basiert auf Font Awesome Free 6.7.2 "music" von Fonticons,
Inc. (CC BY 4.0); Quelldatei und Bearbeitungs-/Attributionshinweis liegen in
`assets/icons/MEDIA.svg` und `assets/icons/MEDIA-LICENSE.txt`.

Unterstützt werden WAV-PCM 8/16/24/32 Bit mit 8–192 kHz sowie IEEE-Float32
und MP3 Layer III. Audio wird auf Stereo gemischt und linear auf 48 kHz resampelt. AAC, MP4/MOV,
H.264 und HEVC werden **nicht** dekodiert. PhobOS besitzt aktuell auch noch
keine Video-Framebuffer-Wiedergabe oder synchronisierte A/V-Uhr.

Für echte FFmpeg-Integration, MP4-Container und HEVC fehlen ein vollständiger
freestanding FFmpeg-Build (`libavutil`, `libavcodec`, `libavformat`), passende
PhobOS-SDK-Anpassungen und ein Videopfad. Die normale FFmpeg-Konfiguration
konnte in dieser Windows-Umgebung nicht ausgeführt werden, da keine
GNU-Make-Toolchain verfügbar ist. MP4- oder HEVC-Unterstützung wird nicht
behauptet.

Upstream: [CPython 3.13.11](https://www.python.org/downloads/release/python-31311/),
[musl](https://musl.libc.org/releases.html),
[FFmpeg-Quellarchive](https://ffmpeg.org/releases/).
