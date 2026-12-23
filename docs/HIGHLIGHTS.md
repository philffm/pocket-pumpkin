# Highlights

What you marked in books on this Kindle, book by book (newest first), and the words you looked up with the sentences you found them in. Get it from App Shelf (Tools). It needs the system update 0.38.8 or later.

`highlights.sh` reads `documents/My Clippings.txt` and `system/vocabulary/vocab.db` when the app opens and writes small copies under `PALM/Highlights/`. Both files are only read; the database is copied first. Bookmarks are left out, and a passage you marked again shows once.

Passages marked in Reader and Wiki (`apps/ksel.h`) are in `PALM/Highlights/palm` and show as their own titles in front of the books.

**Words** shows the words kept in Dict (its *Keep in my word list* checkbox, `PALM/Dict/words`) first, newest first, then the Kindle's looked-up words (newest first). A word kept after Look up in Reader or Wiki carries its sentence and the book's or article's title; a word looked up in Dict itself shows "Palm OS" as its source. The app reads Dict's file itself, so these show without the helper and at once.

Not there yet: marking text inside Travel.
