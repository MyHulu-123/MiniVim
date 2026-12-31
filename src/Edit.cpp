#include "Editor.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace sjtu {
namespace {

TextRange CharacterRange(Position a, Position b) {
    return {std::min(a, b), std::max(a, b), RangeKind::Characterwise};
}

TextRange LineRange(std::size_t first, std::size_t last) {
    return {{first, 0}, {last, 0}, RangeKind::Linewise};
}

bool IsLinewise(Motion motion, bool has_count) {
    return motion == Motion::Up || motion == Motion::Down || motion == Motion::First_Line ||
           motion == Motion::Last_line || (motion == Motion::MatchBracket && has_count);
}

bool IsInclusive(Motion motion) {
    return motion == Motion::Line_End || motion == Motion::Next_Word_End ||
           motion == Motion::Next_WORD_End || motion == Motion::Pre_Word_End ||
           motion == Motion::Pre_WORD_End || motion == Motion::MatchBracket ||
           motion == Motion::FindForward || motion == Motion::TillForward;
}

std::optional<CharTypeForWord> WordTypeAt(const Buffer& buffer, Position position, bool big_word) {
    const auto& line = buffer.GetLineAt(position.row_);
    if (position.column_ < line.size()) {
        return ClassifyWordCharacter(line[position.column_], big_word);
    }
    if (position.row_ + 1 < buffer.GetLineCount()) return CharTypeForWord::Empty;
    return std::nullopt;
}

Position AdvanceCharacter(const Buffer& buffer, Position position) {
    if (position.column_ < buffer.GetLineAt(position.row_).size()) {
        return {position.row_, position.column_ + 1};
    }
    return {position.row_ + 1, 0};
}

Position StartOfWordRun(const Buffer& buffer, Position position, bool big_word) {
    const auto kind = WordTypeAt(buffer, position, big_word);
    while (position.row_ != 0 || position.column_ != 0) {
        const Position previous = position.column_ != 0
            ? Position{position.row_, position.column_ - 1}
            : Position{position.row_ - 1, buffer.GetLineAt(position.row_ - 1).size()};
        if (WordTypeAt(buffer, previous, big_word) != kind) break;
        position = previous;
    }
    return position;
}

Position EndOfWordRun(const Buffer& buffer, Position position, bool big_word) {
    const auto kind = WordTypeAt(buffer, position, big_word);
    if (!kind) return position;
    do {
        position = AdvanceCharacter(buffer, position);
    } while (WordTypeAt(buffer, position, big_word) == kind);
    return position;
}

std::optional<TextRange> FindWordObject(const Buffer& buffer, Position cursor, bool big_word,
                                       Modifier modifier, std::size_t count) {
    const auto kind = WordTypeAt(buffer, cursor, big_word);
    if (!kind) return std::nullopt;
    auto begin = StartOfWordRun(buffer, cursor, big_word);
    auto end = begin;

    if (modifier == Modifier::Inside) {
        while (count != 0 && WordTypeAt(buffer, end, big_word)) {
            end = EndOfWordRun(buffer, end, big_word);
            --count;
        }
        return CharacterRange(begin, end);
    }

    const bool starts_on_blank = kind == CharTypeForWord::Empty;
    if (starts_on_blank) {
        end = EndOfWordRun(buffer, end, big_word);
        if (!WordTypeAt(buffer, end, big_word)) {
            if (begin.column_ == 0) return std::nullopt;
            begin = StartOfWordRun(buffer, {begin.row_, begin.column_ - 1}, big_word);
            return CharacterRange(begin, end);
        }
    }
    while (count != 0) {
        auto next_word = end;
        if (WordTypeAt(buffer, next_word, big_word) == CharTypeForWord::Empty) {
            next_word = EndOfWordRun(buffer, next_word, big_word);
        }
        if (!WordTypeAt(buffer, next_word, big_word)) break;
        end = EndOfWordRun(buffer, next_word, big_word);
        --count;
    }
    if (!starts_on_blank) {
        const auto& last_line = buffer.GetLineAt(end.row_);
        const auto first_after_word = end.column_;
        while (end.column_ < last_line.size() &&
               ClassifyWordCharacter(last_line[end.column_]) == CharTypeForWord::Empty) {
            ++end.column_;
        }
        if (end.column_ == first_after_word) {
            const auto& first_line = buffer.GetLineAt(begin.row_);
            while (begin.column_ > 0 &&
                   ClassifyWordCharacter(first_line[begin.column_ - 1]) == CharTypeForWord::Empty) {
                --begin.column_;
            }
        }
    }
    return CharacterRange(begin, end);
}

bool CoversWholeLines(const Buffer& buffer, const TextRange& range) {
    if (range.begin.row_ == range.end.row_) return false;
    const std::string_view first = buffer.GetLineAt(range.begin.row_);
    const std::string_view last = buffer.GetLineAt(range.end.row_);
    return first.substr(0, range.begin.column_).find_first_not_of(" \t") == std::string_view::npos &&
           last.substr(range.end.column_).find_first_not_of(" \t") == std::string_view::npos;
}

} // namespace

void Editor::ExecuteOperator(const EditorAction& action) {
    const auto operation = action.operator_.value();
    const auto motion = action.motion_.value();
    const auto count = action.count_.value_or(1);
    const auto cursor = window_.GetCursor();
    if (motion == Motion::WholeLine) {
        const auto end = cursor.row_ + std::min(count, buffer_.GetLineCount() - cursor.row_);
        ApplyOperator(operation, LineRange(cursor.row_, end), cursor);
        return;
    }
    if (motion == Motion::WordObject || motion == Motion::WORDObject) {
        const auto range = FindWordObject(buffer_, cursor, motion == Motion::WORDObject,
                                          action.modifier_.value(), count);
        if (range) ApplyOperator(operation, *range, cursor);
        return;
    }
    if (motion == Motion::Next_Word_Start || motion == Motion::Next_WORD_Start) {
        const auto end = window_.GetOperatorWordEnd(buffer_, count, motion == Motion::Next_WORD_Start,
                                                     operation == Operator::Change);
        ApplyOperator(operation, CharacterRange(cursor, end), cursor);
        return;
    }

    const auto target = action.char_ ? window_.FindCharacter(buffer_, motion, *action.char_, count)
                                     : window_.GetOperatorTarget(buffer_, motion, action.count_.value_or(0));
    if (!target) return;
    if (IsLinewise(motion, action.count_.has_value())) {
        const auto range = LineRange(std::min(cursor.row_, target->row_),
                                     std::max(cursor.row_, target->row_) + 1);
        ApplyOperator(operation, range, target->row_ < cursor.row_ ? *target : cursor);
        return;
    }
    auto range = CharacterRange(cursor, *target);
    if (IsInclusive(motion) && range.end.column_ < buffer_.GetLineAt(range.end.row_).size()) {
        ++range.end.column_;
    }
    ApplyOperator(operation, range, cursor);
}

void Editor::ApplySearchMatch(Position match, std::optional<Operator> operation) {
    if (operation) {
        ApplyOperator(*operation, CharacterRange(window_.GetCursor(), match), window_.GetCursor());
    } else {
        window_.SetCursor(buffer_, match, false);
    }
}

void Editor::ApplyOperator(Operator operation, TextRange range, Position yank_cursor) {
    if (operation == Operator::ShiftLeft || operation == Operator::ShiftRight) {
        ShiftIndentation(range, operation == Operator::ShiftRight);
        return;
    }
    const bool change = operation == Operator::Change;
    if (range.kind == RangeKind::Characterwise && operation == Operator::Delete &&
        CoversWholeLines(buffer_, range)) {
        range = LineRange(range.begin.row_, range.end.row_ + 1);
    }

    if (range.begin == range.end ||
        (range.kind == RangeKind::Linewise && buffer_.IsEmpty() && operation != Operator::Yank)) {
        if (change) EnterInsert(window_.GetCursor());
        return;
    }

    auto text = buffer_.CopyRange(range);
    if (operation == Operator::Yank) {
        const auto destination = range.kind == RangeKind::Linewise ? yank_cursor : range.begin;
        unnamed_register_ = RegisterContents{range.kind, std::move(text)};
        if (!(destination == window_.GetCursor())) window_.SetCursor(buffer_, destination, false);
        return;
    }

    buffer_.EraseRange(range, change);
    unnamed_register_ = RegisterContents{range.kind, std::move(text)};
    if (change) {
        EnterInsert(range.begin);
    } else {
        auto destination = range.begin;
        if (range.kind == RangeKind::Linewise) {
            destination.row_ = std::min(destination.row_, buffer_.GetLineCount() - 1);
            destination.column_ = FirstNonBlankColumn(buffer_.GetLineAt(destination.row_));
        }
        window_.SetCursor(buffer_, destination, false);
    }
}

void Editor::ShiftIndentation(const TextRange& range, bool right) {
    if (range.begin == range.end) return;
    const auto last = range.end.row_ + (range.end.column_ != 0 ? 1 : 0);
    for (auto row = range.begin.row_; row < last; ++row) {
        const auto& line = buffer_.GetLineAt(row);
        if (line.empty()) continue;
        const auto first_text = line.find_first_not_of(" \t");
        const auto indent_length = std::min(first_text, line.size());
        const auto width = BufferColumnToRenderColumn(line, indent_length);
        const auto spaces = right ? width + tabStop : width - std::min(width, tabStop);
        buffer_.ReplaceLine(row, std::string(spaces, ' ') + line.substr(indent_length));
    }
    window_.SetCursor(buffer_,
                      {range.begin.row_, FirstNonBlankColumn(buffer_.GetLineAt(range.begin.row_), " ")},
                      false);
}

void Editor::Put(bool after, std::size_t count) {
    if (!unnamed_register_) return;
    const auto& [kind, text] = *unnamed_register_;
    auto repeated = text;
    for (std::size_t i = 1; i < count; ++i) {
        if (kind == RangeKind::Linewise) {
            repeated.insert(repeated.end(), text.begin(), text.end());
        } else {
            repeated.back() += text.front();
            repeated.insert(repeated.end(), std::next(text.begin()), text.end());
        }
    }

    auto position = window_.GetCursor();
    if (kind == RangeKind::Linewise) {
        if (after) ++position.row_;
        buffer_.InsertLines(position.row_, std::move(repeated));
        position.column_ = FirstNonBlankColumn(buffer_.GetLineAt(position.row_));
        window_.SetCursor(buffer_, position, false);
        return;
    }

    if (after && !buffer_.GetLineAt(position.row_).empty()) ++position.column_;
    const auto last_column = (repeated.size() == 1 ? position.column_ : 0) + repeated.back().size();
    const Position destination{position.row_ + repeated.size() - 1, last_column == 0 ? 0 : last_column - 1};
    buffer_.InsertText(position, std::move(repeated));
    window_.SetCursor(buffer_, destination, false);
}

} // namespace sjtu
