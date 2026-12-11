#include "Searcher.hpp"

#include <algorithm>
#include <vector>

namespace sjtu {
namespace {

bool Before(Position a, Position b) {
    return a.row_ < b.row_ || (a.row_ == b.row_ && a.column_ < b.column_);
}

std::optional<Position> FindLiteral(const Buffer& buffer, SearchDirection direction, Position cursor,
                                    std::string_view pattern, std::size_t count) {
    if (pattern.empty()) return std::nullopt;

    std::vector<Position> matches;
    for (std::size_t row = 0; row < buffer.GetLineCount(); ++row) {
        const std::string_view line = buffer.GetLineAt(row);
        for (auto col = line.find(pattern); col != std::string_view::npos;
             col = line.find(pattern, col + 1)) {
            matches.push_back({row, col});
        }
    }
    if (matches.empty()) return std::nullopt;

    // 跳过光标本身，环绕后仍可落回该匹配。count 只改变匹配下标。
    const auto offset = (std::max(count, std::size_t{1}) - 1) % matches.size();
    if (direction == SearchDirection::Forward) {
        const auto next = std::upper_bound(matches.begin(), matches.end(), cursor, Before);
        const auto index = static_cast<std::size_t>(next - matches.begin());
        return matches[(index + offset) % matches.size()];
    }
    const auto first_at_or_after = std::lower_bound(matches.begin(), matches.end(), cursor, Before);
    const auto index = static_cast<std::size_t>(first_at_or_after - matches.begin());
    return matches[(index + matches.size() - 1 - offset) % matches.size()];
}

constexpr std::string_view BracketPairs = "()[]{}";

struct Bracket {
    Position position;
    std::size_t type;
    bool escaped;
    std::optional<Position> quote;
};

bool ContinuesLine(std::string_view line) {
    return !line.empty() && line.back() == '\\';
}

std::size_t FirstContinuedRow(const Buffer& buffer, std::size_t row) {
    while (row > 0 && ContinuesLine(buffer.GetLineAt(row - 1))) --row;
    return row;
}

std::size_t LastContinuedRow(const Buffer& buffer, std::size_t row) {
    while (row + 1 < buffer.GetLineCount() && ContinuesLine(buffer.GetLineAt(row))) ++row;
    return row;
}

std::vector<Bracket> ScanBrackets(const Buffer& buffer, std::size_t first, std::size_t last) {
    std::vector<Bracket> brackets;
    std::optional<Position> quote;
    std::size_t quote_start = 0;
    for (auto row = first; row <= last; ++row) {
        const auto& line = buffer.GetLineAt(row);
        bool escaped = false;
        for (std::size_t col = 0; col < line.size(); ++col) {
            const char value = line[col];
            if (value == '"' && !escaped) {
                if (quote) {
                    quote.reset();
                } else {
                    quote = Position{row, col};
                    quote_start = brackets.size();
                }
            } else if (const auto type = BracketPairs.find(value); type != std::string_view::npos) {
                brackets.push_back({{row, col}, type, escaped, quote});
            }
            escaped = value == '\\' && !escaped;
        }
    }
    if (quote) {
        // 只有已经闭合的双引号才形成需要跳过的区间。
        for (auto i = quote_start; i < brackets.size(); ++i) brackets[i].quote.reset();
    }
    return brackets;
}

} // namespace

Position Searcher::Find(const Buffer& buffer, SearchDirection dir, const Position& cursor,
                        std::string_view str) {
    return Find(buffer, dir, cursor, str, 1).value_or(cursor);
}

std::optional<Position> Searcher::Find(const Buffer& buffer, SearchDirection dir,
                                      const Position& cursor, std::string_view str, std::size_t count) {
    if (!str.empty()) last_pattern_.assign(str);
    if (last_pattern_.empty()) return std::nullopt;
    last_direction_ = dir;
    return FindLiteral(buffer, dir, cursor, last_pattern_, count);
}

std::optional<Position> Searcher::Repeat(const Buffer& buffer, const Position& cursor, bool opposite,
                                        std::size_t count) const {
    auto direction = last_direction_;
    if (opposite) {
        direction = direction == SearchDirection::Forward ? SearchDirection::Backward
                                                          : SearchDirection::Forward;
    }
    return FindLiteral(buffer, direction, cursor, last_pattern_, count);
}

std::optional<Position> Searcher::FindMatchingBracket(const Buffer& buffer, Position cursor) {
    auto first = FirstContinuedRow(buffer, cursor.row_);
    auto last = LastContinuedRow(buffer, cursor.row_);
    auto brackets = ScanBrackets(buffer, first, last);
    const auto candidate = std::lower_bound(brackets.begin(), brackets.end(), cursor,
        [](const Bracket& bracket, Position pos) { return Before(bracket.position, pos); });
    if (candidate == brackets.end() || candidate->position.row_ != cursor.row_) return std::nullopt;

    const Bracket origin = *candidate;
    const bool forward = origin.type % 2 == 0;
    const auto opposite = forward ? origin.type + 1 : origin.type - 1;
    std::size_t depth = 0;
    const auto match = [&](auto current, auto end) -> std::optional<Position> {
        for (; current != end; ++current) {
            const auto& bracket = *current;
            const bool passed_origin = forward ? Before(origin.position, bracket.position)
                                               : Before(bracket.position, origin.position);
            if (!passed_origin || bracket.escaped != origin.escaped ||
                (bracket.quote && !(bracket.quote == origin.quote))) {
                continue;
            }
            if (bracket.type == origin.type) {
                ++depth;
            } else if (bracket.type == opposite) {
                if (depth == 0) return bracket.position;
                --depth;
            }
        }
        return std::nullopt;
    };

    while (true) {
        if (forward) {
            if (const auto pos = match(brackets.cbegin(), brackets.cend())) return pos;
            if (last + 1 == buffer.GetLineCount()) break;
            first = last + 1;
            last = LastContinuedRow(buffer, first);
        } else {
            if (const auto pos = match(brackets.crbegin(), brackets.crend())) return pos;
            if (first == 0) break;
            last = first - 1;
            first = FirstContinuedRow(buffer, last);
        }
        brackets = ScanBrackets(buffer, first, last);
    }
    return std::nullopt;
}

} // namespace sjtu
