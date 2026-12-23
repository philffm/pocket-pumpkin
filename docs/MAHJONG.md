# Mahjong

![Mahjong: Mei discards, you may pung](mahjong.png)

Real Mahjong for four players: you against Ana, Mei and Kenji, the three computer players, which play on the Kindle without a network. This is not the tile-matching solitaire. Get it from App Shelf (category Games).

## How a hand goes

- There are 144 tiles: characters, dots and bamboo 1 to 9, four winds, three dragons (4 of each), plus 4 flowers and 4 seasons. Everyone gets 13 tiles. A flower or season you draw is put aside and replaced from the back of the wall.
- On your turn you draw one tile, which stands a little apart at the right. **Tap a tile to lift it, tap it again to discard it**, or lift it and tap **Discard**.
- When someone discards a tile you can use, a box asks you: **Pung** (you hold two of it), **Kong** (you hold three), a **Chow** such as 4-5-6 (only on Kenji's discards, because he plays just before you, and only offered when it brings you closer), **Mahjong!** if it completes your hand, or **Pass**. Nothing runs on a timer.
- **Kong** in the button row declares four alike from your hand, or adds a fourth tile to a pung you show. You then draw a replacement tile.
- A complete hand is four sets and a pair. Seven pairs and thirteen orphans count too.
- The dealer is East. When another player wins, the deal moves on; after everyone has dealt, the round wind changes. **Menu ▸ Game Length** sets the East round only (the default, about 4 to 8 hands) or all four rounds.

## The rules: Hong Kong, 3 faan minimum

A win needs at least **3 faan**:

| Faan | For |
|---|---|
| 1 | self-drawn, concealed hand (won on a discard), all chows, each pung of dragons, a pung of your seat wind, a pung of the round wind, each of your own flower and season, no flowers at all, winning on the last tile, winning on a replacement tile |
| 3 | all pungs, mixed one suit (one suit plus honours) |
| 4 | seven pairs |
| 5 | small three dragons |
| 6 | small four winds |
| 7 | pure one suit |
| 8 | big three dragons |
| 10 | all honours |
| 13 | thirteen orphans, big four winds |

Points: 3 faan 8, 4 faan 16, 5 faan 24, 6 faan 32, 7 faan 48, 8 faan 64, 9 faan 96, 10 or more 128. The player who discarded the winning tile pays double and the others pay single. On a self-drawn win all three pay double. Everyone starts with 1000. **Menu ▸ Rules** shows this on the Kindle.

## The coach

The box above your hand says what to do:

- which tile to discard, and how far you then are from being ready;
- when you are ready: the tiles you wait for, how many of them you haven't seen yet, and whether a win on them reaches 3 faan (those that do are drawn with a thick frame);
- when a claim is offered: whether it brings you closer, and that passing keeps your hand concealed (+1 faan);
- warnings: a player who shows three sets may be ready (the tiles they already discarded are safe), or one whose sets are all in one suit.

**Hint** lifts the tile the coach suggests. **Menu ▸ Coach On/Off** turns it off; the box then just says what happened last.

## The computer players

They count the tiles they can see and discard to get closer to a complete hand. They keep pairs of dragons and their own winds, go for one suit when their hand leans that way, and only declare a win with 3 faan. When someone shows three sets they become careful and discard tiles that player has already thrown away. Each runs in a few milliseconds.

The game is saved after every move; leave whenever you like.

## Behind the scenes

`apps/Mahjong/game.c` holds the rules, the scoring, the computer players and the screen. The tiles are 1-bit pictures made by `gen_tiles.py` (the characters come from Noto Sans CJK, SIL OFL 1.1) in two sizes: 27 × 36 for your hand and 20 × 27 for the table. Building with `AUTOPLAY` set to 1 makes the computer play your seat too, which is how the rules are tested (hundreds of hands, every tile accounted for).
