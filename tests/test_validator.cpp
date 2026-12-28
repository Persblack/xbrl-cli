#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "fixtures.h"
#include "validator.h"

using Catch::Matchers::ContainsSubstring;

// ── Test Helpers ─────────────────────────────────────────────────────────────

static std::string finde(const std::vector<ValidationMessage>& meldungen, const std::string& rule) {
    for (const auto& m : meldungen) {
        if (m.rule == rule) return m.message;
    }
    return "";
}

static bool hatFehler(const ValidationResult& r, const std::string& rule) {
    return !finde(r.errors, rule).empty();
}

static bool hatWarnung(const ValidationResult& r, const std::string& rule) {
    return !finde(r.warnings, rule).empty();
}

// Failure output lists everything the validator said
static std::string alle(const ValidationResult& r) {
    std::string text;
    for (const auto& e : r.errors) text += "\n  FEHLER [" + e.rule + "] " + e.message;
    for (const auto& w : r.warnings) text += "\n  WARNUNG [" + w.rule + "] " + w.message;
    return text;
}

// Exactly this rule complains, nothing else
static void nurFehler(const ValidationResult& r, const std::string& rule) {
    INFO(alle(r));
    REQUIRE_FALSE(r.isValid);
    for (const auto& e : r.errors) CHECK(e.rule == rule);
}

static void keineFehler(const ValidationResult& r) {
    INFO(alle(r));
    REQUIRE(r.isValid);
    REQUIRE(r.errors.empty());
}

struct Fall {
    Stammdaten stamm = musterStamm();
    BilanzData bilanz = musterBilanz();
    GuVData guv = musterGuv();

    ValidationResult pruefe() const { return Validator().validate(stamm, bilanz, guv); }
};

static Fall gruendung(double kapital = 25000.0) {
    return {gruendungsStamm(kapital), gruendungsBilanz(kapital), GuVData{}};
}

// ── Valid data ───────────────────────────────────────────────────────────────

TEST_CASE("Validator: Stimmige Daten ohne Fehler und Warnungen") {
    for (const auto& fall : {Fall{}, gruendung()}) {
        auto result = fall.pruefe();
        keineFehler(result);
        REQUIRE(result.warnings.empty());
    }
}

// ── Rules 1 and 2 ────────────────────────────────────────────────────────────

TEST_CASE("Validator: Bilanz ausgeglichen") {
    Fall f;
    SECTION("Rundungsrest unter einem Cent") {
        f.bilanz.summeAktiva += 0.004;
        keineFehler(f.pruefe());
    }
    SECTION("Ein Cent Differenz") {
        f.bilanz.positionen["kassenbestand"] += 0.01;
        rechne(f.bilanz);
        nurFehler(f.pruefe(), "bilanz_ausgeglichen");
    }
    SECTION("Vorjahr nicht ausgeglichen") {
        f.bilanz.vorjahrPositionen["kassenbestand"] += 100.0;
        rechne(f.bilanz);
        auto result = f.pruefe();
        nurFehler(result, "bilanz_ausgeglichen");
        REQUIRE_THAT(finde(result.errors, "bilanz_ausgeglichen"), ContainsSubstring("Vorjahr"));
    }
}

TEST_CASE("Validator: Jahresüberschuss konsistent") {
    Fall f;
    f.guv.positionen["guv_umsatzerloese"] += 1000.0;
    rechne(f.guv);
    nurFehler(f.pruefe(), "jahresueberschuss_konsistent");
}

// ── Rule 3: Rechtsform & Mindestkapital ──────────────────────────────────────

TEST_CASE("Validator: GmbH-Kapital") {
    keineFehler(gruendung(25000.0).pruefe());
    keineFehler(gruendung(50000.0).pruefe());
    nurFehler(gruendung(24999.0).pruefe(), "gmbh_kapital");
    nurFehler(gruendung(1.0).pruefe(), "gmbh_kapital");
}

TEST_CASE("Validator: UG-Kapital") {
    auto ug = [](double kapital) {
        Fall f = gruendung(kapital);
        f.stamm.rechtsform = "ug";
        return f.pruefe();
    };
    keineFehler(ug(1.0));
    REQUIRE_FALSE(hatWarnung(ug(12500.0), "ug_kapital"));
    REQUIRE(hatFehler(ug(0.0), "ug_kapital"));

    auto result = ug(30000.0);  // could register as GmbH
    keineFehler(result);
    REQUIRE(hatWarnung(result, "ug_kapital"));
}

TEST_CASE("Validator: Unbekannte Rechtsform ohne Kapitalprüfung") {
    for (const char* rechtsform : {"", "ag"}) {
        Fall f = gruendung(1.0);
        f.stamm.rechtsform = rechtsform;
        nurFehler(f.pruefe(), "rechtsform");
    }
}

TEST_CASE("Validator: UG gesetzliche Rücklage (§ 5a Abs. 3 GmbHG)") {
    Fall f;
    f.stamm.rechtsform = "ug";
    f.stamm.ergebnisverwendung = "ausschuettung";

    f.stamm.ausschuettungsbetrag = 14000.0;  // 76 % of 18.300,05
    auto result = f.pruefe();
    REQUIRE(hatWarnung(result, "ug_ruecklage"));
    keineFehler(result);  // not machine-verifiable, so only a warning

    f.stamm.ausschuettungsbetrag = 13000.0;
    REQUIRE_FALSE(hatWarnung(f.pruefe(), "ug_ruecklage"));
}

// ── Rules 4 to 8, 13, 14: Stammdaten ─────────────────────────────────────────

TEST_CASE("Validator: Stammdaten-Formate") {
    Fall f;
    SECTION("Steuernummer") {
        f.stamm.steuernummer = "invalid";
        nurFehler(f.pruefe(), "steuernummer_format");
    }
    SECTION("BuFa-Nummer") {
        f.stamm.finanzamtsNummer = "12";
        nurFehler(f.pruefe(), "bufa_format");
    }
    SECTION("Bundeseinheitliche Steuernummer") {
        f.stamm.steuernummerBund = "123456789";
        nurFehler(f.pruefe(), "bundessteuernummer_format");
    }
    SECTION("Handelsregister ohne HRB") {
        f.stamm.handelsregisterNr = "12345";
        nurFehler(f.pruefe(), "handelsregister_format");
    }
    SECTION("Handelsregister ohne Leerzeichen, mit Ortszusatz") {
        for (const char* nr : {"HRB12345", "HRB 12345 B"}) {
            f.stamm.handelsregisterNr = nr;
            keineFehler(f.pruefe());
        }
    }
    SECTION("PLZ") {
        f.stamm.plz = "1067";
        nurFehler(f.pruefe(), "plz_format");
    }
    SECTION("Größenklasse") {
        f.stamm.groessenklasse = "mittelgroß";
        nurFehler(f.pruefe(), "groessenklasse");
    }
    SECTION("Übermittlungsanlass") {
        f.stamm.uebermittlungsanlass = "berichtigung";
        nurFehler(f.pruefe(), "uebermittlungsanlass");
    }
}

TEST_CASE("Validator: Pflichtfelder") {
    for (auto feld : {&Stammdaten::firmenname, &Stammdaten::strasse, &Stammdaten::ort, &Stammdaten::geschaeftszweck,
                      &Stammdaten::groessenklasse}) {
        Fall f;
        f.stamm.*feld = "";
        nurFehler(f.pruefe(), "pflichtfelder");
    }
}

// ── Rules 9 to 12 ────────────────────────────────────────────────────────────

TEST_CASE("Validator: Vorjahreswerte im Erstjahr nur als Warnung") {
    Fall f = gruendung();
    f.bilanz.vorjahrPositionen["gezeichnetes_kapital"] = 25000.0;
    auto result = f.pruefe();
    keineFehler(result);
    REQUIRE(hatWarnung(result, "erstjahr_konsistenz"));

    REQUIRE_FALSE(hatWarnung(Fall{}.pruefe(), "erstjahr_konsistenz"));
}

TEST_CASE("Validator: Ergebnisverwendung") {
    for (const char* art : {"ausschuettung", "teilausschuettung"}) {
        Fall f;
        f.stamm.ergebnisverwendung = art;
        nurFehler(f.pruefe(), "ergebnisverwendung");
        f.stamm.ausschuettungsbetrag = 5000.0;
        keineFehler(f.pruefe());
    }
}

TEST_CASE("Validator: Wirtschaftsjahr Dauer (§ 240 Abs. 2 HGB)") {
    Fall f;
    SECTION("Rumpfwirtschaftsjahr") {
        f.stamm.wirtschaftsjahrVon = "2025-04-01";
        keineFehler(f.pruefe());
    }
    SECTION("Ein Tag zu lang") {
        f.stamm.wirtschaftsjahrVon = "2024-12-31";
        nurFehler(f.pruefe(), "wirtschaftsjahr_dauer");
    }
    SECTION("Ende vor Beginn") {
        f.stamm.wirtschaftsjahrVon = "2026-01-01";
        nurFehler(f.pruefe(), "wirtschaftsjahr_dauer");
    }
    SECTION("Beginn des Vorjahres") {
        f.stamm.vorjahrVon = "2024-07-01";
        keineFehler(f.pruefe());
        f.stamm.vorjahrVon = "2023-12-31";
        nurFehler(f.pruefe(), "wirtschaftsjahr_dauer");
        f.stamm.vorjahrVon = "2025-01-01";
        nurFehler(f.pruefe(), "wirtschaftsjahr_dauer");
    }
}

TEST_CASE("Validator: Bilanzstichtag") {
    Fall f;
    f.stamm.bilanzstichtag = "2025-06-30";
    nurFehler(f.pruefe(), "bilanzstichtag");
}

// ── Rule 15: Gesellschafter ──────────────────────────────────────────────────

TEST_CASE("Validator: Gesellschafter") {
    Fall f;
    SECTION("Keine") { f.stamm.gesellschafter.clear(); }
    SECTION("Unbekannte Art") { f.stamm.gesellschafter[0].art = "Verein"; }
    SECTION("Ohne Namen") { f.stamm.gesellschafter[0].name = ""; }
    SECTION("Summe ungleich gezeichnetem Kapital") { f.stamm.gesellschafter[0].nennbetrag = 14000.0; }
    SECTION("Kein voller Euro-Betrag") {
        f.stamm.gesellschafter[0].nennbetrag = 14999.5;
        f.stamm.gesellschafter[1].nennbetrag = 10000.5;
    }
    nurFehler(f.pruefe(), "gesellschafter");
}

// ── Rules 16 to 19: amounts ──────────────────────────────────────────────────

TEST_CASE("Validator: Zwischensummen") {
    Fall f;
    SECTION("Bilanz") {
        f.bilanz.positionen["forderungen_summe"] += 10.0;
        auto result = f.pruefe();
        nurFehler(result, "summen_bilanz");
        REQUIRE_THAT(finde(result.errors, "summen_bilanz"), ContainsSubstring("Zeile 46") &&
                                                             ContainsSubstring("15.010,00") &&
                                                             ContainsSubstring("15.000,00"));
    }
    SECTION("Bilanz, Vorjahr") {
        f.bilanz.vorjahrPositionen["forderungen_summe"] += 10.0;
        nurFehler(f.pruefe(), "summen_bilanz");
    }
    SECTION("GuV") {
        f.guv.positionen["guv_material_summe"] = 0.0;
        nurFehler(f.pruefe(), "summen_guv");
    }
    SECTION("GuV: Summe ohne Einzelposten hat keine Auffangposition") {
        f.guv.positionen["guv_material_leistungen"] = 0.0;
        f.guv.positionen["guv_material_roh"] = 0.0;
        nurFehler(f.pruefe(), "summen_guv");
    }
    SECTION("Auffangposition: Summe ohne Einzelposten ist erlaubt") {
        f.bilanz.positionen["forderungen_lul"] = 0.0;
        f.bilanz.positionen["forderungen_sonstige"] = 0.0;
        f.bilanz.positionen.erase("forderungen_sonstige_gesellschafter");
        keineFehler(f.pruefe());
    }
}

TEST_CASE("Validator: Davon-Zeilen") {
    SECTION("Unbeantwortet, obwohl die Hauptzeile gefüllt ist") {
        for (const auto& davon : DAVON_POSITIONEN) {
            CAPTURE(davon.id);
            Fall f;
            f.bilanz.positionen.erase(davon.id);
            f.guv.positionen.erase(davon.id);
            REQUIRE(hatFehler(f.pruefe(), "davon_position"));
        }
    }
    SECTION("Unbeantwortet im Vorjahr: nur bei Beteiligungen nötig") {
        // The fixture leaves the other two prior-year cells empty and is valid
        Fall f;
        f.bilanz.vorjahrPositionen.erase("finanzanlagen_beteiligungen_personenges");
        REQUIRE(hatFehler(f.pruefe(), "davon_position"));
    }
    SECTION("Größer als die Hauptzeile") {
        Fall f;
        f.bilanz.positionen["forderungen_sonstige_gesellschafter"] = 3000.01;
        nurFehler(f.pruefe(), "davon_position");
    }
    SECTION("Gewerbesteuer-Aufwand neben Körperschaftsteuer-Erstattung") {
        Fall f;
        f.guv.positionen["guv_steuern_gewerbesteuer"] = 7000.0;
        keineFehler(f.pruefe());
    }
}

TEST_CASE("Validator: Nicht übermittelbare Positionen") {
    SECTION("Steuerlich unzulässig") {
        Fall f;
        f.bilanz.positionen["latente_steuern_aktiv"] = 100.0;
        f.bilanz.positionen["kassenbestand"] -= 100.0;
        rechne(f.bilanz);
        nurFehler(f.pruefe(), "steuerlich_unzulaessig");
    }
    SECTION("Außerordentliche Posten") {
        Fall f;
        f.guv.positionen["guv_ao_ertraege"] = 1000.0;
        f.guv.positionen["guv_sonstige_ertraege"] = 0.0;
        rechne(f.guv);
        nurFehler(f.pruefe(), "ao_ergebnis");
    }
}

TEST_CASE("Validator: Nicht durch Eigenkapital gedeckter Fehlbetrag (§ 268 Abs. 3 HGB)") {
    // Loss of 40.000 against 25.000 capital, financed by a bank loan
    Fall f = gruendung();
    f.guv.positionen["guv_sonstige_aufwendungen"] = 40000.0;
    rechne(f.guv);
    f.bilanz.positionen["jahresueberschuss"] = -40000.0;
    f.bilanz.positionen["verbindlichkeiten_banken"] = 15000.0;
    f.bilanz.positionen["kassenbestand"] = 0.0;

    SECTION("Auf der Aktivseite ausgewiesen") {
        f.bilanz.positionen["fehlbetrag_nicht_durch_eigenkapital_gedeckt"] = 15000.0;
        rechne(f.bilanz);
        keineFehler(f.pruefe());
    }
    SECTION("Negatives Eigenkapital auf der Passivseite") {
        rechne(f.bilanz);
        REQUIRE(f.bilanz.summePassiva == 0.0);
        nurFehler(f.pruefe(), "fehlbetrag");
    }
}

// ── Rule 20: Anlagenspiegel ──────────────────────────────────────────────────

TEST_CASE("Validator: Anlagenspiegel") {
    Fall f;
    SECTION("Bewegungen fehlen") {
        f.bilanz.zugaenge.clear();
        f.bilanz.abgaenge.clear();
        f.bilanz.abschreibungen.clear();
        nurFehler(f.pruefe(), "anlagenspiegel");
    }
    SECTION("Zeile geht nicht auf") {
        f.bilanz.zugaenge["sachanlagen_bga"] = 1000.0;
        rechne(f.bilanz);
        auto result = f.pruefe();
        nurFehler(result, "anlagenspiegel");
        REQUIRE_THAT(finde(result.errors, "anlagenspiegel"), ContainsSubstring("Zeile 16"));
    }
    SECTION("Negativer Abgang") {
        f.bilanz.abgaenge["sachanlagen_bga"] = -500.0;
        f.bilanz.zugaenge["sachanlagen_bga"] = 1000.0;
        rechne(f.bilanz);
        nurFehler(f.pruefe(), "anlagenspiegel");
    }
    SECTION("Abschreibung weicht von der GuV ab") {
        f.bilanz.abschreibungen["sachanlagen_bga"] = 2500.0;
        f.bilanz.abgaenge["sachanlagen_bga"] = 0.0;
        rechne(f.bilanz);
        nurFehler(f.pruefe(), "anlagenspiegel");
    }
    SECTION("Abschreibung auf Finanzanlagen höher als in der GuV") {
        f.bilanz.abschreibungen["finanzanlagen_wertpapiere"] = 600.0;
        f.bilanz.zugaenge["finanzanlagen_wertpapiere"] = 200.0;
        rechne(f.bilanz);
        nurFehler(f.pruefe(), "anlagenspiegel");
    }
}

// ── Rule 21: Kapitalentwicklung ──────────────────────────────────────────────

TEST_CASE("Validator: Kapitalentwicklung") {
    Fall f;
    SECTION("Ausschüttung nicht angegeben") {
        f.stamm.gezahlteAusschuettungen = 0.0;
        auto result = f.pruefe();
        nurFehler(result, "kapitalentwicklung");
        REQUIRE_THAT(finde(result.errors, "kapitalentwicklung"), ContainsSubstring("B28"));
    }
    SECTION("Einlage ohne Veränderung von Kapital oder Rücklage") {
        f.stamm.gezahlteAusschuettungen = 5000.0;
        auto result = f.pruefe();
        keineFehler(result);
        REQUIRE(hatWarnung(result, "kapitalentwicklung"));
    }
    SECTION("Negativer Betrag") {
        f.stamm.gezahlteAusschuettungen = -1.0;
        nurFehler(f.pruefe(), "kapitalentwicklung");
    }
}
