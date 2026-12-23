# Family

The household on one page, with no account and no network. **New in 1.4.1; tried only in the simulator.** It comes from App Shelf (Tools).

- **Today** lists everyone with what they have today (`Piano · School`), then the two lists with how many are open, then one pinned note.
- **People** (the button, or Menu > People): type the names with a comma or a line between them, up to six, 13 letters each. Renaming a person keeps their entries; taking one out moves the people after them up, so their entries go with the places, not the names.
- **A person** opens one day at a time (`<` and `>` change the day). **Add** takes a line: a leading time and a title, `15:30 Piano` or `8 School`; without a time it is an all day entry. A tap on an entry asks to delete it.
- **Shopping and Chores**: **Add**, a tap on an item ticks it (ticked items go below the open ones), **Clear ticked** removes them.
- **Pinned note** (a tap on it, or Menu > Pinned note): one short line for everyone, such as a changed lesson.

Everything is in the database `FamilyDB` and the app's preferences on the Kindle; nothing leaves it. A new day redraws the page on its own (the screen only refreshes when something changed).

Not built yet: Nextcloud as an optional source (one calendar per person, a Deck board for the lists), a card on the lock screen, a week view. The design is on the canvas page "Family, sleep screen, Alt-Tab".

## The family book: Tell me more

`docs/familybook/Tell_Me_More.md` (English) and `Erzaehl_mir_mehr.md` (German) are Reader books of 100 questions in 10 chapters (Childhood, Favourites, Would you rather, What if, Memories, Us now, Dreams, Tell me more, Grandparents, Tiny things), one question to a page and an answer line under each (see READER.md, "answer line"). Tap the dotted rows, write a few words, OK. The answers stay on the Kindle in `PALM/Reader/answers/`. `python3 tools/familybook.py` writes both books from the lists in that file.

Built so far: the two books, the answer line in Reader (tested in the simulator: write, keep, show) and the converter. The books do not ship in the package. They are meant to appear only once the Family app is installed (Family writes them into the library; **not built yet**, for now the `.md` files can be copied to `/mnt/us/books` by hand). **Not built yet:** who answered (the pattern per person from Family), Pass the Kindle, a count of answered questions, jump to the next open question, a new edition each year with last year's answer in grey, the doodle box. The design is on the canvas (Family page, "The family book").
