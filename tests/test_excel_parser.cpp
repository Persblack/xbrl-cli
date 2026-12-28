#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "excel_parser.h"
#include "fixtures.h"

#include <xlnt/xlnt.hpp>

#include <filesystem>

using Catch::Matchers::ContainsSubstring;

// ── Test Helpers ─────────────────────────────────────────────────────────────

// Example workbook on disk, removed at the end of the test. Tests edit it like a user would.
struct Mappe {
    xlnt::workbook wb;
    std::string pfad = (std::filesystem::temp_directory_path() / "ebilanz-parser-test.xlsx").string();

    Mappe() : wb(baueArbeitsmappe(musterStammdaten(), musterGesellschafter(), musterBilanz(), musterGuv())) {}
    ~Mappe() {
        std::error_code ec;
        std::filesystem::remove(pfad, ec);
    }

    xlnt::cell zelle(const std::string& blatt, const std::string& ref) { return wb.sheet_by_title(blatt).cell(ref); }

    Stammdaten stammdaten() {
        wb.save(pfad);
        return ExcelParser().readStammdaten(pfad, loadBufaVerzeichnis(EBILANZ_CONFIG_DIR "/bufa-verzeichnis.json"));
    }
    BilanzData bilanz() {
        wb.save(pfad);
        return ExcelParser().readBilanz(pfad);
    }
    GuVData guv() {
        wb.save(pfad);
        return ExcelParser().readGuV(pfad);
    }
};

// ── Whole sheets ─────────────────────────────────────────────────────────────

TEST_CASE("ExcelParser: Stammdaten lesen") {
    Mappe m;
    m.zelle("Stammdaten", "B28").value(4000.0);
    m.zelle("Stammdaten", "B29").value("01.07.2024");
    auto stamm = m.stammdaten();

    REQUIRE(stamm.steuernummer == "133/8150/8159");
    REQUIRE(stamm.steuernummerBund == "5133081508159");
    REQUIRE(stamm.finanzamtsNummer == "5133");
    REQUIRE(stamm.firmenname == "Muster GmbH");
    REQUIRE(stamm.rechtsform == "gmbh");
    REQUIRE(stamm.strasse == "Musterstraße 123");
    REQUIRE(stamm.plz == "12345");
    REQUIRE(stamm.ort == "Musterstadt");
    REQUIRE(stamm.handelsregisterNr == "HRB 12345");
    REQUIRE(stamm.wirtschaftsjahrVon == "2025-01-01");
    REQUIRE(stamm.wirtschaftsjahrBis == "2025-12-31");
    REQUIRE(stamm.bilanzstichtag == "2025-12-31");
    REQUIRE(stamm.uebermittlungsanlass == "erstmalig");
    REQUIRE_FALSE(stamm.erstjahr);
    REQUIRE(stamm.ergebnisverwendung == "thesaurierung");
    REQUIRE(stamm.geschaeftszweck == "Beratung und Softwareentwicklung");
    REQUIRE(stamm.groessenklasse == "kleinst");
    REQUIRE(stamm.gezahlteAusschuettungen == 4000.0);
    REQUIRE(stamm.vorjahrVon == "2024-07-01");
}

TEST_CASE("ExcelParser: Bilanz und GuV vollständig und in den richtigen Spalten") {
    Mappe m;
    // A distinct figure in every row, so that a swapped row or column cannot go unnoticed
    auto fuelle = [&](const std::string& blatt, const std::string& spalte, double basis,
                      const std::vector<Position>& positionen, int bisZeile) {
        for (const auto& p : positionen) {
            if (p.zeile > bisZeile) break;
            auto cell = m.zelle(blatt, spalte + std::to_string(p.zeile));
            cell.clear_formula();
            cell.value(basis + p.zeile);
        }
    };
    fuelle("Bilanz", "C", 1000.0, BILANZ_POSITIONEN, 100);
    fuelle("Bilanz", "D", 2000.0, BILANZ_POSITIONEN, 100);
    fuelle("Bilanz", "E", 3000.0, BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);
    fuelle("Bilanz", "F", 4000.0, BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);
    fuelle("Bilanz", "G", 5000.0, BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);
    fuelle("GuV", "C", 1000.0, GUV_POSITIONEN, 40);
    fuelle("GuV", "D", 2000.0, GUV_POSITIONEN, 40);

    auto bilanz = m.bilanz();
    for (const auto& p : BILANZ_POSITIONEN) {
        CAPTURE(p.id);
        CHECK(bilanz.positionen.at(p.id) == 1000.0 + p.zeile);
        CHECK(bilanz.vorjahrPositionen.at(p.id) == 2000.0 + p.zeile);
        if (p.zeile > LETZTE_ANLAGEZEILE) continue;
        CHECK(bilanz.zugaenge.at(p.id) == 3000.0 + p.zeile);
        CHECK(bilanz.abgaenge.at(p.id) == 4000.0 + p.zeile);
        CHECK(bilanz.abschreibungen.at(p.id) == 5000.0 + p.zeile);
    }
    REQUIRE(bilanz.summeAktiva == 1061.0);
    REQUIRE(bilanz.summePassiva == 1100.0);
    REQUIRE(bilanz.gezeichnetesKapital == 1067.0);
    REQUIRE(bilanz.jahresueberschuss == 1076.0);

    auto guv = m.guv();
    for (const auto& p : GUV_POSITIONEN) {
        CAPTURE(p.id);
        CHECK(guv.positionen.at(p.id) == 1000.0 + p.zeile);
        CHECK(guv.vorjahrPositionen.at(p.id) == 2000.0 + p.zeile);
    }
    REQUIRE(guv.jahresueberschuss == 1040.0);
}

TEST_CASE("ExcelParser: Gesellschafter") {
    Mappe m;
    SECTION("Alle Zeilen, Leerzeilen übersprungen") {
        m.zelle("Gesellschafter", "A5").value("Beispiel KG");
        m.zelle("Gesellschafter", "C5").value("Personengesellschaft");
        m.zelle("Gesellschafter", "D5").value("1.000,00 €");
        auto g = m.stammdaten().gesellschafter;
        REQUIRE(g.size() == 3);
        REQUIRE(g[0].name == "Mustermann");
        REQUIRE(g[0].vorname == "Max");
        REQUIRE(g[0].art == "NPP");
        REQUIRE(g[0].nennbetrag == 15000.0);
        REQUIRE(g[1].art == "KOER");
        REQUIRE(g[2].art == "PG");
        REQUIRE(g[2].nennbetrag == 1000.0);
    }
    SECTION("Alte Vorlage ohne das Blatt") {
        m.wb.remove_sheet(m.wb.sheet_by_title("Gesellschafter"));
        REQUIRE(m.stammdaten().gesellschafter.empty());
    }
}

// ── Amounts ──────────────────────────────────────────────────────────────────

TEST_CASE("ExcelParser: Beträge als Text") {
    Mappe m;
    auto lies = [&](const std::string& text) {
        m.zelle("Bilanz", "C53").value(text);
        return m.bilanz().positionen.at("kassenbestand");
    };
    REQUIRE(lies("1.234,56") == 1234.56);
    REQUIRE(lies("1234,5") == 1234.5);
    REQUIRE(lies("1234.56") == 1234.56);
    REQUIRE(lies("1.234") == 1234.0);  // German thousands separator
    REQUIRE(lies("-1.234,56 €") == -1234.56);
    REQUIRE(lies(" 100 EUR ") == 100.0);

    for (const char* text : {"zwölf", "1,234.56", "1.23.4", "12-"}) {
        CAPTURE(text);
        REQUIRE_THROWS_WITH(lies(text), ContainsSubstring("Bilanz") && ContainsSubstring("C53"));
    }
}

TEST_CASE("ExcelParser: Beträge werden auf Cent gerundet") {
    Mappe m;
    m.zelle("Bilanz", "C53").value(0.1 + 0.2);
    REQUIRE(m.bilanz().positionen.at("kassenbestand") == 0.3);
}

TEST_CASE("ExcelParser: Formel ohne Ergebnis wird abgelehnt") {
    Mappe m;
    m.zelle("Bilanz", "C53").clear_value();
    m.zelle("Bilanz", "C53").formula("=1+1");
    REQUIRE_THROWS_WITH(m.bilanz(), ContainsSubstring("C53") && ContainsSubstring("Formel"));
}

TEST_CASE("ExcelParser: Leere Davon-Zeile bleibt unbeantwortet, leere Betragszeile ist 0") {
    Mappe m;
    m.zelle("Bilanz", "C47").clear_value();
    m.zelle("Bilanz", "C53").clear_value();
    auto bilanz = m.bilanz();
    REQUIRE(bilanz.positionen.count("forderungen_sonstige_gesellschafter") == 0);
    REQUIRE(bilanz.positionen.at("kassenbestand") == 0.0);
}

// ── Single fields ────────────────────────────────────────────────────────────

TEST_CASE("ExcelParser: Rechtsform aus B6") {
    Mappe m;
    auto lies = [&](const std::string& text) {
        m.zelle("Stammdaten", "B6").value(text);
        return m.stammdaten().rechtsform;
    };
    REQUIRE(lies("GmbH") == "gmbh");
    REQUIRE(lies("UG (haftungsbeschränkt)") == "ug");
    REQUIRE(lies("ug") == "ug");
    REQUIRE(lies("Unternehmergesellschaft (haftungsbeschränkt)") == "ug");
    REQUIRE(lies("Zugspitz AG") == "zugspitz ag");
    REQUIRE(lies("") == "");
}

TEST_CASE("ExcelParser: Kennungen als Zahl eingegeben") {
    Mappe m;
    m.zelle("Stammdaten", "B8").value(1067);  // Excel drops the leading zero
    m.zelle("Stammdaten", "B4").value(5133);
    auto stamm = m.stammdaten();
    REQUIRE(stamm.plz == "01067");
    REQUIRE(stamm.finanzamtsNummer == "5133");
}

TEST_CASE("ExcelParser: Datumsfelder") {
    Mappe m;
    SECTION("Echte Datumszelle") {
        m.zelle("Stammdaten", "B13").value(xlnt::date(2025, 4, 1));
        REQUIRE(m.stammdaten().wirtschaftsjahrVon == "2025-04-01");
    }
    SECTION("Unsinn wird mit Zelle gemeldet") {
        for (const char* text : {"31.02.2025", "Januar", "45000"}) {
            m.zelle("Stammdaten", "B13").value(text);
            REQUIRE_THROWS_WITH(m.stammdaten(), ContainsSubstring("B13"));
        }
    }
}

TEST_CASE("ExcelParser: Erstjahr") {
    Mappe m;
    m.zelle("Stammdaten", "B21").value("Ja");
    REQUIRE(m.stammdaten().erstjahr);
    m.zelle("Stammdaten", "B21").value("vielleicht");
    REQUIRE_THROWS_WITH(m.stammdaten(), ContainsSubstring("B21"));
}
