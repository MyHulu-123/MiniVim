#include "Command.hpp"

namespace sjtu {

EditorAction NormalModeParser::Feed(KeyEvent key) {
    if (key.code_ != KeyCode::Character) {
        Reset();
        return {};
    }

    const char value = key.value_;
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
    case 'z':
    case 'm':
    case '`':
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
        return Finish({ActionKind::InsertBefore});
    case 'a':
        return Finish({ActionKind::InsertAfter});
    case ':':
        return Finish({ActionKind::EnterCommandLine});
    case '/':
        return GenerateSearch(Search::SearchForward);
    case '?':
        return GenerateSearch(Search::SearchBackward);
    case 'n':
        return GenerateSearch(Search::SameDirection);
    case 'N':
        return GenerateSearch(Search::OppositeDirection);
    default:
        Reset();
        return {};
    }
}

EditorAction NormalModeParser::Finish(EditorAction action) {
    action.count_ = count_;
    Reset();
    return action;
}

EditorAction NormalModeParser::GenerateMotion(Motion motion) {
    EditorAction action{ActionKind::Move};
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
}

} // namespace sjtu
