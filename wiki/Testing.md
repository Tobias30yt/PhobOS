# Tests

Die Testskripte liegen unter `tools/`. QEMU-Tests laufen im Gast; Modelltests prüfen begrenzte Komponenten auf dem Host.

## Boot und Shell

```powershell
py tools/test_boot.py --shell
py tools/test_boot.py --ramdisk
```

## Browser und Netzwerk

```powershell
py tools/test_browser.py
py tools/test_browser.py --model-only
py tools/test_network.py
```

## Desktop und Apps

```powershell
py tools/test_desktop.py
py tools/test_apps_model.py
py tools/test_apps_drivers.py
py tools/test_explorer_model.py
```

## Uhr, RTC und Boot-Shell

```powershell
py tools/test_clock_model.py
py tools/test_boot.py --shell
```

Vor Veröffentlichung die Befehle mit dem aktuellen Skriptstand abgleichen. Ein bestandener QEMU-Test ist kein Nachweis für reale Hardware.

Der Desktop-Test nutzt eine eigene Datenträgerkopie unter `build/desktop-test`.
Der Browser-Test legt Bericht und Screenshots unter `build/browser-test` ab;
der Netzwerk-Test schreibt seine Ergebnisse unter `build/network-test`.
Die Testergebnisse beziehen sich auf die im jeweiligen Bericht angegebene
EFI-Version. Nur ein erfolgreicher Boot-/QEMU-Test bestätigt keinen Betrieb
auf echter Hardware.
