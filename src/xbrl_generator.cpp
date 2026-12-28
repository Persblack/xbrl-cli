#include "xbrl_generator.h"
#include "positionen.h"
#include "utils.h"

#include <pugixml.hpp>
#include <spdlog/spdlog.h>

#include <chrono>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {

constexpr double EPSILON = 0.01;

const std::string NS = "de-gaap-ci:";

using Betraege = std::map<std::string, double>;

std::string formatDecimal(double value) {
    // ERiC rejects "-0.00" (zahlNullEnthaeltVorzeichen): normalise negative zero.
    if (std::abs(value) < 0.005) value = 0.0;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << value;
    return oss.str();
}

void createContext(pugi::xml_node& root, const std::string& id,
                   const std::string& startDate, const std::string& endDate,
                   const std::string& steuernummerBund) {
    // Use unprefixed elements (default xbrli namespace)
    auto context = root.append_child("context");
    context.append_attribute("id") = id.c_str();

    auto entity = context.append_child("entity");
    auto identifier = entity.append_child("identifier");
    identifier.append_attribute("scheme") = "http://www.rzf-nrw.de/Steuernummer";
    identifier.text().set(steuernummerBund.c_str());

    auto period = context.append_child("period");
    period.append_child("startDate").text().set(startDate.c_str());
    period.append_child("endDate").text().set(endDate.c_str());
}

void createInstantContext(pugi::xml_node& root, const std::string& id,
                          const std::string& date,
                          const std::string& steuernummerBund) {
    // Use unprefixed elements (default xbrli namespace)
    auto context = root.append_child("context");
    context.append_attribute("id") = id.c_str();

    auto entity = context.append_child("entity");
    auto identifier = entity.append_child("identifier");
    identifier.append_attribute("scheme") = "http://www.rzf-nrw.de/Steuernummer";
    identifier.text().set(steuernummerBund.c_str());

    auto period = context.append_child("period");
    period.append_child("instant").text().set(date.c_str());
}

void addMonetaryFact(pugi::xml_node& root, const std::string& tag,
                     double value, const std::string& contextRef,
                     const std::string& unitRef) {
    auto fact = root.append_child(tag.c_str());
    fact.append_attribute("contextRef") = contextRef.c_str();
    fact.append_attribute("unitRef") = unitRef.c_str();
    fact.append_attribute("decimals") = "2";
    fact.text().set(formatDecimal(value).c_str());
}

void addStringFact(pugi::xml_node& root, const std::string& tag,
                   const std::string& value, const std::string& contextRef) {
    if (value.empty()) return;
    auto fact = root.append_child(tag.c_str());
    fact.append_attribute("contextRef") = contextRef.c_str();
    fact.text().set(value.c_str());
}

void addNilFact(pugi::xml_node& root, const std::string& tag, const std::string& contextRef) {
    auto fact = root.append_child(tag.c_str());
    fact.append_attribute("contextRef") = contextRef.c_str();
    fact.append_attribute("xsi:nil") = "true";
}

// Position amounts -> XBRL facts of the leaf positions. Subtotals are left out: they are
// computed by rechneSumme(), so they always match the calculation linkbase.
Betraege einzelposten(const TaxonomieConfig& config, const Betraege& eingetragen) {
    Betraege positionen = eingetragen;
    for (const auto& davon : DAVON_POSITIONEN) {
        auto von = positionen.find(davon.von);
        if (von != positionen.end()) von->second -= betrag(positionen, davon.id);
    }
    Betraege facts;
    for (const auto& [id, value] : positionen) {
        auto it = config.mapping.find(id);
        if (it != config.mapping.end() && config.summen.count(it->second) == 0) facts[it->second] = value;
    }
    // Catch-all: a group sum without any detail goes to the "not allocable" position. Checked
    // on the figures as entered, because a row that is entirely "davon" is zero by now.
    for (const auto& [name, auffang] : config.auffangpositionen) {
        const double summe = betrag(eingetragen, auffang.summeKey);
        const bool leer = std::all_of(auffang.detailKeys.begin(), auffang.detailKeys.end(),
            [&](const std::string& id) { return std::abs(betrag(eingetragen, id)) < EPSILON / 2; });
        if (leer && std::abs(summe) >= EPSILON / 2) {
            facts[auffang.auffangTag] = summe;
            spdlog::debug("Auffangposition {}: {}", name, auffang.auffangTag);
        }
    }
    return facts;
}

// Fill in a sum tag and every sum below it, bottom-up
double rechneSumme(const TaxonomieConfig& config, const std::string& tag, Betraege& facts) {
    auto gruppe = config.summen.find(tag);
    if (gruppe == config.summen.end()) return betrag(facts, tag);
    double summe = 0.0;
    for (const auto& [kind, vorzeichen] : gruppe->second) {
        summe += vorzeichen * rechneSumme(config, kind, facts);
    }
    return facts[tag] = summe;
}

// Last line of defence: a figure without XBRL mapping must stop the filing, not vanish from it
void pruefeSumme(const std::string& was, double gerechnet, double eingetragen) {
    if (std::abs(gerechnet - eingetragen) >= EPSILON / 2) {
        throw std::runtime_error(was + ": Die XBRL-Positionen ergeben " + formatCurrency(gerechnet) +
                                 " EUR, die Excel-Datei weist " + formatCurrency(eingetragen) + " EUR aus.");
    }
}

} // anonymous namespace

XBRLGenerator::XBRLGenerator(const TaxonomieConfig& config)
    : config_(config) {}

std::string XBRLGenerator::generate(const Stammdaten& stamm,
                                     const BilanzData& bilanz,
                                     const GuVData& guv) const {
    spdlog::debug("Generiere XBRL (Taxonomie v{})", config_.version);

    pugi::xml_document doc;

    // XML declaration
    auto decl = doc.prepend_child(pugi::node_declaration);
    decl.append_attribute("version") = "1.0";
    decl.append_attribute("encoding") = "UTF-8";

    // Root element with namespaces
    // NOTE: ERiC expects xbrli as the DEFAULT namespace (xmlns), not prefixed
    auto root = doc.append_child("xbrl");
    root.append_attribute("xmlns") = "http://www.xbrl.org/2003/instance";
    root.append_attribute("xmlns:link") = config_.linkNamespace.c_str();
    root.append_attribute("xmlns:xlink") = config_.xlinkNamespace.c_str();
    root.append_attribute("xmlns:de-gaap-ci") = config_.namespaceUri.c_str();
    if (!config_.gcdNamespace.empty()) {
        root.append_attribute("xmlns:de-gcd") = config_.gcdNamespace.c_str();
    }
    root.append_attribute("xmlns:iso4217") = "http://www.xbrl.org/2003/iso4217";
    root.append_attribute("xmlns:xbrldi") = "http://xbrl.org/2006/xbrldi";
    root.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";

    // Schema references — GCD + GAAP entry points (both required per Technischer Leitfaden B.3)
    if (!config_.gcdSchemaRef.empty()) {
        auto gcdRef = root.append_child("link:schemaRef");
        gcdRef.append_attribute("xlink:type") = "simple";
        gcdRef.append_attribute("xlink:href") = config_.gcdSchemaRef.c_str();
    }
    auto schemaRef = root.append_child("link:schemaRef");
    schemaRef.append_attribute("xlink:type") = "simple";
    schemaRef.append_attribute("xlink:href") = config_.schemaRef.c_str();

    // ── Contexts ──

    // Current period (duration) — for GuV and Stammdaten
    createContext(root, "current", stamm.wirtschaftsjahrVon,
                  stamm.wirtschaftsjahrBis, stamm.steuernummerBund);

    // Current instant — for Bilanz positions
    createInstantContext(root, "current_instant", stamm.bilanzstichtag,
                         stamm.steuernummerBund);

    // No prior-period contexts: ERiC rejects them ("keine Handelsbilanz vor", 170205105)

    // Dimensional contexts for full Anlagenspiegel (BAL)
    // Hypercube cube_.nt.ass.gross requires both dimensions:
    //   dim_taxTrans (with domain dim_taxBal) and dim_changes.nt.ass.gross
    // Note: condensed form (cube_.nt.ass.gross_short) is FORBIDDEN by ERiC rule 170405047
    auto createDimContext = [&](const std::string& ctxId, const std::string& dimMember) {
        auto ctx = root.append_child("context");
        ctx.append_attribute("id") = ctxId.c_str();
        auto entity = ctx.append_child("entity");
        auto id = entity.append_child("identifier");
        id.append_attribute("scheme") = "http://www.rzf-nrw.de/Steuernummer";
        id.text().set(stamm.steuernummerBund.c_str());
        auto period = ctx.append_child("period");
        period.append_child("startDate").text().set(stamm.wirtschaftsjahrVon.c_str());
        period.append_child("endDate").text().set(stamm.wirtschaftsjahrBis.c_str());
        auto scenario = ctx.append_child("scenario");
        auto taxMember = scenario.append_child("xbrldi:explicitMember");
        taxMember.append_attribute("dimension") = "de-gaap-ci:dim_taxTrans";
        taxMember.text().set("de-gaap-ci:dim_comBal");
        auto assMember = scenario.append_child("xbrldi:explicitMember");
        assMember.append_attribute("dimension") = "de-gaap-ci:dim_changes.nt.ass.gross";
        assMember.text().set(dimMember.c_str());
    };

    // ── Units ──
    auto unit = root.append_child("unit");
    unit.append_attribute("id") = "EUR";
    unit.append_child("measure").text().set("iso4217:EUR");

    // Pure unit for dimensionless numeric items (e.g., currentnumber)
    // Uses default namespace (xmlns = xbrli), so no prefix needed
    auto pureUnit = root.append_child("unit");
    pureUnit.append_attribute("id") = "pure";
    pureUnit.append_child("measure").text().set("pure");

    // ── GCD Stammdaten (genInfo elements in de-gcd namespace) ──

    // ── Document identification (genInfo.doc) ──
    {
        // Generation date — current date in ISO format
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        std::tm tm = *std::localtime(&time);
        std::ostringstream dateOss;
        dateOss << std::put_time(&tm, "%Y-%m-%d");
        addStringFact(root, "de-gcd:genInfo.doc.id.generationDate", dateOss.str(), "current");
    }

    // Document author — tuple with name (required)
    {
        auto author = root.append_child("de-gcd:genInfo.doc.author");
        auto name = author.append_child("de-gcd:genInfo.doc.author.name");
        name.append_attribute("contextRef") = "current";
        name.text().set(stamm.firmenname.c_str());
    }

    // ── Company identification ──
    addStringFact(root, "de-gcd:genInfo.company.id.name", stamm.firmenname, "current");

    // Location — split street into street name + house number
    {
        std::string streetName = stamm.strasse;
        std::string houseNo;
        // House number at the end of the street: "10", "10 a", "10-12", "5/7"
        std::regex houseNoPattern(R"(^(.+?)\s+(\d+\s*[a-zA-Z]?(?:\s*[-/]\s*\d+\s*[a-zA-Z]?)?)$)");
        std::smatch match;
        if (std::regex_match(stamm.strasse, match, houseNoPattern)) {
            streetName = match[1].str();
            houseNo = match[2].str();
        }
        addStringFact(root, "de-gcd:genInfo.company.id.location.street", streetName, "current");
        addStringFact(root, "de-gcd:genInfo.company.id.location.houseNo", houseNo, "current");
    }
    addStringFact(root, "de-gcd:genInfo.company.id.location.zipCode", stamm.plz, "current");
    addStringFact(root, "de-gcd:genInfo.company.id.location.city", stamm.ort, "current");
    addStringFact(root, "de-gcd:genInfo.company.id.location.country", "Deutschland", "current");
    addStringFact(root, "de-gcd:genInfo.company.id.location.country.isoCode", "DE", "current");

    // Legal status — tuple element with substitution group child.
    // GmbH and UG (haftungsbeschränkt) are both legal-form type "KST"
    // (Technischer Leitfaden zur HGB-Taxonomie, Kap. B.4.1 "Rechtsformen"),
    // so only this enumeration child differs: every other KSt-specific
    // emission in this file (KKE nil, statementType.tax nil, the
    // rechtsformfremd nil-handling, incomeClassification)
    // is identical for a UG.
    {
        auto legalStatus = root.append_child("de-gcd:genInfo.company.id.legalStatus");
        const char* legalStatusChild = (stamm.rechtsform == "ug")
            ? "de-gcd:genInfo.company.id.legalStatus.legalStatus.UG"
            : "de-gcd:genInfo.company.id.legalStatus.legalStatus.GMBH";
        auto child = legalStatus.append_child(legalStatusChild);
        child.append_attribute("contextRef") = "current";
    }

    // Company registration (Handelsregister)
    addStringFact(root, "de-gcd:genInfo.company.id.Incorporation.court", stamm.registergericht, "current");
    {
        auto hrType = root.append_child("de-gcd:genInfo.company.id.Incorporation.Type");
        auto child = hrType.append_child("de-gcd:genInfo.company.id.Incorporation.Type.Type.HR");
        child.append_attribute("contextRef") = "current";
    }
    {
        std::string prefix, number;
        splitHandelsregisterNr(stamm.handelsregisterNr, prefix, number);
        addStringFact(root, "de-gcd:genInfo.company.id.Incorporation.prefix", prefix, "current");
        addStringFact(root, "de-gcd:genInfo.company.id.Incorporation.number", number, "current");
    }

    // Company ID numbers — tuple with children in XSD sequence order:
    // HRN?, UID?, ST13?, STID?, STWID?, BF4?, BKN?, BUN?, ...
    {
        auto idNo = root.append_child("de-gcd:genInfo.company.id.idNo");
        // ST13 (13-digit Steuernummer)
        auto st13 = idNo.append_child("de-gcd:genInfo.company.id.idNo.type.companyId.ST13");
        st13.append_attribute("contextRef") = "current";
        st13.text().set(stamm.steuernummerBund.c_str());
        // STID (Steuer-ID) — nil for Kapitalgesellschaften (only for natural persons)
        auto stid = idNo.append_child("de-gcd:genInfo.company.id.idNo.type.companyId.STID");
        stid.append_attribute("contextRef") = "current";
        stid.append_attribute("xsi:nil") = "true";
        // STWID (Wirtschafts-ID) — nil (not yet assigned to most companies)
        auto stwid = idNo.append_child("de-gcd:genInfo.company.id.idNo.type.companyId.STWID");
        stwid.append_attribute("contextRef") = "current";
        stwid.append_attribute("xsi:nil") = "true";
        // BF4 (4-digit Finanzamt number)
        auto bf4 = idNo.append_child("de-gcd:genInfo.company.id.idNo.type.companyId.BF4");
        bf4.append_attribute("contextRef") = "current";
        bf4.text().set(stamm.finanzamtsNummer.c_str());
    }

    // Business description (Geschäftszweck)
    addStringFact(root, "de-gcd:genInfo.company.id.business", stamm.geschaeftszweck, "current");

    // Not a domestic branch of foreign company — nil child item
    {
        auto dbfc = root.append_child("de-gcd:genInfo.company.id.domesticBranchOfForeignCompany");
        auto child = dbfc.append_child("de-gcd:genInfo.company.id.domesticBranchOfForeignCompany.HGB");
        child.append_attribute("contextRef") = "current";
        child.append_attribute("xsi:nil") = "true";
    }

    // Entity with taxable purpose — normal business (Mussfeld for KSt)
    // .normal declared as nil to satisfy Mussfeld without triggering transmissionOption rule
    {
        auto ewtp = root.append_child("de-gcd:genInfo.company.id.entityWithTaxablePurposeBusiness");
        auto child = ewtp.append_child("de-gcd:genInfo.company.id.entityWithTaxablePurposeBusiness.normal");
        child.append_attribute("contextRef") = "current";
        child.append_attribute("xsi:nil") = "true";
    }

    // optionKStGs1a — rechtsformfremd for KSt, but Mussfeld → nil
    {
        auto opt = root.append_child("de-gcd:genInfo.company.id.optionKStGs1a");
        opt.append_attribute("contextRef") = "current";
        opt.append_attribute("xsi:nil") = "true";
    }

    // Shareholders (Gesellschafter) — one tuple each, children in XSD sequence order
    int gesellschafterNr = 0;
    for (const auto& g : stamm.gesellschafter) {
        const std::string T = "de-gcd:genInfo.company.id.shareholder";
        auto sh = root.append_child(T.c_str());
        addStringFact(sh, T + ".name", g.name, "current");
        addStringFact(sh, T + ".FirstName", g.vorname, "current");
        addStringFact(sh, T + ".id", std::to_string(++gesellschafterNr), "current");
        // Partner group and currentnumber: only for partnerships, but Mussfeld → nil
        auto group = sh.append_child((T + ".group").c_str());
        addNilFact(group, T + ".group.limPartner", "current");
        addNilFact(sh, T + ".currentnumber", "current");
        sh.last_child().append_attribute("unitRef") = "pure";
        // Tax numbers of the shareholder: not collected → nil
        addNilFact(sh, T + ".taxnumber", "current");
        addNilFact(sh, T + ".taxid", "current");
        addNilFact(sh, T + ".WID", "current");
        auto ls = sh.append_child((T + ".legalStatus").c_str());
        ls.append_child((T + ".legalStatus.legalStatus." + g.art).c_str()).append_attribute("contextRef") = "current";
        // Share = nominal amount / subscribed capital, both whole EUR (§ 5 Abs. 2 GmbHG)
        auto sdk = sh.append_child((T + ".ShareDivideKey").c_str());
        addStringFact(sdk, T + ".ShareDivideKey.numerator", std::to_string(std::llround(g.nennbetrag)), "current");
        addStringFact(sdk, T + ".ShareDivideKey.denominator",
                      std::to_string(std::llround(bilanz.gezeichnetesKapital)), "current");
        // Only for partnerships, but Mussfeld → nil
        addNilFact(sh, T + ".SpecialBalanceRequired", "current");
        addNilFact(sh, T + ".extensionRequired", "current");
    }

    // Size class (§§ 267, 267a HGB): KstK = Kleinstkapitalgesellschaft, KK = kleine Kapitalgesellschaft
    {
        auto sc = root.append_child("de-gcd:genInfo.company.id.sizeClass");
        const char* sizeClass = (stamm.groessenklasse == "kleinst")
            ? "de-gcd:genInfo.company.id.sizeClass.sizeClass.KstK"
            : "de-gcd:genInfo.company.id.sizeClass.sizeClass.KK";
        sc.append_child(sizeClass).append_attribute("contextRef") = "current";
    }

    // Report period dates
    addStringFact(root, "de-gcd:genInfo.report.period.fiscalYearBegin", stamm.wirtschaftsjahrVon, "current");
    addStringFact(root, "de-gcd:genInfo.report.period.fiscalYearEnd", stamm.wirtschaftsjahrBis, "current");
    addStringFact(root, "de-gcd:genInfo.report.period.balSheetClosingDate", stamm.bilanzstichtag, "current");
    // Report period (usually same as fiscal year for annual reports)
    addStringFact(root, "de-gcd:genInfo.report.period.reportPeriodBegin", stamm.wirtschaftsjahrVon, "current");
    addStringFact(root, "de-gcd:genInfo.report.period.reportPeriodEnd", stamm.wirtschaftsjahrBis, "current");
    // Prior year dates — Mussfeld; a company in its first year has none → nil
    if (stamm.erstjahr) {
        addNilFact(root, "de-gcd:genInfo.report.period.fiscalPreviousYearBegin", "current");
        addNilFact(root, "de-gcd:genInfo.report.period.fiscalPreviousYearEnd", "current");
        addNilFact(root, "de-gcd:genInfo.report.period.balSheetClosingDatePreviousYear", "current");
    } else {
        const std::string vorjahrVon = stamm.vorjahrVon.empty() ? plusYears(stamm.wirtschaftsjahrVon, -1)
                                                                : stamm.vorjahrVon;
        const std::string vorjahrBis = previousDay(stamm.wirtschaftsjahrVon);
        addStringFact(root, "de-gcd:genInfo.report.period.fiscalPreviousYearBegin", vorjahrVon, "current");
        addStringFact(root, "de-gcd:genInfo.report.period.fiscalPreviousYearEnd", vorjahrBis, "current");
        addStringFact(root, "de-gcd:genInfo.report.period.balSheetClosingDatePreviousYear", vorjahrBis, "current");
    }

    // The submitted figures are the HGB financial statements. Tax-only partnership
    // classifications are supplied through the structured reconciliation below.
    {
        auto accStd = root.append_child("de-gcd:genInfo.report.id.accountingStandard");
        auto child = accStd.append_child("de-gcd:genInfo.report.id.accountingStandard.accountingStandard.HGBM");
        child.append_attribute("contextRef") = "current";
    }

    // Statement type — "E" = Einzelabschluss (individual financial statement)
    {
        auto stmtType = root.append_child("de-gcd:genInfo.report.id.statementType");
        auto child = stmtType.append_child("de-gcd:genInfo.report.id.statementType.statementType.E");
        child.append_attribute("contextRef") = "current";
    }

    // Statement type tax — rechtsformfremd for KSt, but Mussfeld → tuple with nil child
    {
        auto stmtTax = root.append_child("de-gcd:genInfo.report.id.statementType.tax");
        auto child = stmtTax.append_child("de-gcd:genInfo.report.id.statementType.tax.statementTypeTax.GHB");
        child.append_attribute("contextRef") = "current";
        child.append_attribute("xsi:nil") = "true";
    }

    // Report status — "E" = endgültig (final)
    {
        auto reportStatus = root.append_child("de-gcd:genInfo.report.id.reportStatus");
        auto child = reportStatus.append_child("de-gcd:genInfo.report.id.reportStatus.reportStatus.E");
        child.append_attribute("contextRef") = "current";
    }

    // Revision status — "E" = erstmalig
    {
        auto revStatus = root.append_child("de-gcd:genInfo.report.id.revisionStatus");
        std::string revChild = (stamm.uebermittlungsanlass == "korrigiert")
            ? "de-gcd:genInfo.report.id.revisionStatus.revisionStatus.K"
            : "de-gcd:genInfo.report.id.revisionStatus.revisionStatus.E";
        auto child = revStatus.append_child(revChild.c_str());
        child.append_attribute("contextRef") = "current";
    }

    // Report elements — declare which parts are included
    // Each reportElement is a separate tuple instance
    auto addReportElement = [&](const char* suffix) {
        auto re = root.append_child("de-gcd:genInfo.report.id.reportElement");
        std::string childName = std::string("de-gcd:genInfo.report.id.reportElement.reportElements.") + suffix;
        auto child = re.append_child(childName.c_str());
        child.append_attribute("contextRef") = "current";
    };
    addReportElement("B");     // Bilanz
    addReportElement("GuV");   // Gewinn- und Verlustrechnung
    addReportElement("EV");    // Ergebnisverwendung (income appropriation)

    // Report elements not included — must be declared as nil (Mussfeld requirement)
    auto addNilReportElement = [&](const char* suffix) {
        auto re = root.append_child("de-gcd:genInfo.report.id.reportElement");
        std::string childName = std::string("de-gcd:genInfo.report.id.reportElement.reportElements.") + suffix;
        auto child = re.append_child(childName.c_str());
        child.append_attribute("contextRef") = "current";
        child.append_attribute("xsi:nil") = "true";
    };
    addNilReportElement("EB");    // Eröffnungsbilanz — not applicable (regular filing)
    addReportElement("STU");      // Strukturierte Überleitungsrechnung
    addReportElement("BVV");      // Beteiligungsübersicht — required when GuV is declared
    addReportElement("BAL");      // Anlagenspiegel — mandatory for fiscal years from 2025
    addNilReportElement("KKE");   // Kapitalkontenentwicklung — not applicable (KSt)
    addNilReportElement("SGE");   // Sonderbilanzen — not applicable
    addNilReportElement("SGEP");  // Ergänzungsbilanzen — not applicable

    // Allocation: incomeUse appears as extension of GuV (EG layout)
    {
        auto alloc = root.append_child("de-gcd:genInfo.report.id.reportElement.allocation.incomeUse");
        auto layout = alloc.append_child("de-gcd:genInfo.report.id.reportElement.allocation.reportElementsLayout.EG");
        layout.append_attribute("contextRef") = "current";
    }

    // Income statement ends with Bilanzgewinn (required when bs.eqLiab.equity.profitLoss is reported)
    addStringFact(root, "de-gcd:genInfo.report.id.incomeStatementendswithBalProfit", "true", "current");

    // Income classification — trade (gewerblich)
    {
        auto ic = root.append_child("de-gcd:genInfo.company.id.incomeClassification");
        auto child = ic.append_child("de-gcd:genInfo.company.id.incomeClassification.trade");
        child.append_attribute("contextRef") = "current";
    }

    // GuV format — GKV (Gesamtkostenverfahren) — tuple element with substitution group child
    {
        auto isFormat = root.append_child("de-gcd:genInfo.report.id.incomeStatementFormat");
        auto child = isFormat.append_child("de-gcd:genInfo.report.id.incomeStatementFormat.incomeStatementFormat.GKV");
        child.append_attribute("contextRef") = "current";
    }

    // Report type — JA (Jahresabschluss)
    {
        auto rt = root.append_child("de-gcd:genInfo.report.id.reportType");
        auto child = rt.append_child("de-gcd:genInfo.report.id.reportType.reportType.JA");
        child.append_attribute("contextRef") = "current";
    }

    // Consolidation range — EA (Einzelabschluss)
    {
        auto cr = root.append_child("de-gcd:genInfo.report.id.consolidationRange");
        auto child = cr.append_child("de-gcd:genInfo.report.id.consolidationRange.consolidationRange.EA");
        child.append_attribute("contextRef") = "current";
    }

    // Special accounting standard — K = keine besondere Rechnungslegungsvorschrift
    // Not nil — ERiC requires a "werthaltige Angabe" (empty string is the value for enum choice items)
    {
        auto sas = root.append_child("de-gcd:genInfo.report.id.specialAccountingStandard");
        auto child = sas.append_child("de-gcd:genInfo.report.id.specialAccountingStandard.K");
        child.append_attribute("contextRef") = "current";
    }

    // Audit — no audit required for small Kapitalgesellschaften
    {
        auto noAudit = root.append_child("de-gcd:genInfo.report.audit.noAudit");
        auto child = noAudit.append_child("de-gcd:genInfo.report.audit.noAudit.noAuditRequi");
        child.append_attribute("contextRef") = "current";
    }

    // accordingTo — Mussfeld but only werthaltig for Sonder-/Ergänzungsbilanzen → nil children
    {
        auto at = root.append_child("de-gcd:genInfo.report.id.accordingTo");
        auto name = at.append_child("de-gcd:genInfo.report.id.accordingTo.name");
        name.append_attribute("contextRef") = "current";
        name.append_attribute("xsi:nil") = "true";
        // idNo is a sub-tuple — need nil child inside it
        auto idNo = at.append_child("de-gcd:genInfo.report.id.accordingTo.idNo");
        auto st13 = idNo.append_child("de-gcd:genInfo.company.id.idNo.type.companyId.ST13");
        st13.append_attribute("contextRef") = "current";
        st13.append_attribute("xsi:nil") = "true";
        auto yearEnd = at.append_child("de-gcd:genInfo.report.id.accordingTo.yearEnd");
        yearEnd.append_attribute("contextRef") = "current";
        yearEnd.append_attribute("xsi:nil") = "true";
    }

    // ── Amounts ──
    std::set<std::string> writtenTags;
    auto emit = [&](const std::string& tag, double value, const char* contextRef) {
        addMonetaryFact(root, NS + tag, value, contextRef, "EUR");
        writtenTags.insert(NS + tag);
    };

    // Balance sheet of one year. The report ends with the Bilanzgewinn, so equity carries
    // profitLoss = Gewinnvortrag + Jahresüberschuss instead of the two separate positions.
    // § 268 Abs. 3 HGB: an asset-side deficit is mirrored in equity, which then is zero.
    auto bilanzFactsFor = [&](const Betraege& positionen) {
        Betraege facts = einzelposten(config_, positionen);
        facts[NS + "bs.eqLiab.equity.profitLoss"] =
            betrag(positionen, "gewinnvortrag") + betrag(positionen, "jahresueberschuss");
        facts.erase(NS + "bs.eqLiab.equity.netIncome");
        facts[NS + "bs.eqLiab.equity.deficitNotCoveredByCapital"] =
            betrag(positionen, "fehlbetrag_nicht_durch_eigenkapital_gedeckt");
        rechneSumme(config_, NS + "bs.ass", facts);
        rechneSumme(config_, NS + "bs.eqLiab", facts);
        return facts;
    };
    const Betraege bilanzFacts = bilanzFactsFor(bilanz.positionen);
    pruefeSumme("Summe Aktiva", betrag(bilanzFacts, NS + "bs.ass"), bilanz.summeAktiva);
    pruefeSumme("Summe Passiva", betrag(bilanzFacts, NS + "bs.eqLiab"), bilanz.summePassiva);
    for (const auto& [tag, value] : bilanzFacts) {
        emit(tag.substr(NS.size()), value, "current_instant");
    }
    // Only needed for BVV and Anlagenspiegel; the prior year itself is not transmitted
    const Betraege priorPositionen = stamm.erstjahr ? Betraege{} : bilanz.vorjahrPositionen;
    const Betraege priorBilanzFacts = bilanzFactsFor(priorPositionen);

    // Movements of the fixed assets (columns E to G)
    auto bewegungFor = [&](const Betraege& positionen) {
        Betraege facts = einzelposten(config_, positionen);
        rechneSumme(config_, NS + "bs.ass.fixAss", facts);
        return facts;
    };
    const Betraege zugaenge = bewegungFor(bilanz.zugaenge);
    const Betraege abgaenge = bewegungFor(bilanz.abgaenge);
    const Betraege abschreibungen = bewegungFor(bilanz.abschreibungen);

    // ── GuV ──
    // The sheet has one row for depreciation on intangible and tangible assets; the
    // taxonomy wants them apart, and the Anlagenspiegel columns know the split.
    Betraege guvPositionen = guv.positionen;
    {
        const double immateriell = betrag(abschreibungen, NS + "bs.ass.fixAss.intan");
        const double firmenwert = betrag(abschreibungen, NS + "bs.ass.fixAss.intan.goodwill");
        guvPositionen["guv_abschreibungen_firmenwert"] = firmenwert;
        guvPositionen["guv_abschreibungen_immateriell"] = immateriell - firmenwert;
        guvPositionen["guv_abschreibungen_immateriell_sach"] -= immateriell;
    }
    Betraege guvFacts = einzelposten(config_, guvPositionen);
    rechneSumme(config_, NS + "is.netIncome", guvFacts);
    // Informational sums outside the calculation tree
    rechneSumme(config_, NS + "is.netIncome.regular.fin.netParticipation", guvFacts);
    rechneSumme(config_, NS + "is.netIncome.regular.fin.netInterest", guvFacts);
    pruefeSumme("Jahresüberschuss", betrag(guvFacts, NS + "is.netIncome"), guv.jahresueberschuss);
    for (const auto& [tag, value] : guvFacts) {
        emit(tag.substr(NS.size()), value, "current");
    }

    // ── BVV (Betriebsvermögensvergleich), duration context ──
    // profitLoss = assetsCurrentYear - assetsPreviousYear + withdrawalDistrib - contribution
    {
        auto betriebsvermoegen = [](const Betraege& facts) {
            return betrag(facts, NS + "bs.eqLiab.equity") - betrag(facts, NS + "bs.ass.deficitNotCoveredByCapital");
        };
        const double current = betriebsvermoegen(bilanzFacts);
        const double previous = betriebsvermoegen(priorBilanzFacts);
        emit("BVV.profitLoss", guv.jahresueberschuss, "current");
        emit("BVV.profitLoss.assetsCurrentYear", current, "current");
        emit("BVV.profitLoss.assetsPreviousYear", previous, "current");
        emit("BVV.profitLoss.assetsPreviousYear.assets", previous, "current");
        emit("BVV.profitLoss.contribution",
             current - previous - guv.jahresueberschuss + stamm.gezahlteAusschuettungen, "current");
        emit("BVV.profitLoss.withdrawalDistrib", stamm.gezahlteAusschuettungen, "current");
        // BVV.profitLoss.EStG6b does not exist for corporations: nil, written with the Mussfelder
    }

    // ── Ergebnisverwendung (incomeUse), duration context ──
    {
        const double netIncome = guv.jahresueberschuss;
        const double gewinnvortrag = betrag(bilanz.positionen, "gewinnvortrag");
        const double gainLoss = netIncome + gewinnvortrag;
        const double dividends = stamm.ergebnisverwendung == "thesaurierung" ? 0.0 : stamm.ausschuettungsbetrag;
        const double vortragNeu = gainLoss - dividends;

        emit("incomeUse.gainLoss.netIncome", netIncome, "current");
        emit("incomeUse.gainLoss.retainedEarningsPrevYear", std::max(gewinnvortrag, 0.0), "current");
        emit("incomeUse.gainLoss.accumLossPrevYear", std::max(-gewinnvortrag, 0.0), "current");
        // Only advance distributions reduce the Bilanzgewinn. The resolved amount is still part of
        // the equity at the balance sheet date and only reduces the carry-forward below.
        emit("incomeUse.gainLoss.dividensPlanned", 0.0, "current");
        emit("incomeUse.gainLoss", gainLoss, "current");
        emit("incomeUse.retainedEarnings", std::max(vortragNeu, 0.0), "current");
        emit("incomeUse.accumLoss", std::max(-vortragNeu, 0.0), "current");
        emit("incomeUse.dividends", dividends, "current");
    }

    // STU: Reclassify the HGB partnership positions to the tax-only balance-sheet
    // classification and neutralise tax-prohibited GuV detail positions. The
    // collective GuV item preserves the unchanged taxable net result.
    {
        auto transfer = root.append_child("de-gaap-ci:hbst.transfer");
        auto kind = transfer.append_child("de-gaap-ci:hbst.transfer.kind");
        auto kindValue = kind.append_child("de-gaap-ci:hbst.transfer.kind.reclassificationChangeValue");
        kindValue.append_attribute("contextRef") = "current";

        auto addGuVTransfer = [&](const char* position, double change) {
            auto tuple = transfer.append_child("de-gaap-ci:hbst.transfer.isChangeNetIncome");
            auto name = tuple.append_child("de-gaap-ci:hbst.transfer.isChangeNetIncome.name");
            name.append_attribute("contextRef") = "current";
            name.text().set(position);
            auto value = tuple.append_child("de-gaap-ci:hbst.transfer.isChangeNetIncome.changeValueActualPeriod");
            value.append_attribute("contextRef") = "current";
            value.append_attribute("unitRef") = "EUR";
            value.append_attribute("decimals") = "2";
            value.text().set(formatDecimal(change).c_str());
        };
        auto addAssetTransfer = [&](const char* position, double change) {
            auto tuple = transfer.append_child("de-gaap-ci:hbst.transfer.bsAss");
            auto name = tuple.append_child("de-gaap-ci:hbst.transfer.bsAss.name");
            name.append_attribute("contextRef") = "current";
            name.text().set(position);
            auto actual = tuple.append_child("de-gaap-ci:hbst.transfer.bsAss.changeValueActualPeriod");
            actual.append_attribute("contextRef") = "current";
            actual.append_attribute("unitRef") = "EUR";
            actual.append_attribute("decimals") = "2";
            actual.text().set(formatDecimal(change).c_str());
            auto previous = tuple.append_child("de-gaap-ci:hbst.transfer.bsAss.changeValuePreviousPeriod");
            previous.append_attribute("contextRef") = "current";
            previous.append_attribute("unitRef") = "EUR";
            previous.append_attribute("decimals") = "2";
            previous.text().set("0.00");
        };

        const double partnershipProfit =
            betrag(guvFacts, "de-gaap-ci:is.netIncome.regular.fin.netParticipation.earnings.partnerships");
        const double partnershipLoss =
            betrag(guvFacts, "de-gaap-ci:is.netIncome.regular.fin.netParticipation.amortFinanc.partnerships");
        const double partnershipNet = partnershipProfit - partnershipLoss;

        const double partnershipBookValue =
            betrag(bilanzFacts, "de-gaap-ci:bs.ass.fixAss.fin.particip.other");
        addAssetTransfer("de-gaap-ci:bs.ass.fixAss.fin.particip.other", -partnershipBookValue);
        addAssetTransfer("de-gaap-ci:bs.ass.fixAss.fin.particip.partnerships.commPart.other", partnershipBookValue);
        addAssetTransfer("de-gaap-ci:bs.ass.fixAss.fin.particip.partnerships.commPart", partnershipBookValue);
        addAssetTransfer("de-gaap-ci:bs.ass.fixAss.fin.particip.partnerships", partnershipBookValue);

        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin.netParticipation.earnings.partnerships", -partnershipProfit);
        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin.netParticipation.earnings", -partnershipProfit);
        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin.netParticipation.amortFinanc.partnerships", -partnershipLoss);
        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin.netParticipation.amortFinanc", -partnershipLoss);
        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin.netParticipation", -partnershipNet);
        addGuVTransfer("de-gaap-ci:is.netIncome.regular.fin", -partnershipNet);
        addGuVTransfer("de-gaap-ci:is.netIncome.eat", -partnershipNet);
        addGuVTransfer("de-gaap-ci:is.netIncome.collItemChangeProfitHbst", partnershipNet);
    }

    // ── BAL: Anlagenspiegel ──
    // The template carries book values only (Nettomethode): gross cost starts at the opening
    // book value and accumulated depreciation at zero, so the closing value stays correct.
    // ERiC wants the three asset classes as rows of their own, and below them every
    // position that has a value (sums need a detail position).
    {
        std::set<std::string> rows = {NS + "bs.ass.fixAss", NS + "bs.ass.fixAss.intan",
                                      NS + "bs.ass.fixAss.tan", NS + "bs.ass.fixAss.fin"};
        for (const Betraege* spalte : {&bilanzFacts, &priorBilanzFacts, &zugaenge, &abgaenge, &abschreibungen}) {
            for (const auto& [tag, value] : *spalte) {
                if (tag.rfind(NS + "bs.ass.fixAss.", 0) == 0 && std::abs(value) >= EPSILON / 2) rows.insert(tag);
            }
        }
        for (const auto& tag : rows) {
            // "de-gaap-ci:bs.ass.fixAss.tan" -> "current_d_fixAss_tan"
            std::string ctxId = "current_d_" + tag.substr((NS + "bs.ass.").size());
            std::replace(ctxId.begin(), ctxId.end(), '.', '_');
            createDimContext(ctxId, tag);

            const double beginning = betrag(priorBilanzFacts, tag);
            const double addition = betrag(zugaenge, tag);
            const double release = betrag(abgaenge, tag);
            const double depreciation = betrag(abschreibungen, tag);
            const std::vector<std::pair<const char*, double>> spalten = {
                {"grossCost.beginning", beginning},
                {"gross.addition", addition},
                {"gross.release", release},
                {"gross.movements", 0.0},
                {"gross.diff", 0.0},
                {"gross", beginning + addition - release},
                {"revaluation", 0.0},
                {"accDepr.beginning", 0.0},
                {"accDepr.addition", 0.0},  // calc: accDepr = beginning + addition + DeprPeriod
                {"accDepr.release", 0.0},
                {"accDepr.movements", 0.0},
                {"accDepr.diff", 0.0},
                {"accDepr", depreciation},
                {"accDepr.DeprPeriod", depreciation},
                {"accDepr.DeprPeriod.regular", depreciation},
                {"accDepr.DeprPeriod.extraordinary", 0.0},
                {"accDepr.DeprPeriod.impairment", 0.0},
                {"accDepr.DeprPeriod.EStG7g_2", 0.0},
                {"accDepr.DeprPeriod.EStG6b_3", 0.0},
                {"all", betrag(bilanzFacts, tag)},
                {"all_Prev_period", beginning},
            };
            for (const auto& [element, value] : spalten) {
                addMonetaryFact(root, NS + element, value, ctxId, "EUR");
            }
        }
    }

    // ── Mussfelder: ensure mandatory fields are present ──
    for (const auto& mussfeld : config_.mussfelder) {
        if (writtenTags.find(mussfeld) == writtenTags.end()) {
            // Positions belonging to nil report elements or inapplicable sections must be xsi:nil
            // (0.00 is considered "werthaltig" and triggers validation errors)
            // :fpl matches both fpl and fplgm (both are nil sections)
            // operatingCOGS is UKV — must be nil since we declared GKV
            bool isNilSection = (mussfeld.find(":kke") != std::string::npos) ||
                                (mussfeld.find(":fpl") != std::string::npos) ||
                                (mussfeld.find(".operatingCOGS") != std::string::npos);
            if (isNilSection) {
                bool isInstant = (mussfeld.find(":kke") != std::string::npos);
                const char* ctx = isInstant ? "current_instant" : "current";
                auto fact = root.append_child(mussfeld.c_str());
                fact.append_attribute("contextRef") = ctx;
                // kke is stringItemType (no unitRef); BVV/fpl/fplgm are monetary (need unitRef but NOT decimals for nil)
                bool isString = (mussfeld.find(":kke") != std::string::npos);
                if (!isString) {
                    fact.append_attribute("unitRef") = "EUR";
                }
                fact.append_attribute("xsi:nil") = "true";
                spdlog::debug("Mussfeld nil befüllt: {}", mussfeld);
                continue;
            }
            // Positions not allowed with incomeStatementendswithBalProfit=true (KSt):
            // netIncome and retainedEarnings must be nil on BS (absorbed into profitLoss)
            bool isNotAllowedWithBalProfit =
                (mussfeld.find("equity.netIncome") != std::string::npos) ||
                (mussfeld.find("equity.retainedEarnings") != std::string::npos);
            if (isNotAllowedWithBalProfit) {
                auto fact = root.append_child(mussfeld.c_str());
                fact.append_attribute("contextRef") = "current_instant";
                fact.append_attribute("unitRef") = "EUR";
                fact.append_attribute("xsi:nil") = "true";
                spdlog::debug("Mussfeld nil (not allowed with BalProfit): {}", mussfeld);
                continue;
            }
            // Rechtsformfremd positions for KSt: must be reported but as nil, not 0.00
            // Covers all Personengesellschaft-specific positions
            bool isRechtsformfremd =
                (mussfeld.find("partner") != std::string::npos) ||  // partner, partners
                (mussfeld.find("Partner") != std::string::npos) ||  // *Partners*, Partnership, LiablePartner
                (mussfeld.find("limitedLiable") != std::string::npos) ||
                (mussfeld.find("colEntity") != std::string::npos) ||
                (mussfeld.find("privateAccountSP") != std::string::npos) ||
                (mussfeld.find("costAllocItem") != std::string::npos) ||
                (mussfeld.find("EStG6b") != std::string::npos) ||
                (mussfeld.find("EStGs6b") != std::string::npos) ||
                (mussfeld.find("EStG4_4a") != std::string::npos) ||
                (mussfeld.find("EStG15") != std::string::npos) ||
                (mussfeld.find("businessTravelOwner") != std::string::npos) ||
                (mussfeld.find("ownConsumption") != std::string::npos);
            if (isRechtsformfremd) {
                bool isInstant = (mussfeld.find("bs.") != std::string::npos);
                const char* ctx = isInstant ? "current_instant" : "current";
                auto fact = root.append_child(mussfeld.c_str());
                fact.append_attribute("contextRef") = ctx;
                fact.append_attribute("unitRef") = "EUR";
                fact.append_attribute("xsi:nil") = "true";
                spdlog::debug("Mussfeld nil (rechtsformfremd): {}", mussfeld);
                continue;
            }
            // Determine correct context based on XBRL periodType:
            // - bs.* = instant (balance sheet date)
            // - is.*, incomeUse.* = duration (reporting period)
            bool isInstant = (mussfeld.find("bs.") != std::string::npos);
            const char* ctx = isInstant ? "current_instant" : "current";
            addMonetaryFact(root, mussfeld, 0.0, ctx, "EUR");
            spdlog::debug("Mussfeld mit 0 befüllt: {}", mussfeld);
        }
    }

    // ── Serialize to string ──
    std::ostringstream oss;
    doc.save(oss, "  ");
    std::string result = oss.str();

    spdlog::info("XBRL generiert: {} Bytes, {} Positionen", result.size(), writtenTags.size());
    return result;
}
