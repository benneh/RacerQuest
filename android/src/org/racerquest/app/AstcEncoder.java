// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

/**
 * Small ASTC 4x4 LDR encoder for imported texture packs. It writes only three block kinds, so
 * native code can mirror a block by reordering its weights (see native/hd_textures.cpp):
 * a constant colour, an opaque colour line with 8 weight levels, and an RGBA line with 4 levels.
 * Bit layout: Khronos Data Format Specification, "ASTC Compressed Texture Image Formats".
 */
public final class AstcEncoder {
    /** Block mode: 4x4 weights, one plane, 3 bits (opaque) or 2 bits (with alpha) per weight. */
    static final int MODE_OPAQUE = 0x53, MODE_ALPHA = 0x42;
    private AstcEncoder() {}

    /** Bytes for one level whose sides are multiples of four. */
    public static int size(int width, int height) { return width / 4 * (height / 4) * 16; }

    public static void encode(int[] argb, int width, int height, byte[] out, int at) {
        int[] pixels = new int[64];
        float[] line = new float[8];
        int[] ends = new int[8], weights = new int[16];
        for (int y = 0; y < height; y += 4)
            for (int x = 0; x < width; x += 4, at += 16) {
                int first = argb[y * width + x];
                boolean flat = true, opaque = true;
                for (int i = 0; i < 16; ++i) {
                    int p = argb[(y + (i >> 2)) * width + x + (i & 3)];
                    flat &= p == first;
                    opaque &= (p >>> 24) == 255;
                    pixels[i * 4] = p >> 16 & 255;
                    pixels[i * 4 + 1] = p >> 8 & 255;
                    pixels[i * 4 + 2] = p & 255;
                    pixels[i * 4 + 3] = p >>> 24;
                }
                if (flat) constant(first, out, at);
                else block(pixels, opaque, line, ends, weights, out, at);
            }
    }

    private static void constant(int p, byte[] out, int at) {
        // Void extent with no extent coordinates, then four little-endian UNORM16 channels.
        out[at] = (byte) 0xfc; out[at + 1] = (byte) 0xfd;
        for (int i = 2; i < 8; ++i) out[at + i] = (byte) 0xff;
        int[] c = {p >> 16 & 255, p >> 8 & 255, p & 255, p >>> 24};
        for (int i = 0; i < 4; ++i) out[at + 8 + i * 2] = out[at + 9 + i * 2] = (byte) c[i];
    }

    private static int clamp(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (int) (v + .5f); }

    private static void block(int[] px, boolean opaque, float[] line, int[] ends, int[] weights,
                              byte[] out, int at) {
        final int channels = opaque ? 3 : 4, top = opaque ? 7 : 3;
        // Principal axis of the block's colours, by power iteration.
        float m0 = 0, m1 = 0, m2 = 0, m3 = 0;
        for (int i = 0; i < 64; i += 4) { m0 += px[i]; m1 += px[i + 1]; m2 += px[i + 2]; m3 += px[i + 3]; }
        m0 /= 16; m1 /= 16; m2 /= 16; m3 /= 16;
        float rr = 0, rg = 0, rb = 0, ra = 0, gg = 0, gb = 0, ga = 0, bb = 0, ba = 0, aa = 0;
        for (int i = 0; i < 64; i += 4) {
            float r = px[i] - m0, g = px[i + 1] - m1, b = px[i + 2] - m2, a = px[i + 3] - m3;
            rr += r * r; rg += r * g; rb += r * b; ra += r * a; gg += g * g;
            gb += g * b; ga += g * a; bb += b * b; ba += b * a; aa += a * a;
        }
        // Start from the channel with the widest spread, which cannot be orthogonal to the axis.
        float v0 = rr, v1 = rg, v2 = rb, v3 = ra, widest = rr;
        if (gg > widest) { widest = gg; v0 = rg; v1 = gg; v2 = gb; v3 = ga; }
        if (bb > widest) { widest = bb; v0 = rb; v1 = gb; v2 = bb; v3 = ba; }
        if (aa > widest) { v0 = ra; v1 = ga; v2 = ba; v3 = aa; }
        for (int n = 0; n < 4; ++n) {
            float a = rr * v0 + rg * v1 + rb * v2 + ra * v3, b = rg * v0 + gg * v1 + gb * v2 + ga * v3,
                  c = rb * v0 + gb * v1 + bb * v2 + ba * v3, d = ra * v0 + ga * v1 + ba * v2 + aa * v3;
            float big = Math.max(Math.max(Math.abs(a), Math.abs(b)), Math.max(Math.abs(c), Math.abs(d)));
            if (big <= 0) break;
            v0 = a / big; v1 = b / big; v2 = c / big; v3 = d / big;
        }
        float norm = v0 * v0 + v1 * v1 + v2 * v2 + v3 * v3, low = 0, high = 0;
        for (int i = 0; i < 64; i += 4) {
            float t = ((px[i] - m0) * v0 + (px[i + 1] - m1) * v1 + (px[i + 2] - m2) * v2 + (px[i + 3] - m3) * v3) / norm;
            low = Math.min(low, t); high = Math.max(high, t);
        }
        line[0] = m0 + v0 * low; line[1] = m1 + v1 * low; line[2] = m2 + v2 * low; line[3] = m3 + v3 * low;
        line[4] = m0 + v0 * high; line[5] = m1 + v1 * high; line[6] = m2 + v2 * high; line[7] = m3 + v3 * high;
        long before = assign(px, line, ends, weights, top);
        // One least-squares pass: the best end colours for the weights just chosen.
        float ww = 0, wi = 0, ii = 0;
        for (int i = 0; i < 16; ++i) { float w = weight(weights[i], top) / 64f; ww += w * w; wi += w * (1 - w); ii += (1 - w) * (1 - w); }
        float det = ww * ii - wi * wi;
        if (det > 1e-4f) {
            float[] better = new float[8];
            for (int c = 0; c < 4; ++c) {
                float p = 0, q = 0;
                for (int i = 0; i < 16; ++i) { float w = weight(weights[i], top) / 64f; p += w * px[i * 4 + c]; q += (1 - w) * px[i * 4 + c]; }
                better[c] = (q * ww - p * wi) / det;
                better[c + 4] = (p * ii - q * wi) / det;
            }
            if (assign(px, better, ends, weights, top) > before) assign(px, line, ends, weights, top);
        }
        // Direct endpoints must not have the larger sum first: that means "blue contraction".
        if (ends[0] + ends[1] + ends[2] > ends[4] + ends[5] + ends[6]) {
            for (int c = 0; c < 4; ++c) { int t = ends[c]; ends[c] = ends[c + 4]; ends[c + 4] = t; }
            for (int i = 0; i < 16; ++i) weights[i] = top - weights[i];
        }
        long lo = opaque ? MODE_OPAQUE | 8L << 13 : MODE_ALPHA | 12L << 13, hi = 0;
        int bit = 17;
        for (int c = 0; c < channels; ++c)
            for (int e = 0; e < 2; ++e, bit += 8) {
                long value = ends[c + e * 4];
                if (bit < 64) { lo |= value << bit; if (bit > 56) hi |= value >>> (64 - bit); }
                else hi |= value << (bit - 64);
            }
        // Weights fill the block backwards from its last bit.
        int step = opaque ? 3 : 2;
        for (int i = 0; i < 16; ++i)
            for (int b = 0; b < step; ++b)
                hi |= (long) (weights[i] >> b & 1) << (63 - i * step - b);
        for (int i = 0; i < 8; ++i) { out[at + i] = (byte) (lo >>> i * 8); out[at + 8 + i] = (byte) (hi >>> i * 8); }
    }

    /** Unquantised weight, 0 to 64. */
    static int weight(int w, int top) {
        int v = top == 7 ? w << 3 | w : w << 4 | w << 2 | w;
        return v > 32 ? v + 1 : v;
    }

    private static long assign(int[] px, float[] line, int[] ends, int[] weights, int top) {
        for (int i = 0; i < 8; ++i) ends[i] = clamp(line[i]);
        int d0 = ends[4] - ends[0], d1 = ends[5] - ends[1], d2 = ends[6] - ends[2], d3 = ends[7] - ends[3];
        float scale = d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3;
        scale = scale > 0 ? top / scale : 0;
        long error = 0;
        for (int i = 0; i < 16; ++i) {
            int p = i * 4;
            float t = ((px[p] - ends[0]) * d0 + (px[p + 1] - ends[1]) * d1 + (px[p + 2] - ends[2]) * d2
                       + (px[p + 3] - ends[3]) * d3) * scale;
            int w = t <= 0 ? 0 : t >= top ? top : (int) (t + .5f), u = weight(w, top);
            weights[i] = w;
            for (int c = 0; c < 4; ++c) {
                int e = ((ends[c] * (64 - u) + ends[c + 4] * u + 32) >> 6) - px[p + c];
                error += e * e;
            }
        }
        return error;
    }

    /** Half-size level by box filter, matching the mipmaps the original textures get. */
    static int[] halve(int[] argb, int width, int height) {
        int w = width / 2, h = height / 2;
        int[] out = new int[w * h];
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int at = y * 2 * width + x * 2, a = argb[at], b = argb[at + 1], c = argb[at + width], d = argb[at + width + 1];
                int value = 0;
                for (int s = 0; s < 32; s += 8)
                    value |= ((a >>> s & 255) + (b >>> s & 255) + (c >>> s & 255) + (d >>> s & 255) + 2 >> 2) << s;
                out[y * w + x] = value;
            }
        return out;
    }
}
