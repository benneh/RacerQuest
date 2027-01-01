// Windows host tools have no texture pack; the real loader needs POSIX mmap.
#include "hd_textures.hpp"

std::shared_ptr<HdTexture> findHdTexture(int, int, int) { return nullptr; }
