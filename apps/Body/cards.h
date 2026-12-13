// What Body says. Reworded; facts checked 13 Dec 2026 against the pages listed in docs/BODY.md.
// Change a number or a warning sign only with a page to show for it, and update the date.
#define CHECKED "13 Dec 2026"

typedef struct { const char *title; const char *line[10]; } Card;

static const Card aid[] = {
  { "Choking, adult", {
    "Ask: are you choking? Act if they cannot breathe, cough or make a sound.",
    "1. Tell them to cough.",
    "2. Up to 5 sharp blows between the shoulder blades. Check the mouth after each.",
    "3. Up to 5 pulls on the belly, sharply inwards and upwards.",
    "4. Still stuck: call 112. Repeat 5 blows and 5 pulls.",
    "If they stop responding: start CPR." } },
  { "Choking, child", {
    "Not for a baby under one: call 112 and follow what they tell you.",
    "1. Tell the child to cough.",
    "2. Up to 5 sharp blows between the shoulder blades.",
    "3. Up to 5 pulls on the belly, inwards and upwards.",
    "4. Still stuck: call 112 and repeat.",
    "Do not sweep the mouth with a finger.",
    "After belly pulls, a hospital must see the child, even if all seems well." } },
  { "Heavy bleeding", {
    "1. Press hard on the wound with a clean cloth. Gloves if you have them.",
    "Something stuck in it: leave it, press on both sides.",
    "2. Call 112, or have someone call.",
    "3. Bandage firmly, not so tight that it cuts off the blood.",
    "Blood comes through: add another dressing on top.",
    "4. Lay them down, legs raised, keep them warm." } },
  { "Burns and scalds", {
    "1. Cool running water for 20 minutes. Still worth it up to 3 hours after.",
    "2. Take off clothes and jewellery nearby, but nothing that sticks.",
    "3. Lay cling film over it. Do not wrap it round.",
    "Call 112 if it is large or deep, on the face, genitals or bottom, or from chemicals or electricity.",
    "No butter, oil or cream. Do not burst blisters." } },
  { "Recovery position", {
    "For someone who does not respond but is breathing normally.",
    "1. Kneel beside them. Straighten the legs.",
    "2. Near arm out at a right angle, palm up.",
    "3. Far hand across to the near cheek.",
    "4. Pull the far knee up, foot flat. Roll them towards you.",
    "5. Tilt the head back, chin up, so they can breathe.",
    "6. Call 112 and watch them. After 30 minutes, turn to the other side." } },
};
#define NAID (sizeof(aid) / sizeof(aid[0]))

static const Card cpr = { "CPR", {
  "For someone who does not respond and is not breathing normally.",
  "1. Call 112, on speaker. Send someone for a defibrillator (AED).",
  "2. Heel of your hand in the middle of the chest, other hand on top.",
  "3. Press down 5 to 6 cm and let the chest come back up. 100 to 120 a minute.",
  "4. Trained: 30 presses, then 2 breaths. Not trained: just keep pressing." } };

// the questions, most urgent first. Back and neck; an empty list is skipped.
typedef struct {
  const char *name;
  Card now, today, soon, care;
  UInt8 first, nex;           // its exercises
} Spot;

static const Spot spot[2] = {
  { "Lower back",
    { "Any of these?", {
      "Pain, tingling, weakness or numbness in both legs",
      "No feeling around the genitals or bottom",
      "New trouble with bladder or bowels",
      "Sex suddenly feels different or does not work",
      "Chest pain",
      "It started after a serious accident" } },
    { "Or any of these?", {
      "You feel hot, cold, shivery or unwell",
      "Severe pain that started suddenly, or it is quickly getting worse" } },
    { "And any of these?", {
      "No better after a few weeks at home, or not better with rest, or worse at night",
      "It stops your daily life, or you are worried or cannot cope",
      "You lost weight without trying",
      "A lump or swelling, or your back changed shape",
      "Worse when you sneeze, cough or go to the toilet",
      "It is in the upper back, between the shoulders" } },
    { "What often helps", {
      "Keep moving and carry on with your day. Do not stay in bed for long.",
      "Heat or ice, wrapped in a tea towel.",
      "Ibuprofen can help but does not suit everyone: ask a pharmacist. Paracetamol alone is not advised.",
      "Gentle stretches. Stop if the pain gets worse." } },
    2, 1 },
  { "Neck",
    { "Stiff or sore neck and...?", {
      "A very bad headache",
      "Bright light hurts your eyes",
      "Confused, slurred speech, very sleepy",
      "A rash that does not fade when you press a glass on it",
      "A fit (seizure) for the first time",
      "Very high or very low temperature, or shivering",
      "It started after a serious accident" } },
    { NULL, { NULL } },
    { "And any of these?", {
      "Pain or stiffness that has not gone after a few weeks",
      "Painkillers have not worked",
      "Pins and needles, or a cold arm",
      "You are worried about it" } },
    { "What often helps", {
      "Paracetamol or ibuprofen. Ask a pharmacist if unsure.",
      "A low, firm pillow.",
      "Heat for 20 minutes, 2 to 3 times a day, or cold for 5 minutes, 3 times a day. Wrap it in a tea towel.",
      "No neck collar unless a doctor says so.",
      "Do not drive or cycle if you cannot turn your head." } },
    0, 2 },
};

typedef struct { const char *name, *how; UInt8 hold, reps, pic; } Move;
static const Move move[3] = {
  { "Turn your head", "Sit upright, shoulders down. Turn your head slowly to one side, as far as is comfortable. Hold, come back.", 5, 3, 0 },
  { "Tilt your head", "Sit upright. Hold one shoulder down with the other hand and tilt your head slowly away from it.", 5, 3, 1 },
  { "Side bend", "Stand, feet hip-width apart. Slide one arm down your side as far as is comfortable. Hold, come back.", 2, 3, 2 },
};
