#include "steuernummer.h"

#include <cctype>
#include <fstream>
#include <regex>
#include <stdexcept>

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

BufaVerzeichnis loadBufaVerzeichnis(const std::string& jsonPath) {
    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        throw std::runtime_error("BuFa-Verzeichnis nicht gefunden: " + jsonPath);
    }

    nlohmann::json j;
    file >> j;

    BufaVerzeichnis bufa;

    for (const auto& [name, land] : j.at("bundeslaender").items()) {
        for (const auto& prefix : land.at("bufaPrefix")) {
            bufa.prefixMap[prefix.get<std::string>()] = land.at("bundeslandCode").get<std::string>();
        }
    }

    return bufa;
}

std::string convertSteuernummer(const std::string& vereinfacht,
                                 const std::string& bufaNr,
                                 const BufaVerzeichnis& bufa) {
    // Validate inputs
    if (!validateSteuernummerFormat(vereinfacht) || !validateBufaFormat(bufaNr)) {
        spdlog::error("Ungültige Eingabe für Steuernummer-Konvertierung: {} / {}", vereinfacht, bufaNr);
        return "";
    }

    if (bundeslandCode(bufaNr, bufa).empty()) {
        spdlog::error("BuFa-Prefix {} nicht im Verzeichnis gefunden", bufaNr.substr(0, 2));
        return "";
    }

    std::string digits;
    for (char c : vereinfacht) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            digits += c;
        }
    }

    // Same rule in every state: the leading two or three digits repeat the tax office
    // and give way to the BuFa number, the last eight (district, number, check digit) stay.
    std::string result = bufaNr + "0" + digits.substr(digits.size() - 8);
    spdlog::debug("Steuernummer konvertiert: {} + {} -> {}", vereinfacht, bufaNr, result);
    return result;
}

std::string bundeslandCode(const std::string& bufaNr, const BufaVerzeichnis& bufa) {
    auto it = bufa.prefixMap.find(bufaNr.substr(0, 2));
    return it != bufa.prefixMap.end() ? it->second : "";
}

bool validateSteuernummerFormat(const std::string& nr) {
    // FF/BBB/UUUUP, FFF/BBB/UUUUP (Bayern, Hessen, Osten), FFF/BBBB/UUUP (NRW) and
    // FFBBB/UUUUP (Baden-Württemberg, e.g. 12345/67890)
    static const std::regex pattern(
        R"(\d{2,3}[/ ]\d{3}[/ ]\d{5}|\d{3}[/ ]\d{4}[/ ]\d{4}|\d{5}[/ ]\d{5})");
    return std::regex_match(nr, pattern);
}

bool validateBufaFormat(const std::string& nr) {
    static const std::regex pattern(R"(\d{4})");
    return std::regex_match(nr, pattern);
}

bool validateBundesSteuernummerFormat(const std::string& nr) {
    static const std::regex pattern(R"(\d{13})");
    return std::regex_match(nr, pattern);
}
