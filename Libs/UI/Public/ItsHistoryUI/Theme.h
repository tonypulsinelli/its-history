// IT'S HISTORY - UI presentation core
// Plain C++17, same rules as Sim/: no engine headers, no exceptions, no RTTI.
// Colour tokens and font roles. The UE layer mirrors these in UIhUITheme.
#pragma once

#include <cstdint>

namespace ih {
namespace ui {

struct Rgba {
  uint8_t r = 0, g = 0, b = 0, a = 255;
  constexpr float rf() const { return float(r) / 255.0f; }
  constexpr float gf() const { return float(g) / 255.0f; }
  constexpr float bf() const { return float(b) / 255.0f; }
  constexpr float af() const { return float(a) / 255.0f; }
  constexpr bool operator==(const Rgba& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
  constexpr bool operator!=(const Rgba& o) const { return !(*this == o); }
};

constexpr Rgba rgb(uint32_t hex, uint8_t alpha = 255) {
  return Rgba{uint8_t((hex >> 16) & 0xFF), uint8_t((hex >> 8) & 0xFF), uint8_t(hex & 0xFF), alpha};
}

// Design tokens (art direction: warm paper, dark ink panels, four knowledge hues).
namespace color {
constexpr Rgba Paper = rgb(0xF2F0EC);
constexpr Rgba Ink = rgb(0x1D1B18);
constexpr Rgba Panel = rgb(0x1D1B18, 224); // rgba(29,27,24,0.88)
constexpr Rgba PanelText = rgb(0xF3EAD8);
constexpr Rgba Muted = rgb(0xA9A191);
constexpr Rgba InkBlue = rgb(0x2F7FD1);       // ink entries on paper
constexpr Rgba InkBlueOnDark = rgb(0x5AA0EA); // ink entries on a panel
constexpr Rgba EchoAmber = rgb(0xE8A33D);     // traces of past lives (player-only)
constexpr Rgba Pencil = rgb(0x8B867C);        // past-life knowledge on paper
constexpr Rgba PencilOnDark = rgb(0xB5AFA4);
constexpr Rgba Good = rgb(0x6FAE6A);
constexpr Rgba Warning = rgb(0xE0B13A);
constexpr Rgba Danger = rgb(0xD8452F);
constexpr Rgba OmenViolet = rgb(0x9B7BD8);
constexpr Rgba OmenVioletOnDark = rgb(0xB9A2EE);
} // namespace color

enum class FontRole : uint8_t {
  Title,       // Big Shoulders Display: title cards, screen headers, "34 years later"
  UI,          // Inter: everything interactive
  Record,      // IBM Plex Mono: records, headstones, ledgers, dates
  Handwriting, // Caveat: the Notebook's ink and pencil
};

const char* fontFamily(FontRole role);
// The font used for Notebook text when "plain notebook font" is on.
const char* plainNotebookFontFamily();

enum class ColorSafePalette : uint8_t { Off, Deuteranopia, Protanopia, Tritanopia };

const char* toString(ColorSafePalette p);

// A full set of resolved colours. On-dark variants are what panels use; the
// colour-safe variants separate ink < omen < echo by lightness as well as hue,
// with pencil darkest, so they read correctly in greyscale too.
struct Palette {
  Rgba paper, ink, panel, panelText, muted;
  Rgba inkBlue, inkBlueOnDark;
  Rgba echoAmber;
  Rgba pencil, pencilOnDark;
  Rgba good, warning, danger;
  Rgba omenViolet, omenVioletOnDark;
};

Palette paletteFor(ColorSafePalette variant, bool highContrast = false);

// WCAG 2.x relative luminance and contrast ratio (alpha ignored).
double relativeLuminance(Rgba c);
double contrastRatio(Rgba a, Rgba b);

} // namespace ui
} // namespace ih
