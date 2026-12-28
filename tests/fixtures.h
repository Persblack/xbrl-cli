#pragma once

#include "models.h"
#include "positionen.h"
#include "workbook.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// One coherent company: balanced, every subtotal, movement and equity change adds up.
// Tests change single figures and call rechne() to refresh the subtotals.

// Rows without a figure are 0 in the sheet; "davon" rows stay unanswered
inline void ergaenzeNullen(std::map<std::string, double>& werte, const std::vector<Position>& positionen) {
    for (const auto& p : positionen) {
        bool davon = std::any_of(DAVON_POSITIONEN.begin(), DAVON_POSITIONEN.end(),
                                 [&](const DavonPosition& d) { return d.id == p.id; });
        if (!davon) werte.emplace(p.id, 0.0);
    }
}

inline void rechne(BilanzData& b) {
    ergaenzeNullen(b.positionen, BILANZ_POSITIONEN);
    ergaenzeNullen(b.vorjahrPositionen, BILANZ_POSITIONEN);
    for (auto* spalte : {&b.positionen, &b.vorjahrPositionen, &b.zugaenge, &b.abgaenge, &b.abschreibungen}) {
        rechneSummen(*spalte, BILANZ_SUMMEN);
    }
    b.summeAktiva = betrag(b.positionen, "summe_aktiva");
    b.summePassiva = betrag(b.positionen, "summe_passiva");
    b.gezeichnetesKapital = betrag(b.positionen, "gezeichnetes_kapital");
    b.jahresueberschuss = betrag(b.positionen, "jahresueberschuss");
}

inline void rechne(GuVData& g) {
    ergaenzeNullen(g.positionen, GUV_POSITIONEN);
    ergaenzeNullen(g.vorjahrPositionen, GUV_POSITIONEN);
    rechneSummen(g.positionen, GUV_SUMMEN);
    rechneSummen(g.vorjahrPositionen, GUV_SUMMEN);
    g.jahresueberschuss = betrag(g.positionen, "guv_jahresueberschuss");
}

inline std::vector<Gesellschafter> musterGesellschafter() {
    return {{"Mustermann", "Max", "NPP", 15000.0}, {"Muster Holding GmbH", "", "KOER", 10000.0}};
}

inline Stammdaten musterStamm() {
    Stammdaten s;
    s.steuernummer = "133/8150/8159";
    s.steuernummerBund = "5133081508159";
    s.finanzamtsNummer = "5133";
    s.firmenname = "Muster GmbH";
    s.rechtsform = "gmbh";
    s.strasse = "Musterstraße 123";
    s.plz = "12345";
    s.ort = "Musterstadt";
    s.geschaeftsfuehrer = "Max Mustermann";
    s.handelsregisterNr = "HRB 12345";
    s.registergericht = "Amtsgericht Musterstadt";
    s.wirtschaftsjahrVon = "2025-01-01";
    s.wirtschaftsjahrBis = "2025-12-31";
    s.bilanzstichtag = "2025-12-31";
    s.uebermittlungsanlass = "erstmalig";
    s.bilanzaufstellung = "handelsrecht";
    s.ergebnisverwendung = "thesaurierung";
    s.geschaeftszweck = "Beratung und Softwareentwicklung";
    s.groessenklasse = "kleinst";
    s.gezahlteAusschuettungen = 4000.0;
    s.gesellschafter = musterGesellschafter();
    return s;
}

inline BilanzData musterBilanz() {
    BilanzData b;
    b.positionen = {
        {"immaterielleVG_konzessionen", 500.0}, {"immaterielleVG_firmenwert", 1400.0},
        {"sachanlagen_bga", 7500.0},
        {"finanzanlagen_beteiligungen", 11000.0}, {"finanzanlagen_beteiligungen_personenges", 5000.0},
        {"finanzanlagen_wertpapiere", 2600.0},
        {"vorraete_fertig", 5000.0},
        {"forderungen_lul", 12000.0}, {"forderungen_sonstige", 3000.0},
        {"forderungen_sonstige_gesellschafter", 1000.0},
        {"kassenbestand", 31800.05}, {"rechnungsabgrenzung_aktiv", 500.0},
        {"gezeichnetes_kapital", 25000.0}, {"kapitalruecklage", 2000.0}, {"gewinnvortrag", 4000.0},
        {"jahresueberschuss", 18300.05},
        {"rueckstellungen_steuern", 3000.0}, {"rueckstellungen_sonstige", 2000.0},
        {"verbindlichkeiten_banken", 10000.0}, {"verbindlichkeiten_lul", 6000.0},
        {"verbindlichkeiten_sonstige", 5000.0}, {"verbindlichkeiten_sonstige_gesellschafter", 2000.0},
    };
    b.vorjahrPositionen = {
        {"immaterielleVG_konzessionen", 600.0}, {"immaterielleVG_firmenwert", 1500.0},
        {"sachanlagen_bga", 8000.0},
        {"finanzanlagen_beteiligungen", 10000.0}, {"finanzanlagen_beteiligungen_personenges", 4000.0},
        {"finanzanlagen_wertpapiere", 3000.0},
        {"vorraete_fertig", 4000.0}, {"forderungen_lul", 9000.0}, {"forderungen_sonstige", 2000.0},
        {"kassenbestand", 7000.0}, {"rechnungsabgrenzung_aktiv", 400.0},
        {"gezeichnetes_kapital", 25000.0}, {"kapitalruecklage", 1000.0}, {"gewinnvortrag", 3000.0},
        {"jahresueberschuss", 5000.0},
        {"rueckstellungen_steuern", 1000.0}, {"rueckstellungen_sonstige", 1500.0},
        {"verbindlichkeiten_banken", 5000.0}, {"verbindlichkeiten_lul", 3000.0},
        {"verbindlichkeiten_sonstige", 1000.0},
    };
    b.zugaenge = {
        {"immaterielleVG_konzessionen", 200.0}, {"sachanlagen_bga", 2000.0},
        {"finanzanlagen_beteiligungen", 1000.0}, {"finanzanlagen_beteiligungen_personenges", 1000.0},
    };
    b.abgaenge = {{"sachanlagen_bga", 500.0}};
    b.abschreibungen = {
        {"immaterielleVG_konzessionen", 300.0}, {"immaterielleVG_firmenwert", 100.0},
        {"sachanlagen_bga", 2000.0}, {"finanzanlagen_wertpapiere", 400.0},
    };
    rechne(b);
    return b;
}

inline GuVData musterGuv() {
    GuVData g;
    g.positionen = {
        {"guv_umsatzerloese", 200000.10}, {"guv_sonstige_ertraege", 1000.0},
        {"guv_material_roh", 40000.0}, {"guv_material_leistungen", 10000.0},
        {"guv_personal_loehne", 80000.05}, {"guv_personal_sozial", 16000.0},
        {"guv_abschreibungen_immateriell_sach", 2400.0}, {"guv_abschreibungen_umlauf", 100.0},
        {"guv_sonstige_aufwendungen", 30000.0},
        {"guv_ertraege_beteiligungen", 2500.0}, {"guv_ertraege_beteiligungen_personenges", 1500.0},
        {"guv_ertraege_wertpapiere", 50.0}, {"guv_zins_ertraege", 20.0},
        {"guv_abschreibungen_finanz", 500.0}, {"guv_abschreibungen_finanz_personenges", 100.0},
        {"guv_zins_aufwendungen", 120.0},
        {"guv_steuern_einkommen", 6000.0}, {"guv_steuern_gewerbesteuer", 3000.0},
        {"guv_steuern_sonstige", 150.0},
    };
    rechne(g);
    return g;
}

// Founding year: cash contribution of the subscribed capital, nothing else
inline BilanzData gruendungsBilanz(double kapital = 25000.0) {
    BilanzData b;
    b.positionen = {{"kassenbestand", kapital}, {"gezeichnetes_kapital", kapital}};
    rechne(b);
    return b;
}

inline Stammdaten gruendungsStamm(double kapital = 25000.0) {
    Stammdaten s = musterStamm();
    s.erstjahr = true;
    s.gezahlteAusschuettungen = 0.0;
    s.gesellschafter = {{"Mustermann", "Max", "NPP", kapital}};
    return s;
}
