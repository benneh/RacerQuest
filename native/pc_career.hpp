// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "career.hpp"
#include <optional>
namespace rq {
struct PcRacerFile {std::string name;std::vector<uint8_t> bytes;CareerProfile profile;};
struct PcGlobalFile {std::string name;std::vector<uint8_t> bytes;CareerSave state;};
struct PcSaveIssue {std::string name,message;};
struct PcCareerFiles {
    bool directoryPresent=false;
    std::vector<PcRacerFile> racers;
    std::vector<PcGlobalFile> global;
    std::vector<PcSaveIssue> issues;
};
CareerProfile decodePcRacerFile(const std::vector<uint8_t> &);
// The PC loader checks the version, not the Quest-owned career CRC. Preserve
// all PC bytes separately; never use this as a fallback for a corrupt Quest save.
CareerSave decodePcGlobalFile(const std::vector<uint8_t> &);
// Read-only, nonrecursive inventory. Duplicate names remain separate candidates;
// selection, merging and durable Quest commits belong to a subsequent action.
PcCareerFiles discoverPcCareerFiles(const std::string &playerDirectory);
}
