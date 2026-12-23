# Mail

Mail over IMAP and SMTP with any provider that has them: Fastmail, iCloud, Gmail, GMX, Yahoo, or your own server. One app, three views of the same messages, chosen at the top right (the choice is remembered):

- **Inbox**: newest first, a dot for unread.
- **People**: one row per sender, with how many are unread; a tap shows the mail of that person.
- **Triage**: Today, Later, Done. Each row has **Later** and **Done**; the list gets shorter as you go. **Later** sets the follow-up flag on the server (Flagged: the star in Thunderbird and Gmail, the flag in Outlook and Apple Mail), so the Later list also shows what you flagged on other devices. **Done** removes the flag and marks the mail read; the Done list is kept on the Kindle only. In the Done list **Archive all** moves every done mail to the archive folder in one request. **Menu > Archive...** switches on "Done archives the mail" (off at first: Done then moves the mail at once) and picks the folder from the server's own list; "automatic" takes the folder the server marks as archive (Gmail: All Mail), else a folder called Archive.
- **Sent** and **Drafts** are in the same list.

Open a message to read it (HTML is turned into text with some structure: headings in bold, lists, quotes, table cells; attachments and links are listed). A mail with an **invitation** (.ics) starts with a card: title, time (in your time zone), place, and what Date Book already has then; **Add to Date Book** puts it in, with a daily, weekly, monthly or yearly repeat; the Nextcloud sync sends it on. Accepting or declining by mail is not there yet, and a repeat with several weekdays and a count is kept without an end. **Reply** quotes the message; **New** writes a new one; **To:** in the writing window lists your Address Book contacts that have an e-mail address. Menu: New message, Check mail, Search (sender and subject), Mark all read, Accounts (sign out), About.

## Setting up

Open Mail, pick your provider, type your address and password. Gmail and iCloud need an **app password** (made in your account's security settings), not your own password. Microsoft and Outlook accounts only allow a web sign-in and do not work. The password is typed in the clear on the Kindle's screen, then the app writes it to a file that `mail.sh` takes at once; it is kept in `/mnt/us/mail.netrc` (mode 600), outside Palm OS, and never appears on a command line. **Menu > Accounts** removes it.

## How it works

`mail.sh` (started by `run.sh`) does the network work with curl: the app writes one-line requests to `PALM/Mail/request` (`setup`, `check <folder>`, `open <folder> <uid>`, `read`, `unread`, `trash`, `archive`, `send`, `folders`, `signout`) and reads `PALM/Mail/status`, `index`, `msg/<uid>` and `boxes`. `mail.lua` decodes messages (RFC 2047 words, quoted-printable, base64, multipart, HTML to text, UTF-8 to Windows-1252) and builds the mail you send. The newest 40 messages of a folder are kept; Later and Done are stored in `PALM/Mail/triage` on the Kindle only (they are not IMAP flags).

Not yet: other scripts than Latin (Cyrillic and Greek show when the Unicode plug-in from App Shelf is installed, see SCRIPTS.md; Chinese, Japanese and Korean show as `?`), attachments you can open, pictures, checking by itself on a timer.

`tools/mailtest/fake_mail_server.py` is a small IMAP and SMTP server for testing the helper with curl on a computer.
