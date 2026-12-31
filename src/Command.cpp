#include "Command.hpp"

namespace sjtu {
namespace {

std::optional<Operator> GetOperator(char key) {
    switch (key) {
    case 'd': return Operator::Delete;
    case 'c': return Operator::Change;
    case 'y': return Operator::Yank;
    case '<': return Operator::ShiftLeft;
    case '>': return Operator::ShiftRight;
    default: return std::nullopt;
    }
}

} // namespace

EditorAction NormalModeParser::Feed(KeyEvent key) {
    if (key.code_ != KeyCode::Character) {
        if (key.code_ == KeyCode::Backspace && pending_operator_ && !pending_prefix_ && !pending_find_) {
            return GenerateMotion(Motion::Left);
        }
        Reset();
        return {};
    }

    const char value = key.value_;
    if (pending_find_) {
        if ((value >= ' ' && value <= '~') || value == '\t') {
            EditorAction action{pending_operator_ ? ActionKind::Edit : ActionKind::Move};
            action.motion_ = pending_find_;
            action.char_ = value;
            return Finish(action);
        }
        Reset();
        return {};
    }
    if (pending_prefix_) {
        if (*pending_prefix_ == 'g') {
            switch (value) {
            case 'g':
                return GenerateMotion(Motion::First_Line);
            case 'e':
                return GenerateMotion(Motion::Pre_Word_End);
            case 'E':
                return GenerateMotion(Motion::Pre_WORD_End);
            }
        } else if (*pending_prefix_ == 'z') {
            switch (value) {
            case 't':
                return GenerateMotion(Motion::AlignTop);
            case 'z':
                return GenerateMotion(Motion::AlignCenter);
            case 'b':
                return GenerateMotion(Motion::AlignBottom);
            }
        } else if (*pending_prefix_ == 'i' || *pending_prefix_ == 'a') {
            if (value == 'w' || value == 'W') {
                EditorAction action{ActionKind::Edit};
                action.motion_ = value == 'w' ? Motion::WordObject : Motion::WORDObject;
                action.modifier_ = *pending_prefix_ == 'i' ? Modifier::Inside : Modifier::Around;
                return Finish(action);
            }
        } else if (value >= 'a' && value <= 'z') {
            EditorAction action{
                *pending_prefix_ == 'm' ? ActionKind::SetMark : ActionKind::JumpToMark};
            action.char_ = value;
            return Finish(action);
        }
        Reset();
        return {};
    }

    if (value >= '0' && value <= '9' && (value != '0' || count_)) {
        const size_t digit = value - '0';
        const size_t count = count_.value_or(0);
        count_ = count > (COUNT_MAX - digit) / 10 ? COUNT_MAX : count * 10 + digit;
        return {};
    }

    if (const auto operation = GetOperator(value)) {
        if (pending_operator_ == operation) return GenerateMotion(Motion::WholeLine);
        if (pending_operator_) {
            Reset();
        } else {
            pending_operator_ = operation;
            operator_count_ = count_;
            count_.reset();
        }
        return {};
    }

    switch (value) {
    case 'h':
        return GenerateMotion(Motion::Left);
    case 'j':
        return GenerateMotion(Motion::Down);
    case 'k':
        return GenerateMotion(Motion::Up);
    case 'l':
        return GenerateMotion(Motion::Right);
    case 'w':
        return GenerateMotion(Motion::Next_Word_Start);
    case 'b':
        return GenerateMotion(Motion::Pre_Word_Start);
    case 'e':
        return GenerateMotion(Motion::Next_Word_End);
    case 'g':
        pending_prefix_ = value;
        return {};
    case 'f':
        pending_find_ = Motion::FindForward;
        return {};
    case 'F':
        pending_find_ = Motion::FindBackward;
        return {};
    case 't':
        pending_find_ = Motion::TillForward;
        return {};
    case 'T':
        pending_find_ = Motion::TillBackward;
        return {};
    case 'z':
    case 'm':
    case '`':
        if (pending_operator_) break;
        pending_prefix_ = value;
        return {};
    case 'W':
        return GenerateMotion(Motion::Next_WORD_Start);
    case 'B':
        return GenerateMotion(Motion::Pre_WORD_Start);
    case 'E':
        return GenerateMotion(Motion::Next_WORD_End);
    case '0':
        return GenerateMotion(Motion::Line_Start);
    case '^':
        return GenerateMotion(Motion::Line_First_None_Empty);
    case '$':
        return GenerateMotion(Motion::Line_End);
    case 'G':
        return GenerateMotion(Motion::Last_line);
    case '%':
        return GenerateMotion(Motion::MatchBracket);
    case 'i':
    case 'a':
        if (pending_operator_) {
            pending_prefix_ = value;
            return {};
        }
        return Finish({value == 'i' ? ActionKind::InsertBefore : ActionKind::InsertAfter});
    case ':':
        if (pending_operator_) break;
        return Finish({ActionKind::EnterCommandLine});
    case '/':
        return GenerateSearch(Search::SearchForward);
    case '?':
        return GenerateSearch(Search::SearchBackward);
    case 'n':
        return GenerateSearch(Search::SameDirection);
    case 'N':
        return GenerateSearch(Search::OppositeDirection);
    case 'x':
    case 'X':
    case 'D':
    case 'C':
    case 'Y':
    case 'p':
    case 'P':
        if (pending_operator_) break;
        switch (value) {
        case 'x': return GenerateEdit(Operator::Delete, Motion::Right);
        case 'X': return GenerateEdit(Operator::Delete, Motion::Left);
        case 'D': return GenerateEdit(Operator::Delete, Motion::Line_End);
        case 'C': return GenerateEdit(Operator::Change, Motion::Line_End);
        case 'Y': return GenerateEdit(Operator::Yank, Motion::WholeLine);
        case 'p': return Finish({ActionKind::PutAfter});
        case 'P': return Finish({ActionKind::PutBefore});
        }
        break;
    }
    Reset();
    return {};
}

EditorAction NormalModeParser::Finish(EditorAction action) {
    action.count_ = count_;
    if (operator_count_) {
        const auto count = count_.value_or(1);
        action.count_ = *operator_count_ > COUNT_MAX / count
            ? COUNT_MAX : *operator_count_ * count;
    }
    if (pending_operator_) action.operator_ = pending_operator_;
    Reset();
    return action;
}

EditorAction NormalModeParser::GenerateMotion(Motion motion) {
    EditorAction action{pending_operator_ ? ActionKind::Edit : ActionKind::Move};
    action.motion_ = motion;
    return Finish(action);
}

EditorAction NormalModeParser::GenerateEdit(Operator operation, Motion motion) {
    EditorAction action{ActionKind::Edit};
    action.operator_ = operation;
    action.motion_ = motion;
    return Finish(action);
}

EditorAction NormalModeParser::GenerateSearch(Search search) {
    EditorAction action{ActionKind::Search};
    action.search_ = search;
    return Finish(action);
}

void NormalModeParser::Reset() {
    count_.reset();
    pending_prefix_.reset();
    pending_find_.reset();
    pending_operator_.reset();
    operator_count_.reset();
}

} // namespace sjtu
