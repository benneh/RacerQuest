// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include "racer_data.hpp"
#include <iostream>
using namespace rq;
static void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
// Lighting normals independently identify the exterior of the shell. The face
// retained by culling must predominantly agree with those original normals.
static void exterior(const Track &part, unsigned &triangles, bool requireShell = true) {
    double outward = 0, inward = 0;
    for (const auto &m : part.meshes) {
        if (!m.lit || m.translucent || m.visibleFaces == 3) continue;
        for (size_t i=0; i<m.indices.size(); i+=3) {
            const auto &a=m.vertices[m.indices[i]], &b=m.vertices[m.indices[i+1]],
                       &c=m.vertices[m.indices[i+2]];
            float agreement=dot(cross(b.p-a.p,c.p-a.p),a.normal+b.normal+c.normal);
            if (m.visibleFaces==2) agreement=-agreement;
            if (agreement>0) outward+=agreement; else inward-=agreement;
            ++triangles;
        }
    }
    if (!requireShell && outward+inward == 0) return; // Unlit/double-sided opponent LODs.
    check(outward+inward>0, "No oriented shell geometry checked");
    check(outward/(outward+inward)>.95, "Engine culling retains inside faces");
}
int main(int argc,char **argv) {
    try {
        check(argc==3,"pod_face_tests executable asset-directory");
        const auto block=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        const auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        unsigned triangles=0;
        for(unsigned pilot=0;pilot<23;++pilot) {
            const auto ids=readPodModelIds(argv[1],pilot);
            auto model=mergeAlternateModel(block.asset(ids.detailed,2,1),block.asset(ids.alternate,2,1),
                                          block.asset(ids.alternate,2,0));
            const auto pod=parsePodModel(model,textures);
            exterior(pod.leftEngine,triangles);
            exterior(pod.rightEngine,triangles);
            if(!pod.leftSecondaryEngine.meshes.empty()) {
                exterior(pod.leftSecondaryEngine,triangles);
                exterior(pod.rightSecondaryEngine,triangles);
            }
            const auto opponent=parseOpponentModel(block.asset(ids.opponent,2,1),textures);
            for (const auto &lod : opponent.lod)
                exterior(lod,triangles,false);
            std::cout << "PASS exterior shell pilot " << pilot << '\n';
        }
        std::cout << "PASS all 23 detailed pods and both opponent LODs; " << triangles << " shell triangles\n";
        return 0;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
