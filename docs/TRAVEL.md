# Travel

A country on one page, with no network: the emergency number, plug types, voltage, currency, the side of the road, the dialling code, a few phrases (Spanish, French, German, Italian, Portuguese) and three lines of your own (embassy, where you sleep, a note). *App Shelf* ▸ Tools.

**China** also has nine phrases to show (tap one and it fills the screen in large Chinese characters, with the pronunciation; numbers are tones) and a page *Good to know*: paying, blocked sites, passport, water. The characters are pictures drawn from Noto Sans CJK (SIL OFL) by `apps/Travel/tools/gen_zh.py`; payments, the Wikipedia block and train tickets were checked on the web in December 2026, the rest was not.

**Trip** (bottom right) keeps one trip: the day you leave and the day you are back (tap one and pick it in the calendar, the same one Date Book uses; the x beside it clears it), a countdown ("In 5 days", "Day 3 of 8"), and a packing list you tick off. It starts with a plug adapter for the country's plug types plus the usual things; *Add* puts your own on it, *Remove* then a tap takes one off, *New* starts again for the country you were looking at. It lives in `PALM/Travel/trip`. It doesn't talk to Wiki or Departures yet; *Guide* on the country page opens the Wikivoyage article.

Tap the country's name at the top right for another one (37 so far).

**The facts were written by hand from common knowledge and have not been checked against an official source.** Check what matters before you rely on it. They are in `apps/Travel/countries.h`; corrections are welcome.
