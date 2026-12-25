# Third-party components

vellum is MIT licensed (see `LICENSE`). What is distributed with it keeps its own licence; the
full texts are installed in `share/licenses/vellum/`.

| Component | How it is distributed | Licence |
|---|---|---|
| Skia | linked | BSD 3-Clause |
| md4c | linked | MIT |
| toml++ 3.4.0 | compiled in | MIT |
| Hunspell 1.7.6 | linked | MPL 1.1 (also offered under GPL and LGPL) |
| es_ES and ar dictionaries | data files | MPL 1.1 (also offered under GPL and LGPL) |
| en_US dictionary (SCOWL) | data files | permissive, see its `license.txt` |
| fr_FR dictionary | data files | MPL 2.0 |
| de_DE, it_IT, hi_IN and bn_BD dictionaries | data files | GPL (see each folder) |
| pt_BR and id_ID dictionaries | data files | LGPL 3 (pt_BR also MPL) |
| ru_RU dictionary | data files | BSD |
| Graphviz (with an included leak patch) | linked | Eclipse Public License |
| MicroTeX | linked | MIT |
| Latin Modern Math | font file | GUST Font License |
| Inter | font files | SIL OFL 1.1 |
| JetBrains Mono | font files | SIL OFL 1.1 |
| Source Serif 4 | font files | SIL OFL 1.1 |
| Noto Color Emoji | font file | SIL OFL 1.1 |
| Noto Sans (symbols, Arabic, Hebrew, Devanagari, Bengali, Thai and CJK) | font files | SIL OFL 1.1 |

The dictionaries are independent data files that vellum reads at run time; they are not linked
into the program. The GPL ones are shipped with their licence texts, and removing their folders
from `assets/dictionaries/` leaves them out of a build.

On Linux, SDL3, libcurl, FreeType, HarfBuzz, ICU and FontConfig are used as system libraries.
The Windows installer carries them (except FontConfig, unused there) and copies their licences
into the `licenses` folder.
