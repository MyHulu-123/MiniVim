#include <fstream>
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
    const auto first_shifted_row = column == 0 ? row : row + 1;
    for (auto& mark : marks_) {
        if (mark && mark->row_ >= first_shifted_row) ++mark->row_;
    }
    empty_ = false;
    modified_ = true;
}

void Buffer::JoinLine(std::size_t row) {
    //把第row + 1行合并进第row行
    if(row + 1 >= lines_.size())return;
    lines_[row] += lines_[row + 1];
    lines_.erase(lines_.begin() + row + 1);
    for (auto& mark : marks_) {
        if (!mark || mark->row_ <= row) continue;
        if (mark->row_ == row + 1) mark.reset();
        else --mark->row_;
    }
    modified_ = true;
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
