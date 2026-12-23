# App Shelf sources

App Shelf can show Palm apps from more than one place. A source is a folder on any web server (a GitHub
repository works) with an `index.txt` and, usually, the apps in `apps/`.

## Format

`index.txt` is UTF-8 or Windows-1252, one app a line, fields separated by `|`, lines starting with `#`
ignored:

    id|Name|Category|KB|files|sha256s|creator|description|changed|needs|news

| Field | |
|---|---|
| `id` | short and unique: `a-z 0-9 . _ -` |
| `Category` | `Games`, `Tools` or `Cloud` |
| `files` | `.prc`/`.pdb` files, comma separated. A plain name is read from the source's `apps/` folder; a full `https://` address is read from there |
| `sha256s` | one SHA-256 per file, same order. A file that doesn't match is not installed |
| `creator` | the app's four-letter creator code, as in the `.prc` |
| `changed` | Unix time of the last change (may be empty) |
| `needs` | the system release the app needs, for example `0.46` (may be empty) |
| `news` | what is new, entries separated by `~` (may be empty) |

`store/make_index.py DIR` writes it from `DIR/apps.txt` (`id|Name|Category|files|creator|description`),
`DIR/changes.txt` (`id|release|text`, newest first, optional) and the files in `DIR/apps/`.

## Which sources a Kindle reads

In this order; an id or creator that an earlier source has is not taken again.

| Source | Where | Offers |
|---|---|---|
| `velin` | [velin-nav](https://github.com/philffm/velin-nav), `palmos/store` | only `ride` |
| `kindle-palmos` | this repository, `store` | the built-in store |
| `palmdb` | this repository, `store/classics` | tried classics, loaded straight from [palmdb.net](https://palmdb.net) |

Your own go in `pumpkin/shelf.conf`:

    SHELF_SOURCES="mine=https://example.com/palm club=https://example.org/store"

A source that can't be reached keeps the list it gave last time. An app's page says where it comes from
when that isn't this repository.

**Only add sources you trust.** The checksum shows that a file is the one the source listed, not that the
source is harmless. Sources deliver Palm apps only; helper scripts always come with the system.
