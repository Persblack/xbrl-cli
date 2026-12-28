#pragma once

#include "models.h"
#include "positionen.h"

#include <xlnt/xlnt.hpp>

#include <map>
#include <string>
#include <vector>

// Writes workbooks in the layout of the shipped template. Used by create_test_data (which
// builds that template) and by the tests, so parser and template cannot drift apart.

using Zellen = std::map<std::string, std::string>;  // "B5" -> text, sheet "Stammdaten"

inline const std::vector<std::string> STAMMDATEN_LABELS = {
    "Steuernummer (vereinfacht)",
    "Steuernummer (bundeseinheitlich, leer lassen)",
    "Finanzamts-Nummer (BuFa, 4-stellig)",
    "Firmenname",
    "Rechtsform",
    "Straße",
    "PLZ",
    "Ort",
    "Geschäftsführer",
    "Handelsregister-Nr.",
    "Registergericht",
    "Wirtschaftsjahr von",
    "Wirtschaftsjahr bis",
    "Bilanzstichtag",
    "WZ-Code (optional)",
    "Telefon (optional)",
    "E-Mail (optional)",
    "Übermittlungsanlass",
    "Bilanzaufstellung",
    "Erstjahr",
    "Ergebnisverwendung",
    "Ausschüttungsbetrag (beschlossen, EUR)",
    "HerstellerID",
    "DatenLieferant (optional)",
    "Geschäftszweck",
    "Größenklasse",
    "Im Wirtschaftsjahr ausgezahlte Ausschüttungen (EUR)",
    "Beginn des Vorjahres (nur nach Rumpfwirtschaftsjahr)",
};

// Fictional example company
inline Zellen musterStammdaten() {
    return {
        {"B2", "133/8150/8159"},
        {"B4", "5133"},
        {"B5", "Muster GmbH"},
        {"B6", "GmbH"},
        {"B7", "Musterstraße 123"},
        {"B8", "12345"},
        {"B9", "Musterstadt"},
        {"B10", "Max Mustermann"},
        {"B11", "HRB 12345"},
        {"B12", "Amtsgericht Musterstadt"},
        {"B13", "01.01.2025"},
        {"B14", "31.12.2025"},
        {"B15", "31.12.2025"},
        {"B19", "Erstmalig"},
        {"B20", "Handelsrecht"},
        {"B21", "Nein"},
        {"B22", "Thesaurierung"},
        {"B26", "Beratung und Softwareentwicklung"},
        {"B27", "Kleinstkapitalgesellschaft"},
    };
}

// Compute the subtotals from their details; a catch-all subtotal without details is kept
inline void rechneSummen(std::map<std::string, double>& werte, const std::vector<SummenGruppe>& gruppen) {
    for (const auto& gruppe : gruppen) {
        double summe = 0.0;
        bool leer = true;
        for (const auto& [id, vorzeichen] : gruppe.details) {
            summe += vorzeichen * betrag(werte, id);
            leer = leer && betrag(werte, id) == 0.0;
        }
        if (!(gruppe.auffang && leer)) werte[gruppe.summe] = summe;
    }
}

inline void schreibeSpalte(xlnt::worksheet& ws, const std::string& spalte, int bisZeile,
                           const std::vector<Position>& positionen, const std::vector<SummenGruppe>& gruppen,
                           const std::map<std::string, double>& werte) {
    for (const auto& p : positionen) {
        if (p.zeile > bisZeile) break;
        bool davon = false;
        for (const auto& d : DAVON_POSITIONEN) davon = davon || d.id == p.id;
        // "davon" cells stay empty until answered, see DavonPosition
        if (davon && werte.count(p.id) == 0) continue;
        auto cell = ws.cell(spalte + std::to_string(p.zeile));
        cell.value(betrag(werte, p.id));
        cell.number_format(xlnt::number_format::number_comma_separated1());
    }
    for (const auto& gruppe : gruppen) {
        if (position(gruppe.summe).zeile > bisZeile) continue;
        std::string formel = "=";
        for (const auto& [id, vorzeichen] : gruppe.details) {
            formel += (vorzeichen < 0 ? "-" : formel.size() > 1 ? "+" : "") + spalte +
                      std::to_string(position(id).zeile);
        }
        // The value set above stays as the cached result of the formula
        ws.cell(spalte + std::to_string(position(gruppe.summe).zeile)).formula(formel);
    }
}

inline xlnt::workbook baueArbeitsmappe(const Zellen& stammdaten, const std::vector<Gesellschafter>& gesellschafter,
                                       const BilanzData& bilanz, const GuVData& guv) {
    xlnt::workbook wb;
    auto breite = [](xlnt::worksheet& ws, const std::string& spalte, double wert) {
        auto& eigenschaften = ws.column_properties(spalte);
        eigenschaften.width = wert;
        eigenschaften.custom_width = true;
    };

    auto ws = wb.active_sheet();
    ws.title("Stammdaten");
    ws.cell("A1").value("Feld");
    ws.cell("B1").value("Wert");
    for (size_t i = 0; i < STAMMDATEN_LABELS.size(); ++i) {
        ws.cell("A" + std::to_string(i + 2)).value(STAMMDATEN_LABELS[i]);
    }
    for (const auto& [zelle, wert] : stammdaten) ws.cell(zelle).value(wert);
    breite(ws, "A", 52);
    breite(ws, "B", 38);

    auto ges = wb.create_sheet();
    ges.title("Gesellschafter");
    ges.cell("A1").value("Nachname oder Firma");
    ges.cell("B1").value("Vorname");
    ges.cell("C1").value("Art");
    ges.cell("D1").value("Nennbetrag (EUR)");
    static const std::map<std::string, std::string> arten = {
        {"NPP", "Natürliche Person (Privatvermögen)"},
        {"NPB", "Natürliche Person (Betriebsvermögen)"},
        {"KOER", "Kapitalgesellschaft"},
        {"PG", "Personengesellschaft"},
    };
    for (size_t i = 0; i < gesellschafter.size(); ++i) {
        const std::string zeile = std::to_string(i + 2);
        ges.cell("A" + zeile).value(gesellschafter[i].name);
        ges.cell("B" + zeile).value(gesellschafter[i].vorname);
        ges.cell("C" + zeile).value(arten.at(gesellschafter[i].art));
        ges.cell("D" + zeile).value(gesellschafter[i].nennbetrag);
    }
    breite(ges, "A", 28);
    breite(ges, "B", 18);
    breite(ges, "C", 38);
    breite(ges, "D", 18);

    auto bs = wb.create_sheet();
    bs.title("Bilanz");
    const std::map<std::string, std::string> bilanzTexte = {
        {"A1", "Position"}, {"C1", "Aktuelles Jahr"}, {"D1", "Vorjahr"},
        {"E1", "Zugänge"}, {"F1", "Abgänge"}, {"G1", "Abschreibungen"},
        {"E2", "nur Anlagevermögen, positive Beträge"},
        {"A3", "AKTIVA"}, {"A5", "A. Anlagevermögen"}, {"A33", "B. Umlaufvermögen"},
        {"A63", "PASSIVA"}, {"A65", "A. Eigenkapital"}, {"A80", "B. Rückstellungen"},
        {"A86", "C. Verbindlichkeiten"},
    };
    for (const auto& [zelle, text] : bilanzTexte) bs.cell(zelle).value(text);
    for (const auto& p : BILANZ_POSITIONEN) bs.cell("A" + std::to_string(p.zeile)).value(p.label);
    const int letzteBilanzzeile = BILANZ_POSITIONEN.back().zeile;
    schreibeSpalte(bs, "C", letzteBilanzzeile, BILANZ_POSITIONEN, BILANZ_SUMMEN, bilanz.positionen);
    schreibeSpalte(bs, "D", letzteBilanzzeile, BILANZ_POSITIONEN, BILANZ_SUMMEN, bilanz.vorjahrPositionen);
    schreibeSpalte(bs, "E", LETZTE_ANLAGEZEILE, BILANZ_POSITIONEN, BILANZ_SUMMEN, bilanz.zugaenge);
    schreibeSpalte(bs, "F", LETZTE_ANLAGEZEILE, BILANZ_POSITIONEN, BILANZ_SUMMEN, bilanz.abgaenge);
    schreibeSpalte(bs, "G", LETZTE_ANLAGEZEILE, BILANZ_POSITIONEN, BILANZ_SUMMEN, bilanz.abschreibungen);
    breite(bs, "A", 62);
    for (const char* spalte : {"C", "D", "E", "F", "G"}) breite(bs, spalte, 16);

    auto gs = wb.create_sheet();
    gs.title("GuV");
    const std::map<std::string, std::string> guvTexte = {
        {"A1", "Position"}, {"C1", "Aktuelles Jahr"}, {"D1", "Vorjahr"},
        {"A8", "5. Materialaufwand"}, {"A13", "6. Personalaufwand"}, {"A18", "7. Abschreibungen"},
    };
    for (const auto& [zelle, text] : guvTexte) gs.cell(zelle).value(text);
    for (const auto& p : GUV_POSITIONEN) gs.cell("A" + std::to_string(p.zeile)).value(p.label);
    const int letzteGuvZeile = GUV_POSITIONEN.back().zeile;
    schreibeSpalte(gs, "C", letzteGuvZeile, GUV_POSITIONEN, GUV_SUMMEN, guv.positionen);
    schreibeSpalte(gs, "D", letzteGuvZeile, GUV_POSITIONEN, GUV_SUMMEN, guv.vorjahrPositionen);
    breite(gs, "A", 68);
    for (const char* spalte : {"C", "D"}) breite(gs, spalte, 16);

    return wb;
}
