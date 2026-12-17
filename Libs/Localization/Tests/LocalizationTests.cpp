// Libs/Localization tests. Plain checks, no framework (like the other libs).
// It's History, a game by Apoth/TP.
#include "ItsHistoryLocalization/Format.h"
#include "ItsHistoryLocalization/Glossary.h"
#include "ItsHistoryLocalization/Measure.h"
#include "ItsHistoryLocalization/Plural.h"
#include "ItsHistoryLocalization/Pseudo.h"
#include "ItsHistoryLocalization/StringTable.h"
#include "ItsHistoryLocalization/Translation.h"

#include "MiniJson.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace ih::loc;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)
#define CHECK_EQ(a, b)                                                                        \
  do {                                                                                        \
    ++checks;                                                                                 \
    const std::string va_ = (a), vb_ = (b);                                                   \
    if (va_ != vb_) {                                                                         \
      ++failures;                                                                             \
      std::printf("FAIL %s:%d  %s\n   got: [%s]\n  want: [%s]\n", __FILE__, __LINE__, #a,     \
                  va_.c_str(), vb_.c_str());                                                  \
    }                                                                                         \
  } while (0)

static bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

static std::string cat(PluralCategory c) { return categoryName(c); }

// ---------------------------------------------------------------- plural

static void testPlural() {
  struct Case { const char* culture; int64_t n; const char* want; };
  const Case cardinal[] = {
      {"ru", 1, "one"},  {"ru", 2, "few"},   {"ru", 5, "many"},  {"ru", 11, "many"},  {"ru", 21, "one"},
      {"ru", 22, "few"}, {"ru", 25, "many"}, {"ru", 111, "many"}, {"ru", 0, "many"},  {"uk", 21, "one"},
      {"uk", 14, "many"}, {"pl", 1, "one"},  {"pl", 2, "few"},   {"pl", 5, "many"},   {"pl", 12, "many"},
      {"pl", 22, "few"}, {"pl", 21, "many"}, {"pl", 0, "many"},  {"ar", 0, "zero"},   {"ar", 1, "one"},
      {"ar", 2, "two"},  {"ar", 3, "few"},   {"ar", 10, "few"},  {"ar", 11, "many"},  {"ar", 99, "many"},
      {"ar", 100, "other"}, {"ar", 102, "other"}, {"ar", 103, "few"}, {"fr", 0, "one"}, {"fr", 1, "one"},
      {"fr", 2, "other"}, {"fr", 1000000, "many"}, {"en", 0, "other"}, {"en", 1, "one"}, {"en", 2, "other"},
      {"en", -1, "one"}, {"de", 1, "one"},   {"cs", 1, "one"},   {"cs", 3, "few"},    {"cs", 5, "other"},
      {"pt-BR", 0, "one"}, {"pt-PT", 0, "other"}, {"pt-PT", 1, "one"}, {"es", 1, "one"}, {"es", 2000000, "many"},
      {"es", 0, "other"}, {"it", 1000000, "many"}, {"ja", 1, "other"}, {"ko", 1, "other"}, {"zh-Hans", 1, "other"},
      {"zh-Hant", 1, "other"}, {"tr", 1, "one"}, {"tr", 2, "other"}, {"da", 1, "one"}, {"nb", 1, "one"},
      {"sv", 1, "one"}, {"fi", 1, "one"},    {"nl", 1, "one"},   {"xx-unknown", 1, "one"},
      {"en", INT64_MIN, "other"},
  };
  for (const Case& c : cardinal) {
    const std::string got = cat(pluralCategory(c.culture, c.n));
    if (got != c.want) std::printf("  cardinal %s %lld\n", c.culture, (long long)c.n);
    CHECK_EQ(got, c.want);
  }
  // Visible fraction digits: "1.0".
  CHECK_EQ(cat(pluralCategory("en", 1, 1)), "other");
  CHECK_EQ(cat(pluralCategory("da", 1, 1)), "one");
  CHECK_EQ(cat(pluralCategory("ru", 1, 1)), "other");
  CHECK_EQ(cat(pluralCategory("cs", 1, 1)), "many");
  CHECK_EQ(cat(pluralCategory("fr", 1, 1)), "one");
  CHECK_EQ(cat(pluralCategory("fr", 1000000, 1)), "other");

  const Case ordinal[] = {
      {"en", 1, "one"},    {"en", 2, "two"},    {"en", 3, "few"},   {"en", 4, "other"}, {"en", 11, "other"},
      {"en", 12, "other"}, {"en", 13, "other"}, {"en", 21, "one"},  {"en", 22, "two"},  {"en", 23, "few"},
      {"en", 101, "one"},  {"en", 111, "other"}, {"en", 0, "other"}, {"fr", 1, "one"},  {"fr", 2, "other"},
      {"it", 8, "many"},   {"it", 11, "many"},  {"it", 800, "many"}, {"it", 7, "other"}, {"sv", 1, "one"},
      {"sv", 2, "one"},    {"sv", 3, "other"},  {"sv", 12, "other"}, {"sv", 22, "one"},  {"uk", 3, "few"},
      {"uk", 13, "other"}, {"uk", 23, "few"},   {"ru", 3, "other"},  {"de", 1, "other"}, {"ar", 1, "other"},
  };
  for (const Case& c : ordinal) {
    const std::string got = cat(ordinalCategory(c.culture, c.n));
    if (got != c.want) std::printf("  ordinal %s %lld\n", c.culture, (long long)c.n);
    CHECK_EQ(got, c.want);
  }

  // Culture lookup.
  CHECK_EQ(resolveCulture("en-GB"), "en");
  CHECK_EQ(resolveCulture("EN_us"), "en");
  CHECK_EQ(resolveCulture("pt-br"), "pt-BR");
  CHECK_EQ(resolveCulture("PT-PT"), "pt-PT");
  CHECK_EQ(resolveCulture("pt"), "pt-BR");
  CHECK_EQ(resolveCulture("zh-Hant-TW"), "zh-Hant");
  CHECK_EQ(resolveCulture("zh-TW"), "zh-Hant");
  CHECK_EQ(resolveCulture("zh-Hans-CN"), "zh-Hans");
  CHECK_EQ(resolveCulture("ru-RU"), "ru");
  CHECK_EQ(resolveCulture("de-AT-x-private"), "de");
  CHECK_EQ(resolveCulture("klingon"), "en");
  CHECK_EQ(resolveCulture(""), "en");
  CHECK(!isSupportedCulture("klingon"));
  CHECK(isSupportedCulture("ar-EG"));
  CHECK(supportedCultures().size() == 22);
  for (const char* c : supportedCultures()) CHECK_EQ(resolveCulture(c), c);

  PluralCategory pc;
  CHECK(parseCategory("few", pc) && pc == PluralCategory::Few);
  CHECK(!parseCategory("Few", pc));
}

// ---------------------------------------------------------------- format

static std::string fmt(const char* pattern, const Args& args, const char* culture = "en") {
  const FormatResult r = format(pattern, args, culture);
  if (!r.ok) std::printf("  format error for [%s]: %s\n", pattern, r.error.c_str());
  return r.text;
}

static void testFormat() {
  Args a;
  a.setText("name", "Ann").setInt("n", 0).setGender("g", Gender::Feminine);
  CHECK_EQ(fmt("Hello {name}", a), "Hello Ann");
  CHECK_EQ(fmt("", a), "");
  CHECK_EQ(fmt("`{x`} `| `` `\"", a), "{x} | ` \"");
  CHECK_EQ(fmt("a`b", a), "a`b");  // backtick before an ordinary char stays

  // Explicit zero is a category, not a special case: English 0 is "other".
  const char* zp = "{n}|plural(zero=none,one=one,other=many)";
  CHECK_EQ(fmt(zp, Args().setInt("n", 0)), "many");
  CHECK_EQ(fmt(zp, Args().setInt("n", 0), "ar"), "none");
  CHECK_EQ(fmt(zp, Args().setInt("n", 1)), "one");
  CHECK_EQ(fmt(zp, Args().setInt("n", 0), "fr"), "one");

  const char* ru = "{n} {n}|plural(one=год,few=года,many=лет,other=года)";
  CHECK_EQ(fmt(ru, Args().setInt("n", 21), "ru-RU"), "21 год");
  CHECK_EQ(fmt(ru, Args().setInt("n", 5), "ru"), "5 лет");
  CHECK_EQ(fmt(ru, Args().setInt("n", 3), "ru"), "3 года");
  // Missing category form falls back to other.
  CHECK_EQ(fmt("{n}|plural(one=x,other=y)", Args().setInt("n", 5), "ru"), "y");

  const char* ord = "{n}{n}|ordinal(one=st,two=nd,few=rd,other=th)";
  CHECK_EQ(fmt(ord, Args().setInt("n", 22)), "22nd");
  CHECK_EQ(fmt(ord, Args().setInt("n", 111)), "111th");
  CHECK_EQ(fmt(ord, Args().setInt("n", -3)), "-3rd");

  const char* gp = "{g}|gender(he,she,they) left";
  CHECK_EQ(fmt(gp, Args().setGender("g", Gender::Feminine)), "she left");
  CHECK_EQ(fmt(gp, Args().setGender("g", Gender::Masculine)), "he left");
  CHECK_EQ(fmt(gp, Args().setGender("g", Gender::Neuter)), "they left");
  // No neuter form: masculine, like UE; format is fine, validate is not.
  {
    const FormatResult r = format("{g}|gender(he,she)", Args().setGender("g", Gender::Neuter), "en");
    CHECK(r.ok);
    CHECK_EQ(r.text, "he");
    CHECK(hasErrors(validate("{g}|gender(he,she)")));
  }

  // Quoted forms, escaped quotes, nested args, whitespace.
  CHECK_EQ(fmt("{n}|plural(one=\"a, b\",other=\"{n} `\"x`\"\")", Args().setInt("n", 2)), "2 \"x\"");
  CHECK_EQ(fmt("{n}|plural(one=\"a, b\",other=\"{n} `\"x`\"\")", Args().setInt("n", 1)), "a, b");
  CHECK_EQ(fmt("{n}|plural( one = a , other = b )", Args().setInt("n", 1)), "a");
  CHECK_EQ(fmt("{n}|plural(one={n} cat,other={n} cats) of {name}", Args().setInt("n", 3).setText("name", "Bo")),
           "3 cats of Bo");
  const char* nested =
      "{g}|gender(\"{n}|plural(one=his cat,other=his cats)\",\"{n}|plural(one=her cat,other=her cats)\","
      "\"{n}|plural(one=their cat,other=their cats)\")";
  CHECK_EQ(fmt(nested, Args().setGender("g", Gender::Feminine).setInt("n", 1)), "her cat");
  CHECK_EQ(fmt(nested, Args().setGender("g", Gender::Neuter).setInt("n", 4)), "their cats");
  CHECK(validate(nested).empty());
  CHECK_EQ(fmt("{n}|plural(one=x,other=y)!", Args().setInt("n", 2)), "y!");
  CHECK_EQ(fmt("{a}|plural", Args().setText("a", "A")), "A|plural");  // not a modifier: literal
  CHECK_EQ(fmt("{credit}", Args().setText("credit", "Apoth/TP")), "Apoth/TP");

  // Missing argument: left in place and reported.
  {
    const FormatResult r = format("Hi {who} and {n}|plural(one=a,other=b) {who}", Args(), "en");
    CHECK(!r.ok);
    CHECK_EQ(r.text, "Hi {who} and {n} {who}");
    CHECK(r.missing.size() == 2 && r.missing[0] == "n" && r.missing[1] == "who");
    CHECK(r.error.find("missing argument 'who'") != std::string::npos);
  }
  // Wrong argument types.
  CHECK(!format("{n}|plural(one=a,other=b)", Args().setText("n", "x"), "en").ok);
  CHECK(!format("{g}|gender(a,b,c)", Args().setInt("g", 1), "en").ok);

  // Malformed patterns: errors, never a crash.
  const char* bad[] = {
      "{oops",      "oops}",          "{n}|plural(one=a)",       "{n}|frob(a)", "{n}|plural(one=a",
      "{a b}",      "{}",             "{n}|plural(one=\"a,other=b)", "{n}|plural(uno=a,other=b)",
      "{n}|plural(one=a,one=b,other=c)", "{n}|plural(a,other=b)", "{g}|gender(a)", "{g}|gender(a,b,c,d)",
      "{n}|plural(one=\"x\"y,other=z)", "{n}|plural(other={m)",
  };
  Args all;
  all.setInt("n", 1).setGender("g", Gender::Masculine).setInt("a", 1).setInt("m", 2);
  for (const char* p : bad) {
    const FormatResult r = format(p, all, "en");
    if (r.ok) std::printf("  expected an error for [%s]\n", p);
    CHECK(!r.ok);
    CHECK(!r.error.empty());
    CHECK(hasErrors(validate(p)));
  }
  CHECK(validate("{n}|frob(a)")[0].message.find("unknown modifier") != std::string::npos);
  CHECK(validate("{n}|plural(one=a)")[0].message.find("other") != std::string::npos);
  CHECK(validate("{oops")[0].message.find("unbalanced") != std::string::npos);

  // Every prefix and suffix of a busy pattern: no crash, text always produced.
  const std::string busy =
      "`{x`} {g}|gender(\"{n}|plural(one=his `\"cat`\",other=his cats)\",she,they) {n}|ordinal(one=st,other=th)!";
  for (size_t k = 0; k <= busy.size(); ++k) {
    format(busy.substr(0, k), all, "ar");
    format(busy.substr(k), all, "ru");
    validate(busy.substr(0, k));
    pseudoLocalize(busy.substr(0, k));
    pseudoLocalize(busy.substr(k));
    visibleLength(busy.substr(k));
  }
  CHECK(validate(busy).empty());

  // Warnings: unescaped pipe.
  {
    const std::vector<Issue> is = validate("a | b");
    CHECK(is.size() == 1 && !is[0].error);
    CHECK(!hasErrors(is));
    CHECK(format("a | b", Args(), "en").ok);
  }

  // argNames: sorted, unique, nested ones included.
  const std::vector<std::string> names = argNames("{b} {a}|plural(one={c},other=\"{a} {b}\") {b}");
  CHECK(names == (std::vector<std::string>{"a", "b", "c"}));
  CHECK(argNames("no args `{here`}").empty());
  CHECK(argNames(nested) == (std::vector<std::string>{"g", "n"}));

  Gender gg;
  CHECK(parseGender("neuter", gg) && gg == Gender::Neuter);
  CHECK(!parseGender("they", gg));
}

// ---------------------------------------------------------------- pseudo + measure

static void testPseudo() {
  CHECK_EQ(pseudoLocalize("Hello {name}"), "[Ĥéļļö {name}~~~]");
  CHECK_EQ(pseudoLocalize(""), "[]");
  CHECK_EQ(pseudoLocalize("By Apoth/TP"), "[Bý Apoth/TP~~~~~]");
  CHECK_EQ(pseudoLocalize("a `{b`}"), "[á `{b`}~~]");
  CHECK_EQ(pseudoLocalize("{n}|plural(one=one cat,other=\"{n} cats\")"),
           "[{n}|plural(one=öñé çáŧ,other=\"{n} çáŧš\")~~~]");
  CHECK_EQ(pseudoLocalize("{g}|gender(he,she,they)"), "[{g}|gender(ĥé,šĥé,ŧĥéý)~~]");
  CHECK_EQ(pseudoLocalize("Café 1, 2"), "[Çáƒé 1, 2~~~~]");  // non-ASCII kept, counted once
  // Padding thresholds: L = 20 -> 8, L = 21 -> 7, L = 1 -> 1.
  CHECK(pseudoPadding(0) == 0);
  CHECK(pseudoPadding(1) == 1);
  CHECK(pseudoPadding(5) == 2);
  CHECK(pseudoPadding(20) == 8);
  CHECK(pseudoPadding(21) == 7);
  CHECK(pseudoPadding(30) == 9);
  CHECK(pseudoPadding(31) == 10);
  CHECK_EQ(pseudoLocalize("abcdefghijklmnopqrst"), "[ábçðéƒĝĥíĵķļmñöþqŕšŧ~~~~~~~~]");
  CHECK_EQ(pseudoLocalize("uvwxyzUVWXYZABCDEFGHI"), "[üvŵxýžÜVŴXÝŽÁBÇÐÉFĜĤÍ~~~~~~~]");
  CHECK(pseudoMap('1') == nullptr && pseudoMap('{') == nullptr);

  CHECK(codePoints("Çáƒé") == 4);
  CHECK(visibleLength("Hello {name}") == 14);
  CHECK(visibleLength("Hello {name}", 0) == 6);
  CHECK(visibleLength("`{a`}") == 3);
  CHECK(visibleLength("{n}|plural(one=a,other=\"{n} bb\")", 8) == 11);
  CHECK(visibleLength("{g}|gender(he,she,they)!") == 5);
  const Fit f1 = fits("Hello {name}", 14, 100);
  CHECK(f1.fits && f1.estimated == 14);
  const Fit f2 = fits("Hello {name}", 14, 130);
  CHECK(!f2.fits && f2.estimated == 19);  // ceil(14 * 1.3) = 19
  CHECK(fits("Hello {name}", 0, 300).fits);
  CHECK(fits("abcdefghij", 13, 130).fits);  // exactly 13
  CHECK(!fits("abcdefghij", 12, 130).fits);
}

static void testPseudoVectors() {
  std::string text;
  if (!readFile(std::string(IHLOC_DATA_DIR) + "/pseudo_vectors.json", text)) {
    std::printf("  pseudo_vectors.json not found\n");
    CHECK(false);
    return;
  }
  minijson::Value root;
  CHECK(minijson::parse(text, root));
  const minijson::Value* map = root.get("map");
  CHECK(map && map->type == minijson::Value::Type::Object);
  if (map) {
    CHECK(map->fields.size() == 52);
    for (const auto& kv : map->fields) {
      CHECK(kv.first.size() == 1);
      if (kv.first.size() != 1) continue;
      const char* mine = pseudoMap(kv.first[0]);
      CHECK(mine != nullptr);
      if (mine) CHECK_EQ(mine, kv.second.s);
    }
    for (char c = 'a'; c <= 'z'; ++c) CHECK(map->get(std::string(1, c)) != nullptr);
    for (char c = 'A'; c <= 'Z'; ++c) CHECK(map->get(std::string(1, c)) != nullptr);
  }
  const minijson::Value* cases = root.get("cases");
  CHECK(cases && cases->type == minijson::Value::Type::Array);
  if (!cases) return;
  int ran = 0;
  for (const minijson::Value& c : cases->items) {
    const minijson::Value* in = c.get("input");
    if (!in) in = c.get("source");
    if (!in) in = c.get("pattern");
    const minijson::Value* want = c.get("expected");
    CHECK(in && want);  // unknown case shape: fail loudly so someone looks
    if (!in || !want) continue;
    CHECK_EQ(pseudoLocalize(in->s), want->s);
    ++ran;
  }
  std::printf("  pseudo_vectors.json: 52-letter map checked, %d case(s)\n", ran);
}

// ---------------------------------------------------------------- string tables

static void testStringTable() {
  StringTable t;
  std::string err;
  CHECK(t.add({"b.key", "Has, comma", "", 0}, err));
  CHECK(t.add({"a_key", "Line1\nLine2 \"quoted\"", "note", 40}, err));
  CHECK(t.add({"c-key.v0", "{n}|plural(one=\"a, b\",other=c)", "Plural, quoted", 0}, err));
  CHECK(!t.add({"a_key", "dup", "", 0}, err) && err.find("duplicate") != std::string::npos);
  CHECK(!t.add({"bad key", "x", "", 0}, err) && err.find("invalid key") != std::string::npos);
  CHECK(!t.add({"", "x", "", 0}, err));
  CHECK(!t.add({"k\xC3\xA9", "x", "", 0}, err));
  CHECK(!t.add({"neg", "x", "", -1}, err));
  CHECK(t.size() == 3);

  const std::string csv = writeStringTableCsv(t);
  const std::string want =
      "Key,SourceString,Comment,MaxChars\n"
      "a_key,\"Line1\nLine2 \"\"quoted\"\"\",note,40\n"
      "b.key,\"Has, comma\",,\n"
      "c-key.v0,\"{n}|plural(one=\"\"a, b\"\",other=c)\",\"Plural, quoted\",\n";
  CHECK_EQ(csv, want);

  const ReadResult r = readStringTableCsv(csv);
  CHECK(r.ok());
  CHECK(r.table.size() == 3);
  const StringRow* row = r.table.find("a_key");
  CHECK(row && row->source == "Line1\nLine2 \"quoted\"" && row->maxChars == 40 && row->comment == "note");
  CHECK(r.table.find("nope") == nullptr);
  CHECK_EQ(writeStringTableCsv(r.table), csv);  // byte-identical round trip

  // CRLF and no final newline read the same.
  const ReadResult crlf = readStringTableCsv("Key,SourceString,Comment,MaxChars\r\nk,v,c,5\r\nj,\"x\r\ny\",,");
  CHECK(crlf.ok());
  CHECK(crlf.table.size() == 2 && crlf.table.find("j") && crlf.table.find("j")->source == "x\r\ny");
  CHECK(crlf.table.find("k") && crlf.table.find("k")->maxChars == 5);

  auto errorsOf = [](const std::string& text) { return readStringTableCsv(text).errors; };
  const std::string h = "Key,SourceString,Comment,MaxChars\n";
  CHECK(!errorsOf("\xEF\xBB\xBF" + h).empty());
  CHECK(!errorsOf("Key,Source,Comment,MaxChars\n").empty());
  CHECK(!errorsOf("").empty());
  CHECK(!errorsOf(h + "k,v,c,0\n").empty());
  CHECK(!errorsOf(h + "k,v,c,abc\n").empty());
  CHECK(!errorsOf(h + "k,v,c,007\n").empty());
  CHECK(!errorsOf(h + "k,v,c\n").empty());
  CHECK(!errorsOf(h + "k,v,c,1,extra\n").empty());
  CHECK(!errorsOf(h + "k,\"unterminated,c,1\n").empty());
  CHECK(!errorsOf(h + "k,\"a\"b,c,1\n").empty());
  CHECK(!errorsOf(h + "k,a\"b,c,1\n").empty());
  CHECK(!errorsOf(h + "k,v,c,\nk,w,c,\n").empty());
  CHECK(!errorsOf(h + "k k,v,c,\n").empty());
  CHECK(!errorsOf(h + "k,\xFF,c,\n").empty());
  CHECK(errorsOf(h + "k,v,c,\n").empty());
  {
    const ReadResult dup = readStringTableCsv(h + "k,v,c,\nk,w,c,\n");
    CHECK(dup.errors.size() == 1 && dup.errors[0].line == 3);
    CHECK(dup.table.size() == 1);
  }
  {
    // Line numbers count embedded newlines.
    const ReadResult ln = readStringTableCsv(h + "a,\"x\ny\nz\",c,\nb b,v,c,\n");
    CHECK(ln.errors.size() == 1 && ln.errors[0].line == 5);
  }
  CHECK_EQ(tableNamespace("Narrative_LifeEvents"), "ItsHistory.Narrative_LifeEvents");
  CHECK(isValidKey("Narrative.LifeEvents.birth-1_v0"));
  CHECK(!isValidKey("a/b"));
}

// ---------------------------------------------------------------- translations (LOC-05a)

static std::string cats(const std::vector<PluralCategory>& v) {
  std::string s;
  for (PluralCategory c : v) s += std::string(s.empty() ? "" : ",") + categoryName(c);
  return s;
}

// requiredCategories must agree with pluralCategory / ordinalCategory: every
// category an integer produces is in the set, and every category in the set
// (other than "other", always required by the syntax) is produced by some n.
static void testRequiredCategories() {
  CHECK_EQ(cats(requiredCategories("en", false)), "one,other");
  CHECK_EQ(cats(requiredCategories("ru", false)), "one,few,many,other");
  CHECK_EQ(cats(requiredCategories("ar", false)), "zero,one,two,few,many,other");
  CHECK_EQ(cats(requiredCategories("ja", false)), "other");
  CHECK_EQ(cats(requiredCategories("fr", false)), "one,many,other");
  CHECK_EQ(cats(requiredCategories("en", true)), "one,two,few,other");
  CHECK_EQ(cats(requiredCategories("en-GB", true)), "one,two,few,other");
  CHECK_EQ(cats(requiredCategories("cs", false)), "one,few,other");

  std::vector<int64_t> ns;
  for (int64_t n = 0; n <= 2000; ++n) ns.push_back(n);
  for (int64_t n = 2001; n <= 2000000; n += 997) ns.push_back(n);
  for (int64_t n : {1000000, 2000000, 1000001, 1000011, 1000100, 1999999}) ns.push_back(n);
  for (const char* culture : supportedCultures()) {
    for (bool ordinal : {false, true}) {
      const std::vector<PluralCategory> need = requiredCategories(culture, ordinal);
      CHECK(!need.empty() && need.back() == PluralCategory::Other);
      CHECK(std::is_sorted(need.begin(), need.end()));
      bool seen[6] = {};
      for (int64_t n : ns) {
        const PluralCategory c = ordinal ? ordinalCategory(culture, n) : pluralCategory(culture, n);
        seen[size_t(c)] = true;
        if (std::find(need.begin(), need.end(), c) == need.end()) {
          std::printf("  %s %s: n=%lld gives %s, not in {%s}\n", culture, ordinal ? "ordinal" : "cardinal",
                      (long long)n, categoryName(c), cats(need).c_str());
          CHECK(false);
          break;
        }
      }
      for (PluralCategory c : need) {
        if (c == PluralCategory::Other || seen[size_t(c)]) continue;
        std::printf("  %s %s: %s is never produced\n", culture, ordinal ? "ordinal" : "cardinal", categoryName(c));
        CHECK(false);
      }
    }
  }
}

static bool hasIssue(const std::vector<Issue>& is, bool error, const char* text) {
  for (const Issue& i : is)
    if (i.error == error && i.message.find(text) != std::string::npos) return true;
  return false;
}

static void dump(const std::vector<Issue>& is) {
  for (const Issue& i : is) std::printf("    %s @%zu: %s\n", i.error ? "error" : "warning", i.offset, i.message.c_str());
}

static void testTranslation() {
  const char* enCount = "{n}|plural(one=one apple,other={n} apples) for {first}";
  // Good: every required form, same args.
  {
    const char* ru = "{n}|plural(one={n} яблоко,few={n} яблока,many={n} яблок,other={n} яблока) для {first}";
    const char* ar = "{n}|plural(zero=لا تفاح,one=تفاحة,two=تفاحتان,few={n} تفاحات,many={n} تفاحة,other={n} تفاحة) لـ {first}";
    const char* ja = "{first}に{n}|plural(other={n}個のりんご)";
    const char* fr = "{n}|plural(one={n} pomme,many={n} de pommes,other={n} pommes) pour {first}";
    for (auto [target, culture] : {std::pair<const char*, const char*>{ru, "ru"}, {ar, "ar"}, {ja, "ja"}, {fr, "fr"},
                                   {fr, "fr-CA"}}) {
      const std::vector<Issue> is = checkTranslation(enCount, target, culture);
      if (!is.empty()) dump(is);
      CHECK(is.empty());
    }
  }
  // Bad: missing categories.
  {
    const std::vector<Issue> ru = checkTranslation(enCount, "{n}|plural(one={n} яблоко,other={n} яблок) для {first}", "ru");
    CHECK(hasErrors(ru));
    CHECK(hasIssue(ru, true, "no 'few' form"));
    CHECK(hasIssue(ru, true, "no 'many' form"));
    const std::vector<Issue> ar = checkTranslation(enCount, "{n}|plural(one=تفاحة,other={n} تفاحة) لـ {first}", "ar");
    CHECK(hasIssue(ar, true, "no 'zero' form") && hasIssue(ar, true, "no 'two' form"));
    const std::vector<Issue> fr = checkTranslation(enCount, "{n}|plural(one={n} pomme,other={n} pommes) pour {first}", "fr");
    CHECK(hasIssue(fr, true, "no 'many' form (fr needs one, many, other)"));
    // ja: an extra 'one' form is dead text, a warning only.
    const std::vector<Issue> ja = checkTranslation(enCount, "{first}に{n}|plural(one=りんご,other={n}個のりんご)", "ja");
    CHECK(!hasErrors(ja));
    CHECK(hasIssue(ja, false, "'one' on {n} is never used in ja"));
  }
  // Ordinals.
  {
    const char* src = "the {n}|ordinal(one=st,two=nd,few=rd,other=th) child";
    CHECK(checkTranslation(src, "le {n}|ordinal(one=er,other=e) enfant", "fr").empty());
    CHECK(checkTranslation(src, "{n}番目の子", "ja").empty());
    CHECK(hasIssue(checkTranslation(src, "the {n}|ordinal(one=st,other=th) kid", "en-GB"), true, "no 'two' form"));
    CHECK(checkTranslation(src, "{n}|ordinal(one=er,other=e)", "fr").empty());
  }
  // Arguments: same set required, kinds must agree.
  {
    CHECK(hasIssue(checkTranslation("{first} met {other}", "{first} встретил", "ru"), true, "{other} of the source is missing"));
    CHECK(hasIssue(checkTranslation("{first} left", "{first} ушёл {house}", "ru"), true, "{house} is not in the source"));
    const char* g = "{subject_g}|gender(He,She,They) left";
    CHECK(checkTranslation(g, "{subject_g}|gender(Il,Elle,Iel) est parti", "fr").empty());
    CHECK(hasIssue(checkTranslation(g, "{subject_g}|gender(Il,Elle) est parti", "fr"), true, "neuter"));
    CHECK(hasIssue(checkTranslation(g, "{subject_g}|plural(one=Il,many=Ils,other=Ils) est parti", "fr"), true,
                   "gender in the source"));
    CHECK(hasIssue(checkTranslation(enCount, "{n}|gender(a,b,c) {first}", "ja"), true, "count in the source but a gender"));
  }
  // validate() errors, empty target, the credit, untranslated.
  {
    CHECK(hasIssue(checkTranslation("{first} left", "{first ушёл", "ru"), true, "unbalanced"));
    CHECK(hasIssue(checkTranslation("{first} left", "", "ru"), true, "empty"));
    CHECK(checkTranslation("", "", "ru").empty());
    CHECK(hasIssue(checkTranslation("A game by Apoth/TP", "Une jeu d'Apoth-TP", "fr"), true, "Apoth/TP"));
    CHECK(checkTranslation("A game by Apoth/TP", "Un jeu d'Apoth/TP", "fr").empty());
    CHECK(hasIssue(checkTranslation("Hello {first}", "Hello {first}", "fr"), false, "untranslated"));
    CHECK(!hasErrors(checkTranslation("Hello {first}", "Hello {first}", "fr")));
    CHECK(checkTranslation("{first}: {n}%", "{first}: {n}%", "fr").empty());  // only args and punctuation
    CHECK(checkTranslation("Apoth/TP", "Apoth/TP", "ja").empty());
    CHECK(hasIssue(checkTranslation("x", "y", "klingon"), true, "unsupported culture"));
  }
  // Tables: pairing by key, untranslated rows, stale rows.
  {
    const std::string h = "Key,SourceString,Comment,MaxChars\n";
    const ReadResult en = readStringTableCsv(h + "a,\"{n}|plural(one=apple,other=apples)\",c,\nb,Hello,c,\nc,Bye,c,\n");
    const ReadResult ru = readStringTableCsv(h + "a,\"{n}|plural(one=яблоко,other=яблок)\",c,\nb,Привет,c,\nz,Old,c,\n");
    CHECK(en.ok() && ru.ok());
    const TableCheck tc = checkTranslationTable(en.table, ru.table, "ru");
    CHECK(tc.total == 3 && tc.translated == 2 && tc.stale == 1);
    CHECK(tc.errors() == 2);  // a: no few, no many
    CHECK(tc.warnings() == 1);
    CHECK(tc.issues.back().key == "z" && !tc.issues.back().issue.error);
    for (const RowIssue& ri : tc.issues)
      if (ri.issue.error) CHECK(ri.key == "a");
  }
}

// LOC-05b: selector added by a translation, MaxChars, glossary.
static void testTranslationFollowUps() {
  // (a) A selector the English never uses on that arg: a warning, not an error.
  {
    const std::vector<Issue> pl = checkTranslation("{first} has {n} apples", "{first} ma {n}|plural(one=jabłko,few=jabłka,many=jabłek,other=jabłka)", "pl");
    CHECK(!hasErrors(pl));
    CHECK(hasIssue(pl, false, "{n} is used as a plural/ordinal count here but only as plain text"));
    const std::vector<Issue> fr = checkTranslation("{first} left", "{first}|gender(Il,Elle,Iel) est parti", "fr");
    CHECK(!hasErrors(fr));
    CHECK(hasIssue(fr, false, "{first} is used as a gender here"));
    CHECK(hasIssue(fr, false, "Ask LOC to add the selector to the English first"));
    // Same selector kind as English: no warning.
    CHECK(checkTranslation("{n}|plural(one=a,other=b)", "{n}|plural(one=x,many=y,other=z)", "fr").empty());
  }
  // (b) Length against the English MaxChars (args count 8): error over, warning over 90%.
  {
    const std::string h = "Key,SourceString,Comment,MaxChars\n";
    const ReadResult en = readStringTableCsv(h + "a,Hi {first},c,20\nb,Hello,c,10\nc,Bye,c,10\nd,Long,c,\n");
    const ReadResult de = readStringTableCsv(h + "a,Hallo {first} und so,c,20\nb,Guten Tag!,c,10\nc,Tschüss,c,10\n"
                                                 "d,Ein sehr sehr langer deutscher Satz ohne Grenze,c,\n");
    CHECK(en.ok() && de.ok());
    CHECK(visibleLength("Hallo {first} und so") == 21);
    const TableCheck tc = checkTranslationTable(en.table, de.table, "de");
    CHECK(tc.errors() == 1 && tc.warnings() == 1);
    bool aErr = false, bWarn = false;
    for (const RowIssue& ri : tc.issues) {
      if (ri.key == "a" && ri.issue.error && ri.issue.message.find("too long: 21 chars") != std::string::npos) aErr = true;
      if (ri.key == "b" && !ri.issue.error && ri.issue.message.find("over 90%") != std::string::npos) bWarn = true;
      CHECK(ri.key != "c" && ri.key != "d");  // 7 of 10 is under 90%; no MaxChars = no limit
    }
    CHECK(aErr && bWarn);
  }
  // (c) Glossary.
  {
    Glossary g;
    std::string err;
    const char* json = R"({"schema":"its-history/localization/glossary@1","credit":"Apoth/TP","terms":[
      {"id":"credit","term":"Apoth/TP","kind":"doNotTranslate","definition":"d","note":"n"},
      {"id":"town","term":"Marrow Falls","kind":"properNoun","definition":"d","note":"n"},
      {"id":"tavern","term":"The Undertow","kind":"properNoun","definition":"d","note":"n","forms":["Undertow Bar"]},
      {"id":"almanac","term":"Almanac","kind":"translateConsistently","definition":"d","note":"n"}]})";
    CHECK(readGlossaryJson(json, g, err));
    CHECK(g.terms.size() == 4 && g.terms[2].forms.size() == 1 && g.terms[0].kind == GlossaryKind::DoNotTranslate);
    CHECK(!readGlossaryJson(R"({"schema":"x","terms":[]})", g, err) && err.find("schema") != std::string::npos);
    CHECK(!readGlossaryJson(R"({"schema":"its-history/localization/glossary@1","terms":[{"id":"a","term":"A","kind":"maybe"}]})", g, err) &&
          err.find("kind") != std::string::npos);
    CHECK(!readGlossaryJson(R"({"schema":"its-history/localization/glossary@1","terms":[{"id":"a","term":"A","kind":"properNoun"},{"id":"a","term":"B","kind":"properNoun"}]})", g, err) &&
          err.find("duplicate") != std::string::npos);
    CHECK(!readGlossaryJson(R"({"schema":"its-history/localization/glossary@1","terms":[{"id":"a","term":"","kind":"properNoun"}]})", g, err));
    CHECK(!readGlossaryJson("{not json", g, err));
    CHECK(readGlossaryJson(json, g, err));

    CHECK(containsTerm("Drinks at the Undertow.", "The Undertow"));
    CHECK(!containsTerm("Undertows", "The Undertow"));
    CHECK(!containsTerm("XMarrow Falls", "Marrow Falls"));
    CHECK(containsTerm("(Marrow Falls)", "Marrow Falls"));
    CHECK(!containsTerm("marrow falls", "Marrow Falls"));

    CHECK(checkGlossary("Welcome to Marrow Falls", "Willkommen in Marrow Falls", g).empty());
    const std::vector<Issue> pn = checkGlossary("Welcome to Marrow Falls", "Добро пожаловать в Марроу-Фоллс", g);
    CHECK(pn.size() == 1 && !hasErrors(pn) && hasIssue(pn, false, "proper noun \"Marrow Falls\" (town)"));
    CHECK(hasIssue(checkGlossary("By Apoth/TP", "Par Apoth-TP", g), true, "\"Apoth/TP\" (credit) must stay verbatim"));
    CHECK(checkGlossary("The Almanac", "L'Almanach", g).empty());       // translateConsistently: not checked
    CHECK(checkGlossary("Night at the Undertow", "Nacht im Undertow", g).empty());
    CHECK(hasIssue(checkGlossary("The Undertow Bar", "Die Undertow-Kneipe", g), false, "\"Undertow Bar\" (tavern)"));
    CHECK(checkGlossary("A quiet night", "Eine ruhige Nacht", g).empty());  // nothing in the English

    const std::string h = "Key,SourceString,Comment,MaxChars\n";
    const ReadResult en = readStringTableCsv(h + "a,Marrow Falls,c,\nb,Hello,c,\n");
    const ReadResult ru = readStringTableCsv(h + "a,Марроу-Фоллс,c,\nb,Привет,c,\n");
    CHECK(checkTranslationTable(en.table, ru.table, "ru").issues.empty());
    const TableCheck tc = checkTranslationTable(en.table, ru.table, "ru", &g);
    CHECK(tc.errors() == 0 && tc.warnings() == 1 && tc.issues[0].key == "a");
  }
  // The committed glossary loads.
  {
    std::string text, err;
    Glossary g;
    CHECK(readFile(std::string(IHLOC_DATA_DIR) + "/glossary.json", text));
    CHECK(readGlossaryJson(text, g, err));
    if (!err.empty()) std::printf("  glossary.json: %s\n", err.c_str());
    bool credit = false;
    for (const GlossaryTerm& t : g.terms) credit = credit || (t.term == "Apoth/TP" && t.kind == GlossaryKind::DoNotTranslate);
    CHECK(credit);
    std::printf("  glossary.json: %zu term(s)\n", g.terms.size());
  }
}

// Every CSV under Data/Localization/StringTables (if any): reads clean, every
// SourceString validates, and the file round-trips byte-identical.
static void testDataTables() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(IHLOC_DATA_DIR) / "StringTables";
  std::error_code ec;
  // The tables are committed, so a missing folder is a failure, not a skip.
  CHECK(fs::is_directory(dir, ec));
  std::vector<fs::path> files;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    if (it->path().extension() == ".csv") files.push_back(it->path());
  std::sort(files.begin(), files.end());
  size_t rows = 0;
  for (const fs::path& p : files) {
    std::string text;
    CHECK(readFile(p.string(), text));
    const ReadResult r = readStringTableCsv(text);
    for (const CsvError& e : r.errors) std::printf("  %s:%d: %s\n", p.filename().string().c_str(), e.line, e.message.c_str());
    CHECK(r.ok());
    for (const StringRow& row : r.table.rows()) {
      for (const Issue& is : validate(row.source)) {
        if (!is.error) continue;
        std::printf("  %s: %s: %s\n", p.filename().string().c_str(), row.key.c_str(), is.message.c_str());
        CHECK(false);
      }
    }
    const std::string again = writeStringTableCsv(r.table);
    if (again != text) std::printf("  %s does not round-trip byte-identical (sorted? LF? quoting?)\n", p.filename().string().c_str());
    CHECK(again == text);
    rows += r.table.size();
    // Python (Tools/Localization/loc.py) wrote Pseudo/<same name>; C++ must agree on every row.
    std::string ptext;
    CHECK(readFile((fs::path(IHLOC_DATA_DIR) / "Pseudo" / p.filename()).string(), ptext));
    const ReadResult pr = readStringTableCsv(ptext);
    CHECK(pr.ok());
    CHECK(pr.table.size() == r.table.size());
    for (const StringRow& row : r.table.rows()) {
      const StringRow* prow = pr.table.find(row.key);
      CHECK(prow != nullptr);
      if (!prow) continue;
      const std::string mine = pseudoLocalize(row.source);
      if (mine != prow->source) {
        std::printf("  pseudo mismatch %s %s\n    C++:    %s\n    Python: %s\n", p.filename().string().c_str(),
                    row.key.c_str(), mine.c_str(), prow->source.c_str());
        CHECK(false);
      }
    }
  }
  CHECK(!files.empty());
  std::printf("  StringTables: %zu file(s), %zu row(s), pseudo rows agree\n", files.size(), rows);
}

int main(int argc, char** argv) {
  const char* filter = argc > 1 ? argv[1] : "";
  struct { const char* name; void (*fn)(); } tests[] = {
      {"plural", testPlural},
      {"format", testFormat},
      {"pseudo", testPseudo},
      {"pseudo_vectors", testPseudoVectors},
      {"string_table", testStringTable},
      {"data_tables", testDataTables},
      {"required_categories", testRequiredCategories},
      {"translation", testTranslation},
      {"translation_follow_ups", testTranslationFollowUps},
  };
  for (auto& t : tests) {
    if (*filter && !std::strstr(t.name, filter)) continue;
    std::printf("%s\n", t.name);
    t.fn();
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
