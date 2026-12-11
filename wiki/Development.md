# Entwicklung

## Quellcode

- `kernel/`: Kernel, Shell, Netzwerk, Browsersteuerung und Loader
- `drivers/`: ATA, USB/xHCI, Netzwerk, Eingabe, Audio, RTC und Screenshot
- `graphics/`: Desktop, Fenster, Apps und Renderer
- `filesystem/fat32/`: FAT32-Treiber
- `apps/`: gebündelte Apps
- `sdk/`: natives App-SDK
- `tools/`: Build-, Medien- und Testskripte
- `vendor/`: dokumentierte Drittanbieterquellen

## Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1 -CompileOnly
```

Der Build verwendet LLVM/Clang und LLD für x86-64; PowerShell orchestriert den Build. Toolpfade und Optionen stehen in `tools/build.ps1`.

## SDK

PhobOS enthält ein einfaches natives App-ABI und einen ELF64-Loader. Das SDK ist klein und stellt keine vollständige POSIX- oder Windows-API bereit. Drittanbieterquellen benötigen dokumentierte Version, Lizenz und Herkunft.

Bei Treiberänderungen unterstützte Geräte, Betriebsmodi und Grenzen dokumentieren. QEMU-Nachweise klar von Ergebnissen echter Hardware unterscheiden.
