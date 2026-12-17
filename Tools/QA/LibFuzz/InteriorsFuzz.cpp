// Edge inputs for Libs/Interiors (data loading, story tags, needs, dressing, JSON).
#include "Common.h"

#include "ItsHistoryInteriors/Interiors.h"

#include <set>

using namespace ihi;

namespace {

const std::vector<qa::Known> kKnown = {
    {"INT-1", "a room on floor >= 2 or < 0 (rooms.csv) with a look allowing that many floors indexes kFloorZ[2]/kCeiling[2] "
              "out of bounds in Dress.cpp (global-buffer-overflow); parseRooms/parseLooks never range-check floor"},
    {"INT-2", "the CSV reader takes strtod's \"nan\"/\"inf\"/\"1e300\": integer() converts them to int unchecked (UB), and "
              "num() lets NaN boxes through rect()'s x0 >= x1 test"},
    {"INT-3", "toJson does not escape control characters: a recipe, tag, job or prop id containing a newline writes invalid "
              "JSON for the Unreal editor script"},
    {"INT-4", "a NaN House::wear gives NaN params and dust, and toJson writes them as bare nan (invalid JSON)"},
    {"INT-5", "an Occupant job with no letters or digits (\"!!!\", \"--\") makes the bare tag \"job_\": snake() returns \"\" "
              "and tagsFor adds \"job_\" + \"\""},
};

// ---- A strict little JSON validator (RFC 8259 grammar, no extensions). -------
struct JsonCheck {
  const std::string& s;
  size_t i = 0;
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
  }
  bool lit(const char* w) {
    const size_t n = std::strlen(w);
    if (s.compare(i, n, w) != 0) return false;
    i += n;
    return true;
  }
  bool str() {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    while (i < s.size() && s[i] != '"') {
      const unsigned char c = static_cast<unsigned char>(s[i]);
      if (c < 0x20) return false;
      if (c == '\\') {
        ++i;
        if (i >= s.size() || !std::strchr("\"\\/bfnrtu", s[i])) return false;
      }
      ++i;
    }
    if (i >= s.size()) return false;
    ++i;
    return true;
  }
  bool num() {
    const size_t start = i;
    if (i < s.size() && s[i] == '-') ++i;
    if (i >= s.size() || !(s[i] >= '0' && s[i] <= '9')) return false;
    while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) ++i;
    return i > start;
  }
  bool value(int depth) {
    if (depth > 100) return false;
    ws();
    if (i >= s.size()) return false;
    if (s[i] == '{') {
      ++i;
      ws();
      if (i < s.size() && s[i] == '}') return ++i, true;
      for (;;) {
        ws();
        if (!str()) return false;
        ws();
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        if (!value(depth + 1)) return false;
        ws();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == '}') return ++i, true;
        return false;
      }
    }
    if (s[i] == '[') {
      ++i;
      ws();
      if (i < s.size() && s[i] == ']') return ++i, true;
      for (;;) {
        if (!value(depth + 1)) return false;
        ws();
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        if (i < s.size() && s[i] == ']') return ++i, true;
        return false;
      }
    }
    if (s[i] == '"') return str();
    if (lit("true") || lit("false") || lit("null")) return true;
    return num();
  }
};
bool validJson(const std::string& s) {
  JsonCheck j{s};
  if (!j.value(0)) return false;
  j.ws();
  return j.i == s.size();
}

std::string readFile(const std::string& path) {
  std::string out;
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return out;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return out;
}

const std::string kDir = IH_ROOT "/Data/Interiors";

Occupant randomOccupant(qa::SplitMix& rng) {
  Occupant o;
  const int ages[] = {0, 1, 2, 4, 5, 12, 13, 17, 18, 39, 40, 64, 65, 120, -3, 1000000};
  o.age = rng.next() % 3 == 0 ? ages[rng.next() % 16] : rng.irange(0, 95);
  o.conscientiousness = rng.unit();
  o.intelligence = rng.unit();
  o.ambition = rng.unit();
  o.sociability = rng.unit();
  o.romanticism = rng.unit();
  o.lifestyle = rng.unit();
  o.education = rng.range(0, 2);
  const char* jobs[] = {"", "Diner", "Lumber Mill", "St. Agnes' School", "Town Hall", "MILL--2"};
  o.job = jobs[rng.next() % 6];
  o.player = rng.next() % 6 == 0;
  return o;
}

House randomHouse(qa::SplitMix& rng) {
  House h;
  const int64_t ids[] = {0, 1, 12, -1, std::numeric_limits<int64_t>::max(), std::numeric_limits<int64_t>::min()};
  h.buildingId = rng.next() % 3 == 0 ? ids[rng.next() % 6] : int64_t(rng.next() % 500);
  h.generation = rng.next() % 4 == 0 ? qa::edgeInts()[rng.next() % qa::edgeInts().size()] : rng.irange(0, 6);
  const double wears[] = {-10, 0, 0.5, 5, 5.0001, 20, 39.99, 40, 60, 80, 80.0001, 94.9, 95, 99.9, 100, 150, 1e9};
  h.wear = rng.next() % 2 ? wears[rng.next() % 17] : rng.range(0, 100);
  const int n = rng.next() % 4 == 0 ? 0 : (rng.next() % 10 == 0 ? rng.irange(0, 40) : rng.irange(1, 5));
  for (int i = 0; i < n; ++i) h.occupants.push_back(randomOccupant(rng));
  h.married = rng.next() & 1;
  h.wealth = rng.next() % 5 == 0 ? rng.edgy(0, 1000) : rng.range(0, 800);
  if (!qa::finite(h.wealth)) h.wealth = 0;
  h.daysSinceDeath = rng.next() % 3 == 0 ? rng.irange(-5, 1000) : -1;
  h.pastSelf = rng.next() % 4 == 0;
  h.hadChildren = rng.next() & 1;
  const char* kinds[] = {"Diary", "Letter", "DeadLetter", "Deed", "Newspaper", "Will", "Photo", ""};
  const int nr = rng.next() % 6 == 0 ? rng.irange(0, 300) : rng.irange(0, 4);
  for (int i = 0; i < nr; ++i) {
    RecordIn r;
    r.id = rng.next() % 10 == 0 ? -int64_t(i) : int64_t(i * 7 + 1);
    r.kind = kinds[rng.next() % 8];
    r.destroyed = rng.next() % 5 == 0;
    r.byOccupant = rng.next() & 1;
    h.records.push_back(r);
  }
  if (rng.next() % 5 == 0) {
    Blocked b;
    b.floor = rng.irange(-1, 2);
    b.box = Rect{rng.range(-300, 300), rng.range(-200, 400), 0, 0};
    b.box.x1 = b.box.x0 + rng.range(10, 600);
    b.box.y1 = b.box.y0 + rng.range(10, 600);
    h.blocked.push_back(b);
  }
  if (rng.next() % 8 == 0) h.blocked.push_back(Blocked{0, Rect{-1e6, -1e6, 1e6, 1e6}});
  const char* tags[] = {"echo", "wealthy", "reader", "zzz", "", "family", "mourning", "a+b"};
  for (int i = 0, k = int(rng.next() % 3); i < k; ++i) h.extraTags.push_back(tags[rng.next() % 8]);
  for (int i = 0, k = int(rng.next() % 4); i < k; ++i) h.lastTags.push_back(tags[rng.next() % 8]);
  return h;
}

void checkDress(qa::Harness& h, const Data& d, const House& house, const char* id) {
  const Result r = dress(d, house);
  h.check(std::is_sorted(r.tags.begin(), r.tags.end()) && std::adjacent_find(r.tags.begin(), r.tags.end()) == r.tags.end(),
          "dress.tagsSorted", nullptr, "%s: tags not sorted/unique", id);
  const bool vacant = house.occupants.empty();
  h.check(std::binary_search(r.tags.begin(), r.tags.end(), std::string("vacant")) == vacant, "dress.vacantTag", nullptr,
          "%s: vacant tag wrong", id);
  h.check(r.taken >= 0 && (vacant || r.taken == 0), "dress.taken", nullptr, "%s: taken %d in an occupied home", id, r.taken);
  for (const ParamValue& p : r.params) h.check(qa::finite(p.value), "dress.params", qa::finite(house.wear) ? nullptr : "INT-4", "%s: param %s = %g", id, p.name.c_str(), p.value);
  int floors = 0;
  for (const LookRow& l : d.looks)
    if (l.stage == r.stage) floors = l.floors;
  std::set<int64_t> recordsSeen;
  for (const Placement& p : r.placements) {
    const Room* room = d.room(house.recipe, p.room);
    h.check(room != nullptr && p.floor == room->floor && p.floor >= 0 && p.floor < floors, "dress.room", nullptr,
            "%s: %s placement %s in room '%s' floor %d (look allows %d)", id, kindName(p.kind), p.prop.c_str(), p.room.c_str(), p.floor,
            floors);
    h.check(d.prop(p.prop) != nullptr && (qa::in01(p.dust) || !qa::finite(house.wear)) && qa::finite(p.x) && qa::finite(p.y) && qa::finite(p.z) && qa::finite(p.yaw),
            "dress.values", nullptr, "%s: %s %s dust %g at (%g, %g, %g)", id, kindName(p.kind), p.prop.c_str(), p.dust, p.x, p.y, p.z);
    if (room) {
      const Rect& b = room->box;
      const double slack = p.kind == Kind::Furniture ? 2.0 : 1.0;
      h.check(p.x >= b.x0 - slack && p.x <= b.x1 + slack && p.y >= b.y0 - slack && p.y <= b.y1 + slack, "dress.insideRoom", nullptr,
              "%s: %s %s at (%g, %g) outside %s [%g..%g, %g..%g]", id, kindName(p.kind), p.prop.c_str(), p.x, p.y, room->id.c_str(),
              b.x0, b.x1, b.y0, b.y1);
    }
    if (p.kind == Kind::Record) {
      bool known = false;
      for (const RecordIn& ri : house.records) known = known || (ri.id == p.record && !ri.destroyed);
      h.check(known && recordsSeen.insert(p.record).second, "dress.records", nullptr, "%s: record %" PRId64 " placed twice or unknown", id,
              p.record);
    }
  }
  const std::string json = toJson(r, house);
  auto plain = [](const std::string& x) {
    for (char ch : x)
      if (static_cast<unsigned char>(ch) < 0x20) return false;
    return true;
  };
  bool plainStrings = plain(house.recipe);
  for (const std::string& t : house.extraTags) plainStrings = plainStrings && plain(t);
  for (const std::string& t : house.lastTags) plainStrings = plainStrings && plain(t);
  for (const Occupant& o : house.occupants) plainStrings = plainStrings && plain(o.job);
  h.check(validJson(json), "toJson.valid", !qa::finite(house.wear) ? "INT-4" : (plainStrings ? nullptr : "INT-3"),
          "%s: toJson output is not valid JSON", id);
  const Result again = dress(d, house);
  h.check(resultHash(again, house) == resultHash(r, house), "dress.deterministic", nullptr, "%s: two dresses differ", id);
}

void dressing(qa::Harness& h, const Data& d) {
  qa::SplitMix rng(0x1A7E);
  for (int iter = 0; iter < 2500; ++iter) {
    House house = randomHouse(rng);
    char id[200];
    std::snprintf(id, sizeof id, "dress(house_a id=%" PRId64 " gen=%d wear=%g occupants=%zu records=%zu blocked=%zu iter=%d)",
                  house.buildingId, house.generation, house.wear, house.occupants.size(), house.records.size(), house.blocked.size(),
                  iter);
    checkDress(h, d, house, id);
  }
  // Unknown or odd recipes dress nothing.
  for (const std::string& recipe : {std::string(""), std::string("house_b"), std::string(100000, 'h'), std::string("house_a ")}) {
    House house;
    house.recipe = recipe;
    house.occupants.push_back(Occupant{});
    const Result r = dress(d, house);
    h.check(r.placements.empty(), "dress.unknownRecipe", nullptr, "recipe '%.20s' (%zu chars) got %zu placements", recipe.c_str(),
            recipe.size(), r.placements.size());
  }
  {
    House house;
    house.recipe = "line\nbreak";
    checkDress(h, d, house, "dress(recipe = \"line\\nbreak\")");
    House odd;
    odd.extraTags.push_back("quote\"and\\slash\x01");
    checkDress(h, d, odd, "dress(extraTags = {\"quote\\\"and\\\\slash\\x01\"})");
    const Result r = dress(d, odd);
    h.check(validJson(toJson(r, odd)), "toJson.tagEscape", "INT-3", "toJson with a tag holding a control character is not valid JSON");
    House nanWear;
    nanWear.wear = qa::kNaN;
    nanWear.occupants.push_back(Occupant{});
    checkDress(h, d, nanWear, "dress(wear = NaN)");
  }
  // Same household, more wear within one stage: the same furniture, only dustier.
  for (int64_t id : {int64_t(3), int64_t(12), int64_t(-7)}) {
    House house;
    house.buildingId = id;
    for (int k = 0; k < 3; ++k) {
      Occupant o;
      o.age = 30 + 4 * k;
      house.occupants.push_back(o);
    }
    for (double w0 : {5.5, 21.0, 41.0, 61.0}) {
      house.wear = w0;
      const Result a = dress(d, house);
      house.wear = w0 + 14;
      const Result b = dress(d, house);
      std::vector<const Placement*> fa, fb;
      for (const Placement& p : a.placements)
        if (p.kind == Kind::Furniture) fa.push_back(&p);
      for (const Placement& p : b.placements)
        if (p.kind == Kind::Furniture) fb.push_back(&p);
      bool same = fa.size() == fb.size();
      bool dustier = true;
      for (size_t i = 0; same && i < fa.size(); ++i) {
        same = fa[i]->prop == fb[i]->prop && fa[i]->x == fb[i]->x && fa[i]->y == fb[i]->y && fa[i]->slot == fb[i]->slot;
        dustier = dustier && fb[i]->dust >= fa[i]->dust;
      }
      h.check(same && a.stage == b.stage, "dress.sameRooms", nullptr, "building %" PRId64 " wear %g -> %g: furniture changed", id, w0,
              w0 + 14);
      h.check(dustier, "dress.dustier", nullptr, "building %" PRId64 " wear %g -> %g: a piece got cleaner", id, w0, w0 + 14);
    }
  }
}

void tagsAndNeeds(qa::Harness& h, const Data& d) {
  const std::vector<std::string> tags = {"a", "b", "echo", "vacant"};
  struct N { const char* needs; bool met; int weight; };
  const N cases[] = {{"", true, 0}, {"-", true, 0}, {"a", true, 1}, {"!a", false, 0}, {"a+b", true, 2}, {"a+!b", false, 1},
                     {"c|a", true, 1}, {"c|d", false, 1}, {"!c", true, 0}, {"a+c|b", true, 2}, {"+", false, 0}, {"|", false, 1},
                     {"!", true, 0}, {"a++b", false, 2}};
  for (const N& c : cases) {
    h.check(needsMet(c.needs, tags) == c.met, "needsMet", nullptr, "needsMet(\"%s\") = %d want %d", c.needs, int(needsMet(c.needs, tags)),
            int(c.met));
    (void)c.weight;
  }
  const std::string longNeeds = std::string(200000, 'a') + "+" + std::string(100000, '|');
  needsMet(longNeeds, tags);
  needsWeight(longNeeds);
  // Job tags.
  House house;
  Occupant o;
  for (const char* job : {"Lumber Mill", "St. Agnes' School", "MILL--2", "  diner  "}) {
    o.job = job;
    house.occupants = {o};
    const auto t = tagsFor(house, d.tuning);
    bool ok = false;
    for (const std::string& s : t) ok = ok || (s.rfind("job_", 0) == 0 && s.size() > 4 && s.find("__") == std::string::npos && s.back() != '_');
    h.check(ok, "tags.job", nullptr, "job '%s' gave no clean job_ tag", job);
  }
  o.job = "!!!";
  house.occupants = {o};
  const auto t = tagsFor(house, d.tuning);
  h.check(!std::binary_search(t.begin(), t.end(), std::string("job_")), "tags.emptyJob", "INT-5",
          "tagsFor(occupant with job \"!!!\") includes the tag \"job_\"");
  // Edge occupants never break tagsFor.
  for (int age : qa::edgeInts()) {
    Occupant e;
    e.age = age;
    e.conscientiousness = qa::kNaN;
    e.lifestyle = qa::kInf;
    house.occupants = {e, e};
    const auto tt = tagsFor(house, d.tuning);
    h.check(std::is_sorted(tt.begin(), tt.end()), "tags.sorted", nullptr, "age %d", age);
  }
}

void loading(qa::Harness& h) {
  {
    Data d;
    std::string err;
    h.check(!loadDir("/nonexistent/dir", d, err) && !err.empty(), "loadDir.missing", nullptr, "loadDir on a missing dir succeeded");
    Data e;
    h.check(!parseFile("nope.csv", "a,b\n1,2\n", e, err), "parseFile.unknown", nullptr, "unknown file accepted");
  }
  // Every truncation and random byte flips of every real file: never crash.
  qa::SplitMix rng(0xC5F);
  for (const std::string& name : fileNames()) {
    const std::string text = readFile(kDir + "/" + name);
    h.check(!text.empty(), "data.read", nullptr, "%s/%s is empty or missing", kDir.c_str(), name.c_str());
    for (size_t cut = 0; cut < text.size(); cut += 1 + text.size() / 300) {
      Data d;
      std::string err;
      const bool ok = parseFile(name, text.substr(0, cut), d, err);
      h.check(ok || !err.empty(), "parseFile.message", nullptr, "%s cut at %zu failed without a message", name.c_str(), cut);
    }
    for (int i = 0; i < 300; ++i) {
      std::string s = text;
      for (int f = 0, n = 1 + int(rng.next() % 3); f < n; ++f) {
        static const char kPool[] = "0123456789,-.\n#";
        const size_t at = size_t(rng.next() % s.size());
        const bool fromPool = rng.next() & 1;
        s[at] = fromPool ? kPool[rng.next() % (sizeof kPool - 1)] : char(rng.next() & 0xFF);
      }
      // Keep the fuzz inside what parses as numbers today: nan/inf/huge are INT-2.
      Data d;
      std::string err;
      parseFile(name, s, d, err);
    }
  }
  // Values the reader should refuse.
  struct Case { const char* file; const char* text; bool ok; };
  const Case cases[] = {
      {"rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,0,0,0,10,10,k,l\n", true},
      {"rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,0,10,0,0,10,k,l\n", false},
      {"rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,0.5,0,0,10,10,k,l\n", false},
      {"rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,0,0,0,10,10,k\n", false},
      {"rooms.csv", "house,id,floor,x0,y0,x1,y1,kind\nh,r,0,0,0,10,10,k\n", false},
      {"rooms.csv", "", false},
      {"props.csv", "id,group,w,d,h,surface,surface_z,flat,catalog,taken_at,tips_at,cover_at,needs,source,label\np,g,0,1,1,-,0,0,-,0,0,0,-,s,l\n", false},
      {"props.csv", "id,group,w,d,h,surface,surface_z,flat,catalog,taken_at,tips_at,cover_at,needs,source,label\np,g,1,1,1,-,0,2,-,0,0,0,-,s,l\n", false},
      {"looks.csv", "stage,wear_min,wear_max,look,floors\na,0,5,x,2\nb,6,9,y,2\n", false},
      {"tuning.csv", "key,value\nnope,1\n", false},
      {"tuning.csv", "key,value\nelder_age,abc\n", false},
      {"clutter.csv", "id,group,on,rooms,per_m2,max,house_max,wear_from,wear_full,fade_from,fade_full,needs,echo,note\nc,g,floor,*,1,1,0,50,10,0,0,-,0,n\n", false},
  };
  for (const Case& c : cases) {
    Data d;
    std::string err;
    const bool ok = parseFile(c.file, c.text, d, err);
    h.check(ok == c.ok, "parseFile.cases", nullptr, "parseFile(%s, %.60s...) = %d want %d (%s)", c.file, c.text, int(ok), int(c.ok), err.c_str());
  }
  {
    // NaN through num(): a room box of NaN is accepted (the reader only tests x0 >= x1).
    Data d;
    std::string err;
    const bool ok = parseFile("rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,0,nan,0,10,10,k,l\n", d, err);
    h.check(!ok, "parseFile.nanBox", "INT-2", "parseFile(rooms.csv, x0 = nan) accepted the room");
  }
  if (h.probe("INT-2", "parseFile(\"rooms.csv\", \"...\\nh,r,1e300,0,0,10,10,k,l\")")) {
    Data d;
    std::string err;
    parseFile("rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,r,1e300,0,0,10,10,k,l\nh,s,nan,0,0,10,10,k,l\n", d, err);
    h.probed("INT-2", false, "floor 1e300 / nan converted to int");
  }
  // A third storey: the data format allows it, the dresser has heights for two.
  {
    Data d;
    std::string err;
    bool ok = parseFile("rooms.csv", "house,id,floor,x0,y0,x1,y1,kind,label\nh,attic,2,0,0,300,300,bedroom,Attic\n", d, err) &&
              parseFile("looks.csv", "stage,wear_min,wear_max,look,floors\nnew,0,100,kept,3\n", d, err) &&
              parseFile("props.csv", "id,group,w,d,h,surface,surface_z,flat,catalog,taken_at,tips_at,cover_at,needs,source,label\n"
                                     "bed,bed,100,200,50,bed,50,0,-,0,0,0,-,s,Bed\n", d, err) &&
              parseFile("slots.csv", "house,room,slot,group,x,y,z,yaw,needs,label\nh,attic,s1,bed,150,150,0,0,-,Bed\n", d, err);
    h.check(ok, "data.thirdFloor", nullptr, "could not build the 3-storey data: %s", err.c_str());
    h.check(!ok, "dress.thirdFloor", "INT-1",
            "parseFile accepted a room on floor 2 and a look with floors 3; dress() would read kFloorZ[2] (probe: --probe-known)");
    if (ok && h.probe("INT-1", "rooms.csv floor 2 + looks.csv floors 3, then dress()")) {
      House house;
      house.recipe = "h";
      house.occupants.push_back(Occupant{});
      const Result r = dress(d, house);
      h.probed("INT-1", !r.placements.empty(), "dressed a floor-2 room (ASan reports the overflow)");
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  qa::Harness h("interiors", kKnown, argc, argv);
  Data d;
  std::string err;
  if (!loadDir(kDir, d, err)) {
    std::printf("FAIL interiors: cannot load %s: %s\n", kDir.c_str(), err.c_str());
    return 1;
  }
  loading(h);
  tagsAndNeeds(h, d);
  dressing(h, d);
  return h.finish();
}
