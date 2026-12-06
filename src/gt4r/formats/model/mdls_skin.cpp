#include "gt4r/formats/model/mdls_skin.h"

#include "gt4r/formats/model/mdls.h"

#include "base/ee_float.h"
#include "formats/ps2/vif.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace gt4r::mdls {

namespace {

float f32_at(ByteSpan d, size_t o) {
    float f;
    std::memcpy(&f, d.data() + o, 4);
    return f;
}

std::string text_at(ByteSpan d, size_t o) {
    std::string s;
    while (o < d.size() && d[o]) s += char(d[o++]);
    return s;
}

void need(ByteSpan d, size_t at, size_t n) {
    if (at > d.size() || d.size() - at < n) throw FormatError("MDLS skin: data out of range");
}

} // namespace

std::vector<Bone> read_bones(ByteSpan d) {
    const Header h = read_header(d);
    std::vector<Bone> out;
    if (!h.bones) return out;
    const u32 table = rd32(d, 0x48);
    need(d, table, 0x50 * size_t(h.bones));
    for (u32 i = 0; i < h.bones; ++i) {
        const size_t o = table + 0x50 * size_t(i);
        Bone b;
        for (int k = 0; k < 16; ++k) b.inverse_bind.m[size_t(k)] = f32_at(d, o + 4 * size_t(k));
        b.index = rd32(d, o + 0x40);
        const u32 name = rd32(d, o + 0x44);
        if (name < d.size()) b.name = text_at(d, name);
        out.push_back(std::move(b));
    }
    return out;
}

std::vector<Symbol> read_symbols(ByteSpan d) {
    std::vector<Symbol> out;
    if (d.size() < 0x80) return out;
    const u32 count = rd16(d, 0x2A), table = rd32(d, 0x58);
    if (!count || !table) return out;
    need(d, table, 8 * size_t(count));
    for (u32 i = 0; i < count; ++i) {
        const u32 name = rd32(d, table + 8 * size_t(i));
        out.push_back({name < d.size() ? text_at(d, name) : std::string(), rd32(d, table + 8 * size_t(i) + 4)});
    }
    return out;
}

SkinBlock read_skin_block(ByteSpan d, size_t at, u32 flags) {
    SkinBlock b;
    if (flags & kShapeSkinVif) {
        // VIF-stream skin block (flags bit 0x4000, used on Online Public Beta discs):
        //   +0x00 f32 scale, u8 vertices, u8 normals' VU destination, u8[10]
        //   +0x10 u16 dma_qwc (DMA END tag), then VIF stream from +0x18 to +0x20 + dma_qwc * 16:
        //   chunks of up to 32 vertices unpacked to VU addresses 0x80 (V3-16 pos), 0x81 (V3-8
        //   normal), 0x82 (V4-5 packed 5-bit weights / 16), 0x83 (V3-8 unsigned bone matrix
        //   offsets in quadwords, 0xFF unused).
        need(d, at, 0x20);
        const float scale = f32_at(d, at);
        const u32 n = d[at + 4];
        b.dest = d[at + 5];
        const size_t qwc = rd16(d, at + 0x10);
        const size_t end = at + 0x20 + qwc * 16;
        need(d, at, end - at);
        ByteSpan pos, nrm, wts, bns;
        u32 chunk_n = 0;
        auto flush = [&] {
            if (!chunk_n) return;
            for (u32 i = 0; i < chunk_n; ++i) {
                SkinVertex v;
                v.scale = scale;
                for (int k = 0; k < 3; ++k) {
                    v.ipos[k] = s16(rd16(pos, size_t(i) * 6 + size_t(k) * 2));
                    v.pos[k] = float(v.ipos[k]) * scale;
                }
                if (nrm.size() >= size_t(chunk_n) * 3) {
                    for (int k = 0; k < 3; ++k) {
                        v.inormal[k] = std::int8_t(nrm[size_t(i) * 3 + size_t(k)]);
                        v.normal[k] = float(v.inormal[k]) / 127.0f;
                    }
                }
                if (wts.size() >= size_t(chunk_n) * 2) {
                    const u16 w = rd16(wts, size_t(i) * 2);
                    v.weights[0] = float(w & 31) / 16.0f;
                    v.weights[1] = float((w >> 5) & 31) / 16.0f;
                    v.weights[2] = float((w >> 10) & 31) / 16.0f;
                    v.weights[3] = 0.0f;
                } else {
                    v.weights[0] = 1.0f;
                }
                if (bns.size() >= size_t(chunk_n) * 3) {
                    for (int k = 0; k < 3; ++k) {
                        const u8 raw = bns[size_t(i) * 3 + size_t(k)];
                        if (raw == 0xFF) v.bones[size_t(k)] = 0, v.weights[size_t(k)] = 0.0f;
                        else v.bones[size_t(k)] = u8(raw >> 2);
                    }
                }
                b.vertices.push_back(v);
            }
            pos = nrm = wts = bns = {};
            chunk_n = 0;
        };
        for (const gt3r::ps2::VifCommand& c : gt3r::ps2::parse_vif(d.subspan(at + 0x18, end - (at + 0x18)))) {
            if (!c.is_unpack()) continue;
            const gt3r::ps2::VifUnpack u = c.unpack();
            if (u.addr == 0x80 && u.vn == 2 && u.vl == 1) {
                flush();
                pos = u.data, chunk_n = u.count;
            } else if (u.addr == 0x81 && u.vn == 2 && u.vl == 2) {
                nrm = u.data;
            } else if (u.addr == 0x82 && u.vn == 3 && u.vl == 3) {
                wts = u.data;
            } else if (u.addr == 0x83 && u.vn == 2 && u.vl == 2) {
                bns = u.data;
            }
        }
        flush();
        if (b.vertices.size() != n) throw FormatError("MDLS skin: VIF block vertex count mismatch");
        b.end = end;
        return b;
    }
    if (flags & kShapeSkinPacked) {
        // f32 scale, u8 vertices, u8 the normals' place; groups: u8 count (| 0x80: another
        // follows), u8 4, u8 bone[4], then per vertex s16 position[3] x scale, (s8 normal[3] / 127
        // when they have a place), s8 weight[4] / 127.
        need(d, at, 6);
        const float scale = f32_at(d, at);
        const u32 n = d[at + 4];
        b.dest = d[at + 5];
        const size_t stride = b.dest ? 13 : 10;
        size_t p = at + 6;
        for (bool more = true; more && b.vertices.size() < n;) {
            need(d, p, 6);
            const u32 count = d[p] & 0x7F;
            more = (d[p] & 0x80) != 0;
            std::array<u8, 4> bones{d[p + 2], d[p + 3], d[p + 4], d[p + 5]};
            p += 6;
            if (count > n - b.vertices.size()) throw FormatError("MDLS skin: group past the vertex count");
            need(d, p, stride * count);
            for (u32 i = 0; i < count; ++i, p += stride) {
                SkinVertex v;
                v.bones = bones;
                v.packed = true;
                v.scale = scale;
                for (int k = 0; k < 3; ++k) {
                    v.ipos[k] = s16(rd16(d, p + 2 * size_t(k)));
                    v.pos[k] = float(v.ipos[k]) * scale;
                }
                size_t w = p + 6;
                if (b.dest) {
                    for (int k = 0; k < 3; ++k) {
                        v.inormal[k] = std::int8_t(d[p + 6 + size_t(k)]);
                        v.normal[k] = float(v.inormal[k]) / 127.0f;
                    }
                    w = p + 9;
                }
                for (int k = 0; k < 4; ++k) {
                    v.iweight[k] = std::int8_t(d[w + size_t(k)]);
                    v.weights[size_t(k)] = float(v.iweight[k]) / 127.0f;
                }
                b.vertices.push_back(v);
            }
        }
        if (b.vertices.size() != n) throw FormatError("MDLS skin: fewer vertices than counted");
        b.end = p;
        return b;
    }
    // The float layout: u16 vertices, u16 the normals' place; groups: u16 count (| 0x8000:
    // another follows), u16 4, u8 bone[4], then per vertex f32 position[3], normal[3], weight[4].
    need(d, at, 4);
    const u32 n = rd16(d, at);
    b.dest = rd16(d, at + 2);
    size_t p = at + 4;
    for (bool more = true; more && b.vertices.size() < n;) {
        need(d, p, 8);
        const u32 count = rd16(d, p) & 0x7FFF;
        more = (rd16(d, p) & 0x8000) != 0;
        std::array<u8, 4> bones{d[p + 4], d[p + 5], d[p + 6], d[p + 7]};
        p += 8;
        if (count > n - b.vertices.size()) throw FormatError("MDLS skin: group past the vertex count");
        need(d, p, 40 * size_t(count));
        for (u32 i = 0; i < count; ++i, p += 40) {
            SkinVertex v;
            v.bones = bones;
            for (int k = 0; k < 3; ++k) v.pos[k] = f32_at(d, p + 4 * size_t(k)), v.normal[k] = f32_at(d, p + 12 + 4 * size_t(k));
            for (int k = 0; k < 4; ++k) v.weights[size_t(k)] = f32_at(d, p + 24 + 4 * size_t(k));
            b.vertices.push_back(v);
        }
    }
    if (b.vertices.size() != n) throw FormatError("MDLS skin: fewer vertices than counted");
    b.end = p;
    return b;
}

bool SkinTable::Key::operator==(const Key& o) const { return std::memcmp(w, o.w, sizeof w) == 0; }

size_t SkinTable::Hash::operator()(const Key& k) const {
    size_t h = 1469598103934665603ull;
    for (u32 x : k.w) h = (h ^ x) * 1099511628211ull;
    return h;
}

SkinTable SkinTable::of(ByteSpan d) {
    SkinTable t;
    const Header h = read_header(d);
    for (u32 s = 0; s < h.shapes; ++s) {
        const u32 so = rd32(d, h.shape_table + 4 * size_t(s));
        need(d, so, 0x10);
        const u32 flags = rd16(d, so + 8);
        if (!(flags & kShapeSkinned)) continue;
        const u32 count = rd16(d, so + 10);
        need(d, so + 0x10, 8 * size_t(count));
        for (u32 k = 0; k < count; ++k) {
            const size_t e = so + 0x10 + 8 * size_t(k);
            const size_t at = so + rd32(d, e) + size_t(rd16(d, e + 4)) * 16;
            for (const SkinVertex& v : read_skin_block(d, at, flags).vertices) {
                Key key{};
                std::memcpy(&key.w[0], v.pos, 12);
                std::memcpy(&key.w[3], v.normal, 12);
                t.map_.emplace(key, v);
            }
        }
    }
    return t;
}

const SkinVertex* SkinTable::find(const float pos[3], const float normal[3]) const {
    Key key{};
    std::memcpy(&key.w[0], pos, 12);
    std::memcpy(&key.w[3], normal, 12);
    const auto it = map_.find(key);
    return it == map_.end() ? nullptr : &it->second;
}

void blend(const SkinVertex& v, const Palette& palette, float pos[3], float normal[3]) {
    using gt3r::ee::F;
    static const gt3r::render::Mat4 kIdentity = gt3r::render::Mat4::identity();
    const gt3r::render::Mat4* m[4];
    for (int k = 0; k < 4; ++k) m[k] = v.bones[size_t(k)] < palette.size() ? &palette[v.bones[size_t(k)]] : &kIdentity;
    // Row i of the program's (row-vector) matrix is column i here: lane r of row i = at(r, i).
    auto e = [&](int k, int r, int i) { return F(m[k]->at(r, i)); };
    F w[4], p[3], n[3];
    for (int k = 0; k < 4; ++k)
        w[k] = v.packed ? gt3r::ee::int_to_f(v.iweight[k]) * F::raw(0x3C010204u) : F(v.weights[size_t(k)]);
    const F scale = v.packed ? F(v.scale) : F::raw(0x3F800000u);
    for (int i = 0; i < 3; ++i) {
        p[i] = (v.packed ? gt3r::ee::int_to_f(v.ipos[i]) : F(v.pos[i])) * scale;
        n[i] = v.packed ? gt3r::ee::int_to_f(v.inormal[i]) : F(v.normal[i]);
    }
    F a[4][3], b[4][3];
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 3; ++i) a[k][i] = n[i] * w[k], b[k][i] = p[i] * w[k];
    F N[3], P[3];
    for (int r = 0; r < 3; ++r) {
        F acc = e(0, r, 0) * a[0][0];
        F accp = e(0, r, 0) * b[0][0];
        for (int k = 0; k < 4; ++k) {
            for (int i = 0; i < 3; ++i) {
                if (k == 0 && i == 0) continue;
                acc = gt3r::ee::madd(acc, e(k, r, i), a[k][i]);
                accp = gt3r::ee::madd(accp, e(k, r, i), b[k][i]);
            }
            accp = gt3r::ee::madd(accp, e(k, r, 3), w[k]);
        }
        N[r] = acc, P[r] = accp;
    }
    const F l2 = (N[0] * N[0] + N[1] * N[1]) + N[2] * N[2];
    for (int r = 0; r < 3; ++r) pos[r] = P[r].host();
    if (l2.bits & 0x7F800000u) {
        const F q = gt3r::ee::rsqrt(F::raw(0x3F800000u), l2);
        for (int r = 0; r < 3; ++r) normal[r] = (N[r] * q).host();
    } else {
        for (int r = 0; r < 3; ++r) normal[r] = v.normal[r];
    }
}

size_t pose(const std::vector<gt3r::scene::Mesh>& bind, const SkinTable& table, const Palette& palette, std::vector<gt3r::scene::Mesh>& out) {
    using gt3r::render::Mat4;
    out = bind;
    size_t moved = 0;
    for (gt3r::scene::Mesh& m : out) {
        const Mat4 own = Mat4::from(m.transform);
        for (gt3r::scene::Vertex& v : m.vertices) {
            const SkinVertex* s = table.find(v.pos, v.normal);
            if (s) {
                blend(*s, palette, v.pos, v.normal);
                ++moved;
                continue;
            }
            float p[3], n[3];
            for (int r = 0; r < 3; ++r) {
                p[r] = own.at(r, 0) * v.pos[0] + own.at(r, 1) * v.pos[1] + own.at(r, 2) * v.pos[2] + own.at(r, 3);
                n[r] = own.at(r, 0) * v.normal[0] + own.at(r, 1) * v.normal[1] + own.at(r, 2) * v.normal[2];
            }
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int r = 0; r < 3; ++r) v.pos[r] = p[r], v.normal[r] = len > 1e-6f ? n[r] / len : v.normal[r];
        }
        m.transform = Mat4::identity().m;
    }
    return moved;
}

} // namespace gt4r::mdls
