# Wiki

Wikipedia and the [Wikivoyage](https://en.wikivoyage.org) travel guide, on *App Shelf* ▸ Cloud.

- **Search...**, tap a result, and read it as pages (**<** **>** or the page keys).
- Switch between **Wikipedia** and **City guide** (Wikivoyage), and the language (en, de, es, fr).
- Everything you read is **kept** (the last 40, plus the survival pack) and opens without a network. **Remove** forgets one.
- **Links** (while reading) lists the kept articles that belong with this one: they share a category, or one links to the other. Each article keeps its categories and the articles it links to; the list is worked out on the Kindle from what you kept. Articles kept before this version have none: read them again.
- From **Travel**, **Read more** and **Travel guide** open the English article about the country.
- **The survival pack** (Offgrid ▸ Library ▸ *Get survival pack*): about 45 Wikipedia articles a language (English, German or both) kept the same way as the ones you read; they show in Wiki's list, do not count against the 40 and stay until you remove them. Offgrid's Library lists everything Wiki kept and opens an article here (`PALM/Wiki/open` with `art<TAB>n`). See [Offgrid](OFFGRID.md), Library. Not tried against Wikipedia or on a Kindle yet.

Very long articles are cut at about 60,000 characters. Tables and pictures are left out.

`wiki.sh` and `wiki.lua` (started by `run.sh`) do the fetching; the articles are in `PALM/Wiki`. Besides `art/<n>.txt` there is `art/<n>.meta` (lines `c<TAB>category`, `l<TAB>linked article`, from one more question to the same site: hidden categories left out, at most 40 categories and 500 links). The request `related<TAB>n` writes `related` (best match first, at most 8) and sets the status to `related`. No Wikidata is used.

**With encryption on** ([Encryption](ENCRYPTION.md)) the texts of the kept articles are encrypted one by one on the drive (`pumpkin/private/wiki/`) and only the last 4 opened are decrypted in RAM; opening another one takes a moment ("opening..."): the app asks `wiki.sh` with `load<TAB>n`, which decrypts it into `art/<n>.txt`. The list, the links files and the sizes (`sizes`, for Offgrid) stay in the encrypted storage in RAM. Needs this version of the Wiki app (it writes `PALM/Wiki/ondemand`); with an older one the texts stay in RAM. Changing the passphrase does not touch them; turning encryption off decrypts them back. Tests: `sh tools/wiki_private_test.sh`. Not tried on a Kindle yet.

## Licence of the text
The text is by the Wikipedia and Wikivoyage authors, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). An article's authors are listed in its page history on the site, under the same title.
