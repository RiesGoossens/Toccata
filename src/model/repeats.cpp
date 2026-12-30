#include "model/repeats.h"

#include <algorithm>
#include <bit>

namespace toccata {
namespace {

// How often the music with these endings is played: all bars with endings that stand together count.
int passesOf(const Score& score, int bar)
{
    const std::vector<BarInfo>& info = score.barInfo;
    int first = bar;
    int last = bar;
    while (first > 0 && info[first - 1].endings && !info[first].repeatStart)
        --first;
    while (last + 1 < score.barCount() && info[last + 1].endings && !info[last + 1].repeatStart)
        ++last;
    int out = 1;
    for (int b = first; b <= last; ++b)
        out = std::max({out, int(std::bit_width(info[b].endings)), info[b].repeatEnd});
    return out;
}

} // namespace

std::vector<int> playOrder(const Score& score)
{
    const std::vector<BarInfo>& info = score.barInfo;
    const int count = score.barCount();
    const auto barWith = [&](Sign sign) {
        return int(std::ranges::find_if(info, [&](const BarInfo& i) { return i.signs & sign; }) - info.begin());
    };
    std::vector<int> out;
    Jump jumped = Jump::None;
    bool inCoda = false; // after "To Coda", repeats count again
    int start = 0;       // where a repeat goes back to
    int pass = 1;
    // Each repeat goes back at most as often as it says, and there is one jump, so this ends.
    for (int bar = 0; bar < count;) {
        const BarInfo& now = info[bar];
        const bool repeats = jumped == Jump::None || inCoda;
        if ((now.repeatStart || (bar > 0 && info[bar - 1].endings && !now.endings)) && bar != start) {
            start = bar;
            pass = 1;
        }
        const int passes = now.endings ? passesOf(score, bar) : now.repeatEnd;
        if (now.endings && !(now.endings >> ((repeats ? pass : passes) - 1) & 1)) {
            ++bar;
            continue;
        }
        out.push_back(bar);
        if (jumped != Jump::None && !inCoda) {
            const bool toCoda = jumped == Jump::DaCapoAlCoda || jumped == Jump::DalSegnoAlCoda;
            if (now.signs & Fine && !toCoda)
                break;
            if (const int coda = barWith(Coda); now.signs & ToCoda && toCoda && coda < count) {
                bar = start = coda;
                pass = 1;
                inCoda = true;
                continue;
            }
        }
        if (now.repeatEnd && repeats) {
            if (pass < passes) {
                ++pass;
                bar = start;
                continue;
            }
            if (!now.endings) {
                start = bar + 1;
                pass = 1;
            }
        }
        if (now.jump != Jump::None && jumped == Jump::None) {
            const bool toSegno = now.jump == Jump::DalSegno || now.jump == Jump::DalSegnoAlFine || now.jump == Jump::DalSegnoAlCoda;
            const int segno = barWith(Segno);
            jumped = now.jump;
            bar = toSegno && segno < count ? segno : 0;
            continue;
        }
        ++bar;
    }
    return out;
}

std::pair<int, int> barsOfEnding(const Score& score, int bar)
{
    const std::vector<BarInfo>& info = score.barInfo;
    const auto joined = [&](int left) { return info[left].endings == info[left + 1].endings && !info[left].repeatEnd && !info[left + 1].repeatStart; };
    int first = bar;
    int last = bar;
    while (first > 0 && joined(first - 1))
        --first;
    while (last + 1 < score.barCount() && joined(last))
        ++last;
    return {first, last + 1};
}

std::optional<unsigned> endingsFromText(const std::string& text)
{
    unsigned out = 0;
    int last = 0;
    bool until = false;
    for (char c : text) {
        if (c >= '1' && c <= '0' + mostEndings) {
            const int number = c - '0';
            for (int n = until ? last : number; n <= number; ++n)
                out |= 1u << (n - 1);
            if (until && number < last)
                return std::nullopt;
            last = number;
            until = false;
        } else if (c == '-' && last > 0 && !until) {
            until = true;
        } else if (c != ' ' && c != ',' && c != '.') {
            return std::nullopt;
        }
    }
    return until ? std::nullopt : std::optional(out);
}

std::string endingsText(unsigned endings)
{
    std::string out;
    for (int n = 1; n <= mostEndings; ++n) {
        if (endings >> (n - 1) & 1)
            out += (out.empty() ? "" : ", ") + std::to_string(n);
    }
    return out;
}

std::string jumpText(Jump jump)
{
    switch (jump) {
    case Jump::None: break;
    case Jump::DaCapo: return "D.C.";
    case Jump::DaCapoAlFine: return "D.C. al Fine";
    case Jump::DaCapoAlCoda: return "D.C. al Coda";
    case Jump::DalSegno: return "D.S.";
    case Jump::DalSegnoAlFine: return "D.S. al Fine";
    case Jump::DalSegnoAlCoda: return "D.S. al Coda";
    }
    return {};
}

std::string signText(Sign sign)
{
    return sign == Segno ? "Segno" : sign == Coda ? "Coda" : sign == ToCoda ? "To Coda" : "Fine";
}

} // namespace toccata
