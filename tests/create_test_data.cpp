// Standalone program: writes the shipped template and example workbooks for manual runs.
// Run from the repository root or the build directory.

#include "fixtures.h"

#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

static void speichere(const fs::path& pfad, const Zellen& stammdaten, const std::vector<Gesellschafter>& gesellschafter,
                      const BilanzData& bilanz, const GuVData& guv) {
    auto wb = baueArbeitsmappe(stammdaten, gesellschafter, bilanz, guv);
    if (pfad.filename() == "test-bilanz.xlsx") {
        wb.sheet_by_title("Stammdaten").cell("B28").value(4000.0);
    }
    wb.save(pfad.string());
    std::cout << "Erstellt: " << pfad.string() << "\n";
}

int main() {
    const fs::path root = fs::exists("templates") ? "." : "..";
    if (!fs::exists(root / "templates")) {
        std::cerr << "FEHLER: Bitte im Projektverzeichnis oder im build-Verzeichnis ausführen.\n";
        return 1;
    }
    const fs::path testdata = root / "tests" / "testdata";
    fs::create_directories(testdata);

    const std::vector<Gesellschafter> gruender = {{"Mustermann", "Max", "NPP", 25000.0}};

    speichere(testdata / "test-bilanz.xlsx", musterStammdaten(), musterGesellschafter(), musterBilanz(), musterGuv());

    auto erstjahr = musterStammdaten();
    erstjahr["B21"] = "Ja";
    speichere(testdata / "test-bilanz-erstjahr.xlsx", erstjahr, gruender, gruendungsBilanz(), GuVData{});

    auto ug = erstjahr;
    ug["B5"] = "Muster UG (haftungsbeschränkt)";
    ug["B6"] = "UG (haftungsbeschränkt)";
    speichere(testdata / "test-bilanz-ug.xlsx", ug, {{"Mustermann", "Max", "NPP", 1000.0}}, gruendungsBilanz(1000.0),
              GuVData{});

    // Several mistakes at once: formats, dates, capital, unbalanced, GuV mismatch
    auto fehlerhaft = musterStammdaten();
    fehlerhaft["B2"] = "invalid-stnr";
    fehlerhaft["B4"] = "12";
    fehlerhaft["B11"] = "12345";
    fehlerhaft["B15"] = "30.12.2025";
    fehlerhaft["B22"] = "Ausschüttung";
    auto unausgeglichen = musterBilanz();
    unausgeglichen.positionen["gezeichnetes_kapital"] = 1000.0;
    rechne(unausgeglichen);
    auto guv = musterGuv();
    guv.positionen["guv_umsatzerloese"] = 9999.0;
    rechne(guv);
    speichere(testdata / "test-bilanz-invalid.xlsx", fehlerhaft, gruender, unausgeglichen, guv);

    speichere(root / "templates" / "ebilanz-template.xlsx", erstjahr, gruender, BilanzData{}, GuVData{});

    // xlnt cannot write data validations, see scripts/add_dropdowns.py
    std::cout << "\nHinweis: Bitte jetzt 'python scripts/add_dropdowns.py' ausführen,\n"
                 "         damit die Vorlage ihre Auswahllisten wieder erhält.\n";
    return 0;
}
