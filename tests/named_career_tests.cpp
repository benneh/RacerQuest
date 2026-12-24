// SPDX-License-Identifier: AGPL-3.0-or-later
#include "named_career.hpp"
#include "racer_data.hpp"
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <sys/stat.h>
#include <unistd.h>
using namespace rq;
static void require(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
template<class F>static void rejects(F action,const char *message) {bool rejected=false;try{action();}catch(const std::exception &){rejected=true;}require(rejected,message);}
static void bytes(const std::string &path,const std::vector<uint8_t> &data) {std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char *>(data.data()),data.size());require(bool(out),"Cannot write test fixture");}
static void patch(std::vector<uint8_t> &data,size_t at,uint64_t value,unsigned count) {for(unsigned i=0;i<count;++i)data.at(at+i)=uint8_t(value>>(i*8));}
static void checksum(std::vector<uint8_t> &data) {uint64_t value=14695981039346656037ull;for(size_t i=0;i<data.size()-8;++i)value=(value^data[i])*1099511628211ull;patch(data,data.size()-8,value,8);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"named_career_tests executable ownedPcProfile scratchDirectory");
        const auto rules=readCareerRules(argv[1]);
        if(std::string(argv[2])=="--migrate-installed-copy") {
            const std::string root=argv[3],legacyPath=root+"/installed-legacy.dat",namedPath=root+"/named-migration.dat";
            auto read=[](const std::string &path){std::ifstream in(path,std::ios::binary);require(bool(in),"Missing migration fixture");return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),{});};
            const auto original=read(legacyPath);const auto old=readCareerSave(legacyPath);
            require(original==old.encode(),"Installed legacy image failed canonical CRC roundtrip");
            require(!std::filesystem::exists(namedPath),"Migration QA destination already exists");
            auto migrated=readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,0);
            const auto stored=migrated.encode();
            require(migrated.profiles().size()==4&&migrated.selectedProfile()==1&&migrated.generation()==1,"Installed copy migration lost slots/selection/generation");
            require(migrated.originalLegacy().encode()==original&&read(legacyPath)==original,"Installed copy migration changed recovery/source image");
            for(unsigned slot=0;slot<4;++slot) {
                const auto id=uint64_t(slot+1);const auto exported=migrated.exportPcProfile(id);
                require(exported.size()==84&&std::equal(exported.begin()+4,exported.end(),old.image.begin()+0x14+slot*80),"Installed profile migration changed opaque bytes");
                migrated.select(id);const auto snapshot=migrated.snapshot();auto expected=old.image;
                std::copy_n(old.image.begin()+0x14+slot*80,80,expected.begin()+0x14);std::fill_n(expected.begin()+0x14+0x3c,4,0);
                require(snapshot.runtime.image==expected&&snapshot.token.profile==id,"Installed runtime migration changed shared records/profile bytes");
            }
            require(readNamedCareerSave(namedPath).encode()==stored&&readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,0).encode()==stored,"Installed copy restart remigrated or changed persisted data");
            require(read(legacyPath)==original,"Installed copy restart rewrote legacy source");
            std::cout<<"PASS installed legacy copy:4byte-exact profiles,recovery image,all4runtime/shared-record projections,CRC roundtrip,durable restart,no source rewrite\n";return 0;
        }
        auto legacy=CareerSave::fresh(rules);
        for(unsigned slot=0;slot<4;++slot) {
            auto p=legacy.profile(slot);p.name=slot==0?"LEGACY ONE":slot==2?"":"Twin";p.money=1700+int(slot)*931;
            p.levels[slot]=uint8_t(slot+1);p.health[slot]=uint8_t(50+slot*30);p.pitDroids=uint8_t(slot+1);
            p.original[0x20]=uint8_t(91+slot);p.original[0x23]=uint8_t(31+slot);p.original[0x3c]=uint8_t(70+slot);p.original[0x4f]=uint8_t(180+slot);
            legacy.setProfile(p);
        }
        for(bool mirror:{false,true}) {
            RaceScore score;score.flags=2;score.completedLaps=3;score.totalTime=mirror?93:69;score.lapTimes=mirror?std::array<float,5>{32,31,30,0,0}:std::array<float,5>{24,23,22,0,0};
            legacy.recordRace(0,mirror,score,3,mirror?"MIRROR RECORD":"NORMAL RECORD",mirror?2:0);
        }
        const auto original=legacy.encode();auto save=NamedCareerSave::migrate(legacy,2);
        require(save.profiles().size()==4&&save.selectedProfile()==3&&save.originalLegacy().encode()==original,"Migration omitted legacy slot/backup/selection");
        for(unsigned slot=0;slot<4;++slot) {
            const auto file=save.exportPcProfile(slot+1);require(file.size()==84,"Wrong PC export size");
            require(std::equal(file.begin()+4,file.end(),legacy.image.begin()+0x14+slot*80),"Migration changed opaque original profile bytes");
            require(save.profile(slot+1).money==legacy.profile(slot).money&&save.profile(slot+1).name==legacy.profile(slot).name,"Migration lost named or unnamed progress");
        }
        const auto beforeMigration=save.encode();require(NamedCareerSave::decode(beforeMigration).encode()==beforeMigration,"Named container roundtrip changed state");
        auto snapshot=save.snapshot();require(snapshot.runtime.profile(0).money==legacy.profile(2).money&&snapshot.runtime.profile(0).name.empty(),"Selected unnamed legacy racer lost progress");
        for(unsigned i=0;i<4;++i)require(snapshot.runtime.image[0x14+0x3c+i]==0,"PC transient field was not reset");
        require(save.exportPcProfile(3)[4+0x3c]==72,"Runtime load changed archived PC bytes");
        require(snapshot.runtime.record(0,false,true).seconds==69&&snapshot.runtime.record(0,true,false).seconds==30,"Migration changed shared normal/mirror records");
        const auto other=save.exportPcProfile(1);auto p=snapshot.runtime.profile(0);p.money+=810;p.levels[6]=5;snapshot.runtime.setProfile(p);
        save.apply(snapshot.token,snapshot.runtime);require(save.profile(3).money==legacy.profile(2).money+810&&save.exportPcProfile(1)==other,"Selected save updated a different named racer");
        require(save.originalLegacy().encode()==original,"Saving new progress changed immutable legacy backup");
        rejects([&]{save.apply(snapshot.token,snapshot.runtime);},"Replayed save token accepted");
        snapshot=save.snapshot();save.select(1);rejects([&]{save.apply(snapshot.token,snapshot.runtime);},"Old selected-profile save accepted");
        auto identity=save.snapshot();save.rename(1,"RENAMED");require(save.selectedProfile()==1&&save.profile(1).money==legacy.profile(0).money,"Renaming changed identity/progress");
        rejects([&]{save.apply(identity.token,identity.runtime);},"Pre-rename save token accepted");
        rejects([&]{save.create(rules,"");},"Empty new racer name accepted");rejects([&]{save.create(rules,std::string(25,'A'));},"Overlong new racer name accepted");
        rejects([&]{save.create(rules,"rEnAmEd");},"Case-conflicting PC filename name accepted");
        for(unsigned i=0;i<12;++i)save.create(rules,"NEW RACER "+std::to_string(i));require(save.profiles().size()==16,"Named roster is still limited to four slots");
        const auto created=save.create(rules,"../literal name");save.select(created);const auto deleted=save.snapshot();save.remove(created);
        require(!save.selectedProfile(),"Removing current racer silently selected another");rejects([&]{save.snapshot();},"Removed profile remained loadable");
        rejects([&]{save.apply(deleted.token,deleted.runtime);},"Deleted-profile save accepted");const auto next=save.create(rules,"LATER");require(next>created,"Deleted profile identity was reused");
        save.select(3);const auto named=save.encode();require(NamedCareerSave::decode(named).encode()==named,"Extended named roster did not roundtrip");
        const auto pc=Bytes::read(argv[2]).data;require(pc.size()==84,"Owned PC reference not84bytes");const auto imported=save.importPcProfile(pc);
        require(save.exportPcProfile(imported)==pc,"Owned PC profile did not roundtrip byte for byte");
        rejects([&]{save.importPcProfile(pc);},"Duplicate PC import overwrote an existing racer");
        auto badPc=pc;badPc.pop_back();rejects([&]{save.importPcProfile(badPc);},"Truncated PC profile accepted");badPc=pc;badPc[0]^=1;rejects([&]{save.importPcProfile(badPc);},"Wrong PC profile magic accepted");
        auto longPc=pc;std::fill_n(longPc.begin()+4,32,'Z');const auto longId=save.importPcProfile(longPc);
        require(save.profile(longId).name==std::string(32,'Z')&&save.exportPcProfile(longId)==longPc,"Legacy32character PC name lost bytes");
        // Corruption with a valid outer checksum still must not bypass identity,
        // selection or the original shared/backup career image checksums.
        for(unsigned corruption=0;corruption<7;++corruption) {
            auto bad=named;
            if(corruption==0)bad.pop_back();
            if(corruption==1)bad[100]^=1;
            if(corruption==2){patch(bad,12,0,8);checksum(bad);}
            if(corruption==3){patch(bad,28,999999,8);checksum(bad);}
            if(corruption==4){patch(bad,40+(CareerSave::imageSize+4)*2+88,1,8);checksum(bad);}
            if(corruption==5){bad[40+8]^=1;checksum(bad);}
            if(corruption==6){bad[40+CareerSave::imageSize+4+8]^=1;checksum(bad);}
            rejects([&]{NamedCareerSave::decode(bad);},"Corrupted named career accepted");
        }
        const std::string root=argv[3];require(mkdir(root.c_str(),0700)==0,"Cannot create migration test directory");
        const auto freshPath=root+"/fresh.dat";
        auto freshRoster=readOrMigrateNamedCareerSave(freshPath,root+"/missing.dat",rules);
        require(freshRoster.profiles().size()==1&&freshRoster.selectedProfile()==freshRoster.profiles()[0].id,"Fresh roster must start with one selected racer");
        freshRoster.create(rules,"SECOND");
        writeNamedCareerSave(freshPath,freshRoster,1);
        require(readNamedCareerSave(freshPath).profiles().size()==2,"Added racer did not survive restart");
        const auto legacyPath=root+"/career.dat",namedPath=root+"/named-career.dat";writeCareerSave(legacyPath,legacy);
        require(mkdir((namedPath+".tmp").c_str(),0700)==0,"Cannot simulate failed migration write");
        rejects([&]{readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,2);},"Failed migration write reported success");
        require(Bytes::read(legacyPath).data==original&&!std::filesystem::exists(namedPath),"Failed migration modified legacy save or published incomplete data");
        require(rmdir((namedPath+".tmp").c_str())==0,"Cannot remove test write obstacle");
        auto disk=readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,2);require(disk.encode()==beforeMigration&&Bytes::read(legacyPath).data==original,"Committed migration differs from preserved source");
        const auto preserved=Bytes::read(namedPath).data;const auto initialGeneration=disk.generation();disk.rename(3,"RECOVERED");
        require(mkdir((namedPath+".tmp").c_str(),0700)==0,"Cannot simulate failed update");rejects([&]{writeNamedCareerSave(namedPath,disk,initialGeneration);},"Blocked update reported success");
        require(Bytes::read(namedPath).data==preserved&&Bytes::read(legacyPath).data==original,"Failed update damaged committed data");
        require(rmdir((namedPath+".tmp").c_str())==0,"Cannot clear update obstacle");writeNamedCareerSave(namedPath,disk,initialGeneration);
        bytes(namedPath+".tmp",{1,2,3});auto restarted=readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,0);
        require(restarted.profile(3).name=="RECOVERED"&&restarted.selectedProfile()==3&&restarted.originalLegacy().encode()==original,"Restart remigrated old data or used incomplete temporary file");
        auto changed=legacy;auto cp=changed.profile(2);cp.money=1;changed.setProfile(cp);writeCareerSave(legacyPath,changed);
        require(readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,0).profile(3).name=="RECOVERED","Existing named progress was replaced from old slot data");
        const auto healthy=Bytes::read(namedPath).data;auto corrupt=healthy;corrupt.back()^=1;bytes(namedPath,corrupt);
        rejects([&]{readOrMigrateNamedCareerSave(namedPath,legacyPath,rules,0);},"Corrupt named data silently fell back to old progress");require(Bytes::read(namedPath).data==corrupt,"Corrupt named data was overwritten");bytes(namedPath,healthy);
        rejects([&]{readOrMigrateNamedCareerSave(legacyPath,legacyPath,rules);},"Migration allowed same destination as legacy file");
        rejects([&]{readOrMigrateNamedCareerSave(root+"/./career.dat",legacyPath,rules);},"Migration allowed legacy path alias");
        auto stale=restarted;stale.rename(3,"STALE");auto current=restarted;current.rename(3,"LATEST");writeNamedCareerSave(namedPath,current,restarted.generation());
        const auto latest=Bytes::read(namedPath).data;
        rejects([&]{writeNamedCareerSave(namedPath,stale,restarted.generation());},"Old async roster writer overwrote latest disk generation");
        require(Bytes::read(namedPath).data==latest,"Stale writer changed committed bytes");
        // Both jobs start from exactly the same authoritative token. The file
        // lock and generation check must allow only one to commit.
        const auto race=current.snapshot();std::promise<void> release;const auto gate=release.get_future().share();
        auto job=[&](int money) {
            gate.wait();auto runtime=race.runtime;auto p=runtime.profile(0);p.money=money;runtime.setProfile(p);
            try{commitNamedCareerRuntime(namedPath,race.token,runtime);return true;}
            catch(const std::exception &e){if(std::string(e.what())!="Stale named racer save")throw;return false;}
        };
        auto first=std::async(std::launch::async,job,12345),second=std::async(std::launch::async,job,23456);release.set_value();
        const bool wonA=first.get(),wonB=second.get();require(wonA!=wonB,"Concurrent stale save jobs did not produce exactly one winner");
        current=readNamedCareerSave(namedPath);require(current.profile(3).money==(wonA?12345:23456)&&current.originalLegacy().encode()==original,"Concurrent commit lost progress or recovery image");
        const auto currentToken=current.snapshot();current.select(1);writeNamedCareerSave(namedPath,current,currentToken.token.generation);
        rejects([&]{commitNamedCareerRuntime(namedPath,currentToken.token,currentToken.runtime);},"Old-profile async runtime commit accepted after on-disk selection changed");
        require(readNamedCareerSave(namedPath).selectedProfile()==1,"Old-profile writer changed on-disk selection");
        const auto parallelPath=root+"/concurrent-named.dat";std::promise<void> startMigration;const auto migrationGate=startMigration.get_future().share();
        auto migrate=[&]{migrationGate.wait();return readOrMigrateNamedCareerSave(parallelPath,legacyPath,rules,2);};
        auto startupA=std::async(std::launch::async,migrate),startupB=std::async(std::launch::async,migrate);startMigration.set_value();
        const auto fromA=startupA.get(),fromB=startupB.get();require(fromA.encode()==fromB.encode()&&fromA.generation()==1&&fromA.selectedProfile()==3&&fromA.originalLegacy().encode()==changed.encode(),"Concurrent startup duplicated/remigrated legacy data");
        std::cout<<"PASS four-slot byte-preserving migration including unnamed/duplicate names,immutable recovery image,shared original/mirrored records,17plus stable named identities,owned84byte PC profile roundtrip,24/32character names,stale tokens/disk generations,one-winner concurrent runtime commits,concurrent startup,checksums,atomic failure/retry/restart and idempotent migration;only temporary QA files modified\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
