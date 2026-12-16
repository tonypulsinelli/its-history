#include "ItsHistoryUI/Theme.h"

#include <cmath>

namespace ih {
namespace ui {

const char* fontFamily(FontRole role) {
  switch (role) {
    case FontRole::Title: return "Big Shoulders Display";
    case FontRole::UI: return "Inter";
    case FontRole::Record: return "IBM Plex Mono";
    case FontRole::Handwriting: return "Caveat";
  }
  return "Inter";
}

const char* plainNotebookFontFamily() { return "Inter"; }

const char* toString(ColorSafePalette p) {
  switch (p) {
    case ColorSafePalette::Off: return "Off";
    case ColorSafePalette::Deuteranopia: return "Deuteranopia";
    case ColorSafePalette::Protanopia: return "Protanopia";
    case ColorSafePalette::Tritanopia: return "Tritanopia";
  }
  return "Off";
}

Palette paletteFor(ColorSafePalette variant, bool highContrast) {
  Palette p;
  p.paper = color::Paper;
  p.ink = color::Ink;
  p.panel = color::Panel;
  p.panelText = color::PanelText;
  p.muted = color::Muted;
  p.inkBlue = color::InkBlue;
  p.inkBlueOnDark = color::InkBlueOnDark;
  p.echoAmber = color::EchoAmber;
  p.pencil = color::Pencil;
  p.pencilOnDark = color::PencilOnDark;
  p.good = color::Good;
  p.warning = color::Warning;
  p.danger = color::Danger;
  p.omenViolet = color::OmenViolet;
  p.omenVioletOnDark = color::OmenVioletOnDark;

  // Colour-safe variants: on dark panels, lightness runs pencil < ink < omen <
  // echo (adjacent contrast >= 1.2:1) and each passes 4.5:1 on the panel.
  // Status colours follow the Okabe-Ito set.
  switch (variant) {
    case ColorSafePalette::Off: break;
    case ColorSafePalette::Deuteranopia:
      p.inkBlue = rgb(0x1F6FCC);
      p.inkBlueOnDark = rgb(0x4D9DF7);
      p.omenViolet = rgb(0x7D63C9);
      p.omenVioletOnDark = rgb(0xC2AEF5);
      p.echoAmber = rgb(0xFFD45C);
      p.pencil = rgb(0x8A857C);
      p.pencilOnDark = rgb(0x8A857C);
      p.good = rgb(0x56B4E9);
      p.warning = rgb(0xF0E442);
      p.danger = rgb(0xD55E00);
      break;
    case ColorSafePalette::Protanopia:
      p.inkBlue = rgb(0x1F6FCC);
      p.inkBlueOnDark = rgb(0x4FA0FA);
      p.omenViolet = rgb(0x7D63C9);
      p.omenVioletOnDark = rgb(0xC6B4F7);
      p.echoAmber = rgb(0xFFD866);
      p.pencil = rgb(0x8A857C);
      p.pencilOnDark = rgb(0x8A857C);
      p.good = rgb(0x56B4E9);
      p.warning = rgb(0xF0E442);
      p.danger = rgb(0xE07B00);
      break;
    case ColorSafePalette::Tritanopia:
      p.inkBlue = rgb(0x0F7F86);
      p.inkBlueOnDark = rgb(0x2FB8BD);
      p.omenViolet = rgb(0xB8457F);
      p.omenVioletOnDark = rgb(0xF59BD2);
      p.echoAmber = rgb(0xFFC4B8);
      p.pencil = rgb(0x8A857C);
      p.pencilOnDark = rgb(0x8A857C);
      p.good = rgb(0x009E73);
      p.warning = rgb(0xCC79A7);
      p.danger = rgb(0xD55E00);
      break;
  }
  if (highContrast) {
    p.panel = rgb(0x0E0D0B, 250);
    p.panelText = rgb(0xFFFFFF);
    p.muted = rgb(0xD6D0C4);
    p.ink = rgb(0x000000);
    p.paper = rgb(0xFFFFFF);
    if (variant == ColorSafePalette::Off) {
      p.pencilOnDark = rgb(0x9C978E);
      p.inkBlueOnDark = rgb(0x7CB8FF);
      p.omenVioletOnDark = rgb(0xD2C0FF);
      p.echoAmber = rgb(0xFFE299);
    }
  }
  return p;
}

namespace {
double themeLinear(uint8_t c) {
  const double v = double(c) / 255.0;
  return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
} // namespace

double relativeLuminance(Rgba c) {
  return 0.2126 * themeLinear(c.r) + 0.7152 * themeLinear(c.g) + 0.0722 * themeLinear(c.b);
}

double contrastRatio(Rgba a, Rgba b) {
  double la = relativeLuminance(a), lb = relativeLuminance(b);
  if (la < lb) {
    const double t = la;
    la = lb;
    lb = t;
  }
  return (la + 0.05) / (lb + 0.05);
}

} // namespace ui
} // namespace ih
