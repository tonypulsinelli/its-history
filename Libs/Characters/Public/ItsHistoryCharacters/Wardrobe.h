#pragma once
// Outfit picking from the garment catalogue (Data/Characters/wardrobe.csv).
// See SourceArt/Characters/Docs/WARDROBE.md for the rules this follows.
#include "ItsHistoryCharacters/Appearance.h"

#include <string>
#include <vector>

namespace ihc {

enum class Era : uint8_t { Eighties, Nineties, Modern, Count };
enum class SocialClass : uint8_t { Working, Middle, Wealthy, Count };
enum class Slot : uint8_t { Top, Bottom, Fullbody, Outer, Shoes, Headwear, Accessory, Count };
enum class Formality : uint8_t { Casual, Work, Formal, Sleep, Count };
enum class Season : uint8_t { Warm, Cold, Any };
// Conventional dress (Tony, 2026-12-16): a garment is worn by anyone, or by one sex only.
enum class Dress : uint8_t { Any, Feminine, Masculine };

// The dress a person of this sex wears in town: Female -> Feminine, Male -> Masculine.
Dress conventionalDress(Sex s);

const char* toString(Era e);         // "80s" "90s" "modern"
const char* toString(SocialClass c); // "working" "middle" "wealthy"
const char* toString(Slot s);
const char* toString(Formality f);

struct Garment {
  std::string id;
  Slot slot = Slot::Top;
  std::string name;
  unsigned eras = 0;     // bit per Era
  unsigned classes = 0;  // bit per SocialClass
  unsigned stages = 0;   // bit per Stage
  std::vector<std::string> jobs; // empty = "any" (everyday wear)
  std::string cut;       // fitted | straight | any (fit hint for the mesh)
  Dress dress = Dress::Any; // CSV "dress": f | m | any
  Season season = Season::Any;
  Formality formality = Formality::Casual;
  double weight = 1.0;
  std::vector<std::string> palette; // colour token names
};

struct Catalogue {
  std::vector<Garment> garments;
  std::vector<std::string> errors; // one line per rejected row; empty = clean
};

// Parses the CSV text (header row required, exact column names). Never throws.
Catalogue parseWardrobeCsv(const std::string& text);

struct OutfitRequest {
  Stage stage = Stage::Adult;
  Era currentEra = Era::Modern;
  Era formativeEra = Era::Modern; // the era they were a teen in (60% of picks)
  SocialClass socialClass = SocialClass::Middle;
  std::string job;                // "" or a job tag: farm, sawmill, store, ...
  Formality formality = Formality::Casual;
  Season season = Season::Warm;
  uint64_t seed = 0;              // person seed + day, for variety
  std::string familyColour;       // optional token the household echoes
  Dress wearer = Dress::Any;      // conventionalDress(sex); Any = no filter (tools, tests)
};

struct OutfitPiece {
  const Garment* garment = nullptr;
  std::string colour; // chosen palette token
};

struct Outfit {
  std::vector<OutfitPiece> pieces; // in Slot order
  bool complete = false;           // has (top+bottom or fullbody) and shoes where the stage wears them
};

Outfit pickOutfit(const Catalogue& c, const OutfitRequest& r);

} // namespace ihc
