#pragma once

#include <string>

// Securely zero a string's memory (volatile to prevent compiler optimization)
void secureZero(std::string& s);

// Read password from terminal without echo
std::string readPassword();

// Parse German date "DD.MM.YYYY" to ISO "YYYY-MM-DD"; throws on dates that do not exist
std::string parseDate(const std::string& germanDate);

// Format double as German currency display (e.g. "1.234,56")
std::string formatCurrency(double value);

// Same day n years later (ISO in, ISO out); 29 February becomes 1 March in common years
std::string plusYears(const std::string& isoDate, int years);

// Day before an ISO date
std::string previousDay(const std::string& isoDate);

// Split "HRB 12345 B" into prefix "HRB" and number "12345 B"; false if malformed
bool splitHandelsregisterNr(const std::string& nr, std::string& prefix, std::string& number);

// Read entire file content to string
std::string readFileContent(const std::string& path);

// Get current timestamp in ISO 8601 format
std::string currentTimestamp();

// Extract year from ISO date string
std::string extractYear(const std::string& isoDate);

// User home directory ($HOME / %USERPROFILE%), "." if unset
std::string userHomeDir();

// true iff the presence of <Testmerker> in the (wrapped) XML matches --test
bool testmerkerMatchesMode(const std::string& xml, bool testMode);
