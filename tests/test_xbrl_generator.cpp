#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "excel_parser.h"
#include "fixtures.h"
#include "validator.h"
#include "xbrl_generator.h"

#include <pugixml.hpp>

#include <filesystem>
#include <optional>
#include <set>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

// ── Test Helpers ─────────────────────────────────────────────────────────────

static const TaxonomieConfig& config() {
    static const TaxonomieConfig c = loadTaxonomieConfig(EBILANZ_CONFIG_DIR "/taxonomie-6.8.json");
    return c;
}

// "de-gaap-ci:bs.ass" -> "bs.ass"
static std::string kurz(const std::string& tag) {
    return tag.substr(tag.find(':') + 1);
}

// Parsed instance document
struct Xbrl {
    pugi::xml_document doc;

    Xbrl(const Stammdaten& stamm, const BilanzData& bilanz, const GuVData& guv) {
        const std::string xml = XBRLGenerator(config()).generate(stamm, bilanz, guv);
        REQUIRE(doc.load_string(xml.c_str()));
    }

    pugi::xml_node root() const { return doc.child("xbrl"); }

    // Amount of a de-gaap-ci fact; nullopt if missing or nil. Two facts for one position fail.
    std::optional<double> wert(const std::string& tag, const std::string& context = "") const {
        std::optional<double> result;
        int treffer = 0;
        const std::string name = "de-gaap-ci:" + tag;  // children() keeps the pointer
        for (auto node : root().children(name.c_str())) {
            if (!context.empty() && context != node.attribute("contextRef").value()) continue;
            ++treffer;
            if (!node.attribute("xsi:nil")) result = node.text().as_double();
        }
        CAPTURE(tag, context);
        REQUIRE(treffer <= 1);
        return result;
    }

    std::vector<std::string> gcd(const std::string& tag) const {
        std::vector<std::string> result;
        for (auto treffer : doc.select_nodes(("//*[name()='de-gcd:" + tag + "']").c_str())) {
            result.push_back(treffer.node().attribute("xsi:nil") ? "nil" : treffer.node().text().get());
        }
        return result;
    }
};

static void pruefe(const Xbrl& x, const std::string& tag, double erwartet, const std::string& context = "") {
    CAPTURE(tag, context);
    auto wert = x.wert(tag, context);
    REQUIRE(wert.has_value());
    REQUIRE_THAT(*wert, WithinAbs(erwartet, 0.001));
}

// Every reported sum must equal its reported details, as the calculation linkbase demands
static void pruefeSummen(const Xbrl& x) {
    for (const auto& [summe, details] : config().summen) {
        const std::string context = kurz(summe).rfind("bs.", 0) == 0 ? "current_instant" : "current";
        double soll = 0.0;
        for (const auto& [detail, vorzeichen] : details) {
            soll += vorzeichen * x.wert(kurz(detail), context).value_or(0.0);
        }
        pruefe(x, kurz(summe), soll, context);
    }
}

// ── Taxonomy config ──────────────────────────────────────────────────────────

TEST_CASE("Taxonomie-Config passt zur Positionstabelle") {
    std::set<std::string> ids;
    for (const auto* tabelle : {&BILANZ_POSITIONEN, &GUV_POSITIONEN}) {
        for (const auto& p : *tabelle) REQUIRE(ids.insert(p.id).second);
    }
    std::set<std::string> summen;
    for (const auto* gruppen : {&BILANZ_SUMMEN, &GUV_SUMMEN}) {
        for (const auto& g : *gruppen) summen.insert(g.summe);
    }
    std::set<std::string> kinder;
    for (const auto& [summe, details] : config().summen) {
        for (const auto& [detail, vorzeichen] : details) kinder.insert(detail);
    }
    // Rows the validator rejects, so no tag is needed
    const std::set<std::string> ohneTag = {"immaterielleVG_schutzrechte", "latente_steuern_aktiv",
                                           "latente_steuern_passiv", "unterschiedsbetrag_aktiv",
                                           "guv_ao_ertraege", "guv_ao_aufwendungen"};

    std::set<std::string> tags;
    for (const auto& id : ids) {
        CAPTURE(id);
        if (summen.count(id) || ohneTag.count(id)) continue;
        auto it = config().mapping.find(id);
        REQUIRE(it != config().mapping.end());
        CHECK(tags.insert(it->second).second);          // no two rows on one tag
        CHECK(config().summen.count(it->second) == 0);  // a leaf, not a computed sum
        // Reported within the Bilanzgewinn, so its tag is not part of the sums
        if (id != "jahresueberschuss") CHECK(kinder.count(it->second) == 1);
    }

    for (const auto& gruppe : BILANZ_SUMMEN) {
        if (!gruppe.auffang) continue;
        CAPTURE(gruppe.summe);
        const AuffangPosition* auffang = nullptr;
        for (const auto& [name, a] : config().auffangpositionen) {
            if (a.summeKey == gruppe.summe) auffang = &a;
        }
        REQUIRE(auffang != nullptr);
        std::vector<std::string> details;
        for (const auto& [id, vorzeichen] : gruppe.details) details.push_back(id);
        CHECK(auffang->detailKeys == details);
        CHECK(kinder.count(auffang->auffangTag) == 1);
    }
}

// ── Structure ────────────────────────────────────────────────────────────────

TEST_CASE("XBRLGenerator: Grundstruktur und Contexts") {
    Xbrl x(musterStamm(), musterBilanz(), musterGuv());

    REQUIRE(std::string(x.root().attribute("xmlns").value()) == "http://www.xbrl.org/2003/instance");
    REQUIRE(std::string(x.root().attribute("xmlns:de-gaap-ci").value()) == config().namespaceUri);

    std::set<std::string> contexts;
    for (auto c : x.root().children("context")) {
        REQUIRE(contexts.insert(c.attribute("id").value()).second);
        auto identifier = c.child("entity").child("identifier");
        REQUIRE(std::string(identifier.text().get()) == "5133081508159");
        REQUIRE(std::string(identifier.attribute("scheme").value()) == "http://www.rzf-nrw.de/Steuernummer");
    }
    REQUIRE(contexts.count("current") == 1);
    REQUIRE(contexts.count("current_instant") == 1);
    // ERiC rejects prior-period contexts ("keine Handelsbilanz vor", 170205105)
    REQUIRE(contexts.count("prior") == 0);
    REQUIRE(contexts.count("prior_instant") == 0);

    for (auto fact : x.root().children()) {
        if (auto ref = fact.attribute("contextRef")) REQUIRE(contexts.count(ref.value()) == 1);
    }
}

TEST_CASE("XBRLGenerator: Alle Mussfelder vorhanden") {
    const Xbrl laufend(musterStamm(), musterBilanz(), musterGuv());
    const Xbrl gruendung(gruendungsStamm(), gruendungsBilanz(), GuVData{});
    for (const auto& mussfeld : config().mussfelder) {
        CAPTURE(mussfeld);
        CHECK(laufend.root().child(mussfeld.c_str()));
        CHECK(gruendung.root().child(mussfeld.c_str()));
    }
}

// ── Amounts ──────────────────────────────────────────────────────────────────

TEST_CASE("XBRLGenerator: Summen stimmen mit der Calculation-Linkbase überein") {
    pruefeSummen(Xbrl(musterStamm(), musterBilanz(), musterGuv()));
    pruefeSummen(Xbrl(gruendungsStamm(), gruendungsBilanz(), GuVData{}));
}

TEST_CASE("XBRLGenerator: Bilanzpositionen") {
    Xbrl x(musterStamm(), musterBilanz(), musterGuv());
    const std::string CTX = "current_instant";

    pruefe(x, "bs.ass", 75300.05, CTX);
    pruefe(x, "bs.eqLiab", 75300.05, CTX);
    pruefe(x, "bs.ass.currAss.cashEquiv.cash", 31800.05, CTX);

    // "davon" rows are split off their parent row
    pruefe(x, "bs.ass.fixAss.fin.particip.corporations", 6000.0, CTX);
    pruefe(x, "bs.ass.fixAss.fin.particip.other", 5000.0, CTX);
    pruefe(x, "bs.ass.currAss.receiv.other.other", 2000.0, CTX);
    pruefe(x, "bs.ass.currAss.receiv.other.shareholders", 1000.0, CTX);
    pruefe(x, "bs.eqLiab.liab.other.other", 3000.0, CTX);
    pruefe(x, "bs.eqLiab.liab.other.shareholders", 2000.0, CTX);

    // Bilanzgewinn instead of Gewinnvortrag and Jahresüberschuss
    pruefe(x, "bs.eqLiab.equity.profitLoss", 22300.05, CTX);
    REQUIRE_FALSE(x.wert("bs.eqLiab.equity.netIncome").has_value());
    REQUIRE_FALSE(x.wert("bs.eqLiab.equity.retainedEarnings").has_value());
}

TEST_CASE("XBRLGenerator: GuV-Positionen") {
    Xbrl x(musterStamm(), musterBilanz(), musterGuv());
    const std::string TC = "is.netIncome.regular.operatingTC.";
    const std::string FIN = "is.netIncome.regular.fin.netParticipation.";

    pruefe(x, "is.netIncome", 18300.05, "current");
    pruefe(x, TC + "grossTradingProfit.totalOutput.netSales", 200000.10);
    // One Excel row, split with the depreciation column of the balance sheet
    pruefe(x, TC + "deprAmort.fixAss.goodwill", 100.0);
    pruefe(x, TC + "deprAmort.fixAss.otherIntan", 300.0);
    pruefe(x, TC + "deprAmort.fixAss.tan.other", 2000.0);
    pruefe(x, FIN + "earnings.corporations", 1000.0);
    pruefe(x, FIN + "earnings.partnerships", 1500.0);
    pruefe(x, FIN + "amortFinanc.financialsExcept.misc", 400.0);
    pruefe(x, FIN + "amortFinanc.partnerships", 100.0);
    pruefe(x, "is.netIncome.tax.gewst", 3000.0);
    pruefe(x, "is.netIncome.tax.otherIncomeTaxes", 3000.0);
}

TEST_CASE("XBRLGenerator: Auffangposition nur ohne Einzelposten") {
    auto bilanz = musterBilanz();
    REQUIRE_FALSE(Xbrl(musterStamm(), bilanz, musterGuv()).wert("bs.ass.currAss.receiv.other.misc").has_value());

    bilanz.positionen["forderungen_lul"] = 0.0;
    bilanz.positionen["forderungen_sonstige"] = 0.0;
    bilanz.positionen.erase("forderungen_sonstige_gesellschafter");
    Xbrl x(musterStamm(), bilanz, musterGuv());
    pruefe(x, "bs.ass.currAss.receiv.other.misc", 15000.0);
    pruefe(x, "bs.ass.currAss.receiv", 15000.0);
    pruefeSummen(x);
}

TEST_CASE("XBRLGenerator: Nicht abgebildeter Betrag bricht ab") {
    auto bilanz = musterBilanz();
    bilanz.positionen["latente_steuern_aktiv"] = 100.0;
    rechne(bilanz);
    REQUIRE_THROWS_WITH(XBRLGenerator(config()).generate(musterStamm(), bilanz, musterGuv()),
                        ContainsSubstring("Summe Aktiva"));

    auto guv = musterGuv();
    guv.positionen["guv_ao_aufwendungen"] = 50.0;
    rechne(guv);
    REQUIRE_THROWS_WITH(XBRLGenerator(config()).generate(musterStamm(), musterBilanz(), guv),
                        ContainsSubstring("Jahresüberschuss"));
}

TEST_CASE("XBRLGenerator: Fehlbetrag spiegelt sich im Eigenkapital") {
    auto bilanz = gruendungsBilanz();
    bilanz.positionen["jahresueberschuss"] = -40000.0;
    bilanz.positionen["verbindlichkeiten_banken"] = 15000.0;
    bilanz.positionen["kassenbestand"] = 0.0;
    bilanz.positionen["fehlbetrag_nicht_durch_eigenkapital_gedeckt"] = 15000.0;
    rechne(bilanz);
    GuVData guv;
    guv.positionen["guv_sonstige_aufwendungen"] = 40000.0;
    rechne(guv);

    Xbrl x(gruendungsStamm(), bilanz, guv);
    pruefe(x, "bs.eqLiab.equity", 0.0);
    pruefe(x, "bs.eqLiab.equity.deficitNotCoveredByCapital", 15000.0);
    pruefe(x, "BVV.profitLoss.assetsCurrentYear", -15000.0);
    pruefe(x, "BVV.profitLoss.contribution", 25000.0);
    pruefeSummen(x);
}

TEST_CASE("XBRLGenerator: Betriebsvermögensvergleich") {
    SECTION("Ausschüttung ist Entnahme, keine negative Einlage") {
        Xbrl x(musterStamm(), musterBilanz(), musterGuv());
        pruefe(x, "BVV.profitLoss", 18300.05);
        pruefe(x, "BVV.profitLoss.assetsCurrentYear", 49300.05);
        pruefe(x, "BVV.profitLoss.assetsPreviousYear", 34000.0);
        pruefe(x, "BVV.profitLoss.withdrawalDistrib", 4000.0);
        pruefe(x, "BVV.profitLoss.contribution", 1000.0);
    }
    SECTION("Erstjahr: Vorjahreswerte bleiben unberücksichtigt") {
        auto bilanz = gruendungsBilanz();
        bilanz.vorjahrPositionen = {{"kassenbestand", 999.0}, {"gezeichnetes_kapital", 999.0}};
        rechne(bilanz);
        Xbrl x(gruendungsStamm(), bilanz, GuVData{});
        pruefe(x, "BVV.profitLoss.assetsPreviousYear", 0.0);
        pruefe(x, "BVV.profitLoss.contribution", 25000.0);
    }
}

TEST_CASE("XBRLGenerator: Ergebnisverwendung") {
    Stammdaten stamm = musterStamm();
    BilanzData bilanz = musterBilanz();
    GuVData guv = musterGuv();

    SECTION("Beschlossene Ausschüttung mindert erst den Vortrag, nicht den Bilanzgewinn") {
        stamm.ergebnisverwendung = "teilausschuettung";
        stamm.ausschuettungsbetrag = 8000.0;
        Xbrl x(stamm, bilanz, guv);
        pruefe(x, "incomeUse.gainLoss", 22300.05);
        pruefe(x, "bs.eqLiab.equity.profitLoss", 22300.05);
        pruefe(x, "incomeUse.gainLoss.dividensPlanned", 0.0);
        pruefe(x, "incomeUse.dividends", 8000.0);
        pruefe(x, "incomeUse.retainedEarnings", 14300.05);
        pruefe(x, "incomeUse.accumLoss", 0.0);
    }
    SECTION("Verluste stehen positiv in den Verlustpositionen") {
        stamm.gezahlteAusschuettungen = 0.0;
        bilanz = gruendungsBilanz();
        bilanz.positionen["gewinnvortrag"] = -8000.0;
        bilanz.positionen["jahresueberschuss"] = -1000.0;
        bilanz.positionen["kassenbestand"] = 16000.0;
        rechne(bilanz);
        guv = GuVData();
        guv.positionen["guv_sonstige_aufwendungen"] = 1000.0;
        rechne(guv);
        Xbrl x(stamm, bilanz, guv);
        pruefe(x, "incomeUse.gainLoss", -9000.0);
        pruefe(x, "incomeUse.gainLoss.netIncome", -1000.0);
        pruefe(x, "incomeUse.gainLoss.retainedEarningsPrevYear", 0.0);
        pruefe(x, "incomeUse.gainLoss.accumLossPrevYear", 8000.0);
        pruefe(x, "incomeUse.retainedEarnings", 0.0);
        pruefe(x, "incomeUse.accumLoss", 9000.0);
    }
}

TEST_CASE("XBRLGenerator: Anlagenspiegel") {
    Xbrl x(musterStamm(), musterBilanz(), musterGuv());

    const std::string BGA = "current_d_fixAss_tan_otherEquipm_misc";
    pruefe(x, "grossCost.beginning", 8000.0, BGA);
    pruefe(x, "gross.addition", 2000.0, BGA);
    pruefe(x, "gross.release", 500.0, BGA);
    pruefe(x, "accDepr.DeprPeriod", 2000.0, BGA);
    pruefe(x, "all", 7500.0, BGA);
    pruefe(x, "all_Prev_period", 8000.0, BGA);

    pruefe(x, "gross.addition", 3200.0, "current_d_fixAss");
    pruefe(x, "gross.release", 500.0, "current_d_fixAss");
    pruefe(x, "accDepr.DeprPeriod", 2800.0, "current_d_fixAss");
    pruefe(x, "all", 23000.0, "current_d_fixAss");

    // Each row: closing value = gross cost - depreciation, and equals the balance sheet
    std::set<std::string> zeilen;
    for (auto c : x.root().children("context")) {
        const std::string id = c.attribute("id").value();
        if (id.rfind("current_d_", 0) != 0) continue;
        CAPTURE(id);
        const std::string tag = kurz(c.child("scenario").last_child().text().get());
        zeilen.insert(tag);
        pruefe(x, "all", *x.wert("gross", id) - *x.wert("accDepr", id), id);
        pruefe(x, "all", *x.wert(tag, "current_instant"), id);
    }
    REQUIRE(zeilen == std::set<std::string>{
                          "bs.ass.fixAss", "bs.ass.fixAss.intan", "bs.ass.fixAss.intan.concessionBrands",
                          "bs.ass.fixAss.intan.goodwill", "bs.ass.fixAss.tan", "bs.ass.fixAss.tan.otherEquipm",
                          "bs.ass.fixAss.tan.otherEquipm.misc", "bs.ass.fixAss.fin", "bs.ass.fixAss.fin.particip",
                          "bs.ass.fixAss.fin.particip.corporations", "bs.ass.fixAss.fin.particip.other",
                          "bs.ass.fixAss.fin.securities"});
}

// ── Stammdaten ───────────────────────────────────────────────────────────────

TEST_CASE("XBRLGenerator: Unternehmensangaben kommen aus den Stammdaten") {
    using Werte = std::vector<std::string>;
    auto stamm = musterStamm();
    stamm.handelsregisterNr = "HRB 12345 B";
    Xbrl x(stamm, musterBilanz(), musterGuv());

    REQUIRE(x.gcd("genInfo.company.id.name") == Werte{"Muster GmbH"});
    REQUIRE(x.gcd("genInfo.company.id.business") == Werte{"Beratung und Softwareentwicklung"});
    REQUIRE(x.gcd("genInfo.company.id.Incorporation.prefix") == Werte{"HRB"});
    REQUIRE(x.gcd("genInfo.company.id.Incorporation.number") == Werte{"12345 B"});
    REQUIRE(x.gcd("genInfo.company.id.sizeClass.sizeClass.KstK").size() == 1);
    REQUIRE(x.gcd("genInfo.company.id.sizeClass.sizeClass.KK").empty());

    REQUIRE(x.gcd("genInfo.company.id.shareholder.name") == Werte{"Mustermann", "Muster Holding GmbH"});
    REQUIRE(x.gcd("genInfo.company.id.shareholder.FirstName") == Werte{"Max"});
    REQUIRE(x.gcd("genInfo.company.id.shareholder.ShareDivideKey.numerator") == Werte{"15000", "10000"});
    REQUIRE(x.gcd("genInfo.company.id.shareholder.ShareDivideKey.denominator") == Werte{"25000", "25000"});
    REQUIRE(x.gcd("genInfo.company.id.shareholder.legalStatus.legalStatus.NPP").size() == 1);
    REQUIRE(x.gcd("genInfo.company.id.shareholder.legalStatus.legalStatus.KOER").size() == 1);
}

TEST_CASE("XBRLGenerator: Hausnummer") {
    auto teile = [](const std::string& strasse) {
        auto stamm = musterStamm();
        stamm.strasse = strasse;
        Xbrl x(stamm, musterBilanz(), musterGuv());
        auto nummer = x.gcd("genInfo.company.id.location.houseNo");
        return x.gcd("genInfo.company.id.location.street").at(0) + "|" + (nummer.empty() ? "" : nummer[0]);
    };
    REQUIRE(teile("Musterstraße 123") == "Musterstraße|123");
    REQUIRE(teile("Musterstraße 10 a") == "Musterstraße|10 a");
    REQUIRE(teile("Musterstraße 10-12") == "Musterstraße|10-12");
    REQUIRE(teile("Straße des 17. Juni 135") == "Straße des 17. Juni|135");
    REQUIRE(teile("Am Markt") == "Am Markt|");
}

TEST_CASE("XBRLGenerator: Vorjahreszeitraum") {
    using Werte = std::vector<std::string>;
    const std::string BEGINN = "genInfo.report.period.fiscalPreviousYearBegin";
    const std::string ENDE = "genInfo.report.period.fiscalPreviousYearEnd";
    auto stamm = musterStamm();

    SECTION("Volles Vorjahr, Schaltjahr") {
        stamm.wirtschaftsjahrVon = "2024-03-01";
        stamm.wirtschaftsjahrBis = "2025-02-28";
        Xbrl x(stamm, musterBilanz(), musterGuv());
        REQUIRE(x.gcd(BEGINN) == Werte{"2023-03-01"});
        REQUIRE(x.gcd(ENDE) == Werte{"2024-02-29"});
    }
    SECTION("Rumpfwirtschaftsjahr davor") {
        stamm.vorjahrVon = "2024-07-01";
        Xbrl x(stamm, musterBilanz(), musterGuv());
        REQUIRE(x.gcd(BEGINN) == Werte{"2024-07-01"});
        REQUIRE(x.gcd(ENDE) == Werte{"2024-12-31"});
    }
    SECTION("Erstjahr hat kein Vorjahr") {
        Xbrl x(gruendungsStamm(), gruendungsBilanz(), GuVData{});
        REQUIRE(x.gcd(BEGINN) == Werte{"nil"});
        REQUIRE(x.gcd(ENDE) == Werte{"nil"});
    }
}

TEST_CASE("XBRLGenerator: Rechtsform legalStatus") {
    auto stamm = musterStamm();
    auto anzahl = [&](const char* suffix) {
        return Xbrl(stamm, musterBilanz(), musterGuv())
            .gcd(std::string("genInfo.company.id.legalStatus.legalStatus.") + suffix).size();
    };
    REQUIRE(anzahl("GMBH") == 1);
    REQUIRE(anzahl("UG") == 0);
    stamm.rechtsform = "ug";
    REQUIRE(anzahl("GMBH") == 0);
    REQUIRE(anzahl("UG") == 1);
}

// ── Excel → XBRL ─────────────────────────────────────────────────────────────

TEST_CASE("Von der Excel-Datei bis zum XBRL") {
    // Umlaut in the path: used to crash on Windows
    const auto pfad = std::filesystem::temp_directory_path() / std::filesystem::u8path("ebilanz-prüfung.xlsx");
    auto zellen = musterStammdaten();
    zellen["B28"] = "4.000,00";
    baueArbeitsmappe(zellen, musterGesellschafter(), musterBilanz(), musterGuv()).save(pfad.u8string());

    ExcelParser parser;
    const auto stamm = parser.readStammdaten(pfad.u8string(),
                                             loadBufaVerzeichnis(EBILANZ_CONFIG_DIR "/bufa-verzeichnis.json"));
    const auto bilanz = parser.readBilanz(pfad.u8string());
    const auto guv = parser.readGuV(pfad.u8string());
    std::filesystem::remove(pfad);

    auto ergebnis = Validator().validate(stamm, bilanz, guv);
    for (const auto& e : ergebnis.errors) UNSCOPED_INFO(e.rule << ": " << e.message);
    REQUIRE(ergebnis.isValid);
    REQUIRE(ergebnis.warnings.empty());

    // The file yields exactly the document of the in-memory data
    REQUIRE(XBRLGenerator(config()).generate(stamm, bilanz, guv) ==
            XBRLGenerator(config()).generate(musterStamm(), musterBilanz(), musterGuv()));
}
