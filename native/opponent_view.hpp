#pragma once
#include <cstdint>
namespace rq {
// Single-player rigid Part model branch of retail PoddAnimateEngines (0x470ae0).
// The original deliberately hides both the root and its LOD selector during recovery.
inline bool originalOpponentVisible(uint32_t flags0) {
    return !(flags0 & 0x84000u) || !(flags0 & 0x5800u);
}
inline unsigned originalOpponentLod(int distance) { return distance < 101 ? 0u : 1u; }
// Enhancement keeps the detailed craft across the visible race. The fallback
// is intentionally very remote (roughly 1.25 km at the port's world scale),
// where a detailed pod occupies only a few pixels.
inline unsigned enhancedOpponentLod(int distance) { return distance < 0 || distance < 2500 ? 0u : 1u; }
} // namespace rq
