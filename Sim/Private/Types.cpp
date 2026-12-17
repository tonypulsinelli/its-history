#include "ItsHistory/Model.h"
#include "ItsHistory/Types.h"

namespace ih {

const char* toString(BuildingStage s) {
  switch (s) {
    case BuildingStage::Pristine: return "well kept";
    case BuildingStage::Worn: return "worn";
    case BuildingStage::Shabby: return "shabby";
    case BuildingStage::Derelict: return "derelict";
    case BuildingStage::Ruin: return "a ruin";
    case BuildingStage::EmptyLot: return "an empty lot";
  }
  return "?";
}

const char* toString(BuildingKind k) {
  switch (k) {
    case BuildingKind::House: return "house";
    case BuildingKind::School: return "school";
    case BuildingKind::TownHall: return "town hall";
    case BuildingKind::Cemetery: return "cemetery";
    case BuildingKind::Workplace: return "workplace";
  }
  return "?";
}

const char* toString(RecordKind k) {
  switch (k) {
    case RecordKind::BirthRecord: return "birth record";
    case RecordKind::DeathRecord: return "death record";
    case RecordKind::MarriageRecord: return "marriage record";
    case RecordKind::Deed: return "deed";
    case RecordKind::Newspaper: return "newspaper";
    case RecordKind::Diary: return "diary";
    case RecordKind::Letter: return "letter";
    case RecordKind::DeadLetter: return "sealed letter";
    case RecordKind::Headstone: return "headstone";
    case RecordKind::Almanac: return "almanac";
    case RecordKind::Will: return "will";
    case RecordKind::AdoptionRecord: return "adoption record";
  }
  return "?";
}

const char* toString(KnowledgeSource s) {
  switch (s) {
    case KnowledgeSource::Lived: return "lived";
    case KnowledgeSource::Told: return "told";
    case KnowledgeSource::Read: return "read";
    case KnowledgeSource::PublicRecord: return "public record";
  }
  return "?";
}

const char* toString(FactKind k) {
  switch (k) {
    case FactKind::Birth: return "Birth";
    case FactKind::Death: return "Death";
    case FactKind::Bond: return "Bond";
    case FactKind::Breakup: return "Breakup";
    case FactKind::Wedding: return "Wedding";
    case FactKind::Conception: return "Conception";
    case FactKind::Sabotage: return "Sabotage";
    case FactKind::Insult: return "Insult";
    case FactKind::Friendship: return "Friendship";
    case FactKind::Feud: return "Feud";
    case FactKind::MovedIn: return "MovedIn";
    case FactKind::MovedOut: return "MovedOut";
    case FactKind::Building: return "Building";
    case FactKind::Diary: return "Diary";
    case FactKind::Slip: return "Slip";
    case FactKind::Town: return "Town";
    case FactKind::Achievement: return "Achievement";
    case FactKind::Reincarnation: return "Reincarnation";
    case FactKind::Killing: return "Killing";
    case FactKind::Omen: return "Omen";
    case FactKind::Resemblance: return "Resemblance";
    case FactKind::Adoption: return "Adoption";
  }
  return "?";
}

const char* toString(DeathKind k) {
  switch (k) {
    case DeathKind::None: return "none";
    case DeathKind::Illness: return "illness";
    case DeathKind::OldAge: return "old age";
    case DeathKind::Childbirth: return "childbirth";
    case DeathKind::Accident: return "accident";
    case DeathKind::Killed: return "killed";
    case DeathKind::Suicide: return "suicide";
  }
  return "?";
}

const char* toString(LifeStage s) {
  switch (s) {
    case LifeStage::Infant: return "infant";
    case LifeStage::Child: return "child";
    case LifeStage::Adolescent: return "adolescent";
    case LifeStage::Adult: return "adult";
    case LifeStage::Elder: return "elder";
  }
  return "?";
}

BuildingStage Building::stage(double ruinBelow, double lotBelow) const {
  if (condition < lotBelow) return BuildingStage::EmptyLot;
  if (condition < ruinBelow) return BuildingStage::Ruin;
  if (condition < 40) return BuildingStage::Derelict;
  if (condition < 60) return BuildingStage::Shabby;
  if (condition < 80) return BuildingStage::Worn;
  return BuildingStage::Pristine;
}

bool Soul::hasAchievement(const std::string& name) const {
  for (const auto& a : achievements)
    if (a == name) return true;
  return false;
}

} // namespace ih
