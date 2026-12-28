# CLAUDE.md — E-Bilanz CLI-Tool

> Projektanweisungen für die Entwicklung mit Claude Code.
> Dieses Dokument wird automatisch geladen und steuert wie Claude Code am Projekt arbeitet.

---

## Projekt-Überblick

**Was:** Ein C++17 CLI-Tool (`ebilanz-submit`) das Bilanzdaten einer kleinen Kapitalgesellschaft (GmbH oder UG (haftungsbeschränkt)) aus einem Excel-Template liest, validiert, eine XBRL-Datei nach HGB-Taxonomie generiert und über das ERiC-SDK (ELSTER) ans deutsche Finanzamt übermittelt.

**Für wen:** Solo-Unternehmer mit kleiner GmbH oder UG (haftungsbeschränkt) (§266 Abs. 1 HGB), die keine teure Steuerberater-Software benötigen.

**Scope:** GmbH und UG (haftungsbeschränkt) — beide Rechtsformtyp "KST" (Technischer Leitfaden HGB-Taxonomie, Kap. B.4.1) —, keine AG und keine Personengesellschaften; nur Bilanz + GuV (Gesamtkostenverfahren), keine Kapitalflussrechnung, kein Anhang, kein Lagebericht. Ausführliches Lastenheft: `lastenheft.md`

---

## Technischer Stack

| Komponente | Technologie | Version | Zweck |
|---|---|---|---|
| Sprache | C++ | 17+ | Core |
| Build | CMake | 3.20+ | Build-System |
| Excel | xlnt | latest | .xlsx lesen |
| XML | pugixml | latest | XBRL generieren |
| CLI | CLI11 | latest | Argument Parsing |
| Logging | spdlog | latest | Datei + Console Logging |
| JSON | nlohmann/json | latest | Taxonomie-Config laden |
| Testing | Catch2 | v3 | Unit + Integration Tests |
| ELSTER | ERiC-SDK | aktuell | Finanzamts-Übermittlung |

**Compiler:**
- macOS (primär): Clang++ via Xcode Command Line Tools
- Windows (sekundär): MSVC oder MinGW-w64

---

## Projektstruktur

```
ebilanz-tool/
├── CMakeLists.txt                    # Haupt-CMake
├── CLAUDE.md                         # ← Du bist hier
├── README.md
├── TEMPLATE_GUIDE.md                 # Beschreibung der Excel-Vorlage
├── lastenheft.md
├── LICENSE
├── config/
│   ├── taxonomie-6.8.json            # XBRL-Tag-Mapping (austauschbar bei Updates)
│   └── bufa-verzeichnis.json         # BuFa-Nummern → Bundesland-Konvertierung
├── templates/
│   └── ebilanz-template.xlsx         # Excel-Vorlage für Nutzer
├── external/
│   └── eric-sdk/                     # ERiC-SDK (NICHT im Git, lokal)
│       ├── include/ericapi.h
│       └── lib/
├── src/
│   ├── main.cpp                      # CLI Entry Point (CLI11)
│   ├── excel_parser.h / .cpp         # xlnt-basiertes Excel-Parsing
│   ├── validator.h / .cpp            # Daten-Validierung
│   ├── xbrl_generator.h / .cpp       # XBRL-XML-Generierung (pugixml)
│   ├── eric_connector.h / .cpp       # ERiC-SDK Wrapper
│   ├── steuernummer.h / .cpp         # Steuernummer-Konvertierung
│   ├── taxonomie_config.h / .cpp     # JSON-Config für Taxonomie-Mapping
│   ├── logger.h / .cpp               # spdlog Setup
│   ├── models.h                      # Alle Datenstrukturen
│   ├── positionen.h                  # Zeilen, Summen und „davon“-Zeilen von Bilanz und GuV
│   ├── elster_wrapper.h / .cpp       # ElsterBasis-Umschlag
│   └── utils.h / .cpp                # Hilfsfunktionen
├── scripts/
│   ├── add_dropdowns.py              # Auswahllisten in die Vorlage schreiben
│   └── xbrl_to_xlsx.py               # XBRL zur Kontrolle als Excel ausgeben
├── tests/
│   ├── fixtures.h                    # Zusammenhängendes Beispielunternehmen
│   ├── workbook.h                    # Schreibt Vorlage und Testdateien
│   ├── create_test_data.cpp
│   ├── test_excel_parser.cpp
│   ├── test_validator.cpp
│   ├── test_xbrl_generator.cpp
│   ├── test_steuernummer.cpp
│   └── testdata/
│       ├── test-bilanz.xlsx
│       ├── test-bilanz-erstjahr.xlsx
│       └── test-bilanz-invalid.xlsx
└── docs/
    └── MANUAL.md
```

---

## Build & Run

```bash
# Dependencies installieren (macOS)
brew install cmake pugixml cli11 spdlog nlohmann-json catch2

# Build
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)

# Tests
cd build && ctest --output-on-failure

# Run
./build/ebilanz-submit --validate templates/ebilanz-template.xlsx
./build/ebilanz-submit --test --cert pfad/zu/zertifikat.pfx bilanz.xlsx
```

**ERiC-SDK Setup (manuell):**
Das ERiC-SDK ist proprietär und muss von https://www.elster.de/elsterweb/entwickler heruntergeladen werden. Entpacken nach `external/eric-sdk/`. Die Library wird per CMake manuell gelinkt — nicht über find_package. `WITH_ERIC` ist automatisch an, wenn das SDK dort liegt.

---

## Code-Konventionen

### Sprache & Stil
- **Sprache im Code:** Englisch (Variablen, Funktionen, Kommentare)
- **Sprache in UI-Output:** Deutsch (Fehlermeldungen, CLI-Ausgabe)
- **Sprache in Docs:** Deutsch (Lastenheft, README, MANUAL)
- **Naming:** camelCase für Variablen/Funktionen, PascalCase für Klassen/Structs, UPPER_CASE für Enums/Konstanten
- **Header Guards:** `#pragma once`
- **Includes:** Standard Library zuerst, dann externe Libraries, dann Projekt-Header
- **Formatierung:** 4 Spaces Indent, öffnende Klammer auf gleicher Zeile

### Architektur-Prinzipien
- **Single Responsibility:** Jede Klasse hat eine Aufgabe (Parser, Validator, Generator, Connector)
- **Dependency Injection:** Klassen erhalten ihre Abhängigkeiten über Konstruktor (z.B. `XBRLGenerator` bekommt `TaxonomieConfig`)
- **Kein globaler State:** Alles über Parameter und Rückgabewerte
- **Error Handling:** Return-Types mit Result-Pattern (`struct ValidationResult`, `struct SubmitResult`), keine Exceptions für erwartete Fehler
- **RAII:** ERiC-Handles und Zertifikate über RAII verwalten (Konstruktor init, Destruktor cleanup)

### Wichtige Patterns

**Datenfluss:**
```
Excel (.xlsx)
  → ExcelParser → Stammdaten + BilanzData + GuVData (models.h)
    → Validator → ValidationResult (errors/warnings)
      → XBRLGenerator → std::string (XBRL-XML)
        → ERiCConnector → SubmitResult (ticket/error)
```

**Steuernummer-Konvertierung:**
Die vereinfachte Steuernummer (XX/XXX/XXXXX) + BuFa-Nr (4-stellig) muss in die bundeseinheitliche 13-stellige Steuernummer konvertiert werden: BuFa-Nr + `0` + letzte acht Ziffern, in allen Ländern gleich. Die Schreibweise unterscheidet sich je Land; `config/bufa-verzeichnis.json` ordnet BuFa-Nummern den Ländern zu.

**Taxonomie-Mapping:**
Das Mapping HGB-Position → XBRL-Tag ist in `config/taxonomie-6.8.json` konfiguriert, NICHT hard-coded. `mapping` enthält nur Einzelposten; alle Summen rechnet der Generator über `summen` (amtliche Calculation-Linkbases) und bricht ab, wenn sie von den eingetragenen Summen abweichen.

**Auffangpositionen:**
Wenn Detailpositionen in der Bilanz nicht befüllt sind (= 0), muss der Gesamtwert in die XBRL-Auffangposition geschrieben werden. Dies ist ein Pflichtmechanismus der HGB-Taxonomie.

---

## Datenmodelle (models.h)

Die zentralen Structs — bei Änderungen hier zuerst aktualisieren:

- `Stammdaten` (Sheets „Stammdaten“ und „Gesellschafter“), `Gesellschafter`, `BilanzData`, `GuVData`: Beträge liegen als Map `posId → Betrag`, das Vorjahr und die Bewegungen des Anlagevermögens (`zugaenge`, `abgaenge`, `abschreibungen`) in eigenen Maps.
- **`src/positionen.h` ist die einzige Quelle für das Layout der Sheets „Bilanz“ und „GuV“**: posId, Zeile, Beschriftung, Zwischensummen und „davon“-Zeilen. Parser, Validator, Vorlagen-Generator und Tests lesen dieselben Tabellen.
- „davon“-Zeilen fehlen in der Map, wenn die Zelle leer ist (nicht beantwortet ≠ 0).

---

## Validierungsregeln

Diese Regeln MÜSSEN alle implementiert sein. Wenn du eine Validierung änderst, aktualisiere diese Liste:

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

Regel-IDs in dieser Reihenfolge (werden in den Tests wörtlich geprüft): `bilanz_ausgeglichen`; `jahresueberschuss_konsistent`; `rechtsform`, `gmbh_kapital`, `ug_kapital`, `ug_ruecklage`; `steuernummer_format`; `bufa_format`; `bundessteuernummer_format`; `handelsregister_format`; `pflichtfelder`; `erstjahr_konsistenz`; `ergebnisverwendung`; `wirtschaftsjahr_dauer`; `bilanzstichtag`; `plz_format`; `groessenklasse`, `uebermittlungsanlass`; `gesellschafter`; `summen_bilanz`, `summen_guv`; `davon_position`; `steuerlich_unzulaessig`, `ao_ergebnis`; `fehlbetrag`; `anlagenspiegel`; `kapitalentwicklung`.

Zu Regel 3: `gmbh_kapital` ERROR unter 25.000 EUR (§ 5 Abs. 1 GmbHG); `ug_kapital` ERROR unter 1 EUR (§ 5a Abs. 1 GmbHG), WARNING ab 25.000 EUR; `ug_ruecklage` WARNING bei `ausschuettungsbetrag > 0.75 * jahresueberschuss` (§ 5a Abs. 3 GmbHG). Die Rechtsform kommt normalisiert als `"gmbh"` / `"ug"` aus `excel_parser.cpp` (Stammdaten B6: `GmbH` bzw. `UG (haftungsbeschränkt)`) und steuert in `xbrl_generator.cpp` das legalStatus-Element (`...legalStatus.legalStatus.GMBH` / `...legalStatus.legalStatus.UG`).

---

## CLI-Interface

```
ebilanz-submit [OPTIONS] <bilanz.xlsx>

Pflicht (bei Versand):
  -c, --cert <file>    ELSTER-Zertifikat (.pfx)

Modi:
  -v, --validate       Nur validieren
  -t, --test           Test-Modus (Vorproduktion)
  (kein Flag)          Echtversand

Optionen:
  -p, --password       Zertifikat-Passwort (besser: Umgebungsvariable EBILANZ_CERT_PASSWORD;
                       sonst interaktiv ohne Echo). Der argv-Wert wird nach dem Parsen überschrieben.
  -o, --output <dir>   XBRL-Datei speichern
  -x, --xbrl <file>    Gespeicherte ELSTER-Datei (*-elster.xml) direkt senden (skip Excel-Parsing)
      --hersteller-id  ELSTER-HerstellerID (Pflicht für Versand; alternativ Stammdaten B24)
      --taxonomie, --bufa  Andere Config-Dateien (Standard: ./config, sonst Projektverzeichnis)
      --verbose        Debug-Level Ausgabe
      --quiet          Nur Fehler
      --log <file>     Log-Datei (default: ./ebilanz.log)
      --version        Version anzeigen
  -h, --help           Hilfe
```

**Exit-Codes:** Entsprechen `ErrorCode` enum in `models.h` (0 = Erfolg, 1-99 = spezifische Fehler).

---

## Sicherheits-Regeln

Diese Regeln sind NICHT verhandelbar:

1. **Zertifikat-Passwort NIEMALS loggen** — weder Console noch Datei
2. **Passwort nach Verwendung aus Speicher löschen** — `secureZero()` mit volatile
3. **Keine Telemetrie, keine Cloud, keine Analytics**
4. **XBRL nur lokal speichern** (außer ELSTER-Versand)
5. **Transfer-History enthält KEINE Bilanzzahlen** — nur Ticket + Timestamp
6. **Interaktive Passwort-Eingabe** ohne Terminal-Echo (POSIX: termios, Windows: _getch)

---

## ERiC-SDK Hinweise

Das ERiC-SDK ist schlecht dokumentiert. Wichtige Hinweise:

- Die exakten Funktionsnamen und Signaturen aus der Header-Datei `ericapi.h` verwenden — das Lastenheft enthält nur Pseudocode
- Die Haupt-Funktion heißt typischerweise `EricBearbeiteVorgang()`, nicht die vereinfachten Namen aus dem Lastenheft
- Handle-Management: `EricInitialisiere()` → Handle → `EricBeende()`
- Zertifikat: `EricGetHandleToCertificate()` → CertHandle → `EricCloseHandleToCertificate()`
- Test-Modus nutzt einen separaten Server (Vorproduktion)
- **Bei API-Unklarheiten:** Immer die Header-Datei und die ERiC-Beispielprogramme als Referenz nehmen, nicht den Pseudocode im Lastenheft

---

## XBRL-Generierung: Wichtige Details

### Contexts
Jede XBRL-Datei braucht mindestens diese Contexts:
- `current` (duration): Wirtschaftsjahr-Zeitraum für GuV
- `current_instant`: Bilanzstichtag für Bilanzpositionen

**Rechnungslegungsstandard HGBM + STU (seit 2026-09):** Die Bilanz wird als Handelsbilanz mit
strukturierter Überleitungsrechnung gemeldet; die STU gliedert nur die Personengesellschafts-
Positionen um (Ergebnis unverändert). Der Anlagenspiegel (BAL) ist ab Wirtschaftsjahr 2025
Pflicht und wird nach der Nettomethode aus Buchwerten gebildet (Abgänge nur über die GuV-AfA
hinaus). Details in der Projekt-Memory `eric-taxonomy-68-lessons`.

**Keine Prior-Contexts (HAOE/Einheitsbilanz):** ERiC weist Vorjahres-Contexts für die
HAOE-Einheitsbilanz ab („keine Handelsbilanz vor", Fehlercode 170205105). Daher werden
`prior`/`prior_instant` bewusst NICHT erzeugt — auch nicht im Erstjahr. Siehe
`xbrl_generator.cpp`.

### Identifier
Der Entity-Identifier ist die **bundeseinheitliche 13-stellige Steuernummer** (nicht das vereinfachte Format). Schema: `http://www.rzf-nrw.de/Steuernummer`

### Taxonomie-Config
Aufbau und Beispiel: `docs/MANUAL.md`, Abschnitt „Konfigurationsdateien“.

### Prüfen ohne ERiC
Schema, Dimensionen und Summen lassen sich mit [Arelle](https://arelle.org) gegen die amtliche Taxonomie prüfen
(`arelleCmdLine --file ebilanz-JJJJ.xbrl --validate --calcDecimals`). Die Regeln des Finanzamts (Mussfelder,
steuerliche Zulässigkeit) prüft nur ERiC.

---

## Testing-Richtlinien

### Was MUSS getestet sein
- Jede Validierungsregel (positive + negative Cases)
- Steuernummer-Konvertierung (mindestens 3 Bundesländer)
- Excel-Parsing aller 4 Daten-Sheets und der Weg Excel → XBRL
- XBRL-Generierung: keine prior-Contexts, jede Summe = Summe der Details
- Erstjahr-Handling (Vorjahreswerte bleiben unberücksichtigt)
- Auffangpositionen-Logik
- Error-Code-Mapping
- CLI Argument-Parsing (alle Flags)

### Test-Benennung
```cpp
TEST_CASE("Komponente: Was wird getestet") {
    SECTION("Spezifischer Fall") { ... }
}
```

### Testdaten
- `testdata/test-bilanz.xlsx` — Valide Bilanz mit Beispielwerten aus Lastenheft
- `testdata/test-bilanz-erstjahr.xlsx` — Erstjahr, alle Vorjahre = 0
- `testdata/test-bilanz-invalid.xlsx` — Diverse Fehler (unausgeglichen, fehlendes Kapital, etc.)

### ERiC-Tests
ERiC-Tests nur ausführen wenn SDK vorhanden. Prüfen mit:
```cpp
if (ericSdkAvailable()) { ... }
```
Oder CMake-Option: `-DWITH_ERIC_TESTS=ON`

---

## Häufige Aufgaben

### Neue Bilanzposition hinzufügen
1. Zeile in `src/positionen.h` ergänzen und in die passende Zwischensumme aufnehmen
2. XBRL-Tag in `config/taxonomie-6.8.json` → `mapping` eintragen, übergeordnete Summen in `summen`, ggf. Auffangposition
3. Beschriftung in `scripts/xbrl_to_xlsx.py` ergänzen
4. Vorlage neu erzeugen: `create_test_data`, danach `python scripts/add_dropdowns.py`
5. Tests: „Taxonomie-Config passt zur Positionstabelle“ meldet Lücken; das XBRL-Ergebnis gegen die Taxonomie prüfen (z.B. mit Arelle)

### Taxonomie-Version aktualisieren
1. Neue `config/taxonomie-X.Y.json` erstellen
2. Namespace-URI und Schema-Ref aktualisieren
3. Änderungen in `mapping`, `summen`, `auffangpositionen` und `mussfelder` eintragen; Tags in `xbrl_generator.cpp` (STU, BAL, BVV, GCD) mitprüfen
4. Alte Config als Referenz behalten
5. Tests mit neuer Config durchlaufen lassen

### Neuen CLI-Flag hinzufügen
1. Flag in `main.cpp` mit CLI11 registrieren
2. In diesem CLAUDE.md unter "CLI-Interface" dokumentieren
3. In README.md + MANUAL.md ergänzen
4. Test für Argument-Parsing ergänzen

---

## Bekannte Fallstricke

1. **xlnt und Datumsformate:** Excel speichert Daten als Seriennummern. `xlnt` kann das, aber Vorsicht bei `to_string()` — immer explizit als Date parsen und nach ISO konvertieren.

2. **Floating Point Vergleiche:** Bilanzwerte IMMER mit Epsilon (0.01) vergleichen, nie mit `==`. Die 0.01 Toleranz ist bewusst gewählt (Cent-Genauigkeit).

3. **pugixml Encoding:** XBRL muss UTF-8 sein. pugixml nutzt per Default UTF-8, aber Vorsicht bei deutschen Sonderzeichen (ä, ö, ü, ß) in Firmennamen.

4. **ERiC-SDK Thread Safety:** ERiC ist NICHT thread-safe. Niemals parallel aufrufen. Für dieses Single-User-Tool kein Problem, aber bei etwaiger Erweiterung beachten.

5. **Windows vs. POSIX:** Die interaktive Passwort-Eingabe (`readPassword()`) braucht platform-spezifischen Code. `#ifdef _WIN32` verwenden.

6. **Windows-Pfade:** Programm und Tests tragen `src/utf8.manifest` (UTF-8 als Prozess-Codepage), sonst scheitern Dateinamen mit Umlauten.

7. **XBRL Auffangpositionen:** Wenn ALLE Detailpositionen einer Gruppe 0 sind, die Summe aber auch 0, dann muss die Auffangposition NICHT befüllt werden. Nur wenn eine Summe > 0 ist aber keine Detailposition, greift die Auffangposition.

---

## Referenzen

- **Lastenheft (vollständig):** `lastenheft.md`
- **ELSTER Entwickler-Portal:** https://www.elster.de/elsterweb/entwickler
- **HGB-Taxonomie:** https://www.xbrl.de/taxonomie/
- **xlnt Docs:** https://github.com/tfussell/xlnt
- **pugixml Docs:** https://pugixml.org/docs/
- **CLI11 Docs:** https://github.com/CLIUtils/CLI11
- **spdlog Docs:** https://github.com/gabime/spdlog
- **ERiC-SDK Doku:** Nach Download im SDK enthalten (`doc/` Verzeichnis)
