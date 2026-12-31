#include "Renderer.hpp"
#include "TextLayout.hpp"

#include <algorithm>

namespace sjtu {

//我们在Render中保留了所有需要用到控制序列的部分逻辑,你不应该修改它们.
//啥是控制序列?它们是嵌入在文本流中的“指令”,告诉终端执行特定操作(比如移动光标、改变文字颜色、清屏或清除行内容).   
namespace {

void AppendClearedLine(std::string& frame, std::string_view contents, std::size_t width, bool newline) {
    //追加不超过width列的显示内容,再用ESC[K清除这一行余下的旧内容
    //需要换行时同时输出回车和换行,因为raw模式关闭了终端的自动输出转换
    //你在生成帧的时候生成每一行都应该调用这个函数
    frame.append(contents.substr(0, width));
    // 写满一行时，终端光标仍停在末格，清除到行末会把末格一起擦掉。
    if (contents.size() < width) frame += "\x1b[K";
    if (newline) {
        frame += "\r\n";
    }
}

std::string CursorSequence(std::size_t row, std::size_t column) {
    //生成定位光标的ANSI转义序列,这里接收的行列都从1开始
    return "\x1b[" + std::to_string(row) + ';' + std::to_string(column) + 'H';
}

std::string FormatLineNumber(const Window& window, std::size_t row, std::size_t width) {
    const auto cursor_row = window.GetCursor().row_;
    const bool relative = window.ShowsRelativeNumber();
    const bool left_aligned = relative && window.ShowsNumber() && row == cursor_row;
    const auto distance = std::max(row, cursor_row) - std::min(row, cursor_row);
    auto number = std::to_string(relative && !left_aligned ? distance : row + 1);

    const auto field_width = width - 1;
    if (number.size() > field_width) {
        number.erase(0, number.size() - field_width);
    }
    if (left_aligned) {
        number.resize(width, ' ');
    } else {
        number.insert(0, field_width - number.size(), ' ');
        number += ' ';
    }
    return number;
}

}

std::string Renderer::Render(const Buffer& buffer, const Window& window, const RenderState& state) const {
    //1. 隐藏光标并回到屏幕左上角,开始拼接新的一帧(一帧就是一个长string)
    //2. 按视口逐行取Buffer内容,展开Tab后再横向截取;超出文件的行显示~
    //3. 绘制底部一行,优先显示命令行,其次是提示信息,最后是Insert模式标记
    //4. 根据当前模式计算光标的屏幕位置,追加定位序列并重新显示光标
    //你应该区分我们的Cursor光标(它代表当前用户在修改文件的哪个位置)和终端显示的白色亮条,白色亮条在屏幕中的位置是由光标位置和视口位置计算的
    auto& viewport = window.GetViewport();
    auto& cursor = window.GetCursor();
    const auto width = viewport.columns_;
    const auto number_width = window.GetLineNumberWidth(buffer);
    const auto text_width = width - number_width;

    std::string frame;
    frame.reserve((viewport.rows_ + 1) * (width + 8));
    frame += "\x1b[?25l";
    frame += "\x1b[H";

    for (std::size_t screen_row = 0; screen_row < viewport.rows_; ++screen_row) {
        const auto row = viewport.top_ + screen_row;
        if (row < buffer.GetLineCount()) {
            if (number_width != 0) {
                frame += FormatLineNumber(window, row, number_width);
            }
            const auto expanded = ExpandForDisplay(buffer.GetLineAt(row));
            const auto left = std::min(viewport.left_, expanded.size());
            AppendClearedLine(frame, std::string_view(expanded).substr(left), text_width, true);
        }
        else{
            AppendClearedLine(frame, "~", width, true);
        }
    }

    std::string bottom;
    if (state.mode_ == Mode::CommandLine) {
        bottom = ":" + state.command_;
    } else if (state.mode_ == Mode::Search) {
        bottom = state.command_;
    } else if (!state.message_.empty()) {
        bottom = state.message_;
    } else if (state.mode_ == Mode::Insert) {
        bottom = "-- INSERT --";
    }
    AppendClearedLine(frame, bottom, width, false);
    //这里是提示3中的部分
    //我们只会在CommandMode的时候检查一下底部的命令内容,在NormalMode不会看底部,所以message你可以随意写

    std::size_t cursor_row{0};
    std::size_t cursor_column{0};

    //计算cursor_row和cursor_column即可    
    if (state.mode_ == Mode::CommandLine || state.mode_ == Mode::Search) {
        cursor_row = viewport.rows_ + 1;
        cursor_column = std::min(bottom.length() + 1, width);
    }
    else{
        cursor_row = cursor.row_ - viewport.top_ + 1;
        cursor_column = number_width + window.GetCursorDisplayColumn(buffer) - viewport.left_ + 1;
    }
    frame += CursorSequence(cursor_row, cursor_column);
    frame += "\x1b[?25h";
    return frame;
}

std::string Renderer::ExpandForDisplay(std::string_view line) {
    //从左到右扫描buffer中一整行的实际内容,并扩展到render应该输出的视图
    //你应该在Render中调用这个函数,并把函数返回的结果按照视口剪切用于Render的某些行
    size_t _col = 0;
    std::string display = "";
    for(int i = 0; i < line.length(); i++){
        if(line[i] == '\t'){
            size_t _space = NextScreenColumn(_col, '\t');
            for(int j = 0; j < _space - _col; j++)display += ' ';
            _col = _space;
        }
        else{
            display += line[i];
            _col++;
        }
    }
    return display;
}
} // namespace sjtu
