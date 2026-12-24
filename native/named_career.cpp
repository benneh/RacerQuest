// SPDX-License-Identifier: AGPL-3.0-or-later
#include "named_career.hpp"
#include "racer_data.hpp"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <unordered_set>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <share.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
namespace rq {
namespace {
constexpr size_t globalSize=CareerSave::imageSize+4,headerSize=40,maxProfiles=65535;
constexpr char magic[]{'R','Q','N','A','M','E','0','1'};
uint64_t number(const std::vector<uint8_t> &bytes,size_t at,unsigned count) {
    if(at>bytes.size()||count>bytes.size()-at)throw std::runtime_error("Truncated named career save");
    uint64_t value=0;for(unsigned n=0;n<count;++n)value|=uint64_t(bytes[at+n])<<(n*8);return value;
}
void put(std::vector<uint8_t> &bytes,uint64_t value,unsigned count) {for(unsigned n=0;n<count;++n)bytes.push_back(uint8_t(value>>(n*8)));}
uint64_t checksum(const uint8_t *bytes,size_t size) {
    uint64_t value=14695981039346656037ull;for(size_t i=0;i<size;++i)value=(value^bytes[i])*1099511628211ull;return value;
}
CareerProfile decodeProfile(const std::array<uint8_t,80> &bytes) {
    CareerSave image;std::copy(bytes.begin(),bytes.end(),image.image.begin()+0x14);return image.profile(0);
}
std::string folded(std::string name) {for(auto &ch:name)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');return name;}
class SaveLock {
    int descriptor=-1;
  public:
    explicit SaveLock(const std::string &path) {
        const auto lock=path+".lock";
#ifdef _WIN32
        if(_sopen_s(&descriptor,lock.c_str(),_O_CREAT|_O_RDWR|_O_BINARY,_SH_DENYRW,_S_IREAD|_S_IWRITE)!=0)
            throw std::runtime_error("Named career save is busy");
#else
        descriptor=open(lock.c_str(),O_CREAT|O_RDWR|O_NOFOLLOW,0600);
        if(descriptor<0)throw std::runtime_error("Cannot open named career lock");
        while(flock(descriptor,LOCK_EX)!=0)if(errno!=EINTR){close(descriptor);descriptor=-1;throw std::runtime_error("Cannot lock named career save");}
#endif
    }
    ~SaveLock() {
#ifdef _WIN32
        if(descriptor>=0)_close(descriptor);
#else
        if(descriptor>=0){flock(descriptor,LOCK_UN);close(descriptor);}
#endif
    }
    SaveLock(const SaveLock &)=delete;SaveLock &operator=(const SaveLock &)=delete;
};
}
size_t NamedCareerSave::index(uint64_t id) const {
    const auto it=std::find_if(entries.begin(),entries.end(),[&](const auto &entry){return entry.id==id;});
    if(it==entries.end())throw std::runtime_error("Named racer no longer exists");return size_t(it-entries.begin());
}
uint64_t NamedCareerSave::nextRevision() const {
    if(revision==std::numeric_limits<uint64_t>::max())throw std::runtime_error("Named career generation exhausted");return revision+1;
}
void NamedCareerSave::validate() const {
    if(entries.size()>maxProfiles||!next||!revision)throw std::runtime_error("Invalid named career header");
    std::unordered_set<uint64_t> ids;
    for(const auto &entry:entries) {
        if(!entry.id||entry.id>=next||!ids.insert(entry.id).second)throw std::runtime_error("Invalid named racer identity");decodeProfile(entry.bytes);
    }
    if(selected&&!ids.count(selected))throw std::runtime_error("Missing selected named racer");
    shared.encode();CareerSave::decode(std::vector<uint8_t>(legacy.begin(),legacy.end()));
}
NamedCareerSave NamedCareerSave::fresh(const CareerRules &rules) {
    auto result=migrate(CareerSave::fresh(rules));
    result.entries.resize(1);
    result.next=2;
    return result;
}
NamedCareerSave NamedCareerSave::migrate(const CareerSave &source,unsigned slot) {
    if(slot>=4)throw std::runtime_error("Invalid legacy racer selection");
    NamedCareerSave result;const auto original=source.encode();result.shared=source;std::copy(original.begin(),original.end(),result.legacy.begin());
    for(unsigned i=0;i<4;++i) {
        Entry entry;entry.id=i+1;std::copy_n(source.image.begin()+0x14+i*80,80,entry.bytes.begin());result.entries.push_back(entry);
    }
    result.selected=slot+1;result.next=5;result.validate();return result;
}
std::vector<uint8_t> NamedCareerSave::encode() const {
    validate();std::vector<uint8_t> bytes;bytes.reserve(headerSize+globalSize*2+entries.size()*88+8);
    bytes.insert(bytes.end(),std::begin(magic),std::end(magic));put(bytes,1,4);put(bytes,revision,8);put(bytes,next,8);put(bytes,selected,8);put(bytes,entries.size(),4);
    const auto image=shared.encode();bytes.insert(bytes.end(),image.begin(),image.end());bytes.insert(bytes.end(),legacy.begin(),legacy.end());
    for(const auto &entry:entries){put(bytes,entry.id,8);bytes.insert(bytes.end(),entry.bytes.begin(),entry.bytes.end());}
    put(bytes,checksum(bytes.data(),bytes.size()),8);return bytes;
}
NamedCareerSave NamedCareerSave::decode(const std::vector<uint8_t> &bytes) {
    if(bytes.size()<headerSize+globalSize*2+8||!std::equal(std::begin(magic),std::end(magic),bytes.begin())||number(bytes,8,4)!=1)
        throw std::runtime_error("Unsupported named career save");
    const auto count=number(bytes,36,4);
    if(count>maxProfiles||bytes.size()!=headerSize+globalSize*2+count*88+8||number(bytes,bytes.size()-8,8)!=checksum(bytes.data(),bytes.size()-8))
        throw std::runtime_error("Named career size or checksum mismatch");
    NamedCareerSave result;result.revision=number(bytes,12,8);result.next=number(bytes,20,8);result.selected=number(bytes,28,8);
    result.shared=CareerSave::decode(std::vector<uint8_t>(bytes.begin()+headerSize,bytes.begin()+headerSize+globalSize));
    std::copy_n(bytes.begin()+headerSize+globalSize,globalSize,result.legacy.begin());size_t at=headerSize+globalSize*2;
    for(unsigned i=0;i<count;++i) {Entry entry;entry.id=number(bytes,at,8);at+=8;std::copy_n(bytes.begin()+at,80,entry.bytes.begin());at+=80;result.entries.push_back(entry);}
    result.validate();return result;
}
CareerProfile NamedCareerSave::profile(uint64_t id) const {return decodeProfile(entries.at(index(id)).bytes);}
std::vector<NamedCareerProfile> NamedCareerSave::profiles() const {
    std::vector<NamedCareerProfile> result;result.reserve(entries.size());for(const auto &entry:entries)result.push_back({entry.id,decodeProfile(entry.bytes)});return result;
}
CareerSave NamedCareerSave::originalLegacy() const {return CareerSave::decode(std::vector<uint8_t>(legacy.begin(),legacy.end()));}
NamedCareerSnapshot NamedCareerSave::snapshot() const {
    if(!selected)throw std::runtime_error("Choose a racer first");NamedCareerSnapshot result;result.token={selected,revision};result.runtime=shared;
    const auto &entry=entries.at(index(selected));std::copy(entry.bytes.begin(),entry.bytes.end(),result.runtime.image.begin()+0x14);
    // Original PC LoadProfile clears only its transient32bit0x3c field.
    std::fill_n(result.runtime.image.begin()+0x14+0x3c,4,0);result.runtime.profile(0);return result;
}
CareerSave NamedCareerSave::runtime(const CareerRules &rules) const {
    if(selected)return snapshot().runtime;
    auto current=shared;current.setProfile(CareerSave::fresh(rules).profile(0));return current;
}
void NamedCareerSave::apply(const NamedCareerToken &token,const CareerSave &runtime) {
    if(token.profile!=selected||token.generation!=revision||!selected)throw std::runtime_error("Stale named racer save");
    const auto name=runtime.profile(0).name;if(name!=profile(selected).name)checkName(name,selected);
    runtime.encode();const auto generation=nextRevision();auto staged=*this;
    std::copy_n(runtime.image.begin()+0x14,80,staged.entries.at(staged.index(selected)).bytes.begin());staged.shared=runtime;staged.revision=generation;
    *this=std::move(staged);
}
void NamedCareerSave::select(uint64_t id) {index(id);if(selected==id)return;const auto generation=nextRevision();selected=id;revision=generation;}
void NamedCareerSave::checkName(const std::string &name,uint64_t except) const {
    if(name.empty()||name.size()>24||std::any_of(name.begin(),name.end(),[](unsigned char ch){return ch<32||ch>126;}))
        throw std::runtime_error("Enter a racer name of 1 to 24 characters");
    const auto key=folded(name);for(const auto &entry:entries)if(entry.id!=except&&folded(decodeProfile(entry.bytes).name)==key)
        throw std::runtime_error("A racer with that name already exists");
}
uint64_t NamedCareerSave::append(const std::array<uint8_t,80> &bytes) {
    decodeProfile(bytes);if(entries.size()>=maxProfiles||next==std::numeric_limits<uint64_t>::max())throw std::runtime_error("Named racer limit reached");
    const auto generation=nextRevision(),id=next;entries.push_back({id,bytes});++next;revision=generation;return id;
}
uint64_t NamedCareerSave::create(const CareerRules &rules,const std::string &name) {
    checkName(name);auto fresh=CareerSave::fresh(rules);auto p=fresh.profile(0);p.name=name;fresh.setProfile(p);std::array<uint8_t,80> bytes{};
    std::copy_n(fresh.image.begin()+0x14,80,bytes.begin());return append(bytes);
}
uint64_t NamedCareerSave::importPcProfile(const std::vector<uint8_t> &file) {
    if(file.size()!=84||number(file,0,4)!=0x10003)throw std::runtime_error("Unsupported PC racer profile");
    std::array<uint8_t,80> bytes{};std::copy_n(file.begin()+4,80,bytes.begin());const auto p=decodeProfile(bytes);
    // Imported files may contain32character legacy names, unlike newly typed
    // names. Retain them verbatim while rejecting a conflicting named racer.
    const auto key=folded(p.name);for(const auto &entry:entries)if(folded(decodeProfile(entry.bytes).name)==key)
        throw std::runtime_error("A racer with that name already exists");return append(bytes);
}
std::vector<uint8_t> NamedCareerSave::exportPcProfile(uint64_t id) const {
    const auto &entry=entries.at(index(id));std::vector<uint8_t> file;put(file,0x10003,4);file.insert(file.end(),entry.bytes.begin(),entry.bytes.end());return file;
}
void NamedCareerSave::rename(uint64_t id,const std::string &name) {
    const auto at=index(id);if(decodeProfile(entries[at].bytes).name==name)return;checkName(name,id);const auto generation=nextRevision();
    auto &bytes=entries[at].bytes;std::fill_n(bytes.begin(),32,0);std::copy(name.begin(),name.end(),bytes.begin());revision=generation;
}
void NamedCareerSave::remove(uint64_t id) {
    const auto at=index(id);const auto generation=nextRevision();entries.erase(entries.begin()+at);if(selected==id)selected=0;revision=generation;
}
NamedCareerSave readNamedCareerSave(const std::string &path) {
    struct stat info{};if(stat(path.c_str(),&info)!=0||info.st_size<0||uint64_t(info.st_size)>headerSize+globalSize*2+maxProfiles*88+8)
        throw std::runtime_error("Cannot read named career save");return NamedCareerSave::decode(Bytes::read(path).data);
}
static void publishNamedCareerSave(const std::string &path,const NamedCareerSave &save) {
    const auto bytes=save.encode();const auto temporary=path+".tmp";
#ifdef _WIN32
    FILE *file=std::fopen(temporary.c_str(),"wb");
#else
    const int descriptor=open(temporary.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    FILE *file=descriptor<0?nullptr:fdopen(descriptor,"wb");if(descriptor>=0&&!file)close(descriptor);
#endif
    if(!file)throw std::runtime_error("Cannot open named career temporary file");
    bool ok=std::fwrite(bytes.data(),1,bytes.size(),file)==bytes.size()&&std::fflush(file)==0;
#ifdef _WIN32
    if(ok)ok=_commit(_fileno(file))==0;
#else
    if(ok)ok=fsync(fileno(file))==0;
#endif
    ok=std::fclose(file)==0&&ok;
    if(!ok||std::rename(temporary.c_str(),path.c_str())!=0)throw std::runtime_error("Cannot commit named career; previous save preserved");
#ifndef _WIN32
    const auto slash=path.find_last_of('/');const auto parent=slash==std::string::npos?std::string("."):slash==0?std::string("/"):path.substr(0,slash);
    const int directory=open(parent.c_str(),O_RDONLY|O_DIRECTORY);if(directory<0)throw std::runtime_error("Named career committed; directory sync unavailable");
    const int result=fsync(directory);close(directory);if(result!=0)throw std::runtime_error("Named career committed; directory sync failed");
#endif
}
void writeNamedCareerSave(const std::string &path,const NamedCareerSave &save,uint64_t expectedGeneration) {
    const auto resolved=std::filesystem::weakly_canonical(path).string();SaveLock lock(resolved);
    if(!expectedGeneration) {
        struct stat info{};if(stat(resolved.c_str(),&info)==0||errno!=ENOENT)throw std::runtime_error("Named career already exists or is unavailable");
    }else {
        const auto current=readNamedCareerSave(resolved);
        if(current.generation()!=expectedGeneration)throw std::runtime_error("Stale named career transaction");
        if(current.encode()==save.encode())return;
        if(save.generation()<=expectedGeneration)throw std::runtime_error("Named career generation did not advance");
    }
    publishNamedCareerSave(resolved,save);
}
NamedCareerSave commitNamedCareerRuntime(const std::string &path,const NamedCareerToken &token,const CareerSave &runtime) {
    const auto resolved=std::filesystem::weakly_canonical(path).string();SaveLock lock(resolved);
    auto current=readNamedCareerSave(resolved);current.apply(token,runtime);publishNamedCareerSave(resolved,current);return current;
}
NamedCareerSave readOrMigrateNamedCareerSave(const std::string &path,const std::string &legacyPath,const CareerRules &rules,unsigned slot) {
    const auto resolved=std::filesystem::weakly_canonical(path).string();
    if(std::filesystem::path(resolved)==std::filesystem::weakly_canonical(legacyPath))
        throw std::runtime_error("Named and legacy career paths must differ");
    SaveLock lock(resolved);struct stat info{};if(stat(resolved.c_str(),&info)==0)return readNamedCareerSave(resolved);
    if(errno!=ENOENT)throw std::runtime_error("Cannot inspect named career save");
    auto result=std::filesystem::exists(legacyPath)?NamedCareerSave::migrate(readCareerSave(legacyPath),slot):NamedCareerSave::fresh(rules);
    publishNamedCareerSave(resolved,result);return result;
}
}
