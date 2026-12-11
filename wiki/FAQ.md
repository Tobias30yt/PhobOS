# FAQ

## Läuft PhobOS auf meinem PC?

Das ist nicht allgemein bestätigt. Der dokumentierte Weg nutzt x86-64 UEFI und GOP; Secure Boot muss ausgeschaltet sein. AHCI, NVMe, WLAN, USB-HID und viele reale Geräte fehlen.

## Bleiben Dateien nach einem Neustart erhalten?

Auf dem normalen QEMU-IDE-Datenträger ja. Beim ISO-/USB-Boot kann das Datenimage in einer RAM-Disk liegen; dort gehen Änderungen beim Ausschalten verloren.

## Warum funktioniert HTTPS nicht?

HTTPS benötigt eine gültige Firmware-Uhr und passende CA-Zertifikate. Fehler bei Zertifikat oder Hostname werden abgewiesen; es gibt keinen unsicheren Fallback.

## Kann der Browser normale Webseiten vollständig darstellen?

Nein. HTML, CSS und JavaScript werden nur in einer begrenzten Teilmenge
unterstützt. Es gibt unter anderem keine Formulare, Cookies, Downloads oder
vollständige Browser-APIs. [Browser](Browser) beschreibt unterstützte Inhalte,
Ressourcenlimits und Bedienung.

## Warum lädt eine Seite langsam oder reagiert die Oberfläche nicht?

Netzwerkabrufe des Browsers laufen synchron und können die GUI während des
Abrufs vorübergehend blockieren. Eine laufende Anfrage lässt sich nicht
abbrechen.

## Wo melde ich einen Hardwarefehler?

Notiere PC-Modell, Bootmedium, genaue Schritte und serielle Ausgabe. Entferne persönliche Daten, bevor du Logs veröffentlichst.
