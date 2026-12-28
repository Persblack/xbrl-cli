#pragma once

#include "models.h"
#include "taxonomie_config.h"

#include <string>

class XBRLGenerator {
public:
    explicit XBRLGenerator(const TaxonomieConfig& config);

    // Generate XBRL XML string from data
    std::string generate(const Stammdaten& stamm,
                         const BilanzData& bilanz,
                         const GuVData& guv) const;

private:
    TaxonomieConfig config_;
};
