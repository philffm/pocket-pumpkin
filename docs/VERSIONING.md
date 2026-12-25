# Versioning

How a version number is chosen, what it is used for, and where the rule is weak. Short version: **the number is a counter that the updater and the App Shelf compare; it is not a promise about size or quality.**

## What the number does

| Job | Who reads it | Must it be exact? |
|---|---|---|
| **Order of updates.** The System app offers an update only when the published number is higher than `pumpkin/VERSION`. | `pumpkinos-kindle/shelf.sh` (`newer()`), `release.py` (refuses a number that is not higher) | Yes. A wrong order means a Kindle never sees the update. |
| **Compatibility gate.** `needs 0.82` in `store/apps.txt` hides the Get button on a system older than that. | `apps/Shelf/shelf.c` (`newerThan()`) | Yes. Too low a number installs an app that cannot run. |
| **Telling people what changed.** The first sections of `CHANGELOG.md` become the "What's new" page. | People | No. This is the only soft job. |

The three comparators (Python in `release.py`, awk in `shelf.sh`, C in `shelf.c`) agree: dot-separated whole numbers, compared part by part, a missing part counts as 0 (`1.4` equals `1.4.0`, `0.40` is newer than `0.38.13`).

## The format

`MAJOR.MINOR` or `MAJOR.MINOR.PATCH`. Digits and dots only: **no `-beta`, no `rc1`, no letters.** The comparators would read `1.5-beta` as `1.5`, so a pre-release would look equal to the release.

## Choosing the next number

- **Minor** (`1.5`): a new app, a new screen or setting people notice at once, or anything that changes what an app can rely on (a new library function, a new package layout). If an app in the store will say `needs 1.5`, it is a minor.
- **Patch** (`1.4.4`): a fix, a text, a small addition inside something that exists.
- **Major** (`2.0`): reserved for a break: files or settings that do not carry over, or a new minimum Kindle firmware. None so far; 1.0 was chosen as "this is a product now" (Mesh, Bluesky, one Bluetooth program).
- The CHANGELOG title says which one it is and why when it is not obvious (`(patch, ...)`).
- **Numbers are never renumbered.** A Kindle that has `0.81` treats anything lower as old and would stop updating. This is why 0.x has 185 releases.

## Challenging it (2026-12-24)

What the history shows: 197 numbered releases in two weeks, 185 of them before 1.0, 78 with a patch part. Honest findings:

1. **The rule is not applied evenly.** 1.4.3 has a patch number but holds a feature block (the Games hub with Tilewords and one-phone play, the Clock world map, Family calendars in Nextcloud, dark mode from tokens, keyboard closed at start). By the rule above it is a minor, **1.5**. It stays 1.4.3 (no renumbering), and the next release with a feature block is 1.5.
2. **The number does not say whether a release was tried on a device.** About 100 changelog entries say "not yet tried on a device", yet every release goes to every Kindle at once. The number cannot carry that; the label in the title does, and a Kindle owner cannot see it before updating. Proposal (not built): a second file `dist/latest-next.txt` for releases not yet tried, which only devices that opted in (System > Updates > "Try new releases early") read. Cost: a second package and a switch. Until then: **no release goes out without a deploy to the Paperwhite and an answer from its owner**, as for 1.4.3.
3. **Too many numbers for the reader.** Several releases a day make "What's new" noise. Proposal: a day with several small fixes is one patch release, cut when the day's work is tested, not per commit.
4. **The compatibility gate is a single number.** `needs 1.5` says nothing about which feature is missing, and a Kindle on 1.4.9 sees a Get button greyed out with no reason. It works; if it gets in the way, name capabilities (`needs keyboard-bar`) in `store/apps.txt` and let System report which it has.
5. **Calendar versions (`2026.12.24`) were considered.** They would order updates just as well and tell the reader how old the Kindle's system is. They lose the minor/patch signal and the `needs` numbers already written (`0.38.8`, `1.4`) would stay in the old scheme. Not worth the switch.
6. **No git tags.** The commit of a release is found by its message ("Release 1.4.3"). Proposal: tag it, `git tag v1.4.3 <release commit>`, so a version is one command away from its source. Tags are published with a push, so this waits for a yes each time.

## Cadence: how often a number goes out (rule since 2026-12-25)

On 25 December 2026 three numbers went out in one day (1.5, 1.5.1, 1.6): a feature block, then a one-line reorder of the intro, then the next feature. Each one is an update on every Kindle and a line on the "What's new" page. The rule above says what a number *means*; this says *when* one is cut.

1. **One new number a day at most.** `release.py` refuses a number that is not the one already built when the last published release is less than 20 hours old. `--urgent` is for a crash, lost data or a start that does not work, and the CHANGELOG title says so (`## 1.6.1: fix, the start crashed`). A rebuild of a number that is not pushed yet is not a new release.
2. **Between releases the changes wait under `## Next`** at the top of `CHANGELOG.md`, with no number. `release.py` stops on a top section that is not a number, so a release is always a decision: rename `## Next` to `## X.Y: title`, check it against the list above, build.
3. **A patch is a fix.** A small addition or a small change of order waits for the next minor; it does not get a number of its own. (The 1.5.1 of this day, the intro order, would have been a line under `## Next`.)
4. **Cut when it is tested on a device, not when it is built.** A release that "was not tried on a Kindle" in its own notes is a reason to wait one more day, unless the day's fixes are the point.
5. **A feature block is a minor and says what it needs.** `needs X.Y` in `store/apps.txt` uses the same number, and Shelf greys the button on an older system.
6. **Numbers are never renumbered or taken back**, so a number that went out stays, whatever the next one is.

The weak spot of rule 1 is the same as before: the number cannot say whether a release is safe. The cadence only keeps the number of releases and the number of updates a person has to take down.

## Checklist for a release

1. First section of `CHANGELOG.md`: `## X.Y[.Z]: title`, one `- ` line per change, the first two sentences are what the Kindle shows.
2. Decide minor or patch with the list above. Anything in `store/apps.txt` that needs the new system gets `needs X.Y` with the same number.
3. Stage from the previous package plus what was tested on a device (see [BUILDING.md](BUILDING.md)); `python3 pumpkinos-kindle/release.py <staging>`.
4. Check the package: version, checksums of the key files against what ran on the device, the file list against the previous package. **Run `run.sh`'s list check with the Kindle's own tar** (copy the package to the Kindle's `/tmp`, `tar tzf` it: no entry outside `pumpkin/` and `extensions/`, none named `._*`). Lesson of 2026-12-24: a tarball made on macOS carried `com.apple.provenance` attributes, the Kindle's busybox tar listed them as `._pumpkin` files and the first 1.4.3 package was refused on the device ("damaged or not ours"); `release.py` now builds without attributes and refuses a package with such entries, but only the Kindle's tar proves it. The first, refused 1.4.3 was replaced under the same number because no device had installed it.
5. Push, then read `dist/latest.txt` from GitHub raw and compare size and sha256.
