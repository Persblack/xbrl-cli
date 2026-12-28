#pragma once

#include <map>
#include <string>

// BuFa directory loaded from config: 2-digit BuFa prefix -> ELSTER state code ("91" -> "BY")
struct BufaVerzeichnis {
    std::map<std::string, std::string> prefixMap;
};

// Load BuFa directory from JSON file
BufaVerzeichnis loadBufaVerzeichnis(const std::string& jsonPath);

// Convert simplified tax number (state format) + BuFa number (4-digit)
// to 13-digit federal tax number (bundeseinheitlich)
// Returns empty string on failure
std::string convertSteuernummer(const std::string& vereinfacht,
                                 const std::string& bufaNr,
                                 const BufaVerzeichnis& bufa);

// ELSTER state code for a BuFa number, empty string if the prefix is unknown
std::string bundeslandCode(const std::string& bufaNr, const BufaVerzeichnis& bufa);

// Validate simplified tax number format (all state formats, "/" or space as separator)
bool validateSteuernummerFormat(const std::string& nr);

// Validate BuFa number format (4 digits)
bool validateBufaFormat(const std::string& nr);

// Validate federal tax number format (13 digits)
bool validateBundesSteuernummerFormat(const std::string& nr);
