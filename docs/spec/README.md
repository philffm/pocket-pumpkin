# Specifications

How each part of Pocket Pumpkin looks and behaves, one page per screen or state. Open [index.html](index.html) (grouped by area) in a browser, or on GitHub Pages once it is enabled.

- **What is here:** the 239 design boards that were built or partly built (checked against the code on 2026-12-24), exported 1:1 from the design canvas, plus the decided Family priorities. A page whose list entry says "partly built" shows more than the code does today.
- **What is not:** boards that were never built (they stay sketches in the canvas) and 7 boards that show a photo of a real device (kept out on purpose).
- **Rule:** a design becomes a specification here when it is decided. The ticket holds the goal, the priority (Must, Should, Could or Won't) and the acceptance criteria, and links to the page; the page shows what it should look like. From then on the file here is the truth: change it in a pull request, not in the sketch.

## How the pages are made

`python3 tools/spec_export.py <board>.dc.html docs/spec/<name>.html --ticket "#12"` exports one board. `python3 tools/spec_export.py --all <canvas project folder> docs/spec` exports every built or partly built board and rewrites the index.

The pages need no script from outside and send no request: the web-font links are removed, so a page uses the fonts the reader has (pixel and clock fonts of the games and the clock boards look plainer than in the canvas). A page scales to the window width. Things that look like a real person's are replaced when exporting (an account name, phone numbers, the old project name); **look a board through for anything personal before you add it, this folder is public.**
