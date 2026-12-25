// Total-dependent playing strategy tables.
#pragma once
#include "core.hpp"
#include <string>

namespace bj {

enum class Act : uint8_t { Stand, Hit, Double, Split };

struct PlayTable {
    // Indexed by [player total][dealer upcard value]. Soft totals count the ace as 11.
    bool hitHard[22][10]{}, hitSoft[22][10]{};
    bool dblHard[22][10]{}, dblSoft[22][10]{};
    bool split[10][10]{};

    // House rule: a hard 17 or higher cannot be hit.
    static bool mayHit(const Hand& h) { return h.soft() ? h.total() < 21 : h.hard < 17; }

    Act decide(const Hand& h, int up, bool canDouble, bool canSplit) const {
        if (canSplit && h.pair && split[h.first][up]) return Act::Split;
        const int t = h.total();
        if (h.soft()) {
            if (canDouble && dblSoft[t][up]) return Act::Double;
            return mayHit(h) && hitSoft[t][up] ? Act::Hit : Act::Stand;
        }
        if (canDouble && dblHard[t][up]) return Act::Double;
        return mayHit(h) && hitHard[t][up] ? Act::Hit : Act::Stand;
    }
    bool operator==(const PlayTable&) const = default;
};

const PlayTable& basicStrategy();                 // optimal total-dependent table for this game
std::string formatTable(const PlayTable&);        // human-readable chart
std::string serialize(const PlayTable&);          // compact text used by basic_table.inc
PlayTable deserialize(const std::string&);

}  // namespace bj
