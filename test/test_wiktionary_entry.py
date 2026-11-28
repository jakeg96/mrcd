"""Host test for the Wiktionary entry parser (src/util/WiktionaryEntry.cpp)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "util/WiktionaryEntry.h"
#include <cassert>
#include <cstring>
int main() {
  const std::string html =
      "<h2>glow</h2><section><h4>Etymology</h4><p>From Old English.</p>"
      "<h4>Noun</h4><ul><li>IPA<span>:</span><span class=\"IPA nowrap\">/ɡləʊ/</span>"
      "<span class=\"IPA nowrap\">[ɡloʊ]</span></li></ul>"
      "<p><span class=\"headword-line\"><strong>glow</strong></span></p>"
      "<ol><li><span class=\"usage-label-sense\">(physics)</span> Soft &amp; steady light.\n"
      "<dl><dd><div class=\"h-usage-example\"><i class=\"e-example\">the glow of embers</i></div></dd>"
      "<dd><i class=\"e-example\">a second example</i></dd>"
      "<dd><span class=\"nyms synonym\">Synonyms: radiance</span></dd></dl>"
      "<ol><li>A nested sub-sense.</li></ol></li>"
      "<li>Warmth of feeling:</li></ol>"
      "<h4>Proper noun</h4><ol><li>A surname.</li></ol>"
      "<h4>Synonyms</h4><ul><li>radiance</li></ul>"
      "<h4>Verb</h4><ol><li>To give off light.</li></ol>"
      "<h4>noun</h4><ol><li>A third noun sense.</li></ol></section>";
  wiktionary::Entry entry;
  assert(wiktionary::parse(html, entry));
  assert(entry.pronunciation == "/ɡləʊ/");
  assert(entry.sections.size() == 3);
  const auto& noun = entry.sections[0];
  assert(noun.partOfSpeech == "Noun");
  assert(noun.senses.size() == 3);
  assert(noun.senses[0].text == "Soft & steady light.");
  assert(noun.senses[0].example == "the glow of embers");
  assert(noun.senses[1].text == "Warmth of feeling");
  assert(noun.senses[2].text == "A third noun sense.");
  assert(entry.sections[1].partOfSpeech == "Verb");
  assert(entry.sections[2].partOfSpeech == "Proper noun");  // proper nouns go last

  wiktionary::Entry plain;
  assert(!wiktionary::parse("<b>glow</b> a soft light", plain));
  return 0;
}
'''

with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "wiktionary.cpp"
    exe = Path(directory) / "wiktionary"
    cpp.write_text(HARNESS, encoding="utf-8")
    subprocess.run(["c++", "-std=c++17", "-I", str(ROOT / "src"), str(ROOT / "src/util/WiktionaryEntry.cpp"),
                    str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("Wiktionary entry parser checks passed")
