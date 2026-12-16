#pragma once
// Tiny text helpers: CSV rows and integers, locale-free so every platform
// reads the data files the same way.
#include <string>
#include <vector>

namespace ihb {

// Splits CSV text into rows of trimmed fields. Skips blank lines and lines
// starting with '#'. Fields may be quoted with "..." (for commas in labels).
void splitCsv(const std::string& text, std::vector<std::vector<std::string>>& rows,
              std::vector<int>& lineNumbers);
bool parseInt(const std::string& s, int& out);
bool parseInt64(const std::string& s, long long& out);
bool parseBool(const std::string& s, bool& out);
// Splits on single spaces (the save format).
std::vector<std::string> splitWords(const std::string& line);
// Percent-escapes spaces, '%' and line breaks so a mark fits one token.
std::string escapeToken(const std::string& s);
std::string unescapeToken(const std::string& s);

} // namespace ihb
