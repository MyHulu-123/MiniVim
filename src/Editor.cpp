#include "Editor.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <string_view>
#include <system_error>

//以下提示均可用于Basic部分的实现,部分函数在Advanced部分中需要修改
//在该文件中,有些函数我们完整保留了正确的实现,有些函数去掉了一些,其余的完全需要你自己填写
namespace sjtu {

namespace {
//匿名namespace,提供了只给当前文件使用的辅助函数

std::string Trim(std::string value) {
    //去掉字符串两端的空白,保留中间的内容;全部是空白时返回空字符串
    //你可以分别从两端找到第一个非空白字符,注意反向迭代器转回正向迭代器时的边界
    size_t i = 0;
    while (i < value.size() && std::isspace(value[i]))
    {
        i++;
    }
    value.erase(0,i);
    size_t j = value.size();
    while (j > 0 && std::isspace(value[j-1]))
    {
        j--;
    }
    value.erase(j);
    return value;
}
std::vector<std::string> Split(std::string value){
    //将命令行按照空格和Tab拆分
    std::vector<std::string> out;
    size_t i = 0, n = value.size();
    while (i < n) {
        // 跳过空格和 tab
        while (i < n && (value[i] == ' ' || value[i] == '\t')) ++i;
        size_t j = i;
        // 找到下一个空格或 tab
        while (j < n && value[j] != ' ' && value[j] != '\t') ++j;

        if (i < j) {
            out.emplace_back(value.substr(i, j - i));
        }
        i = j;
    }
    return out;
}
//判断是否为ASCII可打印字符,Tab由插入模式另外处理
bool IsPrintable(char value) { return value >= ' ' && value <= '~'; }

} // namespace

//用path初始化文件缓冲区,Terminal构造时会准备好终端输入环境
Editor::Editor(const std::filesystem::path& path) : buffer_(path), terminal_() {
    window_.Resize(terminal_.GetScreenSize());
    window_.SetCursor(buffer_, {}, false);
}

void Editor::Run() {
    //每轮先刷新画面,再读取并处理一个按键;退出循环后清屏
    while (running_) {
        RefreshScreen();
        const auto key = terminal_.ReadKey();
        if (key.code_ != KeyCode::Resize) ProcessKey(key);
    }
    terminal_.ClearScreen();
}

//返回编辑器是否还需要继续运行
bool Editor::IsRunning() const noexcept { return false; }

void Editor::RefreshScreen() {
    //1. 获取终端大小(GetScreenSize),更新窗口可显示的范围,并让光标落在可见区域内
    //2. 把当前模式、命令和提示打包成RenderState
    //3. 让Renderer生成一帧字符串,再交给Terminal输出
    //这里是你唯一需要调用Terminal中的接口的地方,请调用WriteOutput
    window_.Resize(terminal_.GetScreenSize());
    window_.EnsureCursorVisible(buffer_);
    RenderState _state = {mode_, command_, message_};
    if (mode_ == Mode::Search) {
        const char prompt = search_dir_ == SearchDirection::Forward ? '/' : '?';
        _state.command_ = prompt + search_;
    }
    terminal_.WriteOutput(renderer_.Render(buffer_, window_, _state));
}

void Editor::ProcessKey(KeyEvent key) {
    //1. (可选)先处理所有模式都能使用的Ctrl-Q,用于紧急退出
    //2. 按当前模式分发给命令行或插入模式的处理函数
    //3. Normal模式下清除旧提示,将按键交给parser,再执行生成的Action
    if(key.IsControl('q')){
        running_ = false;
        return;
    }
    switch (mode_)
    {
    case Mode::CommandLine:
        HandleCommandLine(key);
        break;
    case Mode::Insert:
        HandleInsert(key);
        break;
    case Mode::Search:
        HandleSearch(key);
        break;
    case Mode::Normal:
        message_ = "";
        Execute(normal_parser_.Feed(key));
    default:
        break;
    }
}

void Editor::Execute(const EditorAction& action) {
    Position _cursor = window_.GetCursor();
    //根据Action的种类调用对应模块
    switch (action.kind_) {
    case ActionKind::None:
        return;
    case ActionKind::Move:
        //交给Window吧
        if (action.char_) {
            if (const auto target = window_.FindCharacter(
                    buffer_, action.motion_.value(), *action.char_, action.count_.value_or(1))) {
                window_.SetCursor(buffer_, *target, false);
            }
        } else {
            window_.ApplyMotion(buffer_, action.motion_.value(), action.count_.value_or(0));
        }
        return;
    case ActionKind::Edit:
        ExecuteOperator(action);
        return;
    case ActionKind::PutBefore:
    case ActionKind::PutAfter:
        Put(action.kind_ == ActionKind::PutAfter, action.count_.value_or(1));
        return;
    case ActionKind::InsertBefore:
        //进入InsertMode,Editor自己就有对应方法
        EnterInsert(_cursor);
        return;
    case ActionKind::InsertAfter:
        //从当前Char之后进入InsertMode
        //特判:如果Buffer表示当前Cursor所在的行是空的怎么办?
        _cursor.column_++;
        EnterInsert(_cursor);
        return;
    case ActionKind::Search: {
        const auto search = action.search_.value();
        const auto count = action.count_.value_or(1);
        if (search == Search::SearchForward || search == Search::SearchBackward) {
            mode_ = Mode::Search;
            search_dir_ = search == Search::SearchForward ? SearchDirection::Forward
                                                         : SearchDirection::Backward;
            search_count_ = count;
            search_operator_ = action.operator_;
            search_.clear();
        } else if (const auto match = searcher_.Repeat(
                       buffer_, _cursor, search == Search::OppositeDirection, count)) {
            ApplySearchMatch(*match, action.operator_);
        }
        return;
    }
    case ActionKind::SetMark:
        buffer_.SetMark(action.char_.value(), _cursor);
        return;
    case ActionKind::JumpToMark:
        if (const auto mark = buffer_.GetMark(action.char_.value())) {
            window_.SetCursor(buffer_, *mark, false);
        }
        return;
    case ActionKind::EnterCommandLine:
        //进入Command Mode
        //记得清空当前的message之类的遗留状态
        mode_ = Mode::CommandLine;
        message_ = "";
        return;
    }
}

//Insert模式下Editor对于KeyEvent的处理.
void Editor::HandleInsert(KeyEvent key) {
    //在该函数中你需要同时照顾Buffer和Window的状态
    //1. 若是Escape退出插入模式
    //2. Enter在光标处分行,光标移动到新行开头
    //3. Backspace删除前一个字符;若在行首且不是第一行,则与上一行合并
    //4. 可打印字符和Tab插入当前位置,光标向后移动一列
    //修改内容后记得同步Window中的光标,插入模式允许光标位于line.size()
    size_t _row = window_.GetCursor().row_;
    size_t _column = window_.GetCursor().column_;
    switch (key.code_)
    {
    case KeyCode::Escape:
        LeaveInsert();
        break;
    case KeyCode::Enter:  
        buffer_.SplitLine(_row, _column);
        window_.SetCursor(buffer_, {_row + 1, 0}, true);
        break;
    case KeyCode::Backspace:
        if(_column == 0 && _row > 0){
            window_.SetCursor(buffer_, {_row - 1, buffer_.GetLineAt(_row - 1).length()}, true);
            buffer_.JoinLine(_row - 1);
        }
        else if(_column > 0){
            
            buffer_.EraseCharacter(_row, _column - 1);
            window_.SetCursor(buffer_, {_row, _column - 1}, true);
        }
        break;
    case KeyCode::Delete:
        if (_column < buffer_.GetLineAt(_row).size()) {
            buffer_.EraseCharacter(_row, _column);
        } else if (_row + 1 < buffer_.GetLineCount()) {
            buffer_.JoinLine(_row);
        } else {
            break;
        }
        window_.SetCursor(buffer_, {_row, _column}, true);
        break;
    case KeyCode::Character:
        if(IsPrintable(key.value_) || key.value_ == '\t'){
            buffer_.InsertCharacter(_row, _column, key.value_);
            window_.SetCursor(buffer_, {_row, _column + 1}, true);
        }
        break;
    default:
        break;
    }
}
void Editor::EnterInsert(Position position) {
    //切换到Insert模式,设置插入位置并清除旧提示;允许光标停在行尾字符之后
    mode_ = Mode::Insert;
    window_.SetCursor(buffer_, position, true);
    message_ = "";
}

void Editor::LeaveInsert() {
    //从插入位置回到Normal模式的字符位置:不在行首时先左移一列,再限制光标范围
    mode_ = Mode::Normal;
    Position _cursor = window_.GetCursor();
    if(_cursor.column_ > 0)_cursor.column_--;
    window_.SetCursor(buffer_, _cursor, false);
    message_ = "";
}



void Editor::HandleCommandLine(KeyEvent key) {
    //命令内容保存在command_中,不修改Buffer
    //Escape取消命令,Enter执行命令,Backspace/Delete删除末尾字符,可打印字符追加到末尾
    //注意空命令不能再删除字符
    switch (key.code_)
    {
    case KeyCode::Escape:
        LeaveCommandLine();
        break;
    case KeyCode::Enter:
        ExecuteCommandLine();
        break;
    case KeyCode::Backspace:
    case KeyCode::Delete:
        if(!command_.empty())command_.pop_back();
        break;
    case KeyCode::Character:
        if(IsPrintable(key.value_))command_.push_back(key.value_);
    default:
        break;
    }
}

void Editor::ExecuteCommandLine() {
    const auto arguments = Split(Trim(command_));
    LeaveCommandLine();

    if (arguments.empty()) return;
    std::string_view command = arguments.front();
    const bool force = command.back() == '!';
    if (force) command.remove_suffix(1);
    if (command.empty()) return;
    if (command == "set") {
        if (force || arguments.size() != 2) return;
        const auto& option = arguments[1];
        if (option == "nu" || option == "number") {
            window_.SetNumber(true);
        } else if (option == "nonu" || option == "nonumber") {
            window_.SetNumber(false);
        } else if (option == "rnu" || option == "relativenumber") {
            window_.SetRelativeNumber(true);
        } else if (option == "nornu" || option == "norelativenumber") {
            window_.SetRelativeNumber(false);
        }
        return;
    }
    if (command == "q" || command == "quit") {
        if (arguments.size() != 1) return;
        if (!force && buffer_.IsModified()) {
            message_ = "No write since last change";
        } else {
            running_ = false;
        }
        return;
    }

    if (arguments.size() > 2) return;
    const auto path = arguments.size() == 2
        ? std::filesystem::path(arguments[1]) : std::filesystem::path{};
    if (std::string_view{"edit"}.rfind(command, 0) == 0) {
        EditBuffer(path, force);
        return;
    }

    const bool quit_after_write = command == "wq";
    const bool write_only = std::string_view{"write"}.rfind(command, 0) == 0;
    if (!write_only && !quit_after_write) return;
    if (SaveBuffer(path) && quit_after_write) {
        running_ = false;
    }
}

void Editor::LeaveCommandLine() {
    //恢复Normal模式并清空正在输入的命令
    mode_ = Mode::Normal;
    command_ = "";
}

void Editor::HandleSearch(KeyEvent key) {
    switch (key.code_) {
    case KeyCode::Enter:
        ExecuteSearch();
        break;
    case KeyCode::Escape:
        LeaveSearch();
        break;
    case KeyCode::Backspace:
    case KeyCode::Delete:
        if (search_.empty()) {
            LeaveSearch();
        } else {
            search_.pop_back();
        }
        break;
    case KeyCode::Character:
        if (IsPrintable(key.value_)) search_.push_back(key.value_);
        break;
    default:
        break;
    }
}

void Editor::ExecuteSearch() {
    const auto match = searcher_.Find(buffer_, search_dir_, window_.GetCursor(), search_, search_count_);
    const auto operation = search_operator_;
    LeaveSearch();
    if (match) ApplySearchMatch(*match, operation);
}

void Editor::LeaveSearch() {
    mode_ = Mode::Normal;
    search_.clear();
    search_operator_.reset();
}

void Editor::EditBuffer(const std::filesystem::path& path, bool force) {
    if (!force && buffer_.IsModified()) {
        message_ = "No write since last change";
        return;
    }

    const auto& current = buffer_.GetPath();
    const auto target = path.empty() ? current : path;
    if (target.empty()) {
        message_ = "No file name";
        return;
    }
    std::error_code error;
    const bool same_file = target == current || std::filesystem::equivalent(target, current, error);
    const auto row = same_file ? window_.GetCursor().row_ : 0;

    try {
        buffer_ = Buffer(target);
    } catch (const std::exception& error) {
        message_ = error.what();
        return;
    }
    window_.ResetForBuffer(buffer_, row);
}

bool Editor::SaveBuffer(const std::filesystem::path& path) {
    //1. path为空时调用Save,否则调用SaveAs
    //2. 捕获保存时的异常,把错误写入message_并返回false
    //3. 成功后生成包含文件名和行数的提示,返回true,供wq判断是否可以退出
    try
    {
        if(path.empty())buffer_.Save();
        else buffer_.SaveAs(path);
    }
    catch(const std::exception& e)
    {
        message_ = e.what();
        return false;
    }
    const auto filename = path.empty() ? buffer_.GetDisplayName() : path.filename().string();
    message_ = "文件名：" + filename + " 行数：" + std::to_string(buffer_.GetLineCount());
    return true;
}

} // namespace sjtu
