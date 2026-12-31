#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "Buffer.hpp"

namespace sjtu {

Buffer::Buffer(const std::filesystem::path& path){
    //从path指向的文件构造Buffer,你需要打开文件并且把文件内容填充进Buffer,并正确初始化一些状态.
    //注意path可能为空的边界情况
    if(path.empty() || !std::filesystem::exists(path)){
        lines_ = {""};
    }
    else{
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Cannot read file: " + path.string());
        }
        std::string line;
        while (getline(file,line))
        {
            lines_.push_back(line);
        }
        if (file.bad()) {
            throw std::runtime_error("Cannot read file: " + path.string());
        }
        empty_ = lines_.empty();
        if (empty_) lines_.emplace_back();
    }
    path_ = path;
}

Buffer::Buffer(std::vector<std::string> lines, std::filesystem::path path)
    : lines_(std::move(lines)), path_(std::move(path)), empty_(lines_.empty()), modified_(!empty_) {
    if (empty_) lines_.emplace_back();
}

std::size_t Buffer::GetLineCount() const {
    //返回文件行数
    return lines_.size();
}

const std::string& Buffer::GetLineAt(std::size_t row) const {
    //返回第row行的内容
    return lines_[row];
}

const std::string& Buffer::GetLastLine() const{
    return lines_[lines_.size() - 1];
}

const std::string& Buffer::GetFirstLine() const{
    return lines_[0];
}

const std::filesystem::path& Buffer::GetPath() const {
    return path_;
}

std::string Buffer::GetDisplayName() const {
    //返回文件名,若是新文件,返回"[No Name]"
    if(path_.empty()){
        return "[No Name]";
    }
    return path_.filename().string();
}

bool Buffer::IsModified() const {
    return modified_;
}

void Buffer::SetMark(char name, Position position) {
    if (name >= 'a' && name <= 'z') marks_[name - 'a'] = position;
}

std::optional<Position> Buffer::GetMark(char name) const {
    if (name < 'a' || name > 'z') return std::nullopt;
    return marks_[name - 'a'];
}

void Buffer::InsertCharacter(std::size_t row, std::size_t column, char value) {
    //在第row行第col列插入一个value, 注意越界检查
    if(row >= lines_.size())return;
    if(column > lines_[row].length())return;
    lines_[row].insert(column,1,value);
    empty_ = false;
    modified_ = true;
}

void Buffer::EraseCharacter(std::size_t row, std::size_t column) {
    //在第row行第col列删除一个value
    if(row >= lines_.size())return;
    if(column >= lines_[row].length())return;
    lines_[row].erase(column, 1);
    modified_ = true;
}

void Buffer::SplitLine(std::size_t row, std::size_t column) {
    //在第row行第col列分割,即在此处敲了回车键
    if(row >= lines_.size())return;
    if(column > lines_[row].length())return;
    auto suffix = lines_[row].substr(column);
    lines_.insert(lines_.begin() + row + 1, std::move(suffix));
    lines_[row].resize(column);
    // 行首拆分在原文本前插入空行，其他拆分在当前行后插入新行。
    ShiftMarksForInsertion(column == 0 ? row : row + 1, 1);
    empty_ = false;
    modified_ = true;
}

void Buffer::JoinLine(std::size_t row) {
    //把第row + 1行合并进第row行
    if (row >= lines_.size() - 1) return;
    lines_[row] += lines_[row + 1];
    EraseLines(row + 1, row + 2, false);
}

std::vector<std::string> Buffer::CopyRange(const TextRange& range) const {
    const auto [begin, end, kind] = range;
    if (kind == RangeKind::Linewise) {
        return {lines_.begin() + begin.row_, lines_.begin() + end.row_};
    }
    if (begin.row_ == end.row_) {
        return {lines_[begin.row_].substr(begin.column_, end.column_ - begin.column_)};
    }
    std::vector<std::string> text(lines_.begin() + begin.row_, lines_.begin() + end.row_ + 1);
    text.front().erase(0, begin.column_);
    text.back().resize(end.column_);
    return text;
}

void Buffer::EraseRange(const TextRange& range, bool keep_line) {
    const auto [begin, end, kind] = range;
    if (begin == end) return;
    if (kind == RangeKind::Linewise) {
        EraseLines(begin.row_, end.row_, keep_line);
    } else if (begin.row_ == end.row_) {
        lines_[begin.row_].erase(begin.column_, end.column_ - begin.column_);
        modified_ = true;
    } else if (begin.column_ == 0 && end.column_ == 0) {
        EraseLines(begin.row_, end.row_, false);
    } else {
        auto joined = lines_[begin.row_].substr(0, begin.column_);
        joined.append(lines_[end.row_], end.column_, std::string::npos);
        lines_[begin.row_] = std::move(joined);
        EraseLines(begin.row_ + 1, end.row_ + 1, false);
    }
}

void Buffer::EraseLines(std::size_t first, std::size_t last, bool keep_line) {
    if (keep_line) lines_[first].clear();
    const auto erase_begin = first + (keep_line ? 1 : 0);
    lines_.erase(lines_.begin() + erase_begin, lines_.begin() + last);
    for (auto& mark : marks_) {
        if (!mark || mark->row_ < first) continue;
        if (mark->row_ < last) mark.reset();
        else mark->row_ -= last - erase_begin;
    }
    empty_ = lines_.empty();
    if (empty_) lines_.emplace_back();
    modified_ = true;
}

void Buffer::InsertText(Position position, std::vector<std::string> text) {
    if (text.empty()) return;
    if (text.size() == 1) {
        if (text.front().empty()) return;
        lines_[position.row_].insert(position.column_, text.front());
    } else {
        const auto& line = lines_[position.row_];
        const bool inserts_complete_lines = position.column_ == 0 && text.back().empty();
        text.front().insert(0, line, 0, position.column_);
        text.back().append(line, position.column_, std::string::npos);
        lines_.insert(lines_.begin() + position.row_ + 1,
                      std::make_move_iterator(text.begin() + 1), std::make_move_iterator(text.end()));
        lines_[position.row_] = std::move(text.front());
        ShiftMarksForInsertion(position.row_ + (inserts_complete_lines ? 0 : 1), text.size() - 1);
    }
    empty_ = false;
    modified_ = true;
}

void Buffer::InsertLines(std::size_t row, std::vector<std::string> lines) {
    if (lines.empty()) return;
    lines_.insert(lines_.begin() + row,
                  std::make_move_iterator(lines.begin()), std::make_move_iterator(lines.end()));
    ShiftMarksForInsertion(row, lines.size());
    empty_ = false;
    modified_ = true;
}

void Buffer::ReplaceLine(std::size_t row, std::string line) {
    if (lines_[row] == line) return;
    lines_[row] = std::move(line);
    empty_ = false;
    modified_ = true;
}

void Buffer::ShiftMarksForInsertion(std::size_t row, std::size_t count) {
    for (auto& mark : marks_) {
        if (mark && mark->row_ >= row) mark->row_ += count;
    }
}

void Buffer::Save() {
    SaveAs(path_);
}

void Buffer::SaveAs(const std::filesystem::path& path) {
    WriteTo(path);
    if (path_.empty()) {
        path_ = path;
    } else if (path != path_) {
        std::error_code error;
        if (!std::filesystem::equivalent(path, path_, error)) return;
    }
    modified_ = false;
}

void Buffer::WriteTo(const std::filesystem::path& path) const {
    if (path.empty()) {
        throw std::runtime_error("No file name");
    }
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("Cannot open file for writing: " + path.string());
    }
    if (!empty_) {
        for (const auto& line : lines_) {
            out << line << '\n';
        }
    }
    out.close();
    if (!out) {
        throw std::runtime_error("Cannot write file: " + path.string());
    }
}

} // namespace sjtu
