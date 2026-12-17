# Translator style guide

*It's History*, a game by **Apoth/TP**. Owner: Localization studio (LOC).
Read with `glossary.json` (terms), `Translations/README.md` (files) and the row's **Comment**
(where the text appears, which variant it is, what each arg means).

## The game in one paragraph

One small river town, Marrow Falls, across many generations. You live one life, die, and are
reborn in the same town years later, among the people (and stones, and gossip) your past lives
left behind. The tone is dry small-town comedy with a knife in it: most lines are funny, a few,
placed well, are not. The look blends the 80s and 90s with today (VHS next to smartphones), but
no calendar ever says when.

## General rules

- **Write it as a native writer would**, not word for word. Keep the joke, the rhythm and the
  length class (a two-word button stays a short button).
- **Second person is informal** (fr *tu*, de *du*, es *tú*, ru *ты*...) everywhere the game talks to
  the player. Townsfolk address each other as neighbours would in your language.
- **People talk like people**: short sentences, regional but not folksy. Swearing is allowed at an
  M level when a person would swear: match the English, never add or remove it.
- **Variants** (`.v0`, `.v1`...) are picked at random; each must stand alone. Do not merge them or
  make one refer to another.
- **Never leave English in a row to fill it.** Leave the row out until it is translated.
- Keep straight apostrophes inside glossary names (`Lucky's`): the checker compares bytes.
  Use your language's own quotation marks elsewhere.

## Voice by text family

| Family (table) | Voice |
|---|---|
| Headstones, epitaphs (LegacyTemplates `Headstone`, `epitaph*`) | Carved in stone, priced by the letter: short, plain, no exclamation marks. `Here lies` uses your language's headstone formula, in normal case (the UI may set it in capitals). Scratched words are one short word, in capitals where your script has case. |
| Records, wills, deeds (LegacyTemplates `*Record`, `Will`) | The Town Hall clerk: dry, bureaucratic, faintly bored. `THE LAST WILL OF` uses the legal formula. Clerk's notes may be a little sly. |
| The Courier (LegacyTemplates `Newspaper`) | A small-town weekly. Headlines are in headline case in English (the UI may upper-case them): use your press's headline convention, never all capitals in the text. Obituaries are formal and kind, with one honest detail. |
| Gossip and stories (Gossip) | Spoken, colloquial, warped by feeling. Stories lose detail at each hop (names, then details, then superstition): keep that ladder. `{deed}` phrases are past tense with no subject and are glued after a name (`{name} {deed}.`); if your word order cannot take that, tell LOC rather than bending the sentence. |
| NPC lines (NpcLines, Interactions) | Speech bubbles: one breath, spoken, by how the speaker feels about the listener (warm, neutral, cold). Short. |
| Life events, beats (LifeEvents, Beats) | Second-person narration, present tense, wry. Choice buttons: a short verb phrase. |
| The Almanac (RareEvents `almanac`, `sign.cryptic`) | **Cryptic but fair**, at most 90 characters. A riddle the plain `clear` line later resolves: keep every clue that makes it solvable (a number, a place, a person's role). Never names reincarnation, past lives or souls. |
| Echoes (RareEvents `echoes.*`) | In the voice of the channel in the key (radio ad, fortune cookie, graffiti, child's rhyme, stranger, wrong number). They sharpen a Sign, never reveal it alone, never name reincarnation. |
| Hints (RareEvents `hints.faint.*`, `hints.strong.*`) | Same in-world voice as echoes, at most 110 characters. They play whether or not the Almanac has been read: faint when the character is a little way toward the Sign, strong when close. Never name reincarnation. |
| The Notebook (`notebook*`, `clear`, `notebookInk`, `notebookPencil`) | Second person, plain, practical. Ink = known this life; pencil = half-remembered from a past life (hazier). The `clear` line is a plain instruction ("Live to eighty. You're 76."). |
| Achievements (Achievements) | Names are short and wry, the narrator's raised eyebrow ("Extinction"). Descriptions are public (store page): under 110 characters, plain, no spoilers in `hiddenDescription` teasers. Causal-loop achievements share their name with the loop: same words everywhere (glossary). |
| Diaries and letters (LegacyTemplates `Diary`, `Letter`) | First person, private, unpolished. |
| UI (UiStrings) | Short. Keep the life-and-death wordplay of the menus ("Be born", "Keep living", "Leave town"). |

## Rating M, and what never appears

- **Intimacy is off-screen and never described**, in game and in anything public (store page,
  achievements). Only its outcomes appear: a pregnancy, a scandal, jealousy, "they left together".
  Do not make a line more explicit than the English, even where your language's idiom would.
- Death, grief, violence, cruelty, drink and swearing are allowed at an M level, written plainly and
  never for shock alone.
- **Suicide.** A death by suicide is said as "died by suicide" in the most neutral, non-judgemental
  form your language has (avoid "committed" and its equivalents, e.g. prefer de *Suizid* to
  *Selbstmord*). **Never name or hint at a method**, not even through a verb, an object or a place.
  Rows for this death say so in their Comment ("Never name or hint at a method", "The only allowed
  wording"). A dare is a risk, never a wish to die.

## Pronouns and gender

- `{subject_g}|gender(masculine,feminine,neuter)` always has **three** forms. Neuter is the
  they/them form: used when a person's sex is unknown or must not be revealed. It must read
  **naturally** in your language, never as a slash form (*il/elle*) or a marker nobody says.
- Write the whole phrase inside the block so verbs and adjectives agree:
  `{subject_g}|gender(Il est parti,Elle est partie,Cette personne est partie)`.
- **Languages without a neutral pronoun** (fr, de, es, it, pt, pl, ru, uk, cs, ar...): for the
  neuter form, rephrase to avoid the pronoun and the gendered agreement (a noun such as "this person",
  a passive, an impersonal or participle-free construction), or use the person's name **if the
  English row already has a name arg** (you cannot add an arg). Neopronouns (fr *iel*, sv *hen*) only
  if your culture guide below adopts them.
- Languages with no grammatical gender in the phrase (ja, ko, zh, tr, fi): the three forms may be
  identical. That is fine.

## Plural, ordinal and gender syntax (UE `FText::Format`)

- `{n}|plural(one=...,other=...)`: add a form for **every** category your culture uses, or the
  checker fails the row:
  - en `{n}|plural(one=one apple,other={n} apples)`
  - fr `{n}|plural(one={n} pomme,many={n} de pommes,other={n} pommes)` (fr, es, it, pt need `many` for millions)
  - ru `{n}|plural(one={n} яблоко,few={n} яблока,many={n} яблок,other={n} яблока)`
  - pl `{n}|plural(one={n} jabłko,few={n} jabłka,many={n} jabłek,other={n} jabłka)`
  - ar `{n}|plural(zero=...,one=...,two=...,few=...,many=...,other=...)`
  - ja `{n}|plural(other={n}個のりんご)`: only `other`; an extra `one=` is dead text (warning).
- `{n}|ordinal(...)`: en `{n}|ordinal(one=st,two=nd,few=rd,other=th)`, fr `{n}|ordinal(one=er,other=e)`,
  de `{n}.` (no block needed).
- `{g}|gender(...)`: see above. A count arg is never a gender arg and the other way round.
- Quote a form that contains `,` or `)`: `one="a, b"`. Literal `{ } | ` and a backtick are written
  `` `{ `} `| `` `` ``.
- **Do not add a plural or gender block on an arg the English uses as plain text** (warning): the
  game may pass that value as text. Ask LOC to add the selector to the English first.

## Arguments `{...}`

- Every arg of the English must be in the translation, and no other (error). Never translate an arg
  name (`{first}` stays `{first}`). Move args freely within the sentence; never drop one.
- Names (`{first}`, `{name}`, `{other}`, `{surname}`...), addresses (`{house}`, e.g. "14 Wren Street")
  and the credit are filled in by code, as written. Do not inflect around them in ways that need the
  name to change (case endings on names): use a construction that leaves the name in its base form.
- **Name order.** `{name}` is the full name; its order is decided by code per culture. Where the
  English writes `{first} {surname}`, family-name-first languages (ja, ko, zh) may write
  `{surname} {first}` or `{surname}{first}`.
- `{cause}` is a cause-of-death phrase ("a fall", "pneumonia"), inserted mid-sentence; `{deed}` see Gossip.
- `{slot_*}` args are lines of a layout filled from other rows: keep them on their own lines.

## Proper nouns

Town, street, park, district and landmark names (glossary `properNoun`) stay as they are, in Latin
script, unless your culture guide below says otherwise; the checker warns when one goes missing.
Common nouns inside names (`Town Hall`, `The Water Tower`) are `translateConsistently`: pick one
translation and use it everywhere. Founding family surnames (Garrow, Kettle, Whitlock, Pike,
Calloway, Marsh, Thorne, Bell, Quill, Dunn, Ellery, Reyes) are names: never translated, even when
they are puns ("Kettle Black").

## Time and era

- **No real calendar years**, decades, centuries or dates. Years arrive filled in as `{year}`,
  `{born}`, `{died}` ("Year 34"; the glossary's `Year`). Never write a number of a year yourself.
- The 80s and 90s are texture, not a calendar: keep anachronisms (VHS and streaming in one line) as
  they are; do not "fix" them or localise them into a period.
- Seasons and times of day are fine; do not add month or weekday names the English does not have.

## Length

- Every row with a MaxChars must fit it in your language: over MaxChars is an **error**, over 90% a
  **warning** (args count as 8 characters, a block as its longest form).
- English was written to leave about 30% room (budgets: 220 default, 110 achievement descriptions,
  140 speech bubbles). Speech bubbles are 140 **bytes** of UTF-8 in game: Cyrillic and Greek take two
  bytes a letter, CJK three, so aim for about half the characters there.
- If a natural translation cannot fit, do not abbreviate unnaturally: tell LOC (the limit or the UI
  changes, not the meaning).

## The credit

"Apoth/TP" is never translated, transliterated, spaced, re-cased or pseudo-localized. In tables it is
the `{credit}` arg ("A game by {credit}"); translate the words around it only. If the literal
appears anywhere, keep it byte for byte (checker error otherwise). The title *It's History* stays
in English until marketing decides a local title.

## Checking your work

    its_history_loc_cli check-translations Data/Localization/StringTables Data/Localization/Translations \
        --glossary Data/Localization/glossary.json

Errors: format, args, required plural/ordinal forms, three gender forms, MaxChars, the credit and
`doNotTranslate` terms. Warnings: identical to English, dead plural forms, a new selector, 90% of
MaxChars, a missing proper noun, stale rows.

## Culture guides

Each culture's lead records decisions here (pronoun approach for the neuter form, formality, proper
noun exceptions, the local word for Sign, Almanac and Town Hall). Until a culture has an entry, the
defaults above apply.

| Culture | Decisions |
|---|---|
| (none yet) | |
