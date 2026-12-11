# Browser

Die Desktop-App **Browser** verwendet Lexbor 3.0.0 zum Parsen von HTML, DOM,
URLs und CSS sowie QuickJS (2026-06-04) für JavaScript. Layout, Darstellung
und Desktop-Integration stammen aus PhobOS. Der Browser implementiert eine
begrenzte Teilmenge der Webplattform.

## Öffnen und bedienen

Im Startmenü **Browser** wählen, `Win+B` drücken oder in der Shell `browser`
beziehungsweise `browser URL` eingeben. Beim Start zeigt `about:home` eine
lokale Demoseite; `about:blank` öffnet eine leere Seite.

| Eingabe | Aktion |
| --- | --- |
| `Ctrl+L`, Adresse oder Suchtext, Enter | URL öffnen oder Google-Suche starten |
| Tab | Adressbearbeitung umschalten |
| Zurück / Vorwärts / Reload in der Werkzeugleiste | Navigation steuern |
| Links / Rechts / `R` außerhalb der Adressbearbeitung | Zurück / vorwärts / neu laden |
| Page Up / Page Down | Seite scrollen |
| Link anklicken | Link öffnen |

Ein Hostname ohne Schema wird als HTTP-Adresse behandelt. Ein einzelnes
Suchwort startet eine Google-Suche über HTTPS. HTTPS prüft Zertifikatskette und
Hostname; es gibt keinen unsicheren HTTP-Fallback. Dafür muss die UEFI-Uhr
gültig sein. Siehe [Netzwerk](Networking) für den Transport.

## Unterstützte Inhalte

- HTML-Parsing mit Fehlerkorrektur, Überschriften, Absätzen, Listen,
  vorformatiertem Text, Links und Textumbruch beim Ändern der Fensterbreite.
- Relative Links, Redirects (bis zu fünf), Basis-URLs, Anker im selben
  Dokument und Verlauf mit bis zu 16 Einträgen.
- HTML- und Textantworten. UTF-8 wird dekodiert; fehlerhafte Sequenzen werden
  ersetzt. Nicht unterstützte MIME-Typen werden als Fehler angezeigt.
- CSS aus `style`-Attributen, `<style>` und gleichherkunftlichen Stylesheets.
  Unterstützt werden unter anderem Farben, Schrift, Abstände, Größen,
  Flexbox, ein begrenzter Teil von Grid, CSS-Variablen und Breiten-Media-Queries.
- Gleichherkunftliche PNG-Bilder; GIF, JPEG, WebP, SVG und CSS-Hintergrundbilder
  werden nicht unterstützt.
- JavaScript über QuickJS mit begrenzter DOM-, Ereignis-, Timer- und Promise-
  API. Inline- und gleichherkunftliche externe Skripte laufen nach dem Parsen.

Die Implementierung deckt weder die vollständigen CSS-Standards noch die
vollständige DOM- oder Browser-API ab. Formulare, Cookies, Downloads, Tabs,
WebSockets, Worker, `fetch`, Module und Multimedia fehlen. HTTP/2 und HTTP/3
werden nicht verwendet. Die Seite mit allen Detailgrenzen liegt im
Projektstamm unter `BROWSER.md`.

## Ressourcen- und Sicherheitsgrenzen

Eine Antwort ist auf 128 KiB begrenzt; Layout und Lexbor-Speicher haben feste
Grenzen. Gleichherkunftliche Subressourcen unterliegen eigenen Größen- und
Zeitlimits. JavaScript hat ein 8-MiB-Heaplimit und wird nach begrenzter
Ausführungszeit unterbrochen. QuickJS erhält keine Datei- oder Prozess-APIs.
Diese Grenzen bilden keine Prozessisolation: Parser, Skripte und Browser laufen
derzeit im Kernel. Ein synchroner Abruf blockiert vorübergehend die GUI; es gibt
keinen Abbruch laufender Abrufe.

## Entwicklerprüfung

```powershell
py tools/test_browser.py
py tools/test_browser.py --model-only
```

Der vollständige Test bootet den Gast in headless QEMU und prüft unter anderem
Navigation, Layout, GUI-Eingaben, CSS und JavaScript. `--model-only` führt die
Parser-, Layout- und Skriptprüfungen ohne HTTP-/GUI-Fixtures aus. Erfolgreiche
Läufe melden `BROWSER_ALL_PASS`; Berichte und Screenshots liegen unter
`build/browser-test` beziehungsweise `build/browser-model-test`.
