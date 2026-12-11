# Netzwerk

Der Gast nutzt den RTL8139-Treiber und lwIP 2.2.1. QEMU User Networking stellt NAT, DHCP und DNS bereit. Übliche QEMU-Adressen sind `10.0.2.15` für den Gast, `10.0.2.2` als Gateway/Host und `10.0.2.3` als DNS-Server; sie sind keine fest im Gast codierten Adressen.

```text
netinfo
netinfo wait
nslookup example.com
nslookup -6 example.com
httpget https://example.com/
```

`netinfo wait` wartet bis zu 10 Sekunden auf DHCP. Der Bootvorgang wartet nicht auf eine Adresse. `httpget` unterstützt HTTP und HTTPS und gibt bis zu 4096 Byte aus.

HTTPS prüft Zertifikatskette und Hostnamen. Es gibt keinen Rückfall auf unverschlüsseltes HTTP. Die Prüfung benötigt eine gültige UEFI-Uhr.

HTTPS verwendet Mbed TLS mit TLS 1.2/1.3, einem gebündelten CA-Speicher und obligatorischer Zertifikatsketten- und Hostnamenprüfung. Eine gültige UEFI-Uhr ist erforderlich; bei ungültiger Uhr oder Zertifikaten schlägt die Verbindung fehl.

PhobOS stellt native Kernel- und CPython-Netzwerkfunktionen für DNS, HTTP(S), TCP und UDP bereit. Python CPU-Schleifen müssen gelegentlich `net_poll()` aufrufen; es gibt keinen unabhängigen Netzwerkthread. Diese Schnittstelle ist keine POSIX-Socket-API, und Pythons `socket`, `ssl`, `requests` und `urllib` werden dadurch nicht aktiviert.

Der Browser kann HTML mit CSS und JavaScript sowie gleichherkunftliche PNG-Bilder laden. Seine Funktionen und Grenzen stehen auf der Seite [Browser](Browser). Netzwerkadapter außer RTL8139 und WLAN sind nicht implementiert. IPv6-Fragmentierung über QEMUs User-Networking ist nicht vollständig verifiziert.

## Netzwerktests

```powershell
py tools/test_network.py
py tools/test_network.py --internet
py tools/test_network.py --no-nic
```

Die Tests booten den echten Gast in QEMU. `--internet` benötigt Host-Internetzugang und DNS; `--no-nic` prüft den Boot ohne Netzwerkadapter. Ausführliche API-Beispiele und Grenzen stehen in `NETWORK.md` im Projektstamm.
