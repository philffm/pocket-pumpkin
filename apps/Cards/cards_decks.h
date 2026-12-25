// cards_decks.h: the starter decks, written to PALM/Cards when the folder has no deck yet.
// Windows-1252: an accented letter is a \x escape followed by "" so the next letter is not read as a hex digit.
typedef struct { const char *file, *text; } StarterDeck;

static const StarterDeck starters[] = {
{ "spanish.txt",
  "# Spanish basics\n"
  "hola|hello\n" "adi\xF3" "s|goodbye\n" "por favor|please\n" "gracias|thank you\n" "s\xED|yes\n" "no|no\n"
  "buenos d\xED" "as|good morning\n" "buenas noches|good night\n" "\xBF" "c\xF3mo est\xE1s?|how are you?\n"
  "agua|water\n" "pan|bread\n" "leche|milk\n" "casa|house\n" "perro|dog\n" "gato|cat\n" "libro|book\n"
  "amigo|friend\n" "familia|family\n" "tiempo|time, weather\n" "hoy|today\n" "ma\xF1" "ana|tomorrow\n" "ayer|yesterday\n"
  "grande|big\n" "peque\xF1o|small\n" "uno|one\n" "dos|two\n" "tres|three\n" "comer|to eat\n" "beber|to drink\n" "d\xF3nde est\xE1 el ba\xF1o?|where is the bathroom?\n" },
{ "german.txt",
  "# German basics\n"
  "Hallo|hello\n" "Tsch\xFC" "ss|bye\n" "Bitte|please, you are welcome\n" "Danke|thank you\n" "Ja|yes\n" "Nein|no\n"
  "Guten Morgen|good morning\n" "Gute Nacht|good night\n" "Wie geht es dir?|how are you?\n"
  "das Wasser|the water\n" "das Brot|the bread\n" "die Milch|the milk\n" "das Haus|the house\n" "der Hund|the dog\n"
  "die Katze|the cat\n" "das Buch|the book\n" "der Freund|the friend\n" "die Familie|the family\n" "die Zeit|the time\n"
  "heute|today\n" "morgen|tomorrow\n" "gestern|yesterday\n" "gro\xDF|big\n" "klein|small\n" "eins|one\n" "zwei|two\n" "drei|three\n" "trinken|to drink\n"
  "Wo ist die Toilette?|where is the toilet?\n" "Ich verstehe nicht|I do not understand\n" },
{ "capitals.txt",
  "# Capitals\n"
  "France|Paris\n" "Germany|Berlin\n" "Italy|Rome\n" "Spain|Madrid\n" "Portugal|Lisbon\n" "United Kingdom|London\n"
  "Ireland|Dublin\n" "Netherlands|Amsterdam\n" "Belgium|Brussels\n" "Austria|Vienna\n" "Switzerland|Bern\n"
  "Poland|Warsaw\n" "Czechia|Prague\n" "Hungary|Budapest\n" "Greece|Athens\n" "Sweden|Stockholm\n" "Norway|Oslo\n"
  "Finland|Helsinki\n" "Denmark|Copenhagen\n" "Russia|Moscow\n" "Turkey|Ankara\n" "Egypt|Cairo\n" "Japan|Tokyo\n"
  "China|Beijing\n" "India|New Delhi\n" "Canada|Ottawa\n" "Mexico|Mexico City\n" "Argentina|Buenos Aires\n"
  "Australia|Canberra\n" "Kenya|Nairobi\n" },
{ "tips.txt",
  "# Study tips\n"
  "Spaced repetition|Review a fact just before you would forget it, and wait longer after every success. Many short reviews beat one long cram.\n"
  "Retrieval practice|Trying to recall an answer from memory strengthens it more than reading it again. Cover the answer first.\n"
  "Interleaving|Mix different topics or problem types in one session instead of doing one block at a time. It feels harder and works better.\n"
  "Sleep|Memories settle during sleep. Go over the hard material in the evening and sleep on it; an all-nighter costs more than it gains.\n"
  "Active recall questions|Turn a heading into a question and answer it without looking. A card is a question, not a copy of the text.\n"
  "Elaboration|Ask why and how, and tie a new fact to something you already know. Connected facts are easier to find again.\n"
  "Explain it simply|Explain an idea in plain words, as to a friend. Where you get stuck is where you have not understood it yet.\n"
  "Short, regular sessions|Ten minutes every day work better than two hours once a week. Stop while it still feels doable.\n" },
};
