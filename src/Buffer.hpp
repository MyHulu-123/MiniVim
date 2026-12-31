#ifndef MINIVIM_BUFFER_HPP
#define MINIVIM_BUFFER_HPP

#include <array>
#include <filesystem>
#include <optional>
#include <vector>

#include "Types.hpp"

namespace sjtu {

class Buffer {
/*
Buffer.cpp
Buffer即缓冲区.在我们的MiniVim中,Buffer是用来存储文件的实际内容的
我们保证在Buffer中只含有可打印字符,即[0x20, 0x7E]以及\t
我们约定,当你MiniVim打开一个不含有内容的文件时,不应该让lines_.empty(),而应该让lines含有一个空的string作为占位.即表明文件当前只有一行且是空行
*/
public:
    explicit Buffer(const std::filesystem::path& path = {});
    explicit Buffer(std::vector<std::string> lines, std::filesystem::path path = {});

    std::size_t GetLineCount() const;
    const std::string& GetLineAt(std::size_t row) const;
    const std::string& GetLastLine() const;
    const std::string& GetFirstLine() const;
    const std::filesystem::path& GetPath() const;
    std::string GetDisplayName() const;
    bool IsModified() const ;
    bool IsEmpty() const { return empty_; }

    void SetMark(char name, Position position);
    std::optional<Position> GetMark(char name) const;

    void InsertCharacter(std::size_t row, std::size_t column, char value);
    void EraseCharacter(std::size_t row, std::size_t column);
    void SplitLine(std::size_t row, std::size_t column);
    void JoinLine(std::size_t row);
    std::vector<std::string> CopyRange(const TextRange& range) const;
    void EraseRange(const TextRange& range, bool keep_line = false);
    void InsertText(Position position, std::vector<std::string> text);
    void InsertLines(std::size_t row, std::vector<std::string> lines);
    void ReplaceLine(std::size_t row, std::string line);
    void Save();
    void SaveAs(const std::filesystem::path& path);

private:
    void WriteTo(const std::filesystem::path& path) const;
    void EraseLines(std::size_t first, std::size_t last, bool keep_line);
    void ShiftMarksForInsertion(std::size_t row, std::size_t count);

    std::vector<std::string> lines_; //文件每行的字符内容,不包含末尾换行符
    std::filesystem::path path_;    //打开文件的路径
    bool empty_{true};               //零字节缓冲区的唯一空行是占位行
    bool modified_{false};
    std::array<std::optional<Position>, 26> marks_{};
};

} // namespace sjtu

#endif // MINIVIM_BUFFER_HPP
