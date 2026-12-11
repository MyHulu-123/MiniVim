#ifndef MINIVIM_SEARCHER_HPP
#define MINIVIM_SEARCHER_HPP

#include <optional>
#include <string>
#include <string_view>

#include "Buffer.hpp"
#include "Types.hpp"

namespace sjtu {

class Searcher {
public:
    Position Find(const Buffer& buffer, SearchDirection dir, const Position& cursor, std::string_view str);
    std::optional<Position> Find(const Buffer& buffer, SearchDirection dir, const Position& cursor,
                                 std::string_view str, std::size_t count);
    std::optional<Position> Repeat(const Buffer& buffer, const Position& cursor, bool opposite,
                                   std::size_t count) const;
    static std::optional<Position> FindMatchingBracket(const Buffer& buffer, Position cursor);

private:
    SearchDirection last_direction_{SearchDirection::Forward};
    std::string last_pattern_;
};

}

#endif // MINIVIM_SEARCHER_HPP
