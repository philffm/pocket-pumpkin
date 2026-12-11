// NCDeckDB: the Nextcloud Deck boards on the Kindle, shared by the Nextcloud app (which rebuilds it from the
// server on every sync) and the Deck app (which shows it and records changes as API calls in
// /PALM/Nextcloud/out/deck_*.api for the next sync).
//
// One record per board, stack or card, in the server's order: a board, its stacks, each followed by its cards.
// Record = DeckHdr, then the title and the description, each 0-terminated.
#ifndef DECKDB_H
#define DECKDB_H

#define DECKDB      "NCDeckDB"
#define DECKCREATOR 'NCdk'

#define DECK_BOARD 0
#define DECK_STACK 1
#define DECK_CARD  2

#define DECK_LOCAL 0x01   // card made on the Kindle, not on the server yet (id is a local number)

typedef struct {
  UInt8  type;       // DECK_BOARD, DECK_STACK or DECK_CARD
  UInt8  flags;
  UInt16 pad;
  UInt32 id;         // Deck id (board, stack or card)
  UInt32 board;      // board id (stacks and cards)
  UInt32 stack;      // stack id (cards)
  Int32  order;
  UInt32 srvStack;   // card's stack on the server (moves made here are sent from there)
  char   due[28];    // card due date as Deck sends it (ISO 8601), "" for none
  char   done[28];   // when the card was marked done (ISO 8601), "" if not done
  char   owner[40];  // card owner's user id (Deck wants it back on updates)
} DeckHdr;

#endif
