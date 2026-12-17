// Loading Data/Interiors (a game by Apoth/TP). Owner: Interiors (INT).
// The files are plain CSV: '#' lines are comments, the first other line is the
// header, no quoting (no field contains a comma).
#include "ItsHistoryInteriors/Interiors.h"
#include "ItsHistoryInteriors/Exterior.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace ihi {
namespace {

constexpr double kMaxNumber = 1e6; // cm, days, money: all far below this
constexpr int kMaxFloor = 9;

struct Table {
  std::vector<std::string> header;
  std::vector<std::vector<std::string>> rows;
  std::vector<int> lines; // source line of each row
};

std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : line) {
    if (c == ',') {
      out.push_back(cur);
      cur.clear();
    } else if (c != '\r') {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

Table readTable(const std::string& text) {
  Table t;
  size_t at = 0;
  int lineNo = 0;
  while (at <= text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    ++lineNo;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    if (t.header.empty()) {
      t.header = split(line);
    } else {
      t.rows.push_back(split(line));
      t.lines.push_back(lineNo);
    }
    if (end == text.size()) break;
  }
  return t;
}

class Reader {
public:
  Reader(const std::string& file, const Table& t, std::string& error) : file_(file), t_(t), error_(error) {}

  bool need(const std::vector<std::string>& cols) {
    for (size_t i = 0; i < t_.header.size(); ++i) index_[t_.header[i]] = int(i);
    for (const std::string& c : cols) {
      if (index_.count(c) == 0) return fail(0, "missing column '" + c + "'");
    }
    for (size_t r = 0; r < t_.rows.size(); ++r) {
      if (t_.rows[r].size() != t_.header.size()) {
        return fail(t_.lines[r], "has " + std::to_string(t_.rows[r].size()) + " fields, header has " +
                                     std::to_string(t_.header.size()));
      }
    }
    return true;
  }

  size_t rows() const { return t_.rows.size(); }
  const std::string& s(size_t r, const char* col) const { return t_.rows[r][size_t(index_.at(col))]; }

  bool num(size_t r, const char* col, double& out) {
    const std::string& v = s(r, col);
    char* end = nullptr;
    out = std::strtod(v.c_str(), &end);
    if (v.empty() || end == nullptr || *end != '\0') return fail(t_.lines[r], std::string(col) + " '" + v + "' is not a number");
    // Reject nan/inf and absurd sizes (QA-LF-INT-2): nothing in a house is a kilometre long.
    if (!(out >= -kMaxNumber && out <= kMaxNumber)) return fail(t_.lines[r], std::string(col) + " '" + v + "' is out of range");
    return true;
  }
  bool integer(size_t r, const char* col, int& out) {
    double d = 0;
    if (!num(r, col, d)) return false;
    if (!(d >= -1e6 && d <= 1e6)) return fail(t_.lines[r], std::string(col) + " is out of range");
    out = int(d);
    if (double(out) != d) return fail(t_.lines[r], std::string(col) + " must be a whole number");
    return true;
  }
  bool flag(size_t r, const char* col, bool& out) {
    int v = 0;
    if (!integer(r, col, v)) return false;
    if (v != 0 && v != 1) return fail(t_.lines[r], std::string(col) + " must be 0 or 1");
    out = v == 1;
    return true;
  }
  bool rect(size_t r, Rect& out) {
    if (!num(r, "x0", out.x0) || !num(r, "y0", out.y0) || !num(r, "x1", out.x1) || !num(r, "y1", out.y1)) return false;
    if (out.x0 >= out.x1 || out.y0 >= out.y1) return fail(t_.lines[r], "box is empty or inverted");
    return true;
  }
  bool floorNo(size_t r, int& out) {
    if (!integer(r, "floor", out)) return false;
    if (out < 0 || out > kMaxFloor) return fail(t_.lines[r], "floor must be 0.." + std::to_string(kMaxFloor));
    return true;
  }
  bool fail(int line, const std::string& what) {
    error_ = file_ + (line > 0 ? ":" + std::to_string(line) : std::string()) + ": " + what;
    return false;
  }
  int line(size_t r) const { return t_.lines[r]; }

private:
  std::string file_;
  const Table& t_;
  std::string& error_;
  std::map<std::string, int> index_;
};

bool parseRooms(Reader& rd, Data& d) {
  if (!rd.need({"house", "id", "floor", "x0", "y0", "x1", "y1", "kind", "label"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Room room;
    room.house = rd.s(r, "house");
    room.id = rd.s(r, "id");
    room.kind = rd.s(r, "kind");
    room.label = rd.s(r, "label");
    if (!rd.floorNo(r, room.floor) || !rd.rect(r, room.box)) return false;
    if (d.room(room.house, room.id) != nullptr) return rd.fail(rd.line(r), "duplicate room " + room.id);
    d.rooms.push_back(room);
  }
  return true;
}

bool parseKeepouts(Reader& rd, Data& d) {
  if (!rd.need({"house", "id", "floor", "x0", "y0", "x1", "y1", "why"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    KeepOut k;
    k.house = rd.s(r, "house");
    k.id = rd.s(r, "id");
    k.why = rd.s(r, "why");
    if (!rd.floorNo(r, k.floor) || !rd.rect(r, k.box)) return false;
    d.keepouts.push_back(k);
  }
  return true;
}

bool parseSlots(Reader& rd, Data& d) {
  if (!rd.need({"house", "room", "slot", "group", "x", "y", "z", "yaw", "needs", "label"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Slot s;
    s.house = rd.s(r, "house");
    s.room = rd.s(r, "room");
    s.id = rd.s(r, "slot");
    s.group = rd.s(r, "group");
    s.needs = rd.s(r, "needs");
    s.label = rd.s(r, "label");
    if (!rd.num(r, "x", s.x) || !rd.num(r, "y", s.y) || !rd.num(r, "z", s.z) || !rd.integer(r, "yaw", s.yaw)) return false;
    for (const Slot& o : d.slots) {
      if (o.house == s.house && o.id == s.id) return rd.fail(rd.line(r), "duplicate slot " + s.id);
    }
    d.slots.push_back(s);
  }
  return true;
}

bool parseProps(Reader& rd, Data& d) {
  if (!rd.need({"id", "group", "w", "d", "h", "surface", "surface_z", "flat", "catalog", "taken_at", "tips_at",
                "cover_at", "needs", "source", "label"}))
    return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Prop p;
    p.id = rd.s(r, "id");
    p.group = rd.s(r, "group");
    p.surface = rd.s(r, "surface");
    p.catalog = rd.s(r, "catalog");
    p.needs = rd.s(r, "needs");
    p.source = rd.s(r, "source");
    p.label = rd.s(r, "label");
    if (!rd.num(r, "w", p.w) || !rd.num(r, "d", p.d) || !rd.num(r, "h", p.h) || !rd.num(r, "surface_z", p.surfaceZ) ||
        !rd.flag(r, "flat", p.flat) || !rd.integer(r, "taken_at", p.takenAt) || !rd.integer(r, "tips_at", p.tipsAt) ||
        !rd.integer(r, "cover_at", p.coverAt))
      return false;
    if (p.w <= 0 || p.d <= 0 || p.h <= 0) return rd.fail(rd.line(r), "size must be positive");
    if (d.prop(p.id) != nullptr) return rd.fail(rd.line(r), "duplicate prop " + p.id);
    d.props.push_back(p);
  }
  return true;
}

bool parseClutter(Reader& rd, Data& d) {
  if (!rd.need({"id", "group", "on", "rooms", "per_m2", "max", "house_max", "wear_from", "wear_full", "fade_from", "fade_full",
                "needs", "echo", "note"}))
    return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    ClutterRule c;
    c.id = rd.s(r, "id");
    c.group = rd.s(r, "group");
    c.on = rd.s(r, "on");
    c.rooms = rd.s(r, "rooms");
    c.needs = rd.s(r, "needs");
    c.note = rd.s(r, "note");
    if (!rd.num(r, "per_m2", c.perM2) || !rd.integer(r, "max", c.max) || !rd.integer(r, "house_max", c.houseMax) || !rd.num(r, "wear_from", c.wearFrom) ||
        !rd.num(r, "wear_full", c.wearFull) || !rd.num(r, "fade_from", c.fadeFrom) ||
        !rd.num(r, "fade_full", c.fadeFull) || !rd.flag(r, "echo", c.echo))
      return false;
    if (c.wearFull < c.wearFrom || c.fadeFull < c.fadeFrom) return rd.fail(rd.line(r), "ramp edges out of order");
    d.clutter.push_back(c);
  }
  return true;
}

bool parseRecords(Reader& rd, Data& d) {
  if (!rd.need({"kind", "group", "on", "hide_below"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    RecordRule k;
    k.kind = rd.s(r, "kind");
    k.group = rd.s(r, "group");
    k.on = rd.s(r, "on");
    if (!rd.integer(r, "hide_below", k.hideBelow)) return false;
    d.records.push_back(k);
  }
  return true;
}

bool hasRooms(const Data& d, const std::string& house) {
  for (const Room& room : d.rooms) {
    if (room.house == house) return true;
  }
  return false;
}

bool parseDoors(Reader& rd, Data& d) {
  if (!rd.need({"house", "id", "floor", "x", "y", "z", "width", "height", "facing", "kind", "note"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Door door;
    door.house = rd.s(r, "house");
    door.id = rd.s(r, "id");
    door.kind = rd.s(r, "kind");
    door.note = rd.s(r, "note");
    if (!rd.floorNo(r, door.floor) || !rd.num(r, "x", door.x) || !rd.num(r, "y", door.y) || !rd.num(r, "z", door.z) ||
        !rd.num(r, "width", door.width) || !rd.num(r, "height", door.height) || !rd.num(r, "facing", door.facing))
      return false;
    if (door.id.empty()) return rd.fail(rd.line(r), "door has no id");
    if (door.width <= 0 || door.height <= 0) return rd.fail(rd.line(r), "door has no opening");
    if (door.facing != 0 && door.facing != 90 && door.facing != 180 && door.facing != 270)
      return rd.fail(rd.line(r), "facing must be 0, 90, 180 or 270");
    if (door.kind != "front" && door.kind != "back") return rd.fail(rd.line(r), "kind must be front or back");
    if (!hasRooms(d, door.house)) return rd.fail(rd.line(r), "no recipe " + door.house + " in rooms.csv");
    for (const Door& o : d.doors) {
      if (o.house == door.house && o.id == door.id) return rd.fail(rd.line(r), "duplicate door " + door.id);
    }
    d.doors.push_back(door);
  }
  return true;
}

bool parseWindows(Reader& rd, Data& d) {
  if (!rd.need({"house", "room", "id", "floor", "x", "y", "sill", "width", "height", "azimuth", "size", "curtain", "note"}))
    return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Window w;
    w.house = rd.s(r, "house");
    w.room = rd.s(r, "room");
    w.id = rd.s(r, "id");
    w.curtain = rd.s(r, "curtain");
    w.note = rd.s(r, "note");
    if (!rd.floorNo(r, w.floor) || !rd.num(r, "x", w.x) || !rd.num(r, "y", w.y) || !rd.num(r, "sill", w.sill) ||
        !rd.num(r, "width", w.width) || !rd.num(r, "height", w.height) || !rd.num(r, "azimuth", w.azimuth) ||
        !rd.num(r, "size", w.size))
      return false;
    if (w.width <= 0 || w.height <= 0) return rd.fail(rd.line(r), "window has no glass");
    if (w.azimuth < 0 || w.azimuth >= 360) return rd.fail(rd.line(r), "azimuth must be 0..359");
    if (w.size < 0 || w.size > 1) return rd.fail(rd.line(r), "size must be 0..1");
    if (d.room(w.house, w.room) == nullptr) return rd.fail(rd.line(r), "no room " + w.house + "/" + w.room);
    if (d.room(w.house, w.room)->floor != w.floor) return rd.fail(rd.line(r), "floor differs from room " + w.room);
    for (const Window& o : d.windows) {
      if (o.house == w.house && o.id == w.id) return rd.fail(rd.line(r), "duplicate window " + w.id);
    }
    d.windows.push_back(w);
  }
  return true;
}

bool parseStoreys(Reader& rd, Data& d) {
  if (!rd.need({"house", "floor", "z", "height", "note"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Storey st;
    st.house = rd.s(r, "house");
    if (!rd.floorNo(r, st.floor) || !rd.num(r, "z", st.z) || !rd.num(r, "height", st.height)) return false;
    if (st.height <= 0) return rd.fail(rd.line(r), "height must be positive");
    for (const Storey& o : d.storeys) {
      if (o.house == st.house && o.floor == st.floor) return rd.fail(rd.line(r), "duplicate floor");
    }
    d.storeys.push_back(st);
  }
  return true;
}

bool validFloors(const std::string& list) {
  if (list == "*" || list == "-") return true;
  std::string cur;
  for (size_t i = 0; i <= list.size(); ++i) {
    if (i == list.size() || list[i] == '|') {
      if (cur.size() != 1 || cur[0] < '0' || cur[0] > char('0' + kMaxFloor)) return false;
      cur.clear();
    } else {
      cur += list[i];
    }
  }
  return true;
}

bool parseRecipeRows(Reader& rd, Data& d) {
  if (!rd.need({"building_kind", "workplace", "recipe", "job_tag", "opens", "closes", "work_floors", "note"})) return false;
  static const char* const kKinds[] = {"House", "School", "TownHall", "Cemetery", "Workplace"};
  for (size_t r = 0; r < rd.rows(); ++r) {
    RecipeRow row;
    row.kind = rd.s(r, "building_kind");
    row.workplace = rd.s(r, "workplace");
    row.recipe = rd.s(r, "recipe");
    row.jobTag = rd.s(r, "job_tag");
    row.workFloors = rd.s(r, "work_floors");
    row.note = rd.s(r, "note");
    bool knownKind = false;
    for (const char* k : kKinds) knownKind = knownKind || row.kind == k;
    if (!knownKind) return rd.fail(rd.line(r), "unknown building_kind '" + row.kind + "'");
    if (row.workplace.empty() || row.recipe.empty()) return rd.fail(rd.line(r), "workplace and recipe can't be empty");
    if (row.jobTag != "-" && (row.jobTag.rfind("job_", 0) != 0 || row.jobTag.size() <= 4))
      return rd.fail(rd.line(r), "job_tag must be '-' or job_<name>");
    const bool opens = rd.s(r, "opens") != "-", closes = rd.s(r, "closes") != "-";
    if (opens != closes) return rd.fail(rd.line(r), "give both opens and closes, or neither");
    if (opens) {
      if (!rd.num(r, "opens", row.opens) || !rd.num(r, "closes", row.closes)) return false;
      if (row.opens < 0 || row.opens > 24 || row.closes < 0 || row.closes > 24)
        return rd.fail(rd.line(r), "opening hours must be 0..24");
      row.hasHours = true;
    }
    if (!validFloors(row.workFloors)) return rd.fail(rd.line(r), "work_floors must be '*', '-' or floors like 0|1");
    for (const RecipeRow& o : d.recipes) {
      if (o.kind == row.kind && o.workplace == row.workplace)
        return rd.fail(rd.line(r), "duplicate row " + row.kind + "/" + row.workplace);
    }
    d.recipes.push_back(row);
  }
  return true;
}

bool parseLooks(Reader& rd, Data& d) {
  if (!rd.need({"stage", "wear_min", "wear_max", "look", "floors"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    LookRow l;
    l.stage = rd.s(r, "stage");
    l.look = rd.s(r, "look");
    if (!rd.num(r, "wear_min", l.wearMin) || !rd.num(r, "wear_max", l.wearMax) || !rd.integer(r, "floors", l.floors) ||
        l.floors < 0 || l.floors > kMaxFloor + 1)
      return false;
    if (!d.looks.empty() && d.looks.back().wearMax != l.wearMin) return rd.fail(rd.line(r), "stages must touch");
    d.looks.push_back(l);
  }
  return true;
}

bool parseParams(Reader& rd, Data& d) {
  if (!rd.need({"param", "wear_from", "wear_full", "lo", "hi", "vacant"})) return false;
  for (size_t r = 0; r < rd.rows(); ++r) {
    Param p;
    p.name = rd.s(r, "param");
    if (!rd.num(r, "wear_from", p.wearFrom) || !rd.num(r, "wear_full", p.wearFull) || !rd.num(r, "lo", p.lo) ||
        !rd.num(r, "hi", p.hi))
      return false;
    if (rd.s(r, "vacant") != "-") {
      p.hasVacant = true;
      if (!rd.num(r, "vacant", p.vacant)) return false;
    }
    d.params.push_back(p);
  }
  return true;
}

bool parseTuning(Reader& rd, Data& d) {
  if (!rd.need({"key", "value"})) return false;
  Tuning& t = d.tuning;
  for (size_t r = 0; r < rd.rows(); ++r) {
    const std::string& k = rd.s(r, "key");
    double v = 0;
    if (!rd.num(r, "value", v)) return false;
    if (k == "elder_age") t.elderAge = int(v);
    else if (k == "young_home_max_age") t.youngHomeMaxAge = int(v);
    else if (k == "reader_min") t.readerMin = v;
    else if (k == "ambitious_min") t.ambitiousMin = v;
    else if (k == "social_min") t.socialMin = v;
    else if (k == "romantic_min") t.romanticMin = v;
    else if (k == "tidy_min") t.tidyMin = v;
    else if (k == "messy_max") t.messyMax = v;
    else if (k == "unhealthy_max") t.unhealthyMax = v;
    else if (k == "educated_min") t.educatedMin = v;
    else if (k == "wealthy_min") t.wealthyMin = v;
    else if (k == "poor_max") t.poorMax = v;
    else if (k == "mourning_days") t.mourningDays = int(v);
    else if (k == "wear_jitter") t.wearJitter = int(v);
    else if (k == "clutter_gap_cm") t.clutterGapCm = v;
    else return rd.fail(rd.line(r), "unknown key " + k);
  }
  return true;
}

bool readFile(const std::string& path, std::string& out) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) return false;
  char buf[4096];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

} // namespace

const Room* Data::room(const std::string& house, const std::string& id) const {
  for (const Room& r : rooms) {
    if (r.house == house && r.id == id) return &r;
  }
  return nullptr;
}

const Prop* Data::prop(const std::string& id) const {
  for (const Prop& p : props) {
    if (p.id == id) return &p;
  }
  return nullptr;
}

std::vector<const Prop*> Data::group(const std::string& g) const {
  std::vector<const Prop*> out;
  for (const Prop& p : props) {
    if (p.group == g) out.push_back(&p);
  }
  return out;
}

// House A's floors: the fallback for a recipe or floor storeys.csv doesn't list.
constexpr double kDefaultFloorZ[2] = {40.0, 360.0};
constexpr double kDefaultCeiling[2] = {300.0, 280.0};

double Data::floorZ(const std::string& house, int floor) const {
  for (const Storey& s : storeys) {
    if (s.house == house && s.floor == floor) return s.z;
  }
  return kDefaultFloorZ[floor > 0 ? 1 : 0];
}

double Data::ceilingHeight(const std::string& house, int floor) const {
  for (const Storey& s : storeys) {
    if (s.house == house && s.floor == floor) return s.height;
  }
  return kDefaultCeiling[floor > 0 ? 1 : 0];
}

const std::vector<std::string>& fileNames() {
  static const std::vector<std::string> names = {"tuning.csv",  "rooms.csv",   "keepout.csv", "slots.csv",
                                                 "props.csv",   "clutter.csv", "records.csv", "looks.csv",
                                                 "params.csv",  "storeys.csv", "windows.csv",
                                                 "doors.csv",   "recipes.csv"};
  return names;
}

bool parseFile(const std::string& name, const std::string& text, Data& out, std::string& error) {
  Table t = readTable(text);
  Reader rd(name, t, error);
  if (name == "rooms.csv") return parseRooms(rd, out);
  if (name == "keepout.csv") return parseKeepouts(rd, out);
  if (name == "slots.csv") return parseSlots(rd, out);
  if (name == "props.csv") return parseProps(rd, out);
  if (name == "clutter.csv") return parseClutter(rd, out);
  if (name == "records.csv") return parseRecords(rd, out);
  if (name == "looks.csv") return parseLooks(rd, out);
  if (name == "params.csv") return parseParams(rd, out);
  if (name == "tuning.csv") return parseTuning(rd, out);
  if (name == "storeys.csv") return parseStoreys(rd, out);
  if (name == "windows.csv") return parseWindows(rd, out);
  if (name == "doors.csv") return parseDoors(rd, out);
  if (name == "recipes.csv") return parseRecipeRows(rd, out);
  error = name + ": unknown file";
  return false;
}

namespace {
// Every room must stand on a storey its building has (QA-LF-INT-1): a house
// storeys.csv doesn't list has House A's two floors.
bool checkFloors(const Data& d, std::string& error) {
  for (const Room& room : d.rooms) {
    bool listed = false, any = false;
    for (const Storey& st : d.storeys) {
      if (st.house != room.house) continue;
      any = true;
      listed = listed || st.floor == room.floor;
    }
    if (any ? !listed : room.floor > 1) {
      error = "rooms.csv: room " + room.house + "/" + room.id + " is on floor " + std::to_string(room.floor) +
              ", which storeys.csv doesn't list";
      return false;
    }
  }
  return true;
}

// Every recipe recipes.csv names has rooms (INT-06): a typo would leave buildings bare.
bool checkRecipes(const Data& d, std::string& error) {
  for (const RecipeRow& row : d.recipes) {
    if (row.recipe == "-") continue;
    bool rooms = false;
    for (const Room& room : d.rooms) rooms = rooms || room.house == row.recipe;
    if (!rooms) {
      error = "recipes.csv: " + row.kind + "/" + row.workplace + " names recipe " + row.recipe + ", which rooms.csv doesn't have";
      return false;
    }
  }
  return true;
}
} // namespace

bool loadDir(const std::string& dir, Data& out, std::string& error) {
  for (const std::string& name : fileNames()) {
    std::string text;
    if (!readFile(dir + "/" + name, text)) {
      error = dir + "/" + name + ": cannot read";
      return false;
    }
    if (!parseFile(name, text, out, error)) return false;
  }
  return checkFloors(out, error) && checkRecipes(out, error) && checkDoors(out, error);
}

} // namespace ihi
