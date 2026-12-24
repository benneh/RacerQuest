// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pc_career.hpp"
#include <filesystem>
#include <fstream>
#include <algorithm>
namespace rq {
namespace {
void header(const std::vector<uint8_t> &file,size_t size) {
    if(file.size()!=size||file[0]!=3||file[1]!=0||file[2]!=1||file[3]!=0)
        throw std::runtime_error("Unsupported PC save file");
}
std::string folded(std::string value) {for(char &ch:value)if(ch>='A'&&ch<='Z')ch+=32;return value;}
std::vector<uint8_t> readFile(const std::filesystem::path &path,size_t expected) {
    if(std::filesystem::file_size(path)!=expected)throw std::runtime_error("Unsupported PC save size");
    std::ifstream in(path,std::ios::binary);std::vector<uint8_t> bytes(expected);
    in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(expected));
    if(in.gcount()!=std::streamsize(expected)||in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Cannot read complete PC save");
    return bytes;
}
}
CareerProfile decodePcRacerFile(const std::vector<uint8_t> &file) {
    header(file,84);CareerSave state;
    std::copy(file.begin()+4,file.end(),state.image.begin()+0x14);return state.profile(0);
}
CareerSave decodePcGlobalFile(const std::vector<uint8_t> &file) {
    header(file,CareerSave::imageSize+4);CareerSave state;
    std::copy(file.begin()+4,file.end(),state.image.begin());
    for(unsigned slot=0;slot<4;++slot)state.profile(slot);
    return state;
}
PcCareerFiles discoverPcCareerFiles(const std::string &playerDirectory) {
    namespace fs=std::filesystem;PcCareerFiles result;
    try {
        const auto root=fs::weakly_canonical(playerDirectory);
        if(!fs::exists(root))return result;
        if(!fs::is_directory(root))throw std::runtime_error("PC player folder is not a directory");
        result.directoryPresent=true;std::vector<fs::path> paths;
        for(const auto &entry:fs::directory_iterator(root)) {
            const auto key=folded(entry.path().filename().string());
            if(key!="tgfd.dat"&&folded(entry.path().extension().string())!=".sav")continue;
            if(paths.size()>=65535)throw std::runtime_error("Too many PC save candidates");
            paths.push_back(entry.path());
        }
        std::sort(paths.begin(),paths.end(),[](const auto &a,const auto &b){
            const auto x=a.filename().string(),y=b.filename().string();const auto fx=folded(x),fy=folded(y);return fx==fy?x<y:fx<fy;
        });
        for(const auto &path:paths) {
            const auto name=path.filename().string();
            try {
                const auto status=fs::symlink_status(path);
                if(fs::is_symlink(status)||!fs::is_regular_file(status))throw std::runtime_error("PC save is not a regular file");
                if(folded(name)=="tgfd.dat") {
                    auto bytes=readFile(path,CareerSave::imageSize+4);auto state=decodePcGlobalFile(bytes);
                    result.global.push_back({name,std::move(bytes),std::move(state)});
                }else {
                    auto bytes=readFile(path,84);auto profile=decodePcRacerFile(bytes);
                    result.racers.push_back({name,std::move(bytes),std::move(profile)});
                }
            }catch(const std::exception &e){result.issues.push_back({name,e.what()});}
        }
    }catch(const std::exception &e){result.racers.clear();result.global.clear();result.issues.push_back({"",e.what()});}
    return result;
}
}
