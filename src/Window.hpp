/*
Window.hpp
Window保存光标位置和正文的可见区域,根据Buffer的行数和行长限制移动范围.
移动只改变光标和视口,文件内容的修改由Buffer完成.
*/
#ifndef MINIVIM_WINDOW_HPP
#define MINIVIM_WINDOW_HPP

#include <string_view>

#include "Buffer.hpp"
#include "Types.hpp"


namespace sjtu {

class Window {

public:
    void Resize(ScreenSize terminal_size);

    void ApplyMotion(const Buffer& buffer, Motion motion, size_t count = 0);
    std::optional<Position> GetOperatorTarget(const Buffer& buffer, Motion motion, std::size_t count) const;
    Position GetOperatorWordEnd(const Buffer& buffer, std::size_t count, bool big_word, bool change) const;
    std::optional<Position> FindCharacter(const Buffer& buffer, Motion motion, char value,
                                          std::size_t count) const;

    void EnsureCursorVisible(const Buffer& buffer);

    //allow_line_end为true时允许停在最后一个字符之后,供插入模式使用
    void SetCursor(const Buffer& buffer, Position position, bool allow_line_end);
    void ResetForBuffer(const Buffer& buffer, std::size_t row);
    const Position& GetCursor() const ;
    std::size_t GetCursorDisplayColumn(const Buffer& buffer) const;
    const Viewport& GetViewport() const ;

    void SetNumber(bool enabled) { number_ = enabled; }
    void SetRelativeNumber(bool enabled) { relative_number_ = enabled; }
    bool ShowsNumber() const { return number_; }
    bool ShowsRelativeNumber() const { return relative_number_; }
    std::size_t GetLineNumberWidth(const Buffer& buffer) const;

private:
    void MoveLeft(const Buffer& buffer, size_t count);
    void MoveRight(const Buffer& buffer, size_t count);
    void MoveUp(const Buffer& buffer, size_t count);
    void MoveDown(const Buffer& buffer, size_t count);
    void MoveNextWordStart(const Buffer& buffer, size_t count);
    void MovePreWordStart(const Buffer& buffer, size_t count);
    void MoveNextWordEnd(const Buffer& buffer, size_t count);
    void MovePreWordEnd(const Buffer& buffer, size_t count);
    void MoveNextWORDStart(const Buffer& buffer, size_t count);
    void MovePreWORDStart(const Buffer& buffer, size_t count);
    void MoveNextWORDEnd(const Buffer& buffer, size_t count);
    void MovePreWORDEnd(const Buffer& buffer, size_t count);
    void MoveLineStart();
    void MoveFirstNonBlank(const Buffer& buffer, std::string_view whitespace);
    void MoveLineEnd(const Buffer& buffer, size_t count);
    void MoveFirstLine(const Buffer& buffer, size_t count);
    void MoveLastLine(const Buffer& buffer, size_t count);
    void AlignCursorRow(const Buffer& buffer, size_t line_number, size_t screen_row);

    void RefreshCurswant(const Buffer& buffer);
    void ApplyCurswant(const Buffer& buffer);

    bool Former(const Buffer& buffer, Position& pos, bool ignoreEmptyLine, bool isWORD);
    bool Advance(const Buffer& buffer, Position& pos, bool ignoreEmptyLine, bool isWORD);

    static CharTypeForWord GetPosCharType(const Buffer& buffer, const Position& pos);

    Position cursor_{}; //Buffer中的光标位置
    Viewport viewport_{}; //正文可见区域及其滚动偏移
    size_t desired_column_{0}; //上下移动时希望保持的显示列,经过短行时也保留这个目标
    bool insertion_point_{false};
    bool number_{false};
    bool relative_number_{false};
};

} // namespace sjtu

#endif // MINIVIM_WINDOW_HPP
