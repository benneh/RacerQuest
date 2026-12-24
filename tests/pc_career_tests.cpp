// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pc_career.hpp"
#include "named_career.hpp"
#include "racer_data.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
template<class F>static void rejects(F f,const char *message){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}require(rejected,message);}
static void write(const std::string &path,const std::vector<uint8_t> &bytes){std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());if(!out)throw std::runtime_error("Cannot write QA fixture");}
int main(int argc,char **argv) {
 try {
    require(argc==5,"pc_career_tests executable ownedProfile ownedGlobal scratch");namespace fs=std::filesystem;
    const auto profile=Bytes::read(argv[2]).data,global=Bytes::read(argv[3]).data;
    const auto decoded=decodePcRacerFile(profile);const auto data=decodePcGlobalFile(global);
    require(std::equal(global.begin()+4,global.end(),data.image.begin()),"PC global bytes changed");
    require(std::equal(profile.begin()+4,profile.end(),decoded.original.begin()),"PC racer bytes changed");
    const auto rules=readCareerRules(argv[1]);auto named=NamedCareerSave::migrate(CareerSave::fresh(rules));
    const auto id=named.importPcProfile(profile);require(named.exportPcProfile(id)==profile&&named.profile(id).name==decoded.name,"Discovered profile incompatible with named store");
    rejects([&]{named.importPcProfile(profile);},"Duplicate import replaced a racer");
    rejects([&]{CareerSave::decode(global);},"Owned PC fixture unexpectedly passes Quest CRC; update distinction fixture");
    auto changed=global;changed[4]^=0x80;require(decodePcGlobalFile(changed).image[0]==changed[4],"PC first data word was normalized");
    auto bad=global;bad[0]^=1;rejects([&]{decodePcGlobalFile(bad);},"Wrong PC global magic accepted");bad=global;bad.pop_back();rejects([&]{decodePcGlobalFile(bad);},"Partial PC global accepted");
    const std::string root=argv[4],player=root+"/player";require(fs::create_directories(player),"QA directory exists");
    write(player+"/ANAKIN.SAV",profile);write(player+"/BETA.sav",profile);write(player+"/tgfd.dat",global);
    write(player+"/broken.sav",{0,1,2});bad=profile;bad[0]^=1;write(player+"/bad-version.sav",bad);
    bad=profile;bad[4+0x41]=6;write(player+"/bad-level.sav",bad);bad=profile;bad.push_back(0);write(player+"/too-big.sav",bad);
    write(player+"/notes.txt",{1});fs::create_directory(player+"/nested");write(player+"/nested/hidden.sav",profile);
    fs::create_symlink("ANAKIN.SAV",player+"/link.sav");write(root+"/career.dat",{7,8,9});write(root+"/named-career.dat",{4,5,6});
    const auto found=discoverPcCareerFiles(player);require(found.directoryPresent&&found.racers.size()==2&&found.global.size()==1&&found.issues.size()==5,"PC inventory counts differ");
    require(found.racers[0].name=="ANAKIN.SAV"&&found.racers[1].name=="BETA.sav"&&found.racers[0].bytes==profile&&found.global[0].bytes==global,"PC order/source bytes differ");
    const auto again=discoverPcCareerFiles(player);require(again.racers.size()==2&&again.global[0].bytes==global&&again.issues.size()==5,"Discovery changed on repeat");
    require(Bytes::read(root+"/career.dat").data==std::vector<uint8_t>({7,8,9})&&Bytes::read(root+"/named-career.dat").data==std::vector<uint8_t>({4,5,6}),"Discovery changed Quest saves");
    require(Bytes::read(argv[2]).data==profile&&Bytes::read(argv[3]).data==global&&Bytes::read(player+"/tgfd.dat").data==global,"Discovery changed PC source files");
    const auto absent=discoverPcCareerFiles(root+"/absent");require(!absent.directoryPresent&&absent.racers.empty()&&absent.issues.empty(),"Missing optional PC folder failed");
    fs::create_directory(root+"/empty");const auto empty=discoverPcCareerFiles(root+"/empty");require(empty.directoryPresent&&empty.racers.empty()&&empty.global.empty(),"Empty PC folder invented racers");
    write(player+"/tgfd.dat",{1,2,3});require(discoverPcCareerFiles(player).global.empty(),"Invalid PC global entered inventory");
    require(CareerSave::decode(CareerSave::fresh(rules).encode()).encode()==CareerSave::fresh(rules).encode(),"Quest CRC validation changed");
    std::cout<<"PASS owned84byte racer/4056bytePCglobal preservation,PC/Quest CRC separation,named profile compatibility,sorted case-insensitive discovery,duplicates,invalid sizes/versions/levels,symlink/nonrecursive/missing/empty folders,repeat discovery and unchanged Quest/source files\n";
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
