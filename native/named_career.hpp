// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "career.hpp"
namespace rq {
struct NamedCareerToken {uint64_t profile=0,generation=0;};
struct NamedCareerSnapshot {NamedCareerToken token;CareerSave runtime;};
struct NamedCareerProfile {uint64_t id=0;CareerProfile profile;};
// One atomic container: shared records/unlocks, named80byte PC profiles, and
// an immutable copy of every byte of the original four-slot career image.
// Names never become paths. Filesystem commits lock and check the on-disk
// generation, so an older async job cannot overwrite a newer transaction.
class NamedCareerSave {
    struct Entry {uint64_t id=0;std::array<uint8_t,80> bytes{};};
    CareerSave shared;
    std::array<uint8_t,CareerSave::imageSize+4> legacy{};
    std::vector<Entry> entries;
    uint64_t selected=0,next=1,revision=1;
    NamedCareerSave()=default;
    size_t index(uint64_t id) const;
    uint64_t nextRevision() const;
    void validate() const;
    void checkName(const std::string &,uint64_t except=0) const;
    uint64_t append(const std::array<uint8_t,80> &);
  public:
    static NamedCareerSave fresh(const CareerRules &);
    static NamedCareerSave migrate(const CareerSave &,unsigned selectedLegacySlot=0);
    static NamedCareerSave decode(const std::vector<uint8_t> &);
    std::vector<uint8_t> encode() const;
    std::vector<NamedCareerProfile> profiles() const;
    CareerProfile profile(uint64_t id) const;
    uint64_t selectedProfile() const {return selected;}
    uint64_t generation() const {return revision;}
    CareerSave originalLegacy() const;
    NamedCareerSnapshot snapshot() const;
    // No selected racer still exposes current shared records/unlocks. Its
    // inert runtime slot0 is fresh; it never exposes a removed racer's data.
    CareerSave runtime(const CareerRules &) const;
    void apply(const NamedCareerToken &,const CareerSave &runtime);
    void select(uint64_t id);
    uint64_t create(const CareerRules &,const std::string &name);
    uint64_t importPcProfile(const std::vector<uint8_t> &);
    std::vector<uint8_t> exportPcProfile(uint64_t id) const;
    void rename(uint64_t id,const std::string &name);
    void remove(uint64_t id);
};
// expectedGeneration0 creates a new store only. Updates must name the
// generation they read; stale writers fail without changing committed data.
void writeNamedCareerSave(const std::string &path,const NamedCareerSave &,uint64_t expectedGeneration);
NamedCareerSave commitNamedCareerRuntime(const std::string &path,const NamedCareerToken &,const CareerSave &);
NamedCareerSave readNamedCareerSave(const std::string &path);
// Existing named data wins. Invalid named data is reported, never silently
// replaced by old progress. Migration never modifies the legacy path.
NamedCareerSave readOrMigrateNamedCareerSave(const std::string &path,const std::string &legacyPath,
    const CareerRules &,unsigned selectedLegacySlot=0);
}
