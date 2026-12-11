# Erste Schritte

## Voraussetzungen

Der dokumentierte Entwicklungsweg verwendet Windows, PowerShell, LLVM/Clang, LLD, NASM, CMake, Ninja und QEMU mit OVMF.

## Bauen und in QEMU starten

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1
```

Nur kompilieren, ohne QEMU zu starten:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1 -CompileOnly
```

Nach dem Booten `desktop` eingeben. Die Windows-Taste öffnet das Startmenü; `Esc` verlässt den Desktop.

## Desktop öffnen

`Win+E` öffnet den Dateimanager, `Win+B` den Browser, `Win+Tab` wechselt Fenster und `Win+D` zeigt den Desktop. `Ctrl+Esc` öffnet das Startmenü. Die Tastaturkürzel und App-Funktionen sind unter [Desktop und Apps](Desktop-and-Apps) dokumentiert.

## Erste Shell-Befehle

```text
help
sysinfo
ls
clock
calculator (2+3)*4
netinfo
python -c "print(6 * 7)"
```

Mit `help` im laufenden System die aktuelle Befehlsliste anzeigen.
