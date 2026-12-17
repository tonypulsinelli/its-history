// Translator glossary. It's History, a game by Apoth/TP.
#include "ItsHistoryLocalization/Glossary.h"

#include "MiniJson.h"

#include <set>

namespace ih {
namespace loc {

namespace {

const char kSchema[] = "its-history/localization/glossary@1";

bool isWordByte(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

std::string_view stripArticle(std::string_view form) {
  if (form.size() > 4 && form.substr(0, 4) == "The ") return form.substr(4);
  return form;
}

const minijson::Value* field(const minijson::Value& obj, const char* name, minijson::Value::Type type) {
  const minijson::Value* v = obj.get(name);
  return v && v->type == type ? v : nullptr;
}

} // namespace

const char* glossaryKindName(GlossaryKind k) {
  switch (k) {
    case GlossaryKind::DoNotTranslate: return "doNotTranslate";
    case GlossaryKind::TranslateConsistently: return "translateConsistently";
    case GlossaryKind::ProperNoun: return "properNoun";
  }
  return "translateConsistently";
}

bool parseGlossaryKind(std::string_view name, GlossaryKind& out) {
  for (GlossaryKind k : {GlossaryKind::DoNotTranslate, GlossaryKind::TranslateConsistently, GlossaryKind::ProperNoun})
    if (name == glossaryKindName(k)) {
      out = k;
      return true;
    }
  return false;
}

bool readGlossaryJson(std::string_view json, Glossary& out, std::string& error) {
  using minijson::Value;
  out.terms.clear();
  Value root;
  if (!minijson::parse(json, root) || root.type != Value::Type::Object) {
    error = "not a JSON object";
    return false;
  }
  const Value* schema = field(root, "schema", Value::Type::String);
  if (!schema || schema->s != kSchema) {
    error = std::string("\"schema\" must be \"") + kSchema + "\"";
    return false;
  }
  const Value* terms = field(root, "terms", Value::Type::Array);
  if (!terms) {
    error = "\"terms\" must be an array";
    return false;
  }
  std::set<std::string> ids;
  for (size_t k = 0; k < terms->items.size(); ++k) {
    const Value& t = terms->items[k];
    const std::string where = "terms[" + std::to_string(k) + "]";
    if (t.type != Value::Type::Object) {
      error = where + " is not an object";
      return false;
    }
    const Value* id = field(t, "id", Value::Type::String);
    const Value* term = field(t, "term", Value::Type::String);
    const Value* kind = field(t, "kind", Value::Type::String);
    GlossaryTerm g;
    if (!id || id->s.empty() || !term || term->s.empty()) {
      error = where + " needs a non-empty \"id\" and \"term\"";
      return false;
    }
    if (!kind || !parseGlossaryKind(kind->s, g.kind)) {
      error = where + " (" + id->s + ") has no valid \"kind\"";
      return false;
    }
    if (!ids.insert(id->s).second) {
      error = "duplicate id \"" + id->s + "\"";
      return false;
    }
    g.id = id->s;
    g.term = term->s;
    if (const Value* forms = t.get("forms")) {
      if (forms->type != Value::Type::Array) {
        error = where + " (" + id->s + ") \"forms\" must be an array of strings";
        return false;
      }
      for (const Value& f : forms->items) {
        if (f.type != Value::Type::String || f.s.empty()) {
          error = where + " (" + id->s + ") \"forms\" must be an array of strings";
          return false;
        }
        g.forms.push_back(f.s);
      }
    }
    out.terms.push_back(std::move(g));
  }
  return true;
}

bool containsTerm(std::string_view text, std::string_view form) {
  const std::string_view f = stripArticle(form);
  if (f.empty()) return false;
  for (size_t at = text.find(f); at != std::string_view::npos; at = text.find(f, at + 1)) {
    const bool startOk = at == 0 || !isWordByte(text[at - 1]);
    const size_t end = at + f.size();
    const bool endOk = end == text.size() || !isWordByte(text[end]);
    if (startOk && endOk) return true;
  }
  return false;
}

std::vector<Issue> checkGlossary(std::string_view source, std::string_view target, const Glossary& glossary) {
  std::vector<Issue> out;
  for (const GlossaryTerm& t : glossary.terms) {
    if (t.kind == GlossaryKind::TranslateConsistently) continue;
    const bool error = t.kind == GlossaryKind::DoNotTranslate;
    std::vector<std::string_view> forms{t.term};
    for (const std::string& f : t.forms) forms.push_back(f);
    for (std::string_view f : forms) {
      if (!containsTerm(source, f) || containsTerm(target, f)) continue;
      const std::string shown(stripArticle(f));
      out.push_back(Issue{0, error,
                          error ? "glossary: \"" + shown + "\" (" + t.id + ") must stay verbatim"
                                : "glossary: proper noun \"" + shown + "\" (" + t.id +
                                      ") is missing; keep it as is unless the culture's guide says otherwise"});
    }
  }
  return out;
}

} // namespace loc
} // namespace ih
