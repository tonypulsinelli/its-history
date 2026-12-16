#pragma once
// The animation catalogue: every planned animation row, where its clips come
// from, and the small tables the router reads (verb aliases, moods, height
// bands, gait speeds). It's History, a game by Apoth/TP. Animation studio.
//
// Data lives in Data/Characters/animations.csv (character studio, the list)
// and Data/Animation/*.csv (this studio). The catalogue only parses text; the
// caller reads the files (loadFile is a small helper for tools and tests).
//
// Plain C++17: no engine headers, no exceptions, no RTTI, no RNG.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ihanim {

// Same tokens and order as Libs/Characters Stage and the CSVs.
enum class Stage : uint8_t { Baby, Toddler, Child, Teen, YoungAdult, Adult, Elder, Count };
constexpr int kStageCount = int(Stage::Count);
const char* toString(Stage s);
bool parseStage(const std::string& token, Stage& out);
// Continuous age -> stage, the same start ages the character studio uses (0,1,4,13,20,36,60).
Stage stageForAge(double ageYears);

using StageMask = uint8_t;
constexpr StageMask bit(Stage s) { return StageMask(1u << unsigned(s)); }
constexpr StageMask kAllStages = StageMask((1u << kStageCount) - 1u);

enum class Layer : uint8_t { FullBody, UpperBody, Additive, Face };
enum class Sync : uint8_t { Solo, Paired, Group };
enum class Method : uint8_t { Retarget, Keyframe, FacePose, Procedural, Camera, Unknown };
const char* toString(Layer l);
const char* toString(Sync s);
const char* toString(Method m);

struct Row {
  std::string id, category, name;
  StageMask stages = 0;
  bool loop = false;
  int priority = 1;         // 0 = P0, 1 = P1, 2 = P2
  Layer layer = Layer::FullBody;
  Sync sync = Sync::Solo;
  double durationS = 1.0;
  // From Data/Animation/sources.csv
  Method method = Method::Unknown;
  std::string primary, fallback, childRoute, status;
  // From Data/Animation/height_bands.csv ("same" if not listed)
  uint8_t bands = 1;        // bit per HeightBand
  bool covers(Stage s) const { return (stages & bit(s)) != 0; }
};

enum class HeightBand : uint8_t { Same, AdultChild, AdultToddler, AdultElder, Count };
const char* toString(HeightBand b);
constexpr uint8_t bandBit(HeightBand b) { return uint8_t(1u << unsigned(b)); }

struct MoodEntry {
  std::string mood, mmTag, bodyAdditive, face, walkSuffix, idleSuffix;
};

struct Gait { double walk = 0, jog = 0, run = 0; };   // authored m/s at full body size; 0 = gait not allowed

struct Alias { std::string verb; Stage stage; bool needsCane; std::string row; };

class Catalog {
public:
  // Each loader takes the whole file text. They return false and fill `error`
  // on the first bad line; rows already parsed are kept.
  bool loadAnimations(const std::string& csv, std::string& error);
  bool loadSources(const std::string& csv, std::string& error);
  bool loadAliases(const std::string& csv, std::string& error);
  bool loadMoods(const std::string& csv, std::string& error);
  bool loadHeightBands(const std::string& csv, std::string& error);
  bool loadGait(const std::string& csv, std::string& error);
  // Loads all six files from a repo root ("<root>/Data/Characters/animations.csv", ...).
  bool loadRepo(const std::string& repoRoot, std::string& error);

  const Row* find(const std::string& id) const;
  const std::vector<Row>& rows() const { return rows_; }
  const MoodEntry* mood(const std::string& name) const;
  const Gait& gait(Stage s) const { return gait_[int(s)]; }
  const std::vector<Alias>& aliases() const { return aliases_; }
  // Rows in animations.csv that sources.csv does not mention (must be empty).
  std::vector<std::string> rowsWithoutSource() const;

private:
  std::vector<Row> rows_;
  std::map<std::string, size_t> index_;
  std::vector<Alias> aliases_;
  std::vector<MoodEntry> moods_;
  Gait gait_[kStageCount];
};

bool loadFile(const std::string& path, std::string& out);

}  // namespace ihanim
