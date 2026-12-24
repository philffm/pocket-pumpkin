# Specifications

How each part of Pocket Pumpkin looks and behaves, one page per screen or state. Open [index.html](index.html) in a browser (grouped by area, with a search over titles, descriptions and the texts on the screens; press `/` to search), or on GitHub Pages once it is enabled.

- **What is here:** the 239 design boards that were built or partly built (checked against the code on 2026-12-24), exported 1:1 from the design canvas, plus the decided Family priorities. A page whose list entry says "partly built" shows more than the code does today.
- **What is not:** boards that were never built (they stay sketches in the canvas) and 7 boards that show a photo of a real device (kept out on purpose).
- **Rule:** a design becomes a specification here when it is decided. The ticket holds the goal, the priority (Must, Should, Could or Won't) and the acceptance criteria, and links to the page; the page shows what it should look like. From then on the file here is the truth: change it in a pull request, not in the sketch.

## Every page looks the same

On the left the specification as running text, on the right the screen as HTML (wide boards are shown full width below the text). The text is the Markdown file next to the page (`<page>.md`). The exporter writes it **once**, with the texts that are on the screen as a start and an empty "Behaviour" part, and never overwrites it afterwards: write the description there, run the exporter again, and the page shows it. Most pages still have only the start text; `family-priorities.md` is an example of a finished one.

**The dock is shared.** No page contains a dock of its own: where a board had one (152 boards, in three generations of the design), the page has `<div data-dock></div>` and [dock.js](dock.js) draws the newest dock. Change `dock.js` and every page changes; `data-level="0..10"` sets the brightness bar.

## How the pages are made

`python3 tools/spec_export.py <board>.dc.html docs/spec/<name>.html --ticket "#12"` exports one board. `python3 tools/spec_export.py --all <canvas project folder> docs/spec` exports every built or partly built board and rewrites the index.

The pages need no script from outside and send no request: the web-font links are removed, so a page uses the fonts the reader has (pixel and clock fonts of the games and the clock boards look plainer than in the canvas). A page scales to the window width. Things that look like a real person's are replaced when exporting (an account name, phone numbers, the old project name); **look a board through for anything personal before you add it, this folder is public.**
