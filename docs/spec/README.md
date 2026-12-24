# Specifications

A design becomes a specification here once it is decided. The ticket holds the goal, the priority (Must, Should, Could or Won't) and the acceptance criteria, and links to the page in this folder; the page shows what it should look like.

- **Add one:** `python3 tools/spec_export.py <board>.dc.html docs/spec/<name>.html --ticket "#12"`, then add a line to `index.html`. Look the board through for anything personal before you commit: this folder is public.
- **From then on** the file here is the truth. Change it in a pull request, not in the sketch.
- The page needs no scripts from outside and sends no request (no web fonts). It scales to the window.

| Page | What | Ticket |
|---|---|---|
| [family-priorities.html](family-priorities.html) | Family: what we build, in what order | not yet |
