#include "strategy.hpp"
#include <sstream>

namespace bj {

static const char* kBasic =
#include "basic_table.inc"
;

const PlayTable& basicStrategy() {
    static const PlayTable t = deserialize(kBasic);
    return t;
}

// One row per state, one character (0/1) per upcard A,2..9,T.
template <class F> static void eachRow(PlayTable& t, F f) {
    for (int h = 4; h <= 21; ++h) f(t.hitHard[h]);
    for (int h = 12; h <= 21; ++h) f(t.hitSoft[h]);
    for (int h = 4; h <= 21; ++h) f(t.dblHard[h]);
    for (int h = 12; h <= 21; ++h) f(t.dblSoft[h]);
    for (int r = 0; r < 10; ++r) f(t.split[r]);
}
std::string serialize(const PlayTable& t) {
    PlayTable c = t;
    std::string s;
    eachRow(c, [&](bool* row) { for (int u = 0; u < 10; ++u) s += row[u] ? '1' : '0'; s += ' '; });
    return s;
}
PlayTable deserialize(const std::string& s) {
    PlayTable t;
    size_t i = 0;
    eachRow(t, [&](bool* row) {
        for (int u = 0; u < 10; ++u) {
            while (i < s.size() && s[i] != '0' && s[i] != '1') ++i;
            row[u] = i < s.size() && s[i++] == '1';
        }
    });
    return t;
}

std::string formatTable(const PlayTable& t) {
    std::ostringstream o;
    static const int order[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0};
    auto header = [&](const char* name) {
        o << name;
        for (int u : order) o << "  " << (u == 0 ? "A" : u == 9 ? "T" : std::string(1, char('1' + u)));
        o << "\n";
    };
    auto cell = [&](bool dbl, bool hit) { o << "  " << (dbl ? (hit ? 'D' : 'd') : hit ? 'H' : 'S'); };
    header("hard ");
    for (int h = 5; h <= 17; ++h) {
        o << (h < 10 ? "   " : "  ") << h << " ";
        for (int u : order) cell(t.dblHard[h][u], h < 17 && t.hitHard[h][u]);
        o << "\n";
    }
    header("\nsoft ");
    for (int h = 13; h <= 20; ++h) {
        o << "  A" << h - 11 << " ";
        for (int u : order) cell(t.dblSoft[h][u], t.hitSoft[h][u]);
        o << "\n";
    }
    header("\npair ");
    for (int r = 0; r < 10; ++r) {
        const char c = r == 0 ? 'A' : r == 9 ? 'T' : char('1' + r);
        o << "  " << c << c << " ";
        for (int u : order) o << "  " << (t.split[r][u] ? 'P' : '.');
        o << "\n";
    }
    o << "\nH hit, S stand, D double (else hit), d double (else stand), P split, . play the total\n";
    return o.str();
}

}  // namespace bj
