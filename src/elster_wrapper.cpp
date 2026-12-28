#include "elster_wrapper.h"
#include "logger.h"

#include <pugixml.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <random>
#include <sstream>

// ── ElsterWrapper ───────────────────────────────────────────────────────────

ElsterWrapper::ElsterWrapper(const ElsterConfig& config)
    : config_(config) {
    if (config_.herstellerID.empty()) {
        throw std::runtime_error("HerstellerID darf nicht leer sein");
    }
    if (config_.bundesland.empty()) {
        throw std::runtime_error("Kein Bundesland zur Finanzamtsnummer gefunden");
    }
}

std::string ElsterWrapper::generateNutzdatenTicket() const {
    // Generate UUID-like ticket using timestamp + random component
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(1000, 9999);

    std::ostringstream oss;
    oss << timestamp << "-" << dis(gen);
    return oss.str();
}

std::string ElsterWrapper::wrap(const std::string& xbrlContent,
                                 const Stammdaten& stamm,
                                 bool testMode) const {
    spdlog::debug("ElsterWrapper: Wrapping XBRL content ({} bytes)", xbrlContent.size());

    // Create XML document for ElsterBasis envelope
    pugi::xml_document doc;

    // Add XML declaration
    auto decl = doc.prepend_child(pugi::node_declaration);
    decl.append_attribute("version") = "1.0";
    decl.append_attribute("encoding") = "UTF-8";

    // Root: <Elster>
    auto elster = doc.append_child("Elster");
    elster.append_attribute("xmlns") = config_.elsterNamespace.c_str();

    // ── TransferHeader ──
    auto transferHeader = elster.append_child("TransferHeader");
    transferHeader.append_attribute("version") = std::to_string(config_.version).c_str();

    transferHeader.append_child("Verfahren").text() = config_.verfahren.c_str();
    transferHeader.append_child("DatenArt").text() = "Bilanz";
    transferHeader.append_child("Vorgang").text() = config_.vorgang.c_str();

    // Testmerker only in test mode
    if (testMode) {
        transferHeader.append_child("Testmerker").text() = "700000004";
    }

    // Empfaenger (Bundesland)
    auto empfaenger = transferHeader.append_child("Empfaenger");
    empfaenger.append_attribute("id") = "L";
    empfaenger.append_child("Ziel").text() = config_.bundesland.c_str();

    transferHeader.append_child("HerstellerID").text() = config_.herstellerID.c_str();

    // DatenLieferant (use override or firmenname)
    std::string datenLieferant = config_.datenLieferant.empty() ? stamm.firmenname : config_.datenLieferant;
    transferHeader.append_child("DatenLieferant").text() = datenLieferant.c_str();

    // Datei (encryption/compression metadata)
    auto datei = transferHeader.append_child("Datei");
    datei.append_child("Verschluesselung").text() = "CMSEncryptedData";
    datei.append_child("Kompression").text() = "GZIP";
    datei.append_child("TransportSchluessel");  // Empty element

    // ── DatenTeil ──
    auto datenTeil = elster.append_child("DatenTeil");
    auto nutzdatenblock = datenTeil.append_child("Nutzdatenblock");

    // NutzdatenHeader
    auto nutzdatenHeader = nutzdatenblock.append_child("NutzdatenHeader");
    nutzdatenHeader.append_attribute("version") = std::to_string(config_.version).c_str();

    nutzdatenHeader.append_child("NutzdatenTicket").text() = generateNutzdatenTicket().c_str();

    // Empfaenger (Finanzamt)
    auto empfaengerFA = nutzdatenHeader.append_child("Empfaenger");
    empfaengerFA.append_attribute("id") = "F";
    empfaengerFA.text() = stamm.finanzamtsNummer.c_str();

    // ── Nutzdaten (XBRL content wrapped in EBilanz envelope) ──
    auto nutzdaten = nutzdatenblock.append_child("Nutzdaten");

    // EBilanz wrapper element required by ERiC schema
    auto ebilanz = nutzdaten.append_child("ebilanz:EBilanz");
    ebilanz.append_attribute("xmlns:ebilanz") = config_.ebilanzNamespace.c_str();
    ebilanz.append_attribute("version") = "1";

    // Stichtag (balance sheet closing date) in YYYYMMDD format
    std::string stichtag = stamm.bilanzstichtag;
    // Remove dashes from ISO date (2024-12-31 -> 20241231)
    stichtag.erase(std::remove(stichtag.begin(), stichtag.end(), '-'), stichtag.end());
    ebilanz.append_child("ebilanz:stichtag").text() = stichtag.c_str();

    // Parse XBRL content and insert into EBilanz
    pugi::xml_document xbrlDoc;
    pugi::xml_parse_result parseResult = xbrlDoc.load_string(xbrlContent.c_str());

    if (!parseResult) {
        std::string error = "XBRL-Parsing fehlgeschlagen: ";
        error += parseResult.description();
        spdlog::error(error);
        throw std::runtime_error(error);
    }

    // Copy XBRL root element into EBilanz (after stichtag)
    ebilanz.append_copy(xbrlDoc.document_element());

    // Serialize to string
    std::ostringstream oss;
    doc.save(oss, "  ", pugi::format_default, pugi::encoding_utf8);

    std::string result = oss.str();
    spdlog::debug("ElsterWrapper: Generated wrapped XML ({} bytes)", result.size());

    return result;
}
