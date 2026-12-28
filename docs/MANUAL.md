# E-Bilanz Submitter — Benutzerhandbuch

> Elektronische Bilanzübermittlung ans Finanzamt per Kommandozeile.
> Version 1.2.0

---

## Inhaltsverzeichnis

1. [Übersicht](#übersicht)
2. [Installation](#installation)
3. [Schnellstart](#schnellstart)
4. [Excel-Vorlage](#excel-vorlage)
5. [CLI-Referenz](#cli-referenz)
6. [Modi & Pipelines](#modi--pipelines)
7. [Konfigurationsdateien](#konfigurationsdateien)
8. [ELSTER-Zertifikat](#elster-zertifikat)
9. [Ausgabedateien](#ausgabedateien)
10. [Validierungsregeln](#validierungsregeln)
11. [Exit-Codes](#exit-codes)
12. [Fehlerbehebung](#fehlerbehebung)
13. [Sicherheit](#sicherheit)
14. [Beispiele](#beispiele)

---

## Übersicht

`ebilanz-submit` ist ein CLI-Tool für die elektronische Übermittlung von Bilanzen kleiner Kapitalgesellschaften (GmbH, UG (haftungsbeschränkt)) an das deutsche Finanzamt über die ELSTER-Schnittstelle.

**Was es kann:**
- Bilanzdaten aus einer Excel-Vorlage (.xlsx) einlesen
- Daten validieren (21 Prüfregeln)
- XBRL-Datei nach HGB-Taxonomie 6.8 generieren
- Über das ERiC-SDK (ELSTER) ans Finanzamt senden

**Scope:**
- GmbH und UG (haftungsbeschränkt) — keine AG, keine Personengesellschaften
- Bilanz + GuV (Gesamtkostenverfahren)
- Keine Kapitalflussrechnung, kein Anhang, kein Lagebericht
- Handelsbilanz mit Überleitungsrechnung; die Überleitung gliedert nur Beteiligungen an Personengesellschaften um
- Taxonomie 6.8: für Wirtschaftsjahre, die nach dem 31.12.2024 beginnen. Für Wirtschaftsjahre ab 2026 wird eine neuere Taxonomie-Config benötigt.

---

## Installation

### Voraussetzungen (macOS)

```bash
brew install cmake pugixml cli11 spdlog nlohmann-json catch2
```

xlnt lädt der Build selbst herunter.

### Voraussetzungen (Windows)

Visual Studio mit C++-Workload und [vcpkg](https://vcpkg.io):

```powershell
vcpkg install pugixml cli11 spdlog nlohmann-json catch2
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:/pfad/zu/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

### Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Die ausführbare Datei liegt danach unter `./build/ebilanz-submit`.

### ERiC-SDK (optional, für Versand)

Das ERiC-SDK ist proprietär und muss separat von ELSTER heruntergeladen werden:

1. SDK herunterladen: https://www.elster.de/elsterweb/entwickler
2. JAR-Datei entpacken (ist ein ZIP-Archiv)
3. Native Libraries nach `external/eric-sdk/lib/` kopieren
4. Header nach `external/eric-sdk/include/` kopieren
5. CMake neu ausführen — das SDK wird automatisch erkannt (`WITH_ERIC=ON`)

```bash
# macOS: Quarantine-Attribut entfernen
xattr -d com.apple.quarantine external/eric-sdk/lib/*.dylib

# Ad-hoc Code-Signatur
codesign -s - external/eric-sdk/lib/*.dylib
```

Ohne ERiC-SDK kann das Tool trotzdem XBRL-Dateien generieren und validieren — nur der Versand ans Finanzamt ist nicht möglich.

### Tests ausführen

```bash
cd build && ctest --output-on-failure
```

---

## Schnellstart

### 1. Excel-Vorlage ausfüllen

Kopieren Sie `templates/ebilanz-template.xlsx` und füllen Sie alle Sheets aus (Stammdaten, Gesellschafter, Bilanz, GuV). Details: [TEMPLATE_GUIDE.md](../TEMPLATE_GUIDE.md).

### 2. Validieren

```bash
./ebilanz-submit --validate bilanz-2025.xlsx
```

### 3. XBRL generieren (ohne Versand)

```bash
./ebilanz-submit --output ./output bilanz-2025.xlsx
```

### 4. Test-Versand (Vorproduktion)

```bash
./ebilanz-submit --test --cert zertifikat.pfx bilanz-2025.xlsx
```

### 5. Echtversand

```bash
./ebilanz-submit --cert zertifikat.pfx bilanz-2025.xlsx
```

---

## Excel-Vorlage

Die Vorlage `templates/ebilanz-template.xlsx` hat vier Sheets: **Stammdaten**, **Gesellschafter**, **Bilanz** und **GuV**. Alle Felder, Spalten und Sonderfälle (Erstjahr, Anlagenspiegel, „davon“-Zeilen, Fehlbetrag) beschreibt [TEMPLATE_GUIDE.md](../TEMPLATE_GUIDE.md).

---

## CLI-Referenz

### Syntax

```
ebilanz-submit [OPTIONEN] <bilanz.xlsx>
```

### Positionales Argument

| Argument | Beschreibung |
|----------|-------------|
| `bilanz` | Pfad zur Excel-Datei mit Bilanzdaten (.xlsx). Muss existieren. |

### Modi

| Flag | Beschreibung |
|------|-------------|
| `-v, --validate` | Nur validieren, nicht senden. |
| `-t, --test` | Test-Modus (Vorproduktion). Daten werden nicht ans echte Finanzamt gesendet. |

`--validate` sendet nie, auch nicht zusammen mit `--test`.

### Zertifikat & Passwort

| Flag | Beschreibung |
|------|-------------|
| `-c, --cert <Datei>` | ELSTER-Zertifikat (.pfx). Pflicht bei Versand. |
| `-p, --password <Text>` | Zertifikat-Passwort. Bevorzugt über die Umgebungsvariable `EBILANZ_CERT_PASSWORD` setzen; sonst interaktive Abfrage ohne Echo. Ein auf der Kommandozeile übergebener Wert wird nach dem Einlesen aus `argv` überschrieben, taucht aber in der Shell-History auf. |

### Ausgabe

| Flag | Beschreibung |
|------|-------------|
| `-o, --output <Verzeichnis>` | Verzeichnis zum Speichern der XBRL-Dateien. Wird automatisch erstellt. |
| `-x, --xbrl <Datei>` | Gespeicherte ELSTER-Datei (`ebilanz-JJJJ-elster.xml`) direkt senden (überspringt Excel-Parsing und XBRL-Generierung). |

### ELSTER-Optionen

| Flag | Beschreibung |
|------|-------------|
| `--hersteller-id <ID>` | ELSTER HerstellerID (Pflicht für Übermittlung; alternativ Excel-Feld B24). |

Priorität der HerstellerID: CLI-Flag > Excel-Feld B24.

### Logging

| Flag | Beschreibung |
|------|-------------|
| `--verbose` | Debug-Level Ausgabe. |
| `--quiet` | Nur Fehler ausgeben. |
| `--log <Datei>` | Log-Datei. Standard: `./ebilanz.log`. |

### Konfiguration

| Flag | Standard | Beschreibung |
|------|----------|-------------|
| `--taxonomie <Datei>` | `config/taxonomie-6.8.json` | XBRL-Taxonomie-Mapping. |
| `--bufa <Datei>` | `config/bufa-verzeichnis.json` | Zuordnung der Finanzamtsnummern zu den Bundesländern. |

Die Standarddateien werden zuerst im aktuellen Verzeichnis gesucht (`./config`), dann im Projektverzeichnis, aus dem das Programm gebaut wurde.

### Sonstige

| Flag | Beschreibung |
|------|-------------|
| `-h, --help` | Hilfe anzeigen. |
| `--version` | Version anzeigen. |

---

## Modi & Pipelines

Je nach Kombination der Flags durchläuft das Tool unterschiedliche Pipelines.

### Nur Validierung (`--validate`)

```
Excel einlesen → Validieren → Ergebnis ausgeben
```

```bash
./ebilanz-submit --validate bilanz-2025.xlsx
```

Ausgabe bei Erfolg:
```
E-Bilanz Submitter v1.2.0
=================================================
[1/2] Excel-Datei einlesen...  OK
[2/2] Validierung...
  Bilanz ausgeglichen (100.000,00 EUR)  OK
  Jahresüberschuss konsistent  OK
  Alle Pflichtfelder vorhanden  OK
  Steuernummer konvertiert (5123045067890)  OK
  Formale Prüfung  OK

Validierung erfolgreich! Keine Fehler gefunden.
```

### XBRL generieren (`--output` ohne `--cert`)

```
Excel einlesen → Validieren → XBRL generieren → Dateien speichern
```

```bash
./ebilanz-submit --output ./output bilanz-2025.xlsx
```

Erzeugt:
- `output/ebilanz-2025.xbrl` — Reines XBRL-Instanzdokument
- `output/ebilanz-2025-elster.xml` — ElsterBasis-Wrapper (bereit für ERiC), nur mit HerstellerID

### Test-Versand (`--test --cert`)

```
Excel einlesen → Validieren → XBRL generieren → ERiC-Validierung → Vorproduktion senden
```

```bash
./ebilanz-submit --test --cert zertifikat.pfx bilanz-2025.xlsx
```

Sendet an den ELSTER-Testserver. Die Daten werden nicht an das echte Finanzamt übermittelt. Im Test-Modus wird ein `<Testmerker>` in die XML-Datei geschrieben.

### Echtversand (`--cert` ohne `--test`)

```
Excel einlesen → Validieren → XBRL generieren → ERiC-Validierung → Produktiv senden
```

```bash
./ebilanz-submit --cert zertifikat.pfx bilanz-2025.xlsx
```

Ausgabe bei Erfolg:
```
E-Bilanz Submitter v1.2.0
=================================================
[1/5] Excel-Datei einlesen...  OK
[2/5] Validierung...  OK
[3/5] XBRL-Datei generieren...  OK
[4/5] ERiC-Validierung...  OK
[5/5] An Finanzamt senden...  OK

Transfer-Ticket: 0000000000000000000000000000abcd
Status: Erfolgreich übermittelt
Datum: 2026-02-28T15:30:45Z
```

### Direkt-XBRL-Modus (`--xbrl`)

```
XBRL laden → ERiC-Validierung → Senden
```

```bash
./ebilanz-submit --xbrl ebilanz-2025-elster.xml --cert zertifikat.pfx
```

Überspringt Excel-Parsing und XBRL-Generierung. Erwartet wird die Datei mit dem ElsterBasis-Umschlag (`-elster.xml`), nicht die reine `.xbrl`-Datei. Wurde sie mit `--test` erzeugt, muss auch `--test` angegeben sein.

---

## Konfigurationsdateien

### taxonomie-6.8.json

Enthält das Mapping von Bilanz-/GuV-Positionen auf XBRL-Tags der HGB-Taxonomie.

```json
{
  "version": "6.8",
  "namespace": "http://www.xbrl.de/taxonomies/de-gaap-ci-2024-04-01",
  "mapping": {
    "sachanlagen_maschinen": "de-gaap-ci:bs.ass.fixAss.tan.machinery"
  },
  "auffangpositionen": {
    "sachanlagen": {
      "summeKey": "sachanlagen_summe",
      "detailKeys": ["sachanlagen_grundstuecke", "sachanlagen_maschinen"],
      "auffangTag": "de-gaap-ci:bs.ass.fixAss.tan.other"
    }
  },
  "summen": {
    "de-gaap-ci:bs.ass.fixAss": {
      "de-gaap-ci:bs.ass.fixAss.intan": 1,
      "de-gaap-ci:bs.ass.fixAss.tan": 1,
      "de-gaap-ci:bs.ass.fixAss.fin": 1
    }
  },
  "mussfelder": ["de-gaap-ci:bs.ass", "de-gaap-ci:bs.eqLiab"]
}
```

**mapping** enthält nur Einzelposten. Alle Summen rechnet das Programm über **summen** (Vorzeichen aus den amtlichen Calculation-Linkbases) und vergleicht sie mit den eingetragenen Werten.

**Auffangpositionen:** Wenn alle Einzelposten einer Gruppe leer sind, die Gruppensumme aber nicht, wird die Summe in die Auffangposition geschrieben.

**Taxonomie aktualisieren:** Neue JSON-Datei mit geänderten Tags, Summen und Mussfeldern anlegen und per `--taxonomie` angeben. Tags für Überleitungsrechnung, Anlagenspiegel und Unternehmensangaben stehen in `src/xbrl_generator.cpp` und müssen mitgeprüft werden.

### bufa-verzeichnis.json

Enthält die Zuordnung von Finanzamtsnummern zu Bundesländern und die Regeln zur Steuernummer-Konvertierung.

```json
{
  "bundeslaender": {
    "bayern": { "bufaPrefix": ["91", "92"], "bundeslandCode": "BY" }
  }
}
```

Die Steuernummer wird automatisch in das bundeseinheitliche 13-stellige Format konvertiert: Finanzamtsnummer (4 Ziffern) + `0` + letzte acht Ziffern der Steuernummer. Das gilt für alle Bundesländer, nur die Schreibweise der Steuernummer unterscheidet sich.

---

## ELSTER-Zertifikat

### Beschaffung

Ein ELSTER-Zertifikat (.pfx) erhalten Sie über https://www.elster.de. Für die E-Bilanz-Übermittlung benötigen Sie ein **Organisationszertifikat** (nicht das persönliche Zertifikat).

### Verwendung

```bash
# Passwort interaktiv eingeben (empfohlen)
./ebilanz-submit --cert zertifikat.pfx bilanz-2025.xlsx

# Passwort per Umgebungsvariable (für Automatisierung)
EBILANZ_CERT_PASSWORD="geheim" ./ebilanz-submit --cert zertifikat.pfx bilanz-2025.xlsx
```

Die interaktive Passwort-Eingabe unterdrückt das Terminal-Echo — das Passwort wird nicht auf dem Bildschirm angezeigt.

### Sicherheitshinweise

- Das Passwort wird **niemals** in Log-Dateien geschrieben
- Das Passwort wird nach Verwendung aus dem Speicher gelöscht (`secureZero`)
- Bei Skript-Automatisierung: Passwort per Umgebungsvariable übergeben, nicht im Klartext in Skripten

---

## Ausgabedateien

### XBRL-Instanzdokument (`ebilanz-JJJJ.xbrl`)

Reines XBRL-Instanzdokument nach HGB-Taxonomie. UTF-8 kodiert. Enthält:
- Contexts: `current` (Wirtschaftsjahr), `current_instant` (Bilanzstichtag)
- Entity-Identifier: Bundeseinheitliche 13-stellige Steuernummer
- Bilanz- und GuV-Positionen als XBRL-Facts
- Mussfelder der Taxonomie

### ElsterBasis-XML (`ebilanz-JJJJ-elster.xml`)

XBRL-Dokument eingebettet in den ElsterBasis-Umschlag. Struktur:

```xml
<Elster xmlns="http://www.elster.de/elsterxml/schema/v11">
  <TransferHeader version="11">
    <Verfahren>ElsterBilanz</Verfahren>
    <DatenArt>Bilanz</DatenArt>
    <Vorgang>send-Auth</Vorgang>
    <HerstellerID>00000</HerstellerID>
    ...
  </TransferHeader>
  <DatenTeil>
    <Nutzdatenblock>
      <Nutzdaten>
        <!-- XBRL-Instanzdokument -->
      </Nutzdaten>
    </Nutzdatenblock>
  </DatenTeil>
</Elster>
```

Im Test-Modus enthält der TransferHeader zusätzlich `<Testmerker>700000004</Testmerker>`.

### Transfer-History (`~/.ebilanz/history.json`)

Protokolliert alle Übermittlungen. Enthält **keine** Finanzdaten — nur Metadaten:

```json
{
  "transfers": [
    {
      "timestamp": "2026-02-28T15:30:45Z",
      "ticket": "0000000000000000000000000000abcd",
      "steuernummer": "12/345/67890",
      "wirtschaftsjahr": "2025",
      "testMode": true,
      "xbrlFile": "./output/ebilanz-2025.xbrl"
    }
  ]
}
```

### Log-Datei (`ebilanz.log`)

Detailliertes Protokoll der letzten Ausführung. Format:

```
[2026-02-28 15:30:45.123] [info] E-Bilanz Submitter v1.2.0 gestartet
[2026-02-28 15:30:45.124] [info] Stammdaten gelesen: Meine GmbH
[2026-02-28 15:30:45.156] [info] XBRL gespeichert: /tmp/ebilanz-2025.xbrl
```

Standard-Pfad: `./ebilanz.log`. Ändern mit `--log <Pfad>`.

---

## Validierungsregeln

Alle Regeln werden in Schritt 2 der Pipeline geprüft. Fehler (ERROR) brechen den Vorgang ab. Warnungen (WARNING) werden angezeigt, blockieren aber nicht.

| # | Regel | Typ | Bedingung |
|---|-------|-----|-----------|
| 1 | Bilanz ausgeglichen | ERROR | \|Aktiva − Passiva\| < 0,01 EUR, auch im Vorjahr (Spalte D) |
| 2 | Jahresüberschuss konsistent | ERROR | \|Bilanz-JÜ − GuV-JÜ\| < 0,01 EUR |
| 3 | Rechtsform & Mindestkapital | ERROR / WARNING | GmbH ≥ 25.000 EUR, UG (haftungsbeschränkt) ≥ 1 EUR |
| 4 | Steuernummer-Format | ERROR | Schreibweise eines Bundeslandes, z.B. `12/345/67890`, `123/456/78901`, `123/4567/8901`, `12345/67890` |
| 5 | BuFa-Nummer | ERROR | 4 Ziffern |
| 6 | Bundeseinheitl. Steuernummer | ERROR | 13 Ziffern (wird berechnet, wenn B3 leer ist) |
| 7 | Handelsregisternummer | ERROR | `HRB` und Nummer, Zusatz des Gerichts erlaubt (`HRB 12345 B`) |
| 8 | Pflichtfelder | ERROR | Alle Pflichtfelder nicht leer |
| 9 | Erstjahr-Konsistenz | WARNING | Vorjahreswerte = 0 wenn Erstjahr |
| 10 | Ergebnisverwendung | ERROR | Bekannter Wert; Ausschüttungsbetrag > 0 wenn nicht Thesaurierung |
| 11 | Wirtschaftsjahr-Dauer | ERROR | ≤ 12 Monate (§ 240 Abs. 2 HGB), Beginn vor Ende; Vorjahresbeginn (B29) plausibel |
| 12 | Bilanzstichtag | ERROR | Muss = Wirtschaftsjahr-Ende |
| 13 | PLZ | ERROR | 5 Ziffern |
| 14 | Größenklasse, Übermittlungsanlass | ERROR | Nur die Werte der Auswahlliste |
| 15 | Gesellschafter | ERROR | Mindestens einer, Art bekannt, volle Euro, Summe = gezeichnetes Kapital |
| 16 | Zwischensummen | ERROR | Jede Summenzeile = Summe ihrer Einzelposten; in der Bilanz darf eine Gruppe nur als Summe ausgefüllt sein (Auffangposition) |
| 17 | „davon“-Zeilen | ERROR | Ausgefüllt, sobald die Hauptzeile einen Betrag hat (0 ist erlaubt), und höchstens so hoch wie diese |
| 18 | Unzulässige Posten | ERROR | Keine selbst geschaffenen Schutzrechte, latenten Steuern, aktiven Unterschiedsbeträge (steuerlich unzulässig) und keine außerordentlichen Posten (entfallen seit BilRUG) |
| 19 | Fehlbetrag | ERROR | Negatives Eigenkapital steht auf der Aktivseite (§ 268 Abs. 3 HGB) |
| 20 | Anlagenspiegel | ERROR | Je Zeile: Vorjahr + Zugänge − Abgänge − Abschreibungen = aktuelles Jahr; Abschreibungen passen zur GuV |
| 21 | Kapitalentwicklung | ERROR / WARNING | ERROR, wenn das Eigenkapital stärker sinkt, als Ergebnis und Ausschüttungen (B28) erklären; WARNING, wenn Einlagen nicht zur Änderung von gezeichnetem Kapital und Kapitalrücklage passen |

**Hinweis zu Regel 3:** Die Rechtsform stammt aus Stammdaten B6 und steuert die Kapitalprüfung:

- `rechtsform` — ERROR, wenn B6 leer oder unbekannt ist (erlaubt: `GmbH`, `UG (haftungsbeschränkt)`). In diesem Fall wird keine Kapitalprüfung durchgeführt.
- `gmbh_kapital` — ERROR, wenn GmbH und gezeichnetes Kapital < 25.000 EUR (§ 5 Abs. 1 GmbHG).
- `ug_kapital` — ERROR, wenn UG und gezeichnetes Kapital < 1 EUR (§ 5a Abs. 1 GmbHG); WARNING ab 25.000 EUR, da die Sonderregeln des § 5a GmbHG dann nicht mehr gelten.
- `ug_ruecklage` — WARNING, wenn bei einer UG die geplante Ausschüttung mehr als 75 % des Jahresüberschusses beträgt (gesetzliche Rücklage nach § 5a Abs. 3 GmbHG). Hinweis, keine Blockade — ein Verlustvortrag kann die Grenze verschieben.

---

## Exit-Codes

| Code | Bezeichnung | Beschreibung |
|------|-------------|-------------|
| 0 | SUCCESS | Alle Operationen erfolgreich abgeschlossen |
| 1 | EXCEL_FILE_NOT_FOUND | Keine Excel-Datei angegeben oder Datei nicht gefunden |
| 2 | EXCEL_PARSE_ERROR | Excel-Datei konnte nicht gelesen werden (fehlende Sheets, falsches Format) |
| 3 | VALIDATION_FAILED | Mindestens eine Validierungsregel fehlgeschlagen |
| 4 | XBRL_GENERATION_FAILED | XBRL-Generierung fehlgeschlagen |
| 6 | CONFIG_LOAD_FAILED | Taxonomie- oder BuFa-Config fehlt oder ungültig |
| 10 | ERIC_INIT_FAILED | ERiC-SDK fehlt oder Initialisierung fehlgeschlagen; es wurde nichts übermittelt |
| 11 | ERIC_CERT_LOAD_FAILED | Zertifikat konnte nicht geladen werden |
| 12 | ERIC_VALIDATION_FAILED | ERiC-Validierung fehlgeschlagen |
| 13 | ERIC_SUBMIT_FAILED | Übermittlung vom Finanzamt abgelehnt |
| 99 | UNKNOWN_ERROR | Unbehandelter Fehler (Details in Log-Datei) |
| > 100 | — | Ungültige Kommandozeile, z.B. angegebene Datei existiert nicht |

Verwendung in Skripten:

```bash
./ebilanz-submit --validate bilanz.xlsx
if [ $? -eq 0 ]; then
    echo "Validierung OK"
elif [ $? -eq 3 ]; then
    echo "Validierungsfehler"
fi
```

---

## Fehlerbehebung

### „FEHLER: Excel-Datei konnte nicht gelesen werden"

**Exit-Code:** 2

- Prüfen, ob die Datei im `.xlsx`-Format vorliegt (nicht `.xls`)
- Prüfen, ob die Sheets `Stammdaten`, `Bilanz` und `GuV` vorhanden sind
- Die Meldung nennt Blatt und Zelle: Beträge müssen Zahlen sein, Datumsangaben `TT.MM.JJJJ`
- „Formel ohne berechnetes Ergebnis“: Datei in Excel oder LibreOffice öffnen und speichern
- Prüfen, ob die Datei nicht beschädigt oder durch ein anderes Programm gesperrt ist

### „FEHLER: Config laden fehlgeschlagen"

**Exit-Code:** 6

- Prüfen, ob `config/taxonomie-6.8.json` und `config/bufa-verzeichnis.json` existieren
- Gesucht wird in `./config`, danach im Projektverzeichnis des Builds (wichtig, wenn das Projekt verschoben wurde)
- Alternativ explizit angeben: `--taxonomie /pfad/zu/taxonomie.json`

### „FEHLER: Validierung fehlgeschlagen"

**Exit-Code:** 3

- Die Fehlermeldungen zeigen genau welche Regel(n) verletzt sind
- Häufige Ursachen:
  - Bilanz nicht ausgeglichen (Aktiva ≠ Passiva)
  - Steuernummer im falschen Format (richtig z.B. `12/345/67890`)
  - Handelsregisternummer ohne „HRB" Präfix
  - Ausschüttungsbetrag fehlt bei Ergebnisverwendung „ausschuettung"
  - Alte Vorlage ohne Blatt „Gesellschafter“: Werte in die aktuelle Vorlage übertragen
  - Rechtsform in B6 leer oder unbekannt (erlaubt: `GmbH`, `UG (haftungsbeschränkt)`)
  - Gezeichnetes Kapital unter dem Mindestkapital der Rechtsform (GmbH 25.000 EUR, UG 1 EUR)

### „ERiC-SDK nicht verfügbar"

- Das ERiC-SDK ist nicht installiert oder nicht auffindbar
- Validierung und XBRL-Generierung funktionieren trotzdem
- Für den Versand: SDK installieren (siehe [Installation](#installation))

### „FEHLER: ELSTER-Zertifikat konnte nicht geladen werden"

**Exit-Code:** 11

- Pfad zum Zertifikat prüfen
- Passwort prüfen (Groß-/Kleinschreibung beachten)
- Zertifikat muss im .pfx-Format vorliegen
- Zertifikat darf nicht abgelaufen sein

### ERiC-Validierung schlägt fehl

**Exit-Code:** 12

Die Übermittlung wird abgebrochen, es wird nichts gesendet. Die Meldungen von ERiC stehen in der Konsole und nennen die betroffene Position.

### macOS: „Library not loaded" bei ERiC-SDK

```bash
# Quarantine-Attribut entfernen
xattr -d com.apple.quarantine external/eric-sdk/lib/*.dylib

# Ad-hoc signieren
codesign -s - external/eric-sdk/lib/*.dylib
```

### Plugin-Fehler (Error 610001083)

Das ERiC-SDK benötigt ein `plugins/`-Verzeichnis. Sicherstellen, dass es im `lib/`-Verzeichnis neben den `.dylib`-Dateien liegt.

---

## Sicherheit

### Passwort-Schutz

- Zertifikat-Passwörter werden **niemals** geloggt (weder Konsole noch Datei)
- Passwörter werden nach Verwendung sicher aus dem Speicher gelöscht (`secureZero` mit `volatile`)
- Interaktive Passwort-Eingabe ohne Terminal-Echo

### Datenschutz

- **Keine Telemetrie**, keine Cloud-Anbindung, keine Analytics
- XBRL-Dateien werden nur lokal gespeichert (außer beim ELSTER-Versand)
- Transfer-History enthält **keine** Bilanzzahlen — nur Ticket, Zeitstempel, Steuernummer und Wirtschaftsjahr
- Alle Daten verbleiben auf dem lokalen Rechner

### Empfehlungen

- Zertifikat-Datei mit restriktiven Berechtigungen schützen (`chmod 600`)
- Generierte XBRL-Dateien nach dem Versand sicher aufbewahren
- Passwort nicht in Shell-History hinterlassen (interaktive Eingabe bevorzugen)
- Log-Dateien prüfen, bevor sie geteilt werden (enthalten keine Passwörter, aber Firmennamen/Steuernummern)

---

## Beispiele

### Nur validieren

```bash
./ebilanz-submit --validate bilanz-2025.xlsx
```

Prüft die Excel-Datei auf Fehler, ohne XBRL zu generieren oder zu senden.

### XBRL generieren und lokal speichern

```bash
./ebilanz-submit --output ./output bilanz-2025.xlsx
```

Generiert `output/ebilanz-2025.xbrl` und, wenn eine HerstellerID angegeben ist, `output/ebilanz-2025-elster.xml`. Kein Versand.

### Test-Versand an Vorproduktion

```bash
./ebilanz-submit --test --cert zertifikat.pfx bilanz-2025.xlsx
```

Sendet an den ELSTER-Testserver. Kein Effekt auf echte Steuerdaten.

### Echtversand mit interaktivem Passwort

```bash
./ebilanz-submit --cert zertifikat.pfx bilanz-2025.xlsx
# Passwort wird interaktiv abgefragt
```

### Echtversand mit Passwort-Parameter

```bash
./ebilanz-submit --cert zertifikat.pfx --password "meinPasswort" bilanz-2025.xlsx
```

**Achtung:** Das Passwort erscheint in der Shell-History. Für Skripte besser die Umgebungsvariable `EBILANZ_CERT_PASSWORD` verwenden.

### XBRL generieren UND gleichzeitig senden

```bash
./ebilanz-submit --output ./output --cert zertifikat.pfx bilanz-2025.xlsx
```

Speichert die XBRL-Dateien lokal und sendet gleichzeitig ans Finanzamt.

### Gespeicherte ELSTER-Datei erneut senden

```bash
./ebilanz-submit --xbrl ./output/ebilanz-2025-elster.xml --cert zertifikat.pfx
```

Überspringt Excel-Parsing und XBRL-Generierung. Nützlich nach einem Netzwerkfehler. Vorher im ELSTER-Portal prüfen, ob die erste Übermittlung angekommen ist.

### Verbose-Modus mit eigener Log-Datei

```bash
./ebilanz-submit --verbose --log debug.log --validate bilanz-2025.xlsx
```

Zeigt Debug-Informationen und schreibt das ausführliche Log in `debug.log`.

### Stille Ausführung (für Skripte)

```bash
./ebilanz-submit --quiet --cert zertifikat.pfx bilanz-2025.xlsx
echo "Exit-Code: $?"
```

Gibt nur Fehler aus. Ergebnis über Exit-Code prüfen.

### Eigene HerstellerID verwenden

```bash
./ebilanz-submit --hersteller-id 99999 --test --cert zertifikat.pfx bilanz-2025.xlsx
```

### Alternative Konfigurationsdateien

```bash
./ebilanz-submit \
    --taxonomie /pfad/zu/taxonomie-7.0.json \
    --bufa /pfad/zu/bufa-verzeichnis.json \
    --validate bilanz-2025.xlsx
```

### Typischer Workflow

```bash
# 1. Erst validieren
./ebilanz-submit --validate bilanz-2025.xlsx

# 2. XBRL prüfen
./ebilanz-submit --output ./output bilanz-2025.xlsx

# 3. Test-Versand
./ebilanz-submit --test --output ./output --cert zertifikat.pfx bilanz-2025.xlsx

# 4. Echtversand
./ebilanz-submit --output ./output --cert zertifikat.pfx bilanz-2025.xlsx
```
