#include <catch2/catch_test_macros.hpp>

#include "steuernummer.h"

static const BufaVerzeichnis& bufa() {
    static const BufaVerzeichnis b = loadBufaVerzeichnis(EBILANZ_CONFIG_DIR "/bufa-verzeichnis.json");
    return b;
}

TEST_CASE("Steuernummer: Format-Validierung") {
    SECTION("Gültiges Format") {
        REQUIRE(validateSteuernummerFormat("12/345/67890"));
        REQUIRE(validateSteuernummerFormat("99/999/99999"));
        REQUIRE(validateSteuernummerFormat("181/815/08155"));  // Bayern, Hessen, eastern states
        REQUIRE(validateSteuernummerFormat("133/8150/8159"));  // NRW
        REQUIRE(validateSteuernummerFormat("12345/67890"));    // Baden-Württemberg
    }

    SECTION("Ungültiges Format") {
        REQUIRE_FALSE(validateSteuernummerFormat(""));
        REQUIRE_FALSE(validateSteuernummerFormat("12345678901"));
        REQUIRE_FALSE(validateSteuernummerFormat("12/345/6789"));   // Too short
        REQUIRE_FALSE(validateSteuernummerFormat("12/345/678901")); // Too long
        REQUIRE_FALSE(validateSteuernummerFormat("AB/CDE/FGHIJ"));  // Letters
        REQUIRE_FALSE(validateSteuernummerFormat("12-345-67890"));  // Wrong separator
    }
}

TEST_CASE("Steuernummer: BuFa-Format-Validierung") {
    SECTION("Gültiges Format") {
        REQUIRE(validateBufaFormat("2893"));
        REQUIRE(validateBufaFormat("5214"));
        REQUIRE(validateBufaFormat("9143"));
    }

    SECTION("Ungültiges Format") {
        REQUIRE_FALSE(validateBufaFormat(""));
        REQUIRE_FALSE(validateBufaFormat("123"));     // Too short
        REQUIRE_FALSE(validateBufaFormat("12345"));   // Too long
        REQUIRE_FALSE(validateBufaFormat("ABCD"));    // Letters
    }
}

TEST_CASE("Steuernummer: Bundeseinheitliche Format-Validierung") {
    SECTION("Gültiges Format") {
        REQUIRE(validateBundesSteuernummerFormat("5214021577012"));
        REQUIRE(validateBundesSteuernummerFormat("1234567890123"));
    }

    SECTION("Ungültiges Format") {
        REQUIRE_FALSE(validateBundesSteuernummerFormat(""));
        REQUIRE_FALSE(validateBundesSteuernummerFormat("123456789012"));   // 12 digits
        REQUIRE_FALSE(validateBundesSteuernummerFormat("12345678901234")); // 14 digits
        REQUIRE_FALSE(validateBundesSteuernummerFormat("ABCDEFGHIJKLM"));  // Letters
    }
}

TEST_CASE("Steuernummer: Konvertierung je Landesformat") {
    REQUIRE(convertSteuernummer("181/815/08155", "9181", bufa()) == "9181081508155");  // Bayern
    REQUIRE(convertSteuernummer("133/8150/8159", "5133", bufa()) == "5133081508159");  // NRW
    REQUIRE(convertSteuernummer("93815/08152", "2893", bufa()) == "2893081508152");    // Baden-Württemberg
    REQUIRE(convertSteuernummer("21/815/08150", "1121", bufa()) == "1121081508150");   // Berlin
    REQUIRE(convertSteuernummer("013 815 08153", "2613", bufa()) == "2613081508153");  // Hessen, blanks
}

TEST_CASE("Steuernummer: Bundesland zur BuFa-Nummer") {
    REQUIRE(bundeslandCode("9181", bufa()) == "BY");
    REQUIRE(bundeslandCode("2893", bufa()) == "BW");
    REQUIRE(bundeslandCode("5133", bufa()) == "NW");
    REQUIRE(bundeslandCode("1121", bufa()) == "BE");
    REQUIRE(bundeslandCode("9999", bufa()).empty());
    REQUIRE(bundeslandCode("", bufa()).empty());
}

TEST_CASE("Steuernummer: Ungültige Eingaben") {
    REQUIRE(convertSteuernummer("", "5214", bufa()).empty());
    REQUIRE(convertSteuernummer("12/345/67890", "", bufa()).empty());
    REQUIRE(convertSteuernummer("invalid", "5214", bufa()).empty());
    REQUIRE(convertSteuernummer("12/345/67890", "9999", bufa()).empty());  // unknown BuFa prefix
}
