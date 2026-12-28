# Excel-Vorlage

Die Vorlage `templates/ebilanz-template.xlsx` hat vier Blätter: Stammdaten, Gesellschafter, Bilanz und GuV.
Beispielwerte sind fiktiv und durch eigene Daten zu ersetzen. Zeilen und Spalten nicht verschieben, das
Programm liest feste Zellen.

Fehlerhafte Eingaben (Text statt Betrag, ungültiges Datum) werden mit Blatt und Zelle gemeldet.

---

## Blatt „Stammdaten“ (Spalte B)

| Zeile | Feld | Beispiel | Pflicht |
|------|---------------------------|-----------------------|--------|
| 2 | Steuernummer | `133/8150/8159` (Schreibweise des Bundeslandes) | ja |
| 3 | Steuernummer (bundeseinheitlich, 13-stellig) | | nein, wird berechnet |
| 4 | Finanzamts-Nummer (BuFa) | `5133` | ja |
| 5 | Firmenname | Muster GmbH | ja |
| 6 | Rechtsform | Auswahl: `GmbH`, `UG (haftungsbeschränkt)` | ja |
| 7 | Straße und Hausnummer | Musterstraße 123 | ja |
| 8 | PLZ | 12345 | ja |
| 9 | Ort | Musterstadt | ja |
| 10 | Geschäftsführer | Max Mustermann | ja |
| 11 | Handelsregister-Nr. | HRB 12345 | ja |
| 12 | Registergericht | Amtsgericht Musterstadt | ja |
| 13 | Wirtschaftsjahr von | 01.01.2025 | ja |
| 14 | Wirtschaftsjahr bis | 31.12.2025 | ja |
| 15 | Bilanzstichtag | 31.12.2025 (= Ende des Wirtschaftsjahres) | ja |
| 16 | WZ-Code | 62.01 | nein |
| 17 | Telefon | | nein |
| 18 | E-Mail | | nein |
| 19 | Übermittlungsanlass | Auswahl: `Erstmalig`, `Korrigiert` | ja |
| 20 | Bilanzaufstellung | Handelsrecht (fest) | nein |
| 21 | Erstjahr | Auswahl: `Ja`, `Nein` | leer = Nein |
| 22 | Ergebnisverwendung | Auswahl: `Thesaurierung`, `Ausschüttung`, `Teilausschüttung` | ja |
| 23 | Ausschüttungsbetrag (beschlossen) | 8000 | wenn nicht Thesaurierung |
| 24 | HerstellerID | (eigene ID) | für den Versand |
| 25 | DatenLieferant | Steuerberatung Muster GmbH | nein, Standard: Firmenname |
| 26 | Geschäftszweck | Beratung und Softwareentwicklung | ja |
| 27 | Größenklasse | Auswahl: `Kleinstkapitalgesellschaft`, `Kleine Kapitalgesellschaft` | ja |
| 28 | Im Wirtschaftsjahr ausgezahlte Ausschüttungen | 4000 | nein |
| 29 | Beginn des Vorjahres | nur wenn das Vorjahr ein Rumpfwirtschaftsjahr war | nein |

**Zeile 6:** steuert das Mindestkapital in der Validierung (GmbH ≥ 25.000 EUR nach § 5 Abs. 1 GmbHG, UG ≥ 1 EUR
nach § 5a Abs. 1 GmbHG) und die Rechtsform in der XBRL-Datei.

**Zeile 23 oder 28?** Zeile 23 ist die Ausschüttung, die aus dem Gewinn **dieses** Wirtschaftsjahres beschlossen
wurde. Sie steckt am Bilanzstichtag noch im Eigenkapital. Zeile 28 ist das Geld, das **während** des
Wirtschaftsjahres an die Gesellschafter geflossen ist, meist aus dem Gewinn des Vorjahres. Es wird als Entnahme gemeldet.

**Zeile 24:** Die HerstellerID identifiziert die Software gegenüber ELSTER. Es ist keine eingebaut; sie wird unter
https://www.elster.de/elsterweb/entwickler beantragt. Validieren und XBRL erzeugen geht auch ohne, dann entsteht
aber keine `-elster.xml`. `--hersteller-id` auf der Kommandozeile hat Vorrang.

**Zeile 25:** nur ausfüllen, wenn jemand anderes übermittelt, z.B. ein Steuerberater.

---

## Blatt „Gesellschafter“

Eine Zeile je Gesellschafter, ab Zeile 2:

| Spalte | Inhalt |
|---|---|
| A | Nachname oder Firma |
| B | Vorname (leer bei Gesellschaften) |
| C | Art (Auswahl): `Natürliche Person (Privatvermögen)`, `Natürliche Person (Betriebsvermögen)`, `Kapitalgesellschaft`, `Personengesellschaft` |
| D | Nennbetrag der Geschäftsanteile in vollen Euro |

Die Nennbeträge müssen zusammen das gezeichnete Kapital ergeben.

---

## Blatt „Bilanz“

| Spalte | Inhalt |
|---|---|
| A | Bezeichnung |
| C | Aktuelles Jahr |
| D | Vorjahr |
| E, F, G | Zugänge, Abgänge, Abschreibungen (nur Anlagevermögen, Zeilen 6 bis 31, positive Beträge) |

**Summen:** Die Summenzeilen rechnen selbst. Wer nur eine Gruppensumme kennt (z.B. Summe Sachanlagen), kann die Formel
überschreiben und die Einzelposten leer lassen; gemeldet wird dann eine Sammelposition.

**Anlagevermögen:** In jeder Zeile gilt Vorjahr + Zugänge − Abgänge − Abschreibungen = aktuelles Jahr. Alle Beträge sind
Buchwerte; ein verkauftes Gerät mit Restbuchwert 500 EUR ist ein Abgang von 500. Daraus entsteht der Anlagenspiegel, der
ab dem Wirtschaftsjahr 2025 Pflicht ist. Die Abschreibungen müssen zu den Zeilen 19 und 28 der GuV passen.

**„davon“-Zeilen:** Manche Beträge verlangt das Finanzamt getrennt. Hat die Hauptzeile einen Betrag, muss auch die
„davon“-Zeile ausgefüllt sein, notfalls mit 0:

| Zeile | Frage |
|---|---|
| Bilanz 30 | Wie viel der Beteiligungen betrifft Personengesellschaften (KG, GbR, GmbH & Co. KG)? Auch im Vorjahr und in den Spalten E und F |
| Bilanz 47 | Wie viel der sonstigen Vermögensgegenstände richtet sich gegen Gesellschafter? |
| Bilanz 96 | Wie viel der sonstigen Verbindlichkeiten besteht gegenüber Gesellschaftern, z.B. Gesellschafterdarlehen? |
| GuV 30 | Wie viel der Beteiligungserträge sind Gewinnanteile aus Personengesellschaften? |
| GuV 32 | Wie viel der Abschreibungen auf Finanzanlagen sind Verlustanteile aus Personengesellschaften? |
| GuV 39 | Wie viel der Steuern vom Einkommen und Ertrag ist Gewerbesteuer? |

**Überschuldung:** Ist das Eigenkapital rechnerisch negativ, gehört der Betrag positiv in Zeile 60 („Nicht durch Eigenkapital
gedeckter Fehlbetrag“). Die Summe Eigenkapital ist dann 0 (§ 268 Abs. 3 HGB).

**Nicht zulässig** sind in der Steuerbilanz selbst geschaffene Schutzrechte (Zeile 6), latente Steuern (58, 98) und der
aktive Unterschiedsbetrag (59). Das Programm lehnt sie ab.

---

## Blatt „GuV“

Gesamtkostenverfahren (§ 275 Abs. 2 HGB), Spalte C aktuelles Jahr, Spalte D Vorjahr (wird nicht übermittelt).
Aufwendungen als positive Beträge eintragen. Außerordentliche Posten (Zeilen 33 bis 35) gibt es seit dem BilRUG nicht
mehr; sie gehören zu den sonstigen betrieblichen Erträgen (Zeile 6) oder Aufwendungen (Zeile 23).

---

## Erstjahr

Bei `Ja` in Stammdaten Zeile 21 bleiben alle Vorjahreswerte unberücksichtigt (mit Warnung, falls welche eingetragen
sind). Das gesamte Anlagevermögen ist dann Zugang (Spalte E).

---

## Umstieg von einer älteren Vorlage (vor Version 1.2)

Alte Dateien werden bei der Validierung abgelehnt, weil Angaben fehlen, die das Programm früher fest eingesetzt hat. Die
aktuelle Vorlage nehmen, die Werte übertragen (die Zeilen 2 bis 25 der Stammdaten sind gleich geblieben) und ergänzen:

1. Blatt „Gesellschafter“
2. Stammdaten Zeilen 26 bis 29
3. Bilanz Spalten E bis G für das Anlagevermögen
4. die „davon“-Zeilen

---

## Vorlage neu erzeugen (Entwickler)

`create_test_data` baut die Vorlage mit xlnt neu auf. Weil xlnt keine Auswahllisten schreiben kann, danach immer
`python scripts/add_dropdowns.py` ausführen (beliebig oft möglich).

---

## Häufige Fragen

### Kann ich die HerstellerID via CLI übergeben statt in Excel?
✅ Ja: `--hersteller-id XXXXX`. Das CLI-Flag überschreibt den Excel-Wert.

### Braucht jeder eine eigene HerstellerID?
Die HerstellerID ist **pro Software/Hersteller**. Wer dieses Tool unter eigenem Namen
betreibt und Daten übermittelt, beantragt dafür eine eigene HerstellerID bei ELSTER und
trägt die Verantwortung für die unter dieser ID übermittelten Daten.

### Was ist der Unterschied: HerstellerID vs. DatenLieferant?
- **HerstellerID:** Identifiziert die Software (= Hersteller)
- **DatenLieferant:** Identifiziert, wer die Daten übermittelt (= Firma/Steuerberater)

### Kann ich mehrere Firmen mit derselben HerstellerID übermitteln?
✅ Ja. HerstellerID bleibt gleich, Firmendaten (Stammdaten) ändern sich.
