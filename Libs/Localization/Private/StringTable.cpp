#include "ItsHistoryLocalization/StringTable.h"

#include <algorithm>
#include <cstdint>

namespace ih {
namespace loc {
namespace {

constexpr std::string_view kHeader[4] = {"Key", "SourceString", "Comment", "MaxChars"};
constexpr int kMaxCharsLimit = 100000;

bool validUtf8(std::string_view s) {
  size_t i = 0;
  while (i < s.size()) {
    const uint8_t c = uint8_t(s[i]);
    size_t len = 0;
    uint32_t cp = 0;
    if (c < 0x80) {
      ++i;
      continue;
    } else if ((c & 0xE0) == 0xC0) {
      len = 2;
      cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
      len = 3;
      cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
      len = 4;
      cp = c & 0x07;
    } else {
      return false;
    }
    if (i + len > s.size()) return false;
    for (size_t k = 1; k < len; ++k) {
      const uint8_t cc = uint8_t(s[i + k]);
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF))
      return false;
    i += len;
  }
  return true;
}

bool needsQuotes(std::string_view f) {
  return f.find_first_of(",\"\r\n") != std::string_view::npos;
}

void writeField(std::string_view f, std::string& out) {
  if (!needsQuotes(f)) {
    out.append(f);
    return;
  }
  out += '"';
  for (char c : f) {
    if (c == '"') out += '"';
    out += c;
  }
  out += '"';
}

struct Record {
  int line = 0;
  std::vector<std::string> fields;
};

// RFC 4180 records. Accepts LF or CRLF record ends; a final newline is optional.
void splitRecords(std::string_view t, std::vector<Record>& records, std::vector<CsvError>& errors) {
  size_t i = 0;
  int line = 1;
  const size_t n = t.size();
  while (i < n) {
    Record rec;
    rec.line = line;
    bool endOfRecord = false;
    while (!endOfRecord) {
      std::string field;
      if (i < n && t[i] == '"') {
        const int quoteLine = line;
        ++i;
        bool closed = false;
        while (i < n) {
          if (t[i] == '"') {
            if (i + 1 < n && t[i + 1] == '"') {
              field += '"';
              i += 2;
              continue;
            }
            ++i;
            closed = true;
            break;
          }
          if (t[i] == '\n') ++line;
          field += t[i++];
        }
        if (!closed) {
          errors.push_back({quoteLine, "unterminated quoted field"});
          rec.fields.push_back(std::move(field));
          records.push_back(std::move(rec));
          return;
        }
        if (i < n && t[i] != ',' && t[i] != '\n' && !(t[i] == '\r' && i + 1 < n && t[i + 1] == '\n')) {
          errors.push_back({line, "characters after a closing quote"});
          while (i < n && t[i] != ',' && t[i] != '\n') field += t[i++];
        }
      } else {
        while (i < n && t[i] != ',' && t[i] != '\n') {
          if (t[i] == '"') errors.push_back({line, "quote inside an unquoted field (quote the field, double the \")"});
          if (t[i] == '\r' && !(i + 1 < n && t[i + 1] == '\n'))
            errors.push_back({line, "bare CR inside an unquoted field"});
          if (t[i] == '\r' && i + 1 < n && t[i + 1] == '\n') break;
          field += t[i++];
        }
      }
      rec.fields.push_back(std::move(field));
      if (i >= n) {
        endOfRecord = true;
      } else if (t[i] == ',') {
        ++i;
      } else {
        if (t[i] == '\r') ++i;
        ++i;  // '\n'
        ++line;
        endOfRecord = true;
      }
    }
    records.push_back(std::move(rec));
  }
}

bool parseMaxChars(const std::string& s, int& out) {
  out = 0;
  if (s.empty()) return true;
  if (s[0] < '1' || s[0] > '9' || s.size() > 6) return false;
  int v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + (c - '0');
  }
  if (v > kMaxCharsLimit) return false;
  out = v;
  return true;
}

} // namespace

bool isValidKey(std::string_view key) {
  if (key.empty()) return false;
  for (char c : key) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                    c == '.' || c == '-';
    if (!ok) return false;
  }
  return true;
}

std::string tableNamespace(std::string_view fileStem) { return "ItsHistory." + std::string(fileStem); }

bool StringTable::add(StringRow row, std::string& error) {
  if (!isValidKey(row.key)) {
    error = "invalid key '" + row.key + "' (ASCII letters, digits, _ . - only)";
    return false;
  }
  if (index_.count(row.key)) {
    error = "duplicate key '" + row.key + "'";
    return false;
  }
  if (row.maxChars < 0 || row.maxChars > kMaxCharsLimit) {
    error = "MaxChars out of range for key '" + row.key + "'";
    return false;
  }
  index_.emplace(row.key, rows_.size());
  rows_.push_back(std::move(row));
  return true;
}

const StringRow* StringTable::find(std::string_view key) const {
  auto it = index_.find(key);
  return it == index_.end() ? nullptr : &rows_[it->second];
}

ReadResult readStringTableCsv(std::string_view text) {
  ReadResult r;
  if (text.substr(0, 3) == "\xEF\xBB\xBF") {
    r.errors.push_back({1, "UTF-8 BOM not allowed"});
    text.remove_prefix(3);
  }
  if (!validUtf8(text)) r.errors.push_back({1, "file is not valid UTF-8"});
  std::vector<Record> records;
  splitRecords(text, records, r.errors);
  if (records.empty()) {
    r.errors.push_back({1, "empty file (expected header Key,SourceString,Comment,MaxChars)"});
    return r;
  }
  const Record& head = records[0];
  bool headerOk = head.fields.size() == 4;
  for (size_t k = 0; headerOk && k < 4; ++k) headerOk = head.fields[k] == kHeader[k];
  if (!headerOk) r.errors.push_back({head.line, "header must be exactly Key,SourceString,Comment,MaxChars"});
  for (size_t k = 1; k < records.size(); ++k) {
    Record& rec = records[k];
    if (rec.fields.size() != 4) {
      r.errors.push_back({rec.line, "expected 4 fields, got " + std::to_string(rec.fields.size())});
      continue;
    }
    StringRow row;
    row.key = std::move(rec.fields[0]);
    row.source = std::move(rec.fields[1]);
    row.comment = std::move(rec.fields[2]);
    if (!parseMaxChars(rec.fields[3], row.maxChars)) {
      r.errors.push_back({rec.line, "MaxChars must be empty or a positive integer, got '" + rec.fields[3] + "'"});
      continue;
    }
    std::string error;
    if (!r.table.add(std::move(row), error)) r.errors.push_back({rec.line, error});
  }
  return r;
}

std::string writeStringTableCsv(const StringTable& table) {
  std::vector<const StringRow*> sorted;
  sorted.reserve(table.size());
  for (const StringRow& row : table.rows()) sorted.push_back(&row);
  std::sort(sorted.begin(), sorted.end(), [](const StringRow* a, const StringRow* b) { return a->key < b->key; });
  std::string out = "Key,SourceString,Comment,MaxChars\n";
  for (const StringRow* row : sorted) {
    writeField(row->key, out);
    out += ',';
    writeField(row->source, out);
    out += ',';
    writeField(row->comment, out);
    out += ',';
    if (row->maxChars > 0) out += std::to_string(row->maxChars);
    out += '\n';
  }
  return out;
}

} // namespace loc
} // namespace ih
