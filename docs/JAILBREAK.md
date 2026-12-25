# Jailbreaks: one way through, whatever your Kindle

There is no single jailbreak for every Kindle. Amazon patches holes, so which method works depends on **the model and the exact firmware version**, and it changes every few months. What does stay the same is what Pocket Pumpkin needs from a jailbreak, and that is what this page is built around:

> **Pocket Pumpkin needs two things: a way to run a shell script as root, and firmware 5.16.3 or later.** Everything else is the jailbreak's business.

So the way through is always the same four steps, and only step 2 differs from Kindle to Kindle.

1. **Find your firmware.** Settings > Device options > Device info shows the version (for example 5.17.0) and the serial number. Do this first, and **do not update** afterwards; an update can close the door you are about to use.
2. **Let the wizard choose the jailbreak.** Enter the first 8 digits of the serial number and the firmware version in the [Jailbreak Wizard](https://kindlemodding.org/jailbreak-wizard.html) of kindlemodding.org and follow the guide it names. The table below says what each method needs, so you know what to expect.
3. **Get a launcher** (see [What you have after the jailbreak](#what-you-have-after-the-jailbreak)). KUAL is the usual one; some methods do not bring it.
4. **Install the package** ([README](../README.md#install)) and **check your device** with `tools/device-report.sh` (it only reads).

If the wizard has nothing for your firmware, the site says it plainly: there is no way to estimate when one comes, and you cannot downgrade without a jailbreak. Fill the Kindle's storage so it does not update by itself (the [Prevent Automatic Updates](https://kindlemodding.org/jailbreaking/prevent-auto-update/) page) and wait.

## The methods (as listed on kindlemodding.org, read on 2026-12-24)

The pages do not list firmware ranges or models for most methods: the wizard decides. Where a column says "not listed", that is what the page says. Check the page itself before you act; it is newer than this table.

| Method | Released | Needs | Notes |
|---|---|---|---|
| [WinterBreak](https://kindlemodding.org/jailbreaking/WinterBreak/) | 1 Jan 2025 | a registered Kindle, a PC and cable, Wi-Fi | Does **not** work on firmware 5.18.1 and later. The hotfix is already in |
| [WinterBreak2](https://kindlemodding.org/jailbreaking/WinterBreak2/) | no date | a supported model and firmware, a PC, Wi-Fi, the Kindle's browser | Below firmware 5.16.4 the page says to try WinterBreak instead |
| [AdBreak](https://kindlemodding.org/jailbreaking/AdBreak/) | 24 Sep 2025 | an ad-supported, registered Kindle, a PC | Uses the lock screen ads; it does not turn them off |
| [SpringBreak](https://kindlemodding.org/jailbreaking/SpringBreak/) | 22 Jun 2026 | a registered Kindle, a PC, airplane mode | Fills the storage itself; the hotfix is already in |
| [Nosebleed](https://kindlemodding.org/jailbreaking/Nosebleed/) | 2 Mar 2026 | a supported model and firmware, a PC, the Kindle's browser | |
| [Sanctuary](https://kindlemodding.org/jailbreaking/Sanctuary/) | 30 Jun 2026 | a supported model and firmware, Wi-Fi, the Kindle's browser | Can take about 20 minutes. If a browser check fails, update to the latest jailbreakable firmware first. The hotfix is already in |
| [SpiderCat](https://kindlemodding.org/jailbreaking/SpiderCat/) | 1 Sep 2026 | a supported model and firmware, Wi-Fi; **no PC** | The jailbreak is a book you open on the Kindle |
| [Véra](https://kindlemodding.org/jailbreaking/Vera/) | 10 Aug 2026 | a supported model and firmware, Wi-Fi, the Kindle's browser | Your model is chosen from a list on the page. Firmware between 5.17 and 5.19.6 that is not in the list: the page says to try the nearest one, "not guaranteed" |
| [Shadow](https://kindlemodding.org/jailbreaking/Shadow/) | 26 Oct 2026 | a PC with admin rights, Wi-Fi on the PC | You need the 10-digit build number from Device info |

Older methods (LanguageBreak and the ones before it) are under "Legacy" on the site. LanguageBreak is said to work only up to firmware 5.16.2.1.1, which is **below** what Pocket Pumpkin needs; see [Firmware below 5.16.3](#firmware-below-5163).

Every page says that updates are blocked for you afterwards. The **hotfix** ([page](https://kindlemodding.org/jailbreaking/Legacy/post-jailbreak/setting-up-a-hotfix/)) is what keeps a jailbreak after a later update; methods that already include it say so, and for the others you install it yourself. It must be run again after every update.

## What you have after the jailbreak

This is the part that matters for Pocket Pumpkin. Find your case:

| After the jailbreak you have | How you start Pocket Pumpkin | Where it is described |
|---|---|---|
| **KUAL** (installed from the "What's next" pages: KUAL and MRPI, about 220 MB free) | KUAL > Pocket Pumpkin > Start | [README](../README.md#install), the usual way, works on both tested Kindles |
| **A scriptlet runner, no KUAL** (some newer methods) | copy `PocketPumpkin.sh` from `pumpkin/scriptlets` into the `documents` folder and open it in the library | [README](../README.md#start-and-stop). Works from the library on a WinterBreak Kindle (tried); **not tried yet on one without KUAL** |
| **SSH** (Jobman on the Paperwhite 2024, or KOReader's server) | `ssh root@<kindle> /mnt/us/pumpkin/run.sh` | [INSTALL-PAPERWHITE-2024.md](INSTALL-PAPERWHITE-2024.md), the long way but it always works; also your way back when the screen freezes |

**The way that works on every Kindle is SSH:** it does not depend on KUAL or on a library trick, it lets you read the logs and it is your rescue line. If you are the first on your model, set it up before anything else.

## Firmware below 5.16.3

Kindles whose firmware stops before 5.16.3 use soft-float code. The package does not run on them as it is: it has to be built for them ([PORTING.md](PORTING.md), [BUILDING.md](BUILDING.md)). Whether a newer firmware is available to you depends on your model and on the jailbreak you used; do not update without reading what the hotfix and your method say.

## What you need to know before you start

- Jailbreaking may breach Amazon's terms and may void your warranty ([disclaimer](../README.md#disclaimer)). Back up first.
- Methods and ranges change. This page was written from kindlemodding.org on 2026-12-24 and will age; if it disagrees with the site, the site is right. A correction is a welcome pull request.
- Register or do not register: some methods need a registered Kindle (an Amazon account on it), others need the opposite. The wizard asks.

## Does it fit in the RAM?

Amazon does not publish the RAM of its Kindles, and the places that list specifications mostly leave it out; the cases found are in [COMPATIBILITY.md](COMPATIBILITY.md#memory). What Pocket Pumpkin itself uses was measured only in the simulator: about **80 MB** resident with Home open (a 64-bit build; the 32-bit Kindle build is smaller, and the Kindle's own interface can be stopped at the start, which frees most of what it uses). On a Kindle with 512 MB that should be fine; **under 512 MB nobody has tried it**. `tools/device-report.sh` records the Kindle's total memory (`mem_total_kb`) and the figure is what we are collecting: please post it in your [device report](https://github.com/philffm/pocket-pumpkin/issues/new?template=device-report.md).
