#include "excel_parser.h"
#include "positionen.h"
#include "utils.h"

#include <spdlog/spdlog.h>
#include <xlnt/xlnt.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <optional>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace {

[[noreturn]] void failCell(const xlnt::worksheet& ws, const std::string& cellRef, const std::string& problem) {
    throw std::runtime_error("Blatt '" + ws.title() + "', Zelle " + cellRef + ": " + problem);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

// ws.cell() creates missing cells and only exists for non-const worksheets; a formula
// without cached result would silently read as empty, so it is rejected here for everyone.
xlnt::cell readCell(xlnt::worksheet& ws, const std::string& cellRef) {
    auto cell = ws.cell(cellRef);
    if (cell.has_formula() && !cell.has_value()) {
        failCell(ws, cellRef, "Formel ohne berechnetes Ergebnis. Datei in Excel oder LibreOffice öffnen und speichern.");
    }
    if (cell.data_type() == xlnt::cell_type::error) {
        failCell(ws, cellRef, "Formelfehler (" + cell.to_string() + ").");
    }
    return cell;
}

std::string readString(xlnt::worksheet& ws, const std::string& cellRef) {
    auto cell = readCell(ws, cellRef);
    if (!cell.has_value()) return "";
    if (cell.data_type() == xlnt::cell_type::number) {
        // Identifiers typed as numbers must not pick up the cell's display format
        double value = cell.value<double>();
        if (value == std::floor(value) && std::abs(value) < 1e15) {
            return std::to_string(static_cast<long long>(value));
        }
    }
    std::string text = cell.to_string();
    auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Amount as text: German "1.234,56" or plain "1234.56", optionally with a currency
std::optional<double> parseAmount(std::string text) {
    static const std::regex currency(R"(\s*(€|EUR)\s*)");
    static const std::regex german(R"(-?(\d{1,3}(\.\d{3})+|\d+)(,\d{1,2})?)");
    static const std::regex plain(R"(-?\d+\.\d{1,2})");
    text = std::regex_replace(text, currency, "");
    if (std::regex_match(text, german)) {
        text.erase(std::remove(text.begin(), text.end(), '.'), text.end());
        std::replace(text.begin(), text.end(), ',', '.');
    } else if (!std::regex_match(text, plain)) {
        return std::nullopt;
    }
    return std::stod(text);
}

// nullopt = empty cell. Anything that is neither empty nor an amount is an error:
// reading it as 0 would drop the figure from the balance sheet without a trace.
std::optional<double> readAmount(xlnt::worksheet& ws, const std::string& cellRef) {
    auto cell = readCell(ws, cellRef);
    double value = 0.0;
    if (cell.has_value() && cell.data_type() == xlnt::cell_type::number) {
        value = cell.value<double>();
    } else {
        std::string text = readString(ws, cellRef);
        if (text.empty()) return std::nullopt;
        auto parsed = parseAmount(text);
        if (!parsed) failCell(ws, cellRef, "'" + text + "' ist kein Betrag (erwartet z.B. 1234,56).");
        value = *parsed;
    }
    return std::round(value * 100.0) / 100.0;
}

// Date cell (serial number) or text, returned as ISO date
std::string readDate(xlnt::worksheet& ws, const std::string& cellRef) {
    auto cell = readCell(ws, cellRef);
    std::string text;
    if (cell.has_value() && cell.is_date()) {
        auto dt = cell.value<xlnt::date>();
        std::ostringstream oss;
        oss << std::setfill('0') << std::setw(2) << dt.day << "." << std::setw(2) << dt.month << "."
            << std::setw(4) << dt.year;
        text = oss.str();
    } else {
        text = readString(ws, cellRef);
    }
    try {
        return parseDate(text);
    } catch (const std::exception& ex) {
        failCell(ws, cellRef, ex.what());
    }
}

bool readBool(xlnt::worksheet& ws, const std::string& cellRef) {
    std::string val = toLower(readString(ws, cellRef));
    if (val == "ja" || val == "yes" || val == "true" || val == "1" || val == "wahr") return true;
    if (val.empty() || val == "nein" || val == "no" || val == "false" || val == "0" || val == "falsch") return false;
    failCell(ws, cellRef, "'" + val + "' ist weder Ja noch Nein.");
}

// Normalize rechtsform to internal format
// Template cell B6 offers "GmbH" and "UG (haftungsbeschränkt)"
std::string normalizeRechtsform(const std::string& val) {
    std::string lower = toLower(val);

    // "gmbh" first: text like "Komplementaer GmbH" must never fall through to UG
    if (lower.find("gmbh") != std::string::npos) return "gmbh";
    // No bare find("ug"): company names like "Zugspitz AG" must not match
    if (lower.find("unternehmergesellschaft") != std::string::npos ||
        lower == "ug" || lower.rfind("ug ", 0) == 0 || lower.rfind("ug(", 0) == 0) {
        return "ug";
    }
    return lower;
}

// Normalize ergebnisverwendung to internal format
std::string normalizeErgebnisverwendung(const std::string& val) {
    std::string lower = toLower(val);

    if (lower.find("thesaur") != std::string::npos) return "thesaurierung";
    if (lower.find("teilaussch") != std::string::npos) return "teilausschuettung";
    if (lower.find("aussch") != std::string::npos) return "ausschuettung";
    return lower;
}

// Normalize uebermittlungsanlass to internal format
std::string normalizeUebermittlungsanlass(const std::string& val) {
    std::string lower = toLower(val);

    if (lower.find("erstm") != std::string::npos) return "erstmalig";
    if (lower.find("korr") != std::string::npos) return "korrigiert";
    return lower;
}

std::string normalizeGroessenklasse(const std::string& val) {
    std::string lower = toLower(val);
    if (lower.find("kleinst") != std::string::npos) return "kleinst";
    if (lower.find("klein") != std::string::npos) return "klein";
    return lower;
}

// Shareholder kind -> code of the taxonomy enumeration
std::string normalizeGesellschafterArt(const std::string& val) {
    std::string lower = toLower(val);
    if (lower.find("privat") != std::string::npos) return "NPP";
    if (lower.find("betriebs") != std::string::npos) return "NPB";
    if (lower.find("personenges") != std::string::npos) return "PG";
    if (lower.find("kapitalges") != std::string::npos || lower.find("rperschaft") != std::string::npos) return "KOER";
    return val;
}

std::vector<Gesellschafter> readGesellschafter(xlnt::workbook& wb) {
    std::vector<Gesellschafter> result;
    if (!wb.contains("Gesellschafter")) return result;  // template before 1.2, the validator reports it
    auto ws = wb.sheet_by_title("Gesellschafter");
    for (xlnt::row_t row = 2; row <= ws.highest_row(); ++row) {
        const std::string r = std::to_string(row);
        Gesellschafter g;
        g.name = readString(ws, "A" + r);
        g.vorname = readString(ws, "B" + r);
        g.art = normalizeGesellschafterArt(readString(ws, "C" + r));
        auto nennbetrag = readAmount(ws, "D" + r);
        if (g.name.empty() && g.vorname.empty() && g.art.empty() && !nennbetrag) continue;
        g.nennbetrag = nennbetrag.value_or(0.0);
        result.push_back(g);
    }
    return result;
}

// Read one amount column. Empty cells count as 0, except "davon" rows: they stay absent,
// so that the validator can tell "not answered" from "none".
std::map<std::string, double> readColumn(xlnt::worksheet& ws, const std::string& column,
                                         const std::vector<Position>& positionen, int bisZeile) {
    std::map<std::string, double> result;
    for (const auto& p : positionen) {
        if (p.zeile > bisZeile) break;
        auto value = readAmount(ws, column + std::to_string(p.zeile));
        bool davon = std::any_of(DAVON_POSITIONEN.begin(), DAVON_POSITIONEN.end(),
                                 [&](const DavonPosition& d) { return d.id == p.id; });
        if (value || !davon) result[p.id] = value.value_or(0.0);
    }
    return result;
}

} // anonymous namespace

Stammdaten ExcelParser::readStammdaten(const std::string& filepath,
                                        const BufaVerzeichnis& bufa) const {
    spdlog::debug("Lese Stammdaten aus: {}", filepath);

    xlnt::workbook wb;
    wb.load(filepath);
    auto ws = wb.sheet_by_title("Stammdaten");

    Stammdaten data;
    data.steuernummer = readString(ws, "B2");
    data.steuernummerBund = readString(ws, "B3");
    data.finanzamtsNummer = readString(ws, "B4");
    data.firmenname = readString(ws, "B5");
    data.rechtsform = normalizeRechtsform(readString(ws, "B6"));
    data.strasse = readString(ws, "B7");
    data.plz = readString(ws, "B8");
    if (ws.cell("B8").data_type() == xlnt::cell_type::number && data.plz.size() < 5) {
        data.plz.insert(0, 5 - data.plz.size(), '0');  // Excel drops the leading zero of "01067"
    }
    data.ort = readString(ws, "B9");
    data.geschaeftsfuehrer = readString(ws, "B10");
    data.handelsregisterNr = readString(ws, "B11");
    data.registergericht = readString(ws, "B12");

    data.wirtschaftsjahrVon = readDate(ws, "B13");
    data.wirtschaftsjahrBis = readDate(ws, "B14");
    data.bilanzstichtag = readDate(ws, "B15");

    data.wzCode = readString(ws, "B16");
    data.telefon = readString(ws, "B17");
    data.email = readString(ws, "B18");

    data.uebermittlungsanlass = normalizeUebermittlungsanlass(readString(ws, "B19"));
    data.bilanzaufstellung = "handelsrecht"; // Always handelsrecht
    data.erstjahr = readBool(ws, "B21");
    data.ergebnisverwendung = normalizeErgebnisverwendung(readString(ws, "B22"));
    data.ausschuettungsbetrag = readAmount(ws, "B23").value_or(0.0);
    data.herstellerID = readString(ws, "B24");
    data.datenLieferant = readString(ws, "B25");
    data.geschaeftszweck = readString(ws, "B26");
    data.groessenklasse = normalizeGroessenklasse(readString(ws, "B27"));
    data.gezahlteAusschuettungen = readAmount(ws, "B28").value_or(0.0);
    data.vorjahrVon = readDate(ws, "B29");
    data.gesellschafter = readGesellschafter(wb);

    // Compute bundeseinheitliche Steuernummer if not provided
    if (data.steuernummerBund.empty() && !data.steuernummer.empty() && !data.finanzamtsNummer.empty()) {
        data.steuernummerBund = convertSteuernummer(data.steuernummer, data.finanzamtsNummer, bufa);
    }

    spdlog::debug("Stammdaten gelesen: {} (StNr: {})", data.firmenname, data.steuernummer);
    return data;
}

BilanzData ExcelParser::readBilanz(const std::string& filepath) const {
    spdlog::debug("Lese Bilanz aus: {}", filepath);

    xlnt::workbook wb;
    wb.load(filepath);
    auto ws = wb.sheet_by_title("Bilanz");

    BilanzData bilanz;
    const int letzteZeile = BILANZ_POSITIONEN.back().zeile;
    bilanz.positionen = readColumn(ws, "C", BILANZ_POSITIONEN, letzteZeile);
    bilanz.vorjahrPositionen = readColumn(ws, "D", BILANZ_POSITIONEN, letzteZeile);
    bilanz.zugaenge = readColumn(ws, "E", BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);
    bilanz.abgaenge = readColumn(ws, "F", BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);
    bilanz.abschreibungen = readColumn(ws, "G", BILANZ_POSITIONEN, LETZTE_ANLAGEZEILE);

    bilanz.summeAktiva = bilanz.positionen["summe_aktiva"];
    bilanz.summePassiva = bilanz.positionen["summe_passiva"];
    bilanz.gezeichnetesKapital = bilanz.positionen["gezeichnetes_kapital"];
    bilanz.jahresueberschuss = bilanz.positionen["jahresueberschuss"];

    spdlog::debug("Bilanz gelesen: Aktiva={}, Passiva={}", bilanz.summeAktiva, bilanz.summePassiva);
    return bilanz;
}

GuVData ExcelParser::readGuV(const std::string& filepath) const {
    spdlog::debug("Lese GuV aus: {}", filepath);

    xlnt::workbook wb;
    wb.load(filepath);
    auto ws = wb.sheet_by_title("GuV");

    GuVData guv;
    const int letzteZeile = GUV_POSITIONEN.back().zeile;
    guv.positionen = readColumn(ws, "C", GUV_POSITIONEN, letzteZeile);
    guv.vorjahrPositionen = readColumn(ws, "D", GUV_POSITIONEN, letzteZeile);
    guv.jahresueberschuss = guv.positionen["guv_jahresueberschuss"];

    spdlog::debug("GuV gelesen: Jahresueberschuss={}", guv.jahresueberschuss);
    return guv;
}
