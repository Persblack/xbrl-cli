#include <catch2/catch_test_macros.hpp>

#include "utils.h"

TEST_CASE("Utils: parseDate", "[utils]") {
    SECTION("Deutsches Datum wird nach ISO konvertiert") {
        REQUIRE(parseDate("31.12.2024") == "2024-12-31");
        REQUIRE(parseDate("1.3.2024") == "2024-03-01");
    }

    SECTION("ISO-Datum wird unverändert durchgereicht") {
        REQUIRE(parseDate("2024-12-31") == "2024-12-31");
    }

    SECTION("Leerer String ergibt leeren String") {
        REQUIRE(parseDate("").empty());
    }

    SECTION("ISO-förmige Strings mit Nicht-Ziffern werden abgelehnt") {
        REQUIRE_THROWS(parseDate("abcd-ef-gh"));
        REQUIRE_THROWS(parseDate("2024-1a-31"));
        REQUIRE_THROWS(parseDate("2024-12-3x"));
        REQUIRE_THROWS(parseDate("2024-12-31T"));
        REQUIRE_THROWS(parseDate("2024/12/31"));
    }

    SECTION("Nicht existierende Tage werden abgelehnt") {
        REQUIRE(parseDate("29.02.2024") == "2024-02-29");
        REQUIRE_THROWS(parseDate("29.02.2025"));
        REQUIRE_THROWS(parseDate("31.04.2025"));
        REQUIRE_THROWS(parseDate("00.01.2025"));
        REQUIRE_THROWS(parseDate("2025-13-01"));
        REQUIRE_THROWS(parseDate("01.01.25"));
    }
}

TEST_CASE("Utils: Datumsrechnung", "[utils]") {
    REQUIRE(plusYears("2025-01-01", -1) == "2024-01-01");
    REQUIRE(plusYears("2024-02-29", 1) == "2025-03-01");
    REQUIRE(plusYears("2024-02-29", 4) == "2028-02-29");
    REQUIRE(previousDay("2025-01-01") == "2024-12-31");
    REQUIRE(previousDay("2024-03-01") == "2024-02-29");
    REQUIRE(previousDay("2025-03-15") == "2025-03-14");
}

TEST_CASE("Utils: Handelsregisternummer zerlegen", "[utils]") {
    std::string prefix, number;
    REQUIRE(splitHandelsregisterNr("HRB 12345", prefix, number));
    REQUIRE(prefix == "HRB");
    REQUIRE(number == "12345");
    REQUIRE(splitHandelsregisterNr("HRB12345 B", prefix, number));
    REQUIRE(number == "12345 B");
    REQUIRE_FALSE(splitHandelsregisterNr("12345", prefix, number));
    REQUIRE_FALSE(splitHandelsregisterNr("HRA 12345", prefix, number));
}

TEST_CASE("Utils: Testmerker/--test Konsistenz", "[utils]") {
    const std::string withTestmerker =
        "<TransferHeader><Testmerker>700000004</Testmerker></TransferHeader>";
    const std::string withoutTestmerker = "<TransferHeader><Verfahren>ElsterBilanz</Verfahren></TransferHeader>";

    SECTION("Testmerker vorhanden + --test passt") {
        REQUIRE(testmerkerMatchesMode(withTestmerker, true));
    }
    SECTION("Kein Testmerker + Echtversand passt") {
        REQUIRE(testmerkerMatchesMode(withoutTestmerker, false));
    }
    SECTION("Testmerker vorhanden ohne --test wird abgelehnt") {
        REQUIRE_FALSE(testmerkerMatchesMode(withTestmerker, false));
    }
    SECTION("--test ohne Testmerker wird abgelehnt") {
        REQUIRE_FALSE(testmerkerMatchesMode(withoutTestmerker, true));
    }
}
