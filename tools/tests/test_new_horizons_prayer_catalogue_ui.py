"""Prayer catalogue uses the native spellbook text and shared effect readout."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PrayerCatalogueUITest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (ROOT / "client/windows/SpellbookPrayers.cpp").read_text()

    def test_native_spellbook_font_and_separate_page_headings(self):
        self.assertNotIn("FONT_BIG", self.source)
        self.assertNotIn("FONT_SMALL", self.source)
        self.assertIn("8 + entryWidth / 2, 22, FONT_TINY", self.source)
        self.assertIn("Rect(rightColumn, 16, entryWidth, 46)", self.source)
        self.assertNotIn("bounds.w / 2", self.source)

    def test_faith_shown_once_and_effects_still_use_actual_strength(self):
        self.assertEqual(self.source.count('"Faith " + std::to_string(faith)'), 1)
        self.assertNotIn('"Potency Faith', self.source)
        self.assertIn("ActivePrayer snapshot{prayer, potency, rounds, policy}", self.source)
        self.assertIn("prayerEffect(snapshot, 1)", self.source)
        self.assertIn("strengthBonus > 0", self.source)
        self.assertIn('"\\n\\nDuration: "', self.source)

    def test_six_catalogue_entries_share_images_and_keep_detail_and_filter_modes(self):
        catalogue = (ROOT / "client/battle/CurrentFactionSkillPresentation.h").read_text()
        self.assertIn("constexpr size_t PRAYER_COUNT = 6;", self.source)
        self.assertIn("for(size_t index = 0; index < PRAYER_COUNT; ++index)", self.source)
        self.assertIn("using passiveFactionSkillPresentation::prayerImage;", self.source)
        self.assertIn("ImagePath::builtin(prayerImage(prayer))", self.source)
        images = catalogue.split("inline const char * prayerImage(", 1)[1].split("\n}", 1)[0]
        self.assertEqual(images.count('"NH_prayer_'), 6)
        self.assertIn("return images.at(static_cast<size_t>(prayer))", images)
        self.assertLess(self.source.index("if(choose)"), self.source.index("std::make_shared<PrayerDetails>"))
        self.assertIn("entryNames.emplace_back(consecratedArms::name(prayer))", self.source)
        self.assertIn("TextOperations::isFuzzyMatch(search, entryNames[index])", self.source)
        self.assertIn("WindowBase::close();", self.source)
        self.assertNotIn("castSpell", self.source)
