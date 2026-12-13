#include <gtest/gtest.h>
#include <mishmesh/text/Fonts.h>
#include <mishmesh/text/KeyboardLayouts.h>
#include <mcufont.h>

using namespace mishmesh;

namespace {

// Raw width, not mf_character_width - that one substitutes the fallback glyph's
// width for anything the font lacks, which is exactly what we need to detect.
bool renders(const Font* f, uint16_t cp) {
  return f->character_width(f, (mf_char)cp) != 0;
}

void eachCodepoint(const char* utf8, void (*fn)(uint16_t, void*), void* ctx) {
  if (!utf8) return;
  mf_str p = utf8;
  mf_char ch;
  while ((ch = mf_getchar(&p)) != 0) fn((uint16_t)ch, ctx);
}

// Caption is Tom Thumb 3x6 and ships Latin-1 only; Latin Extended-A
// is left out on purpose (unreadable at that size, so it draws the block
// placeholder). See regenerate.sh. Asserted below in CaptionOmitsLatinExtendedA.
bool skipFor(const char* fontName, uint16_t cp) {
  return fontName[0] == 'C' && cp >= 0x0100 && cp <= 0x017F;
}

struct Missing {
  const Font* font;
  const char* fontName;
  const char* code;
};

void checkOne(uint16_t cp, void* ctx) {
  Missing* m = (Missing*)ctx;
  if (skipFor(m->fontName, cp)) return;
  if (!renders(m->font, cp)) {
    ADD_FAILURE() << m->fontName << " cannot render U+" << std::hex << cp
                  << " used by layout " << m->code;
  }
}

void sweep(const Font* font, const char* fontName) {
  for (int i = 0; i < kbdLayoutCount(); i++) {
    const KbdLayout& l = kbdLayoutAt(i);
    Missing m{font, fontName, l.code};
    for (int c = 0; c < 9; c++) {
      eachCodepoint(l.lower[c], checkOne, &m);
      eachCodepoint(l.upper[c], checkOne, &m);
      eachCodepoint(l.capsLower[c], checkOne, &m);
      eachCodepoint(l.capsUpper[c], checkOne, &m);
    }
  }
}

}  // namespace

// The invariant that keeps layouts and atlases in step: anything a keyboard can
// produce must have a real glyph, in every font that renders message text.
TEST(LatinFontCoverage, EveryLayoutCodepointRendersInBody) {
  sweep(fontBody(), "Body");
}

TEST(LatinFontCoverage, EveryLayoutCodepointRendersInSubtitle) {
  sweep(fontSubtitle(), "Subtitle");
}

TEST(LatinFontCoverage, EveryLayoutCodepointRendersInCaption) {
  sweep(fontCaption(), "Caption");
}

TEST(LatinFontCoverage, CyrillicRemovedFromAllAtlases) {
  for (uint16_t cp = 0x0400; cp <= 0x04FF; cp++) {
    EXPECT_FALSE(renders(fontBody(), cp));
    EXPECT_FALSE(renders(fontSubtitle(), cp));
    EXPECT_FALSE(renders(fontCaption(), cp));
  }
}

TEST(LatinFontCoverage, SwedishAndPunctuationRemain) {
  for (uint16_t cp : {0x00C5,0x00C4,0x00D6,0x00E5,0x00E4,0x00F6,0x2013,0x2026}) {
    EXPECT_TRUE(renders(fontBody(), cp));
    EXPECT_TRUE(renders(fontSubtitle(), cp));
    EXPECT_TRUE(renders(fontCaption(), cp));
  }
}

// Stated so the exclusion in skipFor() is a documented contract, not a silent gap.
TEST(LatinFontCoverage, CaptionOmitsLatinExtendedA) {
  EXPECT_FALSE(renders(fontCaption(), 0x0141));   // Ł
  EXPECT_FALSE(renders(fontCaption(), 0x015F));   // ş
  EXPECT_TRUE(renders(fontCaption(), 0x00E9));    // é - Latin-1 is present
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
