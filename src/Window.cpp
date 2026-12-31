#include "Window.hpp"
#include "Searcher.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <limits>
#include <string>

namespace sjtu {

namespace {

constexpr size_t EndOfLine = std::numeric_limits<size_t>::max();

} // namespace

void Window::Resize(ScreenSize terminal_size) {
    //底部留一行给命令或提示,其余作为正文区域;正文行数和列数都至少取1
    //修改视口即可
    viewport_.rows_ = std::max(size_t{2}, terminal_size.rows_) - 1;
    viewport_.columns_ = std::max((size_t)1, terminal_size.columns_);
}

void Window::ApplyMotion(const Buffer& buffer, Motion motion, size_t count) {
    //1. 根据方向调用对应的移动函数,Basic中每次移动一步,在Advanced中你可以改变count/添加别的case
    //2. 将行列限制在Normal模式的合法范围内(Buffer应始终至少有一行)
    //3. 调整视口,让移动后的光标可见(EnsureCursorVisible)
    switch (motion)
    {
    case Motion::Left:
        MoveLeft(buffer, count == 0 ? 1 : count);
        break;
    case Motion::Right:
        MoveRight(buffer, count == 0 ? 1 : count);
        break;
    case Motion::Up:
        MoveUp(buffer, count == 0 ? 1 : count);
        break;
    case Motion::Down:
        MoveDown(buffer, count == 0 ? 1 : count);
        break;
    case Motion::Next_Word_Start:
        MoveNextWordStart(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Pre_Word_End:
        MovePreWordEnd(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Next_Word_End:
        MoveNextWordEnd(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Pre_Word_Start:
        MovePreWordStart(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Line_Start:
        MoveLineStart();
        RefreshCurswant(buffer);
        break;
    case Motion::Line_First_None_Empty:
        MoveFirstNonBlank(buffer, " ");
        RefreshCurswant(buffer);
        break;
    case Motion::Line_End:
        MoveLineEnd(buffer, count == 0 ? 1 : count);
        break;
    case Motion::Next_WORD_Start:
        MoveNextWORDStart(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Pre_WORD_End:
        MovePreWORDEnd(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Next_WORD_End:
        MoveNextWORDEnd(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::Pre_WORD_Start:
        MovePreWORDStart(buffer, count == 0 ? 1 : count);
        RefreshCurswant(buffer);
        break;
    case Motion::First_Line:
        MoveFirstLine(buffer, count);
        RefreshCurswant(buffer);
        break;
    case Motion::Last_line:
        MoveLastLine(buffer, count);
        RefreshCurswant(buffer);
        break;
    case Motion::MatchBracket:
        if (count > 100) return;
        if (count != 0) {
            const auto lines = buffer.GetLineCount();
            // 先拆分行数，避免直接计算 lines * count。
            const auto row = (lines / 100) * count + ((lines % 100) * count + 99) / 100;
            MoveLastLine(buffer, row);
        } else if (const auto match = Searcher::FindMatchingBracket(buffer, cursor_)) {
            cursor_ = *match;
        } else {
            return;
        }
        RefreshCurswant(buffer);
        break;
    case Motion::AlignTop:
        AlignCursorRow(buffer, count, 0);
        break;
    case Motion::AlignCenter:
        AlignCursorRow(buffer, count, (viewport_.rows_ - 1) / 2);
        break;
    case Motion::AlignBottom:
        AlignCursorRow(buffer, count, viewport_.rows_ - 1);
        break;
    default:
        break;
    }
    EnsureCursorVisible(buffer);
}

std::optional<Position> Window::GetOperatorTarget(const Buffer& buffer, Motion motion,
                                                  std::size_t count) const {
    const bool at_last_line = cursor_.row_ == buffer.GetLineCount() - 1;
    if ((motion == Motion::Up && cursor_.row_ == 0) ||
        (motion == Motion::Down && at_last_line) ||
        (motion == Motion::Line_End && count > 1 && at_last_line)) {
        return std::nullopt;
    }
    if (motion == Motion::Right) {
        const auto length = buffer.GetLineAt(cursor_.row_).size();
        return Position{cursor_.row_, cursor_.column_ + std::min(count ? count : 1, length - cursor_.column_)};
    }
    if (motion == Motion::MatchBracket) {
        if (count == 0) return Searcher::FindMatchingBracket(buffer, cursor_);
        if (count > 100) return std::nullopt;
    }
    // 用副本计算已有移动的落点，保留实际光标、视口和目标列。
    auto probe = *this;
    probe.ApplyMotion(buffer, motion, count);
    return probe.GetCursor();
}

Position Window::GetOperatorWordEnd(const Buffer& buffer, std::size_t count,
                                    bool big_word, bool change) const {
    auto position = cursor_;
    const auto kind = GetPosCharType(buffer, position);
    if (change && kind != CharTypeForWord::Empty) {
        const auto& line = buffer.GetLineAt(position.row_);
        const auto word_kind = ClassifyWordCharacter(line[position.column_], big_word);
        while (position.column_ + 1 < line.size() &&
               ClassifyWordCharacter(line[position.column_ + 1], big_word) == word_kind) {
            ++position.column_;
        }
        if (count == 1) return {position.row_, position.column_ + 1};

        auto probe = *this;
        probe.cursor_ = position;
        probe.ApplyMotion(buffer, big_word ? Motion::Next_WORD_End : Motion::Next_Word_End, count - 1);
        position = probe.GetCursor();
        if (!buffer.GetLineAt(position.row_).empty()) ++position.column_;
        return position;
    }

    auto probe = *this;
    while (count > 1) {
        if (!probe.Advance(buffer, position, false, big_word)) {
            return {position.row_, buffer.GetLineAt(position.row_).size()};
        }
        --count;
    }
    const auto& line = buffer.GetLineAt(position.row_);
    if (line.empty()) {
        probe.Advance(buffer, position, false, big_word);
        return position;
    }
    // 最后一步只扫描本行。越过最后一个词时，停在换行前的插入位置。
    const auto word_kind = ClassifyWordCharacter(line[position.column_], big_word);
    while (position.column_ < line.size() &&
           ClassifyWordCharacter(line[position.column_], big_word) == word_kind) {
        ++position.column_;
    }
    while (position.column_ < line.size() &&
           ClassifyWordCharacter(line[position.column_]) == CharTypeForWord::Empty) {
        ++position.column_;
    }
    return position;
}

std::optional<Position> Window::FindCharacter(const Buffer& buffer, Motion motion, char value,
                                              std::size_t count) const {
    const auto& line = buffer.GetLineAt(cursor_.row_);
    const bool forward = motion == Motion::FindForward || motion == Motion::TillForward;
    auto column = cursor_.column_;
    for (auto remaining = std::max(count, std::size_t{1}); remaining != 0; --remaining) {
        if (!forward && column == 0) return std::nullopt;
        column = forward ? line.find(value, column + 1) : line.rfind(value, column - 1);
        if (column == std::string::npos) return std::nullopt;
    }
    if (motion == Motion::TillForward) --column;
    if (motion == Motion::TillBackward) ++column;
    return Position{cursor_.row_, column};
}

void Window::AlignCursorRow(const Buffer& buffer, size_t line_number, size_t screen_row) {
    if (line_number != 0) {
        cursor_.row_ = std::min(line_number, buffer.GetLineCount()) - 1;
        const auto length = buffer.GetLineAt(cursor_.row_).size();
        const auto last_column = length == 0 ? 0 : length - 1;
        cursor_.column_ = std::min(cursor_.column_, last_column);
    }
    viewport_.top_ = cursor_.row_ - std::min(cursor_.row_, screen_row);
}

void Window::EnsureCursorVisible(const Buffer& buffer) {
    //1. 光标高于或低于可见区域时,调整top_,使光标刚好进入区域
    //2. 把光标的字符下标换算成显示列,再用相同思路调整left_
    if(cursor_.row_ < viewport_.top_)viewport_.top_ = cursor_.row_;
    else if(cursor_.row_ > viewport_.top_ + viewport_.rows_ - 1)viewport_.top_ = cursor_.row_ - viewport_.rows_ + 1;
    const size_t _col = GetCursorDisplayColumn(buffer);
    const auto text_width = viewport_.columns_ - GetLineNumberWidth(buffer);
    if(_col < viewport_.left_)viewport_.left_ = _col;
    else if (_col - viewport_.left_ >= text_width) viewport_.left_ = _col - text_width + 1;
}

const Position& Window::GetCursor() const {
    //返回当前光标位置的只读引用
    return cursor_;
}

std::size_t Window::GetCursorDisplayColumn(const Buffer& buffer) const {
    const auto& line = buffer.GetLineAt(cursor_.row_);
    const auto column = BufferColumnToRenderColumn(line, cursor_.column_);
    // Normal 光标落在 Tab 占用的最后一格，插入点位于字符展开之前。
    if (!insertion_point_ && cursor_.column_ < line.size() && line[cursor_.column_] == '\t') {
        return NextScreenColumn(column, '\t') - 1;
    }
    return column;
}

const Viewport& Window::GetViewport() const {
    //返回当前可见区域的只读引用,供Renderer绘制
    return viewport_;
}

std::size_t Window::GetLineNumberWidth(const Buffer& buffer) const {
    if (!number_ && !relative_number_) return 0;

    const auto largest_absolute = number_ ? buffer.GetLineCount() : 0;
    const auto largest_relative = relative_number_ ? viewport_.rows_ : 0;
    const auto digits = std::to_string(std::max(largest_absolute, largest_relative)).size();
    const auto width = std::max<std::size_t>(4, digits + 1);
    // 终端窄于行号栏时，至少留一列给正文光标。
    return std::min(width, viewport_.columns_ - 1);
}

void Window::SetCursor(const Buffer& buffer, Position position, bool allow_line_end) {
    //1. 先限制行号,再根据该行长度和allow_line_end限制列号
    //2. 用新位置更新上下移动时的目标显示列
    //3. 调整视口,保证光标可见
    insertion_point_ = allow_line_end;
    cursor_.row_ = std::clamp(position.row_, (size_t)0, buffer.GetLineCount() - 1);
    if(buffer.GetLineAt(cursor_.row_).length() == 0)cursor_.column_ = 0;
    else{
        if(allow_line_end)cursor_.column_ = std::clamp(position.column_, (size_t)0, buffer.GetLineAt(cursor_.row_).length());
        else cursor_.column_ = std::clamp(position.column_, (size_t)0, buffer.GetLineAt(cursor_.row_).length() - 1);
    }
    RefreshCurswant(buffer);
    EnsureCursorVisible(buffer);
}

void Window::ResetForBuffer(const Buffer& buffer, std::size_t row) {
    const auto line_count = buffer.GetLineCount();
    insertion_point_ = false;
    cursor_ = {std::min(row, line_count - 1), 0};
    MoveFirstNonBlank(buffer, " \t");
    RefreshCurswant(buffer);

    const auto middle = (viewport_.rows_ - 1) / 2;
    const auto last_top = line_count - std::min(line_count, viewport_.rows_);
    viewport_.top_ = std::min(cursor_.row_ - std::min(cursor_.row_, middle), last_top);
    viewport_.left_ = 0;
    EnsureCursorVisible(buffer);
}

void Window::RefreshCurswant(const Buffer& buffer){
    desired_column_ = GetCursorDisplayColumn(buffer);
}

void Window::ApplyCurswant(const Buffer& buffer) {
    const auto& line = buffer.GetLineAt(cursor_.row_);
    if (line.empty()) {
        cursor_.column_ = 0;
    } else if (desired_column_ == EndOfLine) {
        cursor_.column_ = line.size() - 1;
    } else {
        cursor_.column_ = std::min(RenderColumnToBufferColumn(line, desired_column_), line.size() - 1);
    }
}

void Window::MoveLeft(const Buffer& buffer, std::size_t count) {
    //向左移动count个字符,最多到行首,并更新目标显示列
    if(buffer.GetLineAt(cursor_.row_).empty())return;
    size_t target = cursor_.column_ < count ? 0 : cursor_.column_ - count;
    if (target == cursor_.column_) return;
    cursor_.column_ = target;
    RefreshCurswant(buffer);
}

void Window::MoveRight(const Buffer& buffer, std::size_t count) {
    //向右移动count个字符,最多到最后一个字符,并更新目标显示列
    const size_t len = buffer.GetLineAt(cursor_.row_).length();
    if (len == 0) return;
    const size_t start = std::min(cursor_.column_, len - 1);
    const size_t target = start + std::min(count, len - 1 - start);
    if (target == cursor_.column_) return;
    cursor_.column_ = target;
    RefreshCurswant(buffer);
}

void Window::MoveUp(const Buffer& buffer, std::size_t count) {
    //先算目标行,最多到第一行,再将期望的显示列换算成目标行的字符下标
    //经过短行时不要更新desired_screen_column_,这样继续移动到长行时能回到原来的列
    if (cursor_.row_ == 0) return;
    cursor_.row_ -= std::min(count, cursor_.row_);
    ApplyCurswant(buffer);
}

void Window::MoveDown(const Buffer& buffer, std::size_t count) {
    const size_t remaining_rows = buffer.GetLineCount() - 1 - cursor_.row_;
    if (remaining_rows == 0) return;
    cursor_.row_ += std::min(count, remaining_rows);
    ApplyCurswant(buffer);
}

void Window::MoveNextWordStart(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    while (count > 0)
    {
        if(!Advance(buffer, p, 0, 0)){
            break;
        }
        count--;
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MoveNextWORDStart(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    while (count > 0)
    {
        if(!Advance(buffer, p, 0, 1)){
            break;
        }
        count--;
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MovePreWordStart(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    if(GetPosCharType(buffer, p) != CharTypeForWord::Empty){
        std::string_view str = buffer.GetLineAt(p.row_);
        if(p.column_ > 0 && GetPosCharType(buffer, p) == GetPosCharType(buffer, {p.row_, p.column_ - 1})){
            count--;
        }
    }
    while (count > 0)
    {
        if(!Former(buffer, p, 0, 0)){
            break;
        }
        count--;
    }
    std::string_view str = buffer.GetLineAt(p.row_);
    if(str.empty()){
        cursor_ = p;
    }
    else{
        for(;p.column_ > 0; p.column_--){
            if(GetPosCharType(buffer, p) != GetPosCharType(buffer, {p.row_, p.column_ - 1})){
                cursor_ = p;
                break;
            }
        }
        cursor_ = p;
    }
    RefreshCurswant(buffer);
}

void Window::MovePreWORDStart(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    if(GetPosCharType(buffer, p) != CharTypeForWord::Empty){
        std::string_view str = buffer.GetLineAt(p.row_);
        if(p.column_ > 0 && CharTypeForWord::Empty != GetPosCharType(buffer, {p.row_, p.column_ - 1})){
            count--;
        }
    }
    while (count > 0)
    {
        if(!Former(buffer, p, 0, 1)){
            break;
        }
        count--;
    }
    std::string_view str = buffer.GetLineAt(p.row_);
    if(str.empty()){
        cursor_ = p;
        RefreshCurswant(buffer);
        return;
    }
    for(;p.column_ > 0; p.column_--){
        if(CharTypeForWord::Empty == GetPosCharType(buffer, {p.row_, p.column_ - 1})){
            cursor_ = p;
            RefreshCurswant(buffer);
            return;
        }
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MoveNextWordEnd(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    if(GetPosCharType(buffer, p) != CharTypeForWord::Empty){
        std::string_view str = buffer.GetLineAt(p.row_);
        if(p.column_ + 1 < str.length() && GetPosCharType(buffer, p) == GetPosCharType(buffer, {p.row_, p.column_ + 1})){
            count--;
        }
    }
    while (count > 0)
    {
        if(!Advance(buffer, p, 1, 0)){
            break;
        }
        count--;
    }
    std::string_view str = buffer.GetLineAt(p.row_);
    if(str.empty()){
        cursor_ = p;
        RefreshCurswant(buffer);
        return;
    }
    for(;p.column_ + 1 < str.length(); p.column_++){
        if(GetPosCharType(buffer, p) != GetPosCharType(buffer, {p.row_, p.column_ + 1})){
            cursor_ = p;
            RefreshCurswant(buffer);
            return;
        }
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MoveNextWORDEnd(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    if(GetPosCharType(buffer, p) != CharTypeForWord::Empty){
        std::string_view str = buffer.GetLineAt(p.row_);
        if(p.column_ + 1 < str.length() && CharTypeForWord::Empty != GetPosCharType(buffer, {p.row_, p.column_ + 1})){
            count--;
        }
    }
    while (count > 0)
    {
        if(!Advance(buffer, p, 1, 1)){
            break;
        }
        count--;
    }
    std::string_view str = buffer.GetLineAt(p.row_);
    if(str.empty()){
        cursor_ = p;
        RefreshCurswant(buffer);
        return;
    }
    for(;p.column_ + 1 < str.length(); p.column_++){
        if(CharTypeForWord::Empty == GetPosCharType(buffer, {p.row_, p.column_ + 1})){
            cursor_ = p;
            RefreshCurswant(buffer);
            return;
        }
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MovePreWordEnd(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    while (count > 0)
    {
        if(!Former(buffer, p, 0, 0)){
            break;
        }
        count--;
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

void Window::MovePreWORDEnd(const Buffer& buffer, std::size_t count){
    Position p = cursor_;
    while (count > 0)
    {
        if(!Former(buffer, p, 0, 1)){
            break;
        }
        count--;
    }
    cursor_ = p;
    RefreshCurswant(buffer);
}

bool Window::Former(const Buffer& buffer, Position& pos, bool ignoreEmptyLine, bool isWORD){
    if(pos.row_ == 0 && pos.column_ == 0){
        return false;
    }
    std::string_view str = buffer.GetLineAt(pos.row_);
    CharTypeForWord charType = GetPosCharType(buffer, pos);
    if(pos.column_ == 0){
        pos.row_--;
        str = buffer.GetLineAt(pos.row_);
        if(str.empty())pos.column_ = 0;
        else pos.column_ = str.length() - 1;
        charType = CharTypeForWord::Empty;
    }
    else pos.column_--;

    while (true)
    {
        if(pos.row_ == 0 && pos.column_ == 0){
            return false;
        }
        str = buffer.GetLineAt(pos.row_);
        if(str.empty() && !ignoreEmptyLine)return true;
        CharTypeForWord newCharType = GetPosCharType(buffer, pos);
        if(!isWORD){
            if(newCharType != CharTypeForWord::Empty && newCharType != charType)return true;
        }
        else{
            if(newCharType != CharTypeForWord::Empty && charType == CharTypeForWord::Empty)return true;
        }
        
        charType = newCharType;

        if(pos.column_ == 0){
            pos.row_--;
            str = buffer.GetLineAt(pos.row_);
            if(str.empty())pos.column_ = 0;
            else pos.column_ = str.length() - 1;
            charType = CharTypeForWord::Empty;
        }
        else pos.column_--;
    }
    return false;
}

bool Window::Advance(const Buffer& buffer, Position& pos, bool ignoreEmptyLine, bool isWORD){
    if(buffer.GetLineCount() == pos.row_ + 1 && buffer.GetLastLine().length() <= pos.column_ + 1){
        return false;
    }
    std::string_view str = buffer.GetLineAt(pos.row_);
    CharTypeForWord charType = GetPosCharType(buffer, pos);
    if(buffer.GetLineAt(pos.row_).length() <= pos.column_ + 1){
        pos.row_++;
        pos.column_ = 0;
        charType = CharTypeForWord::Empty;
    }
    else pos.column_++;

    while (true)
    {
        if(buffer.GetLineCount() == pos.row_ + 1 && buffer.GetLastLine().length() <= pos.column_ + 1){
            return false;
        }
        str = buffer.GetLineAt(pos.row_);
        if(str.empty() && !ignoreEmptyLine)return true;
        CharTypeForWord newCharType = GetPosCharType(buffer, pos);
        if(!isWORD){
            if(newCharType != CharTypeForWord::Empty && newCharType != charType)return true;
        }
        else{
            if(newCharType != CharTypeForWord::Empty && charType == CharTypeForWord::Empty)return true;
        }
        
        charType = newCharType;

        if(str.length() <= pos.column_ + 1){
            pos.row_++;
            pos.column_ = 0;
            charType = CharTypeForWord::Empty;
        }
        else pos.column_++;
    }
    return false;
}

void Window::MoveLineStart(){
    cursor_.column_ = 0;
    
}

void Window::MoveFirstNonBlank(const Buffer& buffer, std::string_view whitespace) {
    cursor_.column_ = FirstNonBlankColumn(buffer.GetLineAt(cursor_.row_), whitespace);
}

void Window::MoveLineEnd(const Buffer& buffer, std::size_t count) {
    desired_column_ = EndOfLine;
    const size_t remaining_rows = buffer.GetLineCount() - 1 - cursor_.row_;
    if (remaining_rows == 0 && count > 1) return;
    cursor_.row_ += std::min(count - 1, remaining_rows);
    ApplyCurswant(buffer);
}

void Window::MoveFirstLine(const Buffer& buffer, std::size_t count){
    if(count == 0)cursor_.row_ = 0;
    else if(count > buffer.GetLineCount())cursor_.row_ = buffer.GetLineCount() - 1;
    else cursor_.row_ = count - 1;
    MoveFirstNonBlank(buffer, " \t");
}

void Window::MoveLastLine(const Buffer& buffer, std::size_t count){
    if(count == 0)cursor_.row_ = buffer.GetLineCount() - 1;
    else if(count > buffer.GetLineCount())cursor_.row_ = buffer.GetLineCount() - 1;
    else cursor_.row_ = count - 1;
    MoveFirstNonBlank(buffer, " \t");
}

CharTypeForWord Window::GetPosCharType(const Buffer& buffer, const Position& pos){
    const auto& line = buffer.GetLineAt(pos.row_);
    return pos.column_ == line.size() ? CharTypeForWord::Empty : ClassifyWordCharacter(line[pos.column_]);
}   

} // namespace sjtu

/*
./MiniVim ./f.txt
*/
