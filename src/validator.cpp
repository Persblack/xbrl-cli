#include "validator.h"
#include "positionen.h"
#include "steuernummer.h"
#include "utils.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <regex>
#include <set>
#include <string>

namespace {

constexpr double EPSILON = 0.01;

// Amounts are whole cents; the small margin keeps a one-cent difference from passing
// as 0.00999… in floating point.
bool differs(double a, double b) {
    return std::abs(a - b) >= EPSILON - 1e-6;
}

void addError(ValidationResult& result, const std::string& rule, const std::string& message) {
    result.errors.push_back({rule, message});
    result.isValid = false;
    spdlog::error("Validierung [{}]: {}", rule, message);
}

void addWarning(ValidationResult& result, const std::string& rule, const std::string& message) {
    result.warnings.push_back({rule, message});
    spdlog::warn("Validierung [{}]: {}", rule, message);
}

bool isNonEmpty(const std::string& s) {
    return !s.empty();
}

using Betraege = std::map<std::string, double>;

// "Bilanz Zeile 46 (Summe Forderungen)"
std::string rowName(const std::string& blatt, const std::string& id) {
    const Position& p = position(id);
    std::string label = p.label.substr(p.label.find_first_not_of(' '));
    return blatt + " Zeile " + std::to_string(p.zeile) + " (" + label + ")";
}

// Every subtotal must equal its details, otherwise the XBRL sums (which are computed from
// the details) would silently differ from the figures the user entered.
void checkSums(ValidationResult& result, const std::string& rule, const std::string& blatt,
               const std::string& spalte, const std::vector<SummenGruppe>& gruppen, const Betraege& werte) {
    for (const auto& gruppe : gruppen) {
        double soll = 0.0;
        bool leer = true;
        for (const auto& [id, vorzeichen] : gruppe.details) {
            soll += vorzeichen * betrag(werte, id);
            leer = leer && !differs(betrag(werte, id), 0.0);
        }
        double ist = betrag(werte, gruppe.summe);
        if (!differs(ist, soll) || (gruppe.auffang && leer)) continue;
        addError(result, rule,
                 rowName(blatt, gruppe.summe) + ", " + spalte + ": eingetragen sind " + formatCurrency(ist) +
                 " EUR, die Einzelposten ergeben " + formatCurrency(soll) + " EUR.");
    }
}

void checkDavon(ValidationResult& result, const std::string& spalte, const DavonPosition& davon,
                const Betraege& werte, bool pflicht) {
    const std::string blatt = davon.von.rfind("guv_", 0) == 0 ? "GuV" : "Bilanz";
    const double gesamt = betrag(werte, davon.von);
    auto it = werte.find(davon.id);
    if (it == werte.end()) {
        if (pflicht && differs(gesamt, 0.0)) {
            addError(result, "davon_position",
                     rowName(blatt, davon.id) + ", " + spalte + " ist leer. Bitte den Teilbetrag aus Zeile " +
                     std::to_string(position(davon.von).zeile) + " eintragen, 0 wenn es keinen gibt.");
        }
        return;
    }
    const double teil = it->second;
    const bool ausserhalb = teil < std::min(0.0, gesamt) - EPSILON / 2 || teil > std::max(0.0, gesamt) + EPSILON / 2;
    if (davon.teilmenge && ausserhalb) {
        addError(result, "davon_position",
                 rowName(blatt, davon.id) + ", " + spalte + ": " + formatCurrency(teil) +
                 " EUR sind kein Teil von " + formatCurrency(gesamt) + " EUR in Zeile " +
                 std::to_string(position(davon.von).zeile) + ".");
    }
}

// Sum of a movement column over all rows below a subtotal; the subtotal itself counts
// when only that was filled in (catch-all case)
double bewegungssumme(const Betraege& werte, const std::string& summeId) {
    for (const auto& gruppe : BILANZ_SUMMEN) {
        if (gruppe.summe != summeId) continue;
        double summe = 0.0;
        for (const auto& [id, vorzeichen] : gruppe.details) summe += vorzeichen * betrag(werte, id);
        return differs(summe, 0.0) ? summe : betrag(werte, summeId);
    }
    return 0.0;
}

// Fixed assets: prior value + additions - disposals - depreciation = current value, per row
void checkAnlagenspiegel(ValidationResult& result, const Stammdaten& stamm, const BilanzData& bilanz,
                         const GuVData& guv) {
    const std::string rule = "anlagenspiegel";
    for (const auto& p : BILANZ_POSITIONEN) {
        if (p.zeile > LETZTE_ANLAGEZEILE) break;
        const double vorjahr = stamm.erstjahr ? 0.0 : betrag(bilanz.vorjahrPositionen, p.id);
        const double zugang = betrag(bilanz.zugaenge, p.id);
        const double abgang = betrag(bilanz.abgaenge, p.id);
        const double abschreibung = betrag(bilanz.abschreibungen, p.id);
        if (zugang < 0.0 || abgang < 0.0 || abschreibung < 0.0) {
            addError(result, rule, rowName("Bilanz", p.id) +
                     ": Zugänge, Abgänge und Abschreibungen (Spalten E bis G) als positive Beträge eintragen.");
            continue;
        }
        const double soll = vorjahr + zugang - abgang - abschreibung;
        const double ist = betrag(bilanz.positionen, p.id);
        if (differs(ist, soll)) {
            addError(result, rule,
                     rowName("Bilanz", p.id) + ": Vorjahr " + formatCurrency(vorjahr) + " + Zugänge " +
                     formatCurrency(zugang) + " - Abgänge " + formatCurrency(abgang) + " - Abschreibungen " +
                     formatCurrency(abschreibung) + " = " + formatCurrency(soll) + " EUR, eingetragen sind " +
                     formatCurrency(ist) + " EUR. Bitte die Spalten E bis G ergänzen.");
        }
    }

    const double afaSpiegel = bewegungssumme(bilanz.abschreibungen, "immaterielleVG_summe") +
                              bewegungssumme(bilanz.abschreibungen, "sachanlagen_summe");
    const double afaGuv = betrag(guv.positionen, "guv_abschreibungen_immateriell_sach");
    if (differs(afaSpiegel, afaGuv)) {
        addError(result, rule,
                 "Abschreibungen auf immaterielle VG und Sachanlagen: Bilanz Spalte G ergibt " +
                 formatCurrency(afaSpiegel) + " EUR, GuV Zeile 19 " + formatCurrency(afaGuv) + " EUR.");
    }
    // GuV row 28 may also hold write-downs of current-asset securities
    const double afaFinanz = bewegungssumme(bilanz.abschreibungen, "finanzanlagen_summe");
    const double afaFinanzGuv = betrag(guv.positionen, "guv_abschreibungen_finanz");
    if (afaFinanz > afaFinanzGuv && differs(afaFinanz, afaFinanzGuv)) {
        addError(result, rule,
                 "Abschreibungen auf Finanzanlagen: Bilanz Spalte G ergibt " + formatCurrency(afaFinanz) +
                 " EUR, GuV Zeile 28 nur " + formatCurrency(afaFinanzGuv) + " EUR.");
    }
}

double eigenkapital(const Betraege& werte) {
    return betrag(werte, "eigenkapital_summe") - betrag(werte, "fehlbetrag_nicht_durch_eigenkapital_gedeckt");
}

double kapitalDerGesellschafter(const Betraege& werte) {
    return betrag(werte, "gezeichnetes_kapital") - betrag(werte, "ausstehende_einlagen_nicht_eingefordert") +
           betrag(werte, "kapitalruecklage");
}

// Betriebsvermögensvergleich: whatever the profit does not explain is a contribution
void checkKapitalentwicklung(ValidationResult& result, const Stammdaten& stamm, const BilanzData& bilanz) {
    if (stamm.gezahlteAusschuettungen < 0.0) {
        addError(result, "kapitalentwicklung", "Ausgezahlte Ausschüttungen (Stammdaten B28) dürfen nicht negativ sein.");
        return;
    }
    const Betraege vorjahr = stamm.erstjahr ? Betraege{} : bilanz.vorjahrPositionen;
    const double einlagen = eigenkapital(bilanz.positionen) - eigenkapital(vorjahr) -
                            betrag(bilanz.positionen, "jahresueberschuss") + stamm.gezahlteAusschuettungen;
    const double kapitalzugang = kapitalDerGesellschafter(bilanz.positionen) - kapitalDerGesellschafter(vorjahr);
    if (einlagen < 0.0 && differs(einlagen, 0.0)) {
        addError(result, "kapitalentwicklung",
                 "Das Eigenkapital ist um " + formatCurrency(-einlagen) +
                 " EUR stärker gesunken, als das Jahresergebnis erklärt. Im Wirtschaftsjahr ausgezahlte "
                 "Ausschüttungen und Kapitalrückzahlungen bitte in Stammdaten B28 eintragen, sonst die "
                 "Vorjahreswerte (Spalte D) prüfen.");
    } else if (differs(einlagen, kapitalzugang)) {
        addWarning(result, "kapitalentwicklung",
                   "Es werden Einlagen von " + formatCurrency(einlagen) +
                   " EUR gemeldet, gezeichnetes Kapital und Kapitalrücklage änderten sich aber um " +
                   formatCurrency(kapitalzugang) + " EUR. Bitte Vorjahreswerte und Gewinnvortrag prüfen.");
    }
}

void checkGesellschafter(ValidationResult& result, const Stammdaten& stamm, const BilanzData& bilanz) {
    const std::string rule = "gesellschafter";
    if (stamm.gesellschafter.empty()) {
        addError(result, rule, "Keine Gesellschafter angegeben. Bitte das Blatt 'Gesellschafter' ausfüllen "
                 "(fehlt es, die aktuelle Vorlage verwenden).");
        return;
    }
    static const std::set<std::string> arten = {"NPP", "NPB", "KOER", "PG"};
    double summe = 0.0;
    for (const auto& g : stamm.gesellschafter) {
        const std::string name = g.name.empty() ? "(ohne Name)" : g.name;
        if (g.name.empty()) addError(result, rule, "Gesellschafter ohne Name oder Firma.");
        if (arten.count(g.art) == 0) {
            addError(result, rule, "Gesellschafter " + name + ": Art '" + g.art + "' unbekannt (erlaubt: Natürliche "
                     "Person (Privatvermögen), Natürliche Person (Betriebsvermögen), Kapitalgesellschaft, "
                     "Personengesellschaft).");
        }
        if (g.nennbetrag < 1.0 || g.nennbetrag != std::floor(g.nennbetrag)) {
            addError(result, rule, "Gesellschafter " + name + ": Nennbetrag muss auf volle Euro lauten "
                     "(§ 5 Abs. 2 GmbHG).");
        }
        summe += g.nennbetrag;
    }
    if (differs(summe, bilanz.gezeichnetesKapital)) {
        addError(result, rule, "Die Nennbeträge der Gesellschafter ergeben " + formatCurrency(summe) +
                 " EUR, das gezeichnete Kapital beträgt " + formatCurrency(bilanz.gezeichnetesKapital) + " EUR.");
    }
}

} // anonymous namespace

ValidationResult Validator::validate(const Stammdaten& stamm,
                                      const BilanzData& bilanz,
                                      const GuVData& guv) const {
    ValidationResult result;

    // Rule 1: Bilanz ausgeglichen
    {
        double diff = std::abs(bilanz.summeAktiva - bilanz.summePassiva);
        if (differs(diff, 0.0)) {
            addError(result, "bilanz_ausgeglichen",
                     "Bilanz nicht ausgeglichen! Differenz: " + formatCurrency(diff) +
                     " EUR (Aktiva: " + formatCurrency(bilanz.summeAktiva) +
                     ", Passiva: " + formatCurrency(bilanz.summePassiva) + ")");
        }
    }

    // Rule 2: Jahresüberschuss konsistent (Bilanz == GuV)
    {
        double diff = std::abs(bilanz.jahresueberschuss - guv.jahresueberschuss);
        if (differs(diff, 0.0)) {
            addError(result, "jahresueberschuss_konsistent",
                     "Jahresüberschuss in Bilanz (" + formatCurrency(bilanz.jahresueberschuss) +
                     ") und GuV (" + formatCurrency(guv.jahresueberschuss) +
                     ") stimmen nicht überein! Differenz: " + formatCurrency(diff) + " EUR");
        }
    }

    // Rule 3: Rechtsform und rechtsformabhängiges Mindestkapital.
    // GmbH und UG (haftungsbeschränkt) sind beide vom Typ "KST" (Technischer Leitfaden
    // HGB-Taxonomie, Kap. B.4.1), unterscheiden sich aber im Mindeststammkapital:
    // GmbH >= 25.000 EUR (§ 5 Abs. 1 GmbHG), UG >= 1 EUR (§ 5a Abs. 1 GmbHG).
    // Bei unbekannter Rechtsform greift ausschließlich die Rechtsform-Prüfung,
    // damit keine irreführende Kapitalmeldung erzeugt wird.
    {
        if (stamm.rechtsform != "gmbh" && stamm.rechtsform != "ug") {
            addError(result, "rechtsform",
                     "Rechtsform '" + stamm.rechtsform +
                     "' unbekannt oder leer (erlaubt: GmbH, UG (haftungsbeschränkt)).");
        } else if (stamm.rechtsform == "gmbh") {
            if (bilanz.gezeichnetesKapital < 25000.0) {
                addError(result, "gmbh_kapital",
                         "Gezeichnetes Kapital (" + formatCurrency(bilanz.gezeichnetesKapital) +
                         " EUR) unter 25.000 EUR. Eine GmbH benötigt mindestens 25.000 EUR "
                         "Stammkapital (§ 5 Abs. 1 GmbHG). Für eine UG bitte in der Vorlage "
                         "als Rechtsform 'UG (haftungsbeschränkt)' wählen.");
            }
        } else {
            if (bilanz.gezeichnetesKapital < 1.0) {
                addError(result, "ug_kapital",
                         "Gezeichnetes Kapital (" + formatCurrency(bilanz.gezeichnetesKapital) +
                         " EUR) unter 1 EUR. Eine UG (haftungsbeschränkt) benötigt mindestens "
                         "1 EUR Stammkapital (§ 5a Abs. 1 GmbHG).");
            } else if (bilanz.gezeichnetesKapital >= 25000.0) {
                addWarning(result, "ug_kapital",
                           "Gezeichnetes Kapital (" + formatCurrency(bilanz.gezeichnetesKapital) +
                           " EUR) beträgt 25.000 EUR oder mehr. Damit entfallen die "
                           "UG-Sonderregeln des § 5a GmbHG; Firmierung und Rechtsform müssen "
                           "ggf. auf GmbH umgestellt werden.");
            }

            // Rule 3d: UG-Thesaurierungspflicht (§ 5a Abs. 3 GmbHG) — reiner Hinweis.
            if (guv.jahresueberschuss > 0.0 &&
                stamm.ausschuettungsbetrag > 0.75 * guv.jahresueberschuss) {
                addWarning(result, "ug_ruecklage",
                           "Geplante Ausschüttung (" + formatCurrency(stamm.ausschuettungsbetrag) +
                           " EUR) übersteigt drei Viertel des Jahresüberschusses (" +
                           formatCurrency(guv.jahresueberschuss) +
                           " EUR). Nach § 5a Abs. 3 GmbHG ist mindestens ein Viertel des um einen "
                           "Verlustvortrag geminderten Jahresüberschusses in die gesetzliche "
                           "Rücklage einzustellen. Hinweis, keine Blockade: ein Verlustvortrag "
                           "kann die Grenze verschieben.");
            }
        }
    }

    // Rule 4: Steuernummer Format (all state formats)
    {
        if (!validateSteuernummerFormat(stamm.steuernummer)) {
            addError(result, "steuernummer_format",
                     "Steuernummer ungültiges Format: '" + stamm.steuernummer +
                     "' (erwartet z.B. 12/345/67890, 123/456/78901, 123/4567/8901 oder 12345/67890)");
        }
    }

    // Rule 5: BuFa-Nummer Format (4 digits)
    {
        if (!validateBufaFormat(stamm.finanzamtsNummer)) {
            addError(result, "bufa_format",
                     "BuFa-Nummer ungültiges Format: '" + stamm.finanzamtsNummer +
                     "' (erwartet: 4-stellige Zahl)");
        }
    }

    // Rule 6: Bundeseinheitliche Steuernummer (13 digits)
    {
        if (!validateBundesSteuernummerFormat(stamm.steuernummerBund)) {
            addError(result, "bundessteuernummer_format",
                     "Bundeseinheitliche Steuernummer ungültig: '" + stamm.steuernummerBund +
                     "' (erwartet: 13-stellige Zahl; ist sie leer, passt die BuFa-Nummer zu keinem Bundesland)");
        }
    }

    // Rule 7: Handelsregister-Nummer (HRB XXXXX, optional court suffix)
    {
        std::string prefix, number;
        if (!splitHandelsregisterNr(stamm.handelsregisterNr, prefix, number)) {
            addError(result, "handelsregister_format",
                     "Handelsregisternummer ungültiges Format: '" + stamm.handelsregisterNr +
                     "' (erwartet: HRB XXXXX)");
        }
    }

    // Rule 8: All Pflichtfelder non-empty
    {
        std::vector<std::pair<std::string, std::string>> pflichtfelder = {
            {"Steuernummer", stamm.steuernummer},
            {"Finanzamtsnummer", stamm.finanzamtsNummer},
            {"Firmenname", stamm.firmenname},
            {"Straße", stamm.strasse},
            {"PLZ", stamm.plz},
            {"Ort", stamm.ort},
            {"Geschäftsführer", stamm.geschaeftsfuehrer},
            {"Handelsregister-Nr.", stamm.handelsregisterNr},
            {"Registergericht", stamm.registergericht},
            {"Wirtschaftsjahr von", stamm.wirtschaftsjahrVon},
            {"Wirtschaftsjahr bis", stamm.wirtschaftsjahrBis},
            {"Bilanzstichtag", stamm.bilanzstichtag},
            {"Übermittlungsanlass", stamm.uebermittlungsanlass},
            {"Ergebnisverwendung", stamm.ergebnisverwendung},
            {"Geschäftszweck (B26)", stamm.geschaeftszweck},
            {"Größenklasse (B27)", stamm.groessenklasse},
        };

        std::vector<std::string> missing;
        for (const auto& [name, value] : pflichtfelder) {
            if (!isNonEmpty(value)) {
                missing.push_back(name);
            }
        }

        if (!missing.empty()) {
            std::string msg = "Pflichtfelder nicht ausgefüllt: ";
            for (size_t i = 0; i < missing.size(); ++i) {
                if (i > 0) msg += ", ";
                msg += missing[i];
            }
            addError(result, "pflichtfelder", msg);
        }
    }

    // Rule 9: Erstjahr consistency — Vorjahr values should be 0 (WARNING)
    {
        if (stamm.erstjahr) {
            bool hasNonZeroVorjahr = false;
            for (const auto& [key, value] : bilanz.vorjahrPositionen) {
                if (std::abs(value) >= EPSILON) {
                    hasNonZeroVorjahr = true;
                    break;
                }
            }
            if (!hasNonZeroVorjahr) {
                for (const auto& [key, value] : guv.vorjahrPositionen) {
                    if (std::abs(value) >= EPSILON) {
                        hasNonZeroVorjahr = true;
                        break;
                    }
                }
            }
            if (hasNonZeroVorjahr) {
                addWarning(result, "erstjahr_konsistenz",
                           "Erstjahr markiert, aber Vorjahreswerte ungleich 0 vorhanden. "
                           "Vorjahreswerte werden nicht übernommen.");
            }
        }
    }

    // Rule 10: Ergebnisverwendung — Ausschüttungsbetrag > 0 when not Thesaurierung
    {
        static const std::set<std::string> knownVerwendung = {"thesaurierung", "ausschuettung", "teilausschuettung"};
        if (knownVerwendung.count(stamm.ergebnisverwendung) == 0) {
            addError(result, "ergebnisverwendung",
                     "Ergebnisverwendung '" + stamm.ergebnisverwendung +
                     "' unbekannt (erlaubt: Thesaurierung, Ausschüttung, Teilausschüttung)");
        } else if (stamm.ergebnisverwendung != "thesaurierung" && stamm.ausschuettungsbetrag <= 0.0) {

            addError(result, "ergebnisverwendung",
                     "Ergebnisverwendung ist '" + stamm.ergebnisverwendung +
                     "', aber kein Ausschüttungsbetrag angegeben (muss > 0).");
        }
    }

    // Rule 11: Wirtschaftsjahr at most 12 months (§ 240 Abs. 2 Satz 2 HGB)
    if (!stamm.wirtschaftsjahrVon.empty() && !stamm.wirtschaftsjahrBis.empty()) {
        if (stamm.wirtschaftsjahrBis < stamm.wirtschaftsjahrVon) {
            addError(result, "wirtschaftsjahr_dauer", "Das Wirtschaftsjahr endet vor seinem Beginn.");
        } else if (stamm.wirtschaftsjahrBis >= plusYears(stamm.wirtschaftsjahrVon, 1)) {
            addError(result, "wirtschaftsjahr_dauer",
                     "Das Wirtschaftsjahr dauert länger als 12 Monate (§ 240 Abs. 2 Satz 2 HGB).");
        }
        if (!stamm.vorjahrVon.empty() && !stamm.erstjahr &&
            (stamm.vorjahrVon >= stamm.wirtschaftsjahrVon ||
             stamm.vorjahrVon < plusYears(stamm.wirtschaftsjahrVon, -1))) {
            addError(result, "wirtschaftsjahr_dauer",
                     "Beginn des Vorjahres (B29) muss höchstens 12 Monate vor dem Wirtschaftsjahr liegen.");
        }
    }

    // Rule 12: Bilanzstichtag == Wirtschaftsjahr-Ende
    {
        if (!stamm.bilanzstichtag.empty() && !stamm.wirtschaftsjahrBis.empty()) {
            if (stamm.bilanzstichtag != stamm.wirtschaftsjahrBis) {
                addError(result, "bilanzstichtag",
                         "Bilanzstichtag (" + stamm.bilanzstichtag +
                         ") stimmt nicht mit Wirtschaftsjahr-Ende (" +
                         stamm.wirtschaftsjahrBis + ") überein.");
            }
        }
    }

    // Rule 13: PLZ
    if (!stamm.plz.empty() && !std::regex_match(stamm.plz, std::regex(R"(\d{5})"))) {
        addError(result, "plz_format", "PLZ ungültig: '" + stamm.plz + "' (erwartet: 5 Ziffern)");
    }

    // Rule 14: Größenklasse, Übermittlungsanlass
    if (!stamm.groessenklasse.empty() && stamm.groessenklasse != "kleinst" && stamm.groessenklasse != "klein") {
        addError(result, "groessenklasse",
                 "Größenklasse '" + stamm.groessenklasse + "' nicht unterstützt (erlaubt: Kleinstkapitalgesellschaft, "
                 "Kleine Kapitalgesellschaft). Größere Gesellschaften sind prüfungspflichtig.");
    }
    if (!stamm.uebermittlungsanlass.empty() && stamm.uebermittlungsanlass != "erstmalig" &&
        stamm.uebermittlungsanlass != "korrigiert") {
        addError(result, "uebermittlungsanlass",
                 "Übermittlungsanlass '" + stamm.uebermittlungsanlass + "' unbekannt (erlaubt: Erstmalig, Korrigiert).");
    }

    // Rule 15: Gesellschafter
    checkGesellschafter(result, stamm, bilanz);

    // Rule 16: subtotals. The GuV prior year is not transmitted, so it is not checked either.
    checkSums(result, "summen_bilanz", "Bilanz", "aktuelles Jahr", BILANZ_SUMMEN, bilanz.positionen);
    checkSums(result, "summen_guv", "GuV", "aktuelles Jahr", GUV_SUMMEN, guv.positionen);
    if (!stamm.erstjahr) {
        checkSums(result, "summen_bilanz", "Bilanz", "Vorjahr", BILANZ_SUMMEN, bilanz.vorjahrPositionen);
        if (differs(betrag(bilanz.vorjahrPositionen, "summe_aktiva"),
                    betrag(bilanz.vorjahrPositionen, "summe_passiva"))) {
            addError(result, "bilanz_ausgeglichen", "Vorjahresbilanz (Spalte D) nicht ausgeglichen.");
        }
    }

    // Rule 17: "davon" rows
    for (const auto& davon : DAVON_POSITIONEN) {
        const bool istGuv = davon.von.rfind("guv_", 0) == 0;
        checkDavon(result, "aktuelles Jahr", davon, istGuv ? guv.positionen : bilanz.positionen, true);
        if (davon.vorjahr && !stamm.erstjahr) {
            checkDavon(result, "Vorjahr", davon, bilanz.vorjahrPositionen, true);
        }
    }

    // Rule 18: positions that do not exist in the tax balance sheet or in the GuV any more
    for (const char* id : {"immaterielleVG_schutzrechte", "latente_steuern_aktiv", "unterschiedsbetrag_aktiv",
                           "latente_steuern_passiv"}) {
        if (differs(betrag(bilanz.positionen, id), 0.0) ||
            (!stamm.erstjahr && differs(betrag(bilanz.vorjahrPositionen, id), 0.0))) {
            addError(result, "steuerlich_unzulaessig",
                     rowName("Bilanz", id) + " ist steuerlich nicht zulässig und kann nicht übermittelt werden. "
                     "Bitte eine Bilanz ohne diesen Posten einreichen (§ 5 Abs. 2 EStG, § 60 Abs. 2 EStDV).");
        }
    }
    for (const char* id : {"guv_ao_ertraege", "guv_ao_aufwendungen"}) {
        if (differs(betrag(guv.positionen, id), 0.0)) {
            addError(result, "ao_ergebnis",
                     rowName("GuV", id) + ": außerordentliche Posten gibt es seit dem BilRUG nicht mehr. Bitte unter "
                     "sonstigen betrieblichen Erträgen (Zeile 6) bzw. Aufwendungen (Zeile 23) eintragen.");
        }
    }

    // Rule 19: § 268 Abs. 3 HGB
    {
        const double fehlbetrag = betrag(bilanz.positionen, "fehlbetrag_nicht_durch_eigenkapital_gedeckt");
        const double summe = betrag(bilanz.positionen, "eigenkapital_summe");
        const bool negativ = summe < 0.0 && differs(summe, 0.0);
        const bool ueberzeichnet = differs(fehlbetrag, 0.0) && (fehlbetrag < 0.0 || differs(summe, 0.0));
        if (negativ || ueberzeichnet) {
            addError(result, "fehlbetrag",
                     "Ein negatives Eigenkapital gehört als 'Nicht durch Eigenkapital gedeckter Fehlbetrag' auf die "
                     "Aktivseite (Bilanz Zeile 60); die Summe Eigenkapital ist dann 0 (§ 268 Abs. 3 HGB). Eingetragen: "
                     "Fehlbetrag " + formatCurrency(fehlbetrag) + " EUR, Eigenkapital " + formatCurrency(summe) + " EUR.");
        }
    }

    // Rule 20: Anlagenspiegel
    checkAnlagenspiegel(result, stamm, bilanz, guv);

    // Rule 21: Kapitalentwicklung
    checkKapitalentwicklung(result, stamm, bilanz);

    if (result.isValid) {
        spdlog::info("Validierung erfolgreich ({} Warnungen)", result.warnings.size());
    } else {
        spdlog::error("Validierung fehlgeschlagen: {} Fehler, {} Warnungen",
                      result.errors.size(), result.warnings.size());
    }

    return result;
}
