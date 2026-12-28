#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Single source for the layout of the "Bilanz" and "GuV" sheets. Parser, validator,
// template generator and tests all read these tables; column C = current year, D = prior year.

struct Position {
    std::string id;
    int zeile;
    std::string label;
};

// Subtotal = sum of weight * detail
struct SummenGruppe {
    std::string summe;
    std::vector<std::pair<std::string, int>> details;
    bool auffang = false;  // sum without details is allowed (goes to the XBRL catch-all position)
};

// "davon" row: part of another row that must be reported under its own XBRL tag.
// An empty cell is an error as soon as the parent row carries an amount.
struct DavonPosition {
    std::string id;
    std::string von;
    bool vorjahr;     // also needed for the prior year (Anlagenspiegel)
    bool teilmenge;   // must lie between 0 and the parent amount
};

// Rows up to here are fixed assets and carry movements in columns E, F and G
inline constexpr int LETZTE_ANLAGEZEILE = 31;

inline const std::vector<Position> BILANZ_POSITIONEN = {
    {"immaterielleVG_schutzrechte", 6, "I.1. Selbst geschaffene gewerbliche Schutzrechte"},
    {"immaterielleVG_konzessionen", 7, "I.2. Konzessionen, Lizenzen, ähnliche Rechte"},
    {"immaterielleVG_firmenwert", 8, "I.3. Geschäfts- oder Firmenwert"},
    {"immaterielleVG_anzahlungen", 9, "I.4. Geleistete Anzahlungen auf immaterielle VG"},
    {"immaterielleVG_andere", 10, "I.5. Andere immaterielle Vermögensgegenstände"},
    {"immaterielleVG_summe", 11, "Summe Immaterielle Vermögensgegenstände"},

    {"sachanlagen_grundstuecke", 14, "II.1. Grundstücke und Bauten"},
    {"sachanlagen_maschinen", 15, "II.2. Technische Anlagen und Maschinen"},
    {"sachanlagen_bga", 16, "II.3. Andere Anlagen, Betriebs- und Geschäftsausstattung"},
    {"sachanlagen_anzahlungen", 17, "II.4. Geleistete Anzahlungen und Anlagen im Bau"},
    {"sachanlagen_andere", 18, "II.5. Andere Sachanlagen"},
    {"sachanlagen_summe", 19, "Summe Sachanlagen"},

    {"finanzanlagen_verbundenU", 22, "III.1. Anteile an verbundenen Unternehmen"},
    {"finanzanlagen_ausleihungenVerbundenU", 23, "III.2. Ausleihungen an verbundene Unternehmen"},
    {"finanzanlagen_beteiligungen", 24, "III.3. Beteiligungen"},
    {"finanzanlagen_ausleihungenBeteiligungen", 25, "III.4. Ausleihungen an Beteiligungsunternehmen"},
    {"finanzanlagen_wertpapiere", 26, "III.5. Wertpapiere des Anlagevermögens"},
    {"finanzanlagen_sonstigeAusleihungen", 27, "III.6. Sonstige Ausleihungen"},
    {"finanzanlagen_andere", 28, "III.7. Andere Finanzanlagen"},
    {"finanzanlagen_summe", 29, "Summe Finanzanlagen"},
    {"finanzanlagen_beteiligungen_personenges", 30, "   zu III.3.: davon Beteiligungen an Personengesellschaften"},
    {"anlagevermoegen_summe", 31, "Summe Anlagevermögen"},

    {"vorraete_roh", 35, "I.1. Roh-, Hilfs- und Betriebsstoffe"},
    {"vorraete_unfertig", 36, "I.2. Unfertige Erzeugnisse"},
    {"vorraete_fertig", 37, "I.3. Fertige Erzeugnisse und Waren"},
    {"vorraete_anzahlungen", 38, "I.4. Geleistete Anzahlungen auf Vorräte"},
    {"vorraete_summe", 39, "Summe Vorräte"},

    {"forderungen_eingeforderte_einlagen", 41, "Eingeforderte noch ausstehende Einlagen"},
    {"forderungen_lul", 42, "II.1. Forderungen aus Lieferungen und Leistungen"},
    {"forderungen_verbundenU", 43, "II.2. Forderungen gegen verbundene Unternehmen"},
    {"forderungen_beteiligungen", 44, "II.3. Forderungen gegen Beteiligungsunternehmen"},
    {"forderungen_sonstige", 45, "II.4. Sonstige Vermögensgegenstände"},
    {"forderungen_summe", 46, "Summe Forderungen"},
    {"forderungen_sonstige_gesellschafter", 47, "   zu II.4.: davon gegen Gesellschafter"},

    {"wertpapiere_uv_verbundenU", 49, "III.1. Anteile an verbundenen Unternehmen (UV)"},
    {"wertpapiere_uv_sonstige", 50, "III.2. Sonstige Wertpapiere"},
    {"wertpapiere_uv_summe", 51, "Summe Wertpapiere"},

    {"kassenbestand", 53, "IV. Kassenbestand, Bankguthaben"},
    {"umlaufvermoegen_summe", 55, "Summe Umlaufvermögen"},

    {"rechnungsabgrenzung_aktiv", 57, "C. Rechnungsabgrenzungsposten"},
    {"latente_steuern_aktiv", 58, "D. Aktive latente Steuern"},
    {"unterschiedsbetrag_aktiv", 59, "E. Aktiver Unterschiedsbetrag aus Vermögensverrechnung"},
    {"fehlbetrag_nicht_durch_eigenkapital_gedeckt", 60, "F. Nicht durch Eigenkapital gedeckter Fehlbetrag"},
    {"summe_aktiva", 61, "SUMME AKTIVA"},

    {"gezeichnetes_kapital", 67, "I. Gezeichnetes Kapital"},
    {"ausstehende_einlagen_nicht_eingefordert", 68, "   ./. nicht eingeforderte ausstehende Einlagen"},
    {"kapitalruecklage", 69, "II. Kapitalrücklage"},
    {"gewinnruecklage_gesetzlich", 70, "III.1. Gesetzliche Rücklage"},
    {"gewinnruecklage_herrschend", 71, "III.2. Rücklage für Anteile an herrschendem Unternehmen"},
    {"gewinnruecklage_satzungsmaessig", 72, "III.3. Satzungsmäßige Rücklagen"},
    {"gewinnruecklage_andere", 73, "III.4. Andere Gewinnrücklagen"},
    {"gewinnruecklage_summe", 74, "Summe Gewinnrücklagen"},
    {"gewinnvortrag", 75, "IV. Gewinnvortrag/Verlustvortrag"},
    {"jahresueberschuss", 76, "V. Jahresüberschuss/Jahresfehlbetrag"},
    {"eigenkapital_summe", 78, "Summe Eigenkapital"},

    {"rueckstellungen_pensionen", 81, "   1. Rückstellungen für Pensionen"},
    {"rueckstellungen_steuern", 82, "   2. Steuerrückstellungen"},
    {"rueckstellungen_sonstige", 83, "   3. Sonstige Rückstellungen"},
    {"rueckstellungen_summe", 84, "Summe Rückstellungen"},

    {"verbindlichkeiten_anleihen", 87, "   1. Anleihen"},
    {"verbindlichkeiten_banken", 88, "   2. Verbindlichkeiten gegenüber Kreditinstituten"},
    {"verbindlichkeiten_anzahlungen", 89, "   3. Erhaltene Anzahlungen"},
    {"verbindlichkeiten_lul", 90, "   4. Verbindlichkeiten aus Lieferungen und Leistungen"},
    {"verbindlichkeiten_wechsel", 91, "   5. Verbindlichkeiten aus Wechseln"},
    {"verbindlichkeiten_verbundenU", 92, "   6. Verbindlichkeiten gegenüber verbundenen Unternehmen"},
    {"verbindlichkeiten_beteiligungen", 93, "   7. Verbindlichkeiten gegenüber Beteiligungsunternehmen"},
    {"verbindlichkeiten_sonstige", 94, "   8. Sonstige Verbindlichkeiten"},
    {"verbindlichkeiten_summe", 95, "Summe Verbindlichkeiten"},
    {"verbindlichkeiten_sonstige_gesellschafter", 96, "   zu 8.: davon gegenüber Gesellschaftern"},

    {"rechnungsabgrenzung_passiv", 97, "D. Rechnungsabgrenzungsposten"},
    {"latente_steuern_passiv", 98, "E. Passive latente Steuern"},
    {"summe_passiva", 100, "SUMME PASSIVA"},
};

inline const std::vector<Position> GUV_POSITIONEN = {
    {"guv_umsatzerloese", 3, "1. Umsatzerlöse"},
    {"guv_bestandsveraenderungen", 4, "2. Erhöhung/Verminderung des Bestands"},
    {"guv_eigenleistungen", 5, "3. Andere aktivierte Eigenleistungen"},
    {"guv_sonstige_ertraege", 6, "4. Sonstige betriebliche Erträge"},
    {"guv_material_roh", 9, "   a) Aufwendungen für Roh-, Hilfs- und Betriebsstoffe"},
    {"guv_material_leistungen", 10, "   b) Aufwendungen für bezogene Leistungen"},
    {"guv_material_summe", 11, "   Summe Materialaufwand"},
    {"guv_personal_loehne", 14, "   a) Löhne und Gehälter"},
    {"guv_personal_sozial", 15, "   b) Soziale Abgaben"},
    {"guv_personal_summe", 16, "   Summe Personalaufwand"},
    {"guv_abschreibungen_immateriell_sach", 19, "   a) Auf immaterielle VG und Sachanlagen"},
    {"guv_abschreibungen_umlauf", 20, "   b) Auf Vermögensgegenstände des Umlaufvermögens"},
    {"guv_abschreibungen_summe", 21, "   Summe Abschreibungen"},
    {"guv_sonstige_aufwendungen", 23, "8. Sonstige betriebliche Aufwendungen"},
    {"guv_ertraege_beteiligungen", 25, "9. Erträge aus Beteiligungen"},
    {"guv_ertraege_wertpapiere", 26, "10. Erträge aus anderen Wertpapieren"},
    {"guv_zins_ertraege", 27, "11. Sonstige Zinsen und ähnliche Erträge"},
    {"guv_abschreibungen_finanz", 28, "12. Abschreibungen auf Finanzanlagen"},
    {"guv_zins_aufwendungen", 29, "13. Zinsen und ähnliche Aufwendungen"},
    {"guv_ertraege_beteiligungen_personenges", 30, "   zu 9.: davon Gewinnanteile aus Personengesellschaften"},
    {"guv_ergebnis_gewoehnlich", 31, "14. Ergebnis der gewöhnlichen Geschäftstätigkeit"},
    {"guv_abschreibungen_finanz_personenges", 32, "   zu 12.: davon Verlustanteile aus Personengesellschaften"},
    {"guv_ao_ertraege", 33, "15. Außerordentliche Erträge (entfallen seit BilRUG: Zeile 6 nutzen)"},
    {"guv_ao_aufwendungen", 34, "16. Außerordentliche Aufwendungen (entfallen seit BilRUG: Zeile 23 nutzen)"},
    {"guv_ao_ergebnis", 35, "17. Außerordentliches Ergebnis"},
    {"guv_steuern_einkommen", 37, "18. Steuern vom Einkommen und Ertrag"},
    {"guv_steuern_sonstige", 38, "19. Sonstige Steuern"},
    {"guv_steuern_gewerbesteuer", 39, "   zu 18.: davon Gewerbesteuer"},
    {"guv_jahresueberschuss", 40, "20. Jahresüberschuss/Jahresfehlbetrag"},
};

inline const std::vector<SummenGruppe> BILANZ_SUMMEN = {
    {"immaterielleVG_summe",
     {{"immaterielleVG_schutzrechte", 1}, {"immaterielleVG_konzessionen", 1}, {"immaterielleVG_firmenwert", 1},
      {"immaterielleVG_anzahlungen", 1}, {"immaterielleVG_andere", 1}}, true},
    {"sachanlagen_summe",
     {{"sachanlagen_grundstuecke", 1}, {"sachanlagen_maschinen", 1}, {"sachanlagen_bga", 1},
      {"sachanlagen_anzahlungen", 1}, {"sachanlagen_andere", 1}}, true},
    {"finanzanlagen_summe",
     {{"finanzanlagen_verbundenU", 1}, {"finanzanlagen_ausleihungenVerbundenU", 1}, {"finanzanlagen_beteiligungen", 1},
      {"finanzanlagen_ausleihungenBeteiligungen", 1}, {"finanzanlagen_wertpapiere", 1},
      {"finanzanlagen_sonstigeAusleihungen", 1}, {"finanzanlagen_andere", 1}}, true},
    {"anlagevermoegen_summe",
     {{"immaterielleVG_summe", 1}, {"sachanlagen_summe", 1}, {"finanzanlagen_summe", 1}}},
    {"vorraete_summe",
     {{"vorraete_roh", 1}, {"vorraete_unfertig", 1}, {"vorraete_fertig", 1}, {"vorraete_anzahlungen", 1}}, true},
    {"forderungen_summe",
     {{"forderungen_eingeforderte_einlagen", 1}, {"forderungen_lul", 1}, {"forderungen_verbundenU", 1},
      {"forderungen_beteiligungen", 1}, {"forderungen_sonstige", 1}}, true},
    {"wertpapiere_uv_summe", {{"wertpapiere_uv_verbundenU", 1}, {"wertpapiere_uv_sonstige", 1}}, true},
    {"umlaufvermoegen_summe",
     {{"vorraete_summe", 1}, {"forderungen_summe", 1}, {"wertpapiere_uv_summe", 1}, {"kassenbestand", 1}}},
    {"summe_aktiva",
     {{"anlagevermoegen_summe", 1}, {"umlaufvermoegen_summe", 1}, {"rechnungsabgrenzung_aktiv", 1},
      {"latente_steuern_aktiv", 1}, {"unterschiedsbetrag_aktiv", 1},
      {"fehlbetrag_nicht_durch_eigenkapital_gedeckt", 1}}},
    {"gewinnruecklage_summe",
     {{"gewinnruecklage_gesetzlich", 1}, {"gewinnruecklage_herrschend", 1}, {"gewinnruecklage_satzungsmaessig", 1},
      {"gewinnruecklage_andere", 1}}},
    // § 268 Abs. 3 HGB: a deficit moves to the asset side, so equity itself stops at zero
    {"eigenkapital_summe",
     {{"gezeichnetes_kapital", 1}, {"ausstehende_einlagen_nicht_eingefordert", -1}, {"kapitalruecklage", 1},
      {"gewinnruecklage_summe", 1}, {"gewinnvortrag", 1}, {"jahresueberschuss", 1},
      {"fehlbetrag_nicht_durch_eigenkapital_gedeckt", 1}}},
    {"rueckstellungen_summe",
     {{"rueckstellungen_pensionen", 1}, {"rueckstellungen_steuern", 1}, {"rueckstellungen_sonstige", 1}}, true},
    {"verbindlichkeiten_summe",
     {{"verbindlichkeiten_anleihen", 1}, {"verbindlichkeiten_banken", 1}, {"verbindlichkeiten_anzahlungen", 1},
      {"verbindlichkeiten_lul", 1}, {"verbindlichkeiten_wechsel", 1}, {"verbindlichkeiten_verbundenU", 1},
      {"verbindlichkeiten_beteiligungen", 1}, {"verbindlichkeiten_sonstige", 1}}, true},
    {"summe_passiva",
     {{"eigenkapital_summe", 1}, {"rueckstellungen_summe", 1}, {"verbindlichkeiten_summe", 1},
      {"rechnungsabgrenzung_passiv", 1}, {"latente_steuern_passiv", 1}}},
};

inline const std::vector<SummenGruppe> GUV_SUMMEN = {
    {"guv_material_summe", {{"guv_material_roh", 1}, {"guv_material_leistungen", 1}}},
    {"guv_personal_summe", {{"guv_personal_loehne", 1}, {"guv_personal_sozial", 1}}},
    {"guv_abschreibungen_summe", {{"guv_abschreibungen_immateriell_sach", 1}, {"guv_abschreibungen_umlauf", 1}}},
    {"guv_ergebnis_gewoehnlich",
     {{"guv_umsatzerloese", 1}, {"guv_bestandsveraenderungen", 1}, {"guv_eigenleistungen", 1},
      {"guv_sonstige_ertraege", 1}, {"guv_material_summe", -1}, {"guv_personal_summe", -1},
      {"guv_abschreibungen_summe", -1}, {"guv_sonstige_aufwendungen", -1}, {"guv_ertraege_beteiligungen", 1},
      {"guv_ertraege_wertpapiere", 1}, {"guv_zins_ertraege", 1}, {"guv_abschreibungen_finanz", -1},
      {"guv_zins_aufwendungen", -1}}},
    {"guv_ao_ergebnis", {{"guv_ao_ertraege", 1}, {"guv_ao_aufwendungen", -1}}},
    {"guv_jahresueberschuss",
     {{"guv_ergebnis_gewoehnlich", 1}, {"guv_ao_ergebnis", 1}, {"guv_steuern_einkommen", -1},
      {"guv_steuern_sonstige", -1}}},
};

inline const std::vector<DavonPosition> DAVON_POSITIONEN = {
    {"finanzanlagen_beteiligungen_personenges", "finanzanlagen_beteiligungen", true, true},
    {"forderungen_sonstige_gesellschafter", "forderungen_sonstige", false, true},
    {"verbindlichkeiten_sonstige_gesellschafter", "verbindlichkeiten_sonstige", false, true},
    {"guv_ertraege_beteiligungen_personenges", "guv_ertraege_beteiligungen", false, true},
    {"guv_abschreibungen_finanz_personenges", "guv_abschreibungen_finanz", false, true},
    // A refund of one tax can meet an expense of the other, so no range check here
    {"guv_steuern_gewerbesteuer", "guv_steuern_einkommen", false, false},
};

// Amount of a position, 0 if it is absent (empty cell)
inline double betrag(const std::map<std::string, double>& positionen, const std::string& id) {
    auto it = positionen.find(id);
    return it != positionen.end() ? it->second : 0.0;
}

inline const Position& position(const std::string& id) {
    for (const auto* tabelle : {&BILANZ_POSITIONEN, &GUV_POSITIONEN}) {
        for (const auto& p : *tabelle) {
            if (p.id == id) return p;
        }
    }
    throw std::invalid_argument("Unbekannte Position: " + id);
}
