# Other scripts: Cyrillic, Greek, Chinese, Japanese, Korean

Palm OS text is Windows-1252, one byte per character. PumpkinOS has a way around that, and the first building blocks are in place.

## What is there (0.79)

- **A language plug-in** (`apps/Unicode`, type `0005`, creator `lang`): PumpkinOS lets an app read its text as UTF-8 and draw each character from a font that belongs to a block of 256 characters. An app asks for it with `LanguageInit(langUTF8)` and `LanguageSelect`; apps that don't, keep Windows-1252, so nothing existing changes. Characters up to U+00FF use the app's own font, the rest come from page fonts in the plug-in (resource `0x3000 + high byte`).
- **Pages in it now:** Latin extended, IPA, Greek, Cyrillic, Armenian, Hebrew and Arabic from Unscii (8x8 at 72 dpi, 16x16 at 144 dpi), and some symbols. `tools/fonts/gen_rcp.py` makes the plug-in's resource file from a folder of page files.
- **Mail opts in:** with the plug-in installed it writes `PALM/Mail/utf8`; `mail.sh` and `mail.lua` then keep the mail as UTF-8 instead of turning it into Windows-1252. Without the plug-in nothing changes. Tried in the simulator with Russian and Greek mail (Latin umlauts next to them are right); not tried on the Kindle.

**Apps that ask for the plug-in now:** Mail, News, Reader, Wiki, Chat, Mesh, Dict, Games, Departures. Departures' helper keeps names as UTF-8 while `PALM/Departures/utf8` exists; `trip_next` stays Windows-1252 because Home and the lock screen read it. Places saved before need no conversion: the plug-in shows a byte that is not UTF-8 as Latin-1. Not yet: Weather has nothing to show in other scripts; Mastodon, Bluesky, Web, Videotext, Highlights, Listen and Claude are still Windows-1252. The plug-in loads a page font when a character of it is first drawn (in the simulator about 1.8 MB less memory than loading all at start). Its package in `store/apps/` keeps the page fonts; they are not in the repo, so a code change replaces only the `dlib` resource in it.

## Emoji (0.80)

Windows-1252 has no emoji. The helper scripts of Mail, Wiki, Mastodon, Reader, Departures and Ride now turn the usual ones into short text (`pumpkinos-kindle/emoji.lua`, and `emoji.awk` made from it for Mastodon): :) :D ;) :( <3 +1 (fire) (check) (sun) (bike) ..., a flag as the two letters of its country; skin tones and joiners are dropped, other emoji left out instead of "?". Not yet in the Claude and Highlights helpers. Picture-like monochrome emoji from a font page (16x16) are a later step and need an emoji font that is not in the repo.

## What is missing, and a rough estimate

Work in days of one person, including checks in the simulator; the Kindle tests come on top.

| Part | What | Days |
|---|---|---|
| Better Cyrillic and Greek | the Unscii glyphs are small and sit too high next to the Palm font; make pages at the same size and baseline (a generator from a hex font such as GNU Unifont, `hex2pages` next to `gen_rcp.py`) | 1-2 |
| Reading in more apps | Wiki, Reader, News, Mastodon, Highlights, Travel and Departures turn text into Windows-1252 in their helper scripts (`latin()` in awk, `.lua`): each gets the same flag file as Mail and keeps UTF-8 | 0.5-1 per app |
| Typing Cyrillic and Greek | the on-screen keyboard in the dock needs a layout page for each and has to insert UTF-8; Graffiti stays Latin | 2-3 |
| Japanese, Chinese and Korean, reading | pages 3000-30FF (kana), 4E00-9FFF (about 21,000 Han characters, 82 pages), AC00-D7AF (Hangul, 44 pages) from Unifont: about 130 page fonts, around 6-8 MB in the plug-in. Needs the Unifont files (not in the repo yet) | 2-3 |
| Japanese and Korean, typing | kana by romaji and Hangul by composing letters are small, rules without a dictionary | 2-3 each |
| Chinese, typing | pinyin needs a dictionary (a few MB) and a candidate list | 4-6 |
| Old data | Memo Pad, Address Book and Date Book hold Windows-1252: an app in UTF-8 mode that opens them shows other bytes wrongly, so those apps move over together, with a one-time conversion of what is stored | 3-4 |
| Layout | line breaks (Chinese and Japanese have no spaces), wider lines, mixed fonts in one row | 1-2 |

**The cheapest useful order:** better Cyrillic/Greek pages, then reading in Wiki, Reader and News (all text comes from outside, nothing stored in Palm databases), then Cyrillic typing, then Han/kana/Hangul pages for reading. Typing Chinese and moving the old data come last.

Not decided: whether UTF-8 should become the system default one day (one switch in Settings, all apps at once), or stay a choice per app as it is now.

Emoji: `apps/emoji.h` is the one list of which emoji has a picture (made by `tools/mesh/gen_emoji.py`). The plug-in draws the real characters itself, so programs pass emoji through unchanged; an app that lets one be typed as its picture code turns it back before it leaves the Kindle.
