// Street dressing at runtime (World art, WLD-10). A game by Apoth/TP.
#include "ItsHistoryWorld/Dressing.h"

#include <cstddef>

namespace ihw {
namespace {

const char* const kLayerNames[] = {"surface", "lighting", "utility", "traffic", "transit",
                                   "furniture", "parking", "clutter", "lot", "trees"};

// Fields of one line split on tabs (no copies of the text kept).
struct Fields {
    std::vector<std::string> f;
};

void splitTabs(const std::string& line, Fields& out) {
    out.f.clear();
    size_t start = 0;
    for (;;) {
        const size_t tab = line.find('\t', start);
        if (tab == std::string::npos) {
            out.f.push_back(line.substr(start));
            return;
        }
        out.f.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
}

// Plain decimal ("-12.5", "3", "0.052"): no exponent, no locale. Deterministic on every compiler.
bool parseNumber(const std::string& s, double& out) {
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        ++i;
    }
    double whole = 0.0, frac = 0.0, scale = 1.0;
    bool digits = false;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        whole = whole * 10.0 + double(s[i] - '0');
        digits = true;
        ++i;
    }
    if (i < s.size() && s[i] == '.') {
        ++i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
            frac = frac * 10.0 + double(s[i] - '0');
            scale *= 10.0;
            digits = true;
            ++i;
        }
    }
    if (!digits || i != s.size()) return false;
    const double v = whole + frac / scale;
    out = neg ? -v : v;
    return true;
}

bool parseFloat(const std::string& s, float& out) {
    double d = 0.0;
    if (!parseNumber(s, d)) return false;
    out = float(d);
    return true;
}

bool parseIndex(const std::string& s, uint32_t limit, uint32_t& out) {
    if (s.empty() || s.size() > 9) return false;
    uint32_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10u + uint32_t(c - '0');
    }
    if (v >= limit) return false;
    out = v;
    return true;
}

bool parseBandEnd(const std::string& s, bool& has, float& v) {
    if (s == "-") {
        has = false;
        return true;
    }
    has = true;
    return parseFloat(s, v);
}

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

} // namespace

uint32_t layerBit(const std::string& name) {
    for (uint32_t i = 0; i < sizeof(kLayerNames) / sizeof(kLayerNames[0]); ++i) {
        if (name == kLayerNames[i]) return 1u << i;
    }
    return 0u;
}

bool parse(const std::string& text, Dressing& out, std::string& error) {
    out = Dressing{};
    Fields fl;
    size_t pos = 0;
    int lineNo = 0;
    bool sawSchema = false;
    auto fail = [&](const char* what) {
        error = "dressing line " + std::to_string(lineNo) + ": " + what;
        return false;
    };
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();   // a CRLF checkout
        if (line.empty()) continue;
        splitTabs(line, fl);
        const std::vector<std::string>& f = fl.f;
        if (line[0] == '#') {
            if (lineNo == 1) {
                if (f[0] != "# ITH dressing 1") return fail("not an 'ITH dressing 1' file");
                sawSchema = true;
            } else if (f.size() >= 8 && f[0] == "# scope") {
                out.scope = f[1];
                if (!parseFloat(f[5], out.previewUpkeep) || !parseFloat(f[7], out.previewLotWear))
                    return fail("bad preview state");
            }
            continue;
        }
        if (!sawSchema) return fail("missing '# ITH dressing 1' header");
        if (f[0] == "mesh") {
            if (f.size() != 4) return fail("mesh: want 4 fields");
            uint32_t i = 0;
            if (!parseIndex(f[1], uint32_t(out.meshes.size()) + 1u, i) || i != out.meshes.size())
                return fail("mesh: indices must count up from 0");
            Mesh m;
            m.name = f[2];
            m.layer = layerBit(f[3]);
            if (m.name.empty() || m.layer == 0u) return fail("mesh: empty name or unknown layer");
            out.meshes.push_back(m);
        } else if (f[0] == "lot") {
            if (f.size() != 3) return fail("lot: want 3 fields");
            uint32_t i = 0;
            if (!parseIndex(f[1], uint32_t(out.lots.size()) + 1u, i) || i != out.lots.size())
                return fail("lot: indices must count up from 0");
            out.lots.push_back(f[2]);
        } else if (f[0] == "p") {
            if (f.size() != 19) return fail("p: want 19 fields");
            Placement p;
            if (!parseIndex(f[1], uint32_t(out.meshes.size()), p.mesh)) return fail("p: unknown mesh index");
            float* dst[12] = {&p.location[0], &p.location[1], &p.location[2], &p.rotation[0], &p.rotation[1],
                              &p.rotation[2], &p.scale[0], &p.scale[1], &p.scale[2], &p.wearBias, &p.tint,
                              &p.failsBelow};
            for (int k = 0; k < 12; ++k) {
                if (!parseFloat(f[size_t(2 + k)], *dst[k])) return fail("p: bad number");
            }
            if (!parseBandEnd(f[14], p.upkeep.hasLo, p.upkeep.lo) || !parseBandEnd(f[15], p.upkeep.hasHi, p.upkeep.hi) ||
                !parseBandEnd(f[16], p.lotWear.hasLo, p.lotWear.lo) || !parseBandEnd(f[17], p.lotWear.hasHi, p.lotWear.hi))
                return fail("p: bad band");
            if (f[18] == "-") {
                p.lot = -1;
            } else {
                uint32_t li = 0;
                if (!parseIndex(f[18], uint32_t(out.lots.size()), li)) return fail("p: unknown lot index");
                p.lot = int32_t(li);
            }
            out.placements.push_back(p);
        } else {
            return fail("unknown record");
        }
    }
    if (!sawSchema) {
        error = "dressing: empty file";
        return false;
    }
    return true;
}

bool visible(const Placement& p, float upkeep, float lotWear) {
    return p.upkeep.contains(upkeep) && (p.lot < 0 || p.lotWear.contains(lotWear));
}

float instanceWear(const Dressing& d, const Placement& p, float upkeep) {
    if (p.mesh < d.meshes.size() && d.meshes[p.mesh].layer == kTrees) return p.wearBias;
    return clamp01((1.f - clamp01(upkeep)) * kTownWearGain + p.wearBias);
}

std::vector<std::vector<uint32_t>> select(const Dressing& d, float upkeep, const std::vector<float>& lotWear,
                                          uint32_t layers) {
    std::vector<std::vector<uint32_t>> out(d.meshes.size());
    for (size_t i = 0; i < d.placements.size(); ++i) {
        const Placement& p = d.placements[i];
        if ((d.meshes[p.mesh].layer & layers) == 0u) continue;
        float w = d.previewLotWear;
        if (p.lot >= 0 && size_t(p.lot) < lotWear.size() && lotWear[size_t(p.lot)] >= 0.f) w = lotWear[size_t(p.lot)];
        if (visible(p, upkeep, w)) out[p.mesh].push_back(uint32_t(i));
    }
    return out;
}

} // namespace ihw
