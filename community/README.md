# Community apps

Small apps for Shelf's **Community** tab. Each one is a single file of Lua for the [Create kit](../apps/Create/README.md): it runs sandboxed, with no files and no network.

## Send one in

1. Make it with Create on your Kindle, `bridge/create.py`, or by hand ([what an app can do](../apps/Create/guide.txt)).
2. Add it as `community/<id>.lua` (the id: 2 to 14 of `a-z 0-9 -`) with three lines on top:

       -- name: Coffee Tally
       -- by: your name or handle
       -- about: Count today's cups.

3. Open a pull request. A check builds it with the Kindle's Lua and taps through it. A maintainer reads the code; once merged it is packed and appears in Shelf.

Sending an app in means you wrote it or may share it, and you license it under GPL-3.0 like the rest of this repository. Check the text before you send it: everything in the file becomes public.

## For the reviewer

Read the whole file. Say no to names or art of other companies and copies of existing games, to text that asks people to type personal things, and to anything that pretends to do what it cannot (save, send, measure). Take only `.lua` files here, never a `.prc`; the `scope` check fails a PR that changes anything besides `community/<id>.lua`; do not merge one, since it can change the check itself. Merging publishes: a bot packs the app, commits to `main`, and every Shelf offers it (so `git pull` before your next release).

`python3 community/build.py --check` runs the same check on your computer.

## Icon and saving

An app draws its icon in lines starting `--|` above `app{`: a few shapes on a 48 x 48 canvas, which Home shows in all its icon styles (the commands: `apps/Home/shapeicon.h`; an example: `coffee-tally.lua`). Without them it gets Create's icon. What the app keeps in its state is saved after every tap; there is no clock, so it cannot know what "today" is.
