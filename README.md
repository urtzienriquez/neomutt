# This is the NeoMutt Project

## This fork (branch `modern-ui`)

NeoMutt with a modern look out of the box, Vim's keys, and a cursor in the reader.

- **Defaults** (`default_rc.c`, read before any config file): the terminal's own colours
  only (light and dark themes both work; unread mail bold yellow), threads collapsed
  and newest first (a collapsed thread shows its latest date, and closes again when you
  leave the message), a sidebar with unread counts and an arrow (`$sidebar_indicator_char`, "▶") on the open folder (bold), the status bar on top, a short header
  list, and Esc cancels at once (25 ms unless `$ESCDELAY` is set).
- **Keys**, as Vim's and webmail's: `Enter` reads the conversation, `q` goes
  back (up: from a message to the list, from the list to the folders; it never quits), `:q` quits (`:q!`
  without saving), `j` `k` `gg` `G` `^d` `^u` `^f` `^b` (as in Vim: the
  highlighted line moves, and the list with it, so it keeps its row; in the reader, the
  cursor), `/` `?` `n` `N`,
  `s`/`S` sort (keeping/flipping the direction), `L` filter, `Space` select (see below),
  `r` `R` `f` `m` reply, all, forward, new, `d` delete, `u` undelete, `M` move, `C` copy, `F`
  star, `I`/`U` read/unread, `a` attachments, `za` a thread, `zM` `zR` close or open all (as in Vim), `]]` `[[` next/previous thread (in a conversation: the cursor to the next/previous message, nothing opens or folds), `zt`/`zf` threads
  or a flat list, `E` edit a draft. No key is both a key and the start of others (the
  old `z`, `Z`, `*` and the attachments' `g` were), so nothing waits. A key bound to
  `noop` does nothing, quietly. `q` goes back everywhere, never out of NeoMutt; `Esc` cancels.
  `g?` shows the help: every key here, grouped.
- **One key, one meaning, on every screen**: `Space` select, `Enter`/`l` open, `h` back
  out (`q` too), `o` open in its program (mailcap: qutebrowser, zathura, feh...; `O` as
  text), `s`/`S` sort, `L` filter, `d`/`u` delete/undelete, `C` copy (a message to a
  folder, an attachment to a file), `p` print, `|` pipe, `H` headers, `za` fold (a thread,
  an attachment's parts, quoted text), `r` `R` `gr` `f` `b` reply, all, list, forward,
  bounce, `J`/`K` the conversation's next/previous message, `Ctrl-E`/`Ctrl-Y` scroll a
  line, `Ctrl-D`/`Ctrl-U` half a page, `Ctrl-F`/`Ctrl-B` a page (as in Vim).
  Writing a message: `gy` sends, `P` saves the draft; `g` + a header edits it (`gt` To,
  `gc` Cc, `gb` Bcc, `gR` Reply-To, `gs` Subject, `gf` Fcc, `gp` `gS` `gA` PGP, S/MIME,
  Autocrypt); `c` + a letter changes the attachment (`cd` description, `cn` name, `ce`
  encoding, `cl` language, `ci` inline or attachment, `cu` delete the file once sent,
  `cU` update the encoding, `cf` filter, `cm` edit with mailcap, `cE` edit the file, `cr`
  rename it, `cg` take a copy, `cj`/`ck` move it down/up); `a`/`A` attach a file/message,
  `e` edit, `i` spell check, `&`/`#` group/ungroup. The reader's cursor keys (`w` `b` `e`
  `0` `$` `{` `}`...) and text fields are the only places letters mean something else; `Space`
  does nothing in the reader. Rare functions with no key that fits everywhere are
  unbound, and stay available as `:exec <function>` (or bind them): subscribe,
  unsubscribe, toggle-subscribed, create-mailbox, rename-mailbox,
  enter-new-filename, goto-parent (`h` does it), skip-quoted-text,
  select-tree-parent-entry, show-version, forget-passphrase, attach-new-mime, edit-content-type, edit-content-id,
  group-related, group-multilingual, save-message-copy (compose `w`), edit-headers
  (`e` with `$edit_headers`), append-address-query, toggle-search-highlighting (`Esc`).
- **Several at once, the same on every list** (messages, contacts, files, attachments,
  drafts): `Space` selects or unselects, `*a` all, `*n` none, `*p` by a pattern (in the
  messages also `*r` read, `*u` unread; `Alt-t` a whole thread). With something
  selected, what you do is done to the selection (no `;` needed); once done, the
  selection goes, and `Esc` clears it at any time. Where you choose (files to attach,
  contacts), `Enter` takes the selection (on a folder, it opens the folder); `Esc` or
  `q` choose nothing.
- **Tab in an address field** (To, Cc, Bcc...) completes a contact's alias: one match is
  filled in, several open the list at once, showing only those.
- **Cursor in the reader** (`pager/cursor.c`, `$pager_cursor`): `hjkl`, `w` `b` `e`,
  `0` `$`, `{` `}` (the previous/next blank line), `gg` `G`, counts (`5j`); `v` and `V` highlight text, `y` copies it (or the
  line) to the clipboard through the terminal (OSC 52). A search puts it on the match;
  `Esc` clears the highlighted text, then the search's highlighting. The cursor is the terminal's own.
- **`%{thread-authors}`**: on a collapsed thread, everyone who wrote in it
  ("Ana, John, me"); elsewhere the sender.
- **Conversations** (`pager/conversation.c`): `Enter` shows the whole
  conversation on one page, as webmail does, my replies included: oldest first, what's
  read folded to one line, the rest and the latest open; the cursor on the message it
  opens on, the folded ones above in sight. Each message starts with who wrote it (name
  and address), when, and to whom (To, Cc, with addresses; long lists end in "+N more"),
  in the header colours. What a reply quotes at its end (the earlier messages: "On ...
  wrote:" and `>` lines, or "Original Message") folds to one line. `J`/`K` go to the
  next/previous message, opening it and folding the others; `Enter` on a header opens or
  folds the message, on the quoted line shows or hides it (in the text it moves down);
  NeoMutt's `[-- Attachment ... --]` lines go: each attached file is one line, "▪ report.pdf ·
  application/pdf · 100K" (`$conversation_attach_char`); Enter on it
  opens it (signatures and errors stay as they are). `H`
  shows all headers, `a` the attachments; `r` `R` `f` `d` `F`... work on the message
  under the cursor. `q` goes back to the list, which never moved. My replies come from
  `$conversation_mailbox` (e.g. Proton Bridge's "All Mail"; else `$record`), opened
  read-only on a connection of its own, once, and only when a thread shows signs of
  messages elsewhere.
- **"Purge N deleted messages?" "No" keeps them**: the marks go (on an IMAP server too),
  instead of staying for next time. In a conversation, `d` `u` `F` show at once on the
  message's line ("(deleted)", "★").
- **`Ctrl-S` doesn't freeze the screen**: the terminal's flow control (`Ctrl-S` stops its
  output until `Ctrl-Q`) is off while NeoMutt runs, as in Vim.
- **The cursor stays put** (`$resolve` is off): starring, deleting, selecting or marking
  a message doesn't move to another one; only `j` `k`... move it.
- **`Esc` closes** any list that opens over the screen (contacts from Tab, attachments,
  folders, drafts...), as `q` does; leaving its prompt as it was. With something
  selected, it unselects first.
- **Panels, as Vim's windows**: `Ctrl-w h` goes into the sidebar (`j` `k` `gg` `G` move
  the arrow, `Enter` or `l` opens the folder, `Ctrl-w l`, `q` or `Esc` go back); in a
  conversation, `a` opens the message's attachments in a pane below it, the message
  still in sight: `l`/`Enter` opens one, `o` in its program, `C` saves, `Ctrl-w k` goes back up (the pane
  stays; `Ctrl-w j` returns to it), `q` closes it.
- **Viewers in the background** (`$attach_view_background`): a mailcap viewer with a
  window of its own (no `needsterminal`; zathura, feh, imv...) starts and NeoMutt carries
  on; its temporary file goes when it closes. Terminal viewers wait, as before.
- **New mail stands out**: an unread message is bold yellow, and so is a collapsed
  thread with unread replies in it.
- **One look everywhere**: every title bar is plain words in the same layout
  ("Inbox  2 unread  24 total", "New message  0.1K", "Mailboxes  1 with new mail"); the
  list's status column shows only a status (`$to_chars` is empty: no T/C/F letters); the
  folder list is in the sidebar's order, with the same "2 · 24"; attachments are named by
  what they are ("Message text", "Message with pictures", "report.pdf"), with type and
  size; every screen's hints end in `- back` (or `- cancel`) and `g? all keys`, the help
  page's and an attachment's included.
- **Nothing about your mail is written to the disk**: decoded mail, attachments you
  open and drafts being written (`$tmp_dir`, `$tmp_draft_dir`, when there's no `$TMPDIR`),
  the messages you've opened (`$message_cache_dir`, so opening them again doesn't ask the
  server) and the headers of the list (`$header_cache`: senders, subjects, dates) all go
  to `$XDG_RUNTIME_DIR/neomutt`: in memory, only yours, gone at logout. The messages are
  kept only while NeoMutt runs (each run its own, removed at exit). The first start after
  logging in fetches the headers again.
- **Privacy**: no core dumps, and other programs can't read NeoMutt's memory
  (`PR_SET_DUMPABLE`); a name without a domain isn't completed with `$hostname`
  (`$use_domain` off); the Date of what you send is in UTC (`$local_date_header` off).
- **Discoverable keys** (`gui/keyhelp.c`): while the message line is empty, it shows
  the main keys of the screen, as bound (`$key_hints`); after a prefix key (`g`, `z`,
  `*`) and a short pause, a small panel lists what can follow (`$which_key`, the pause
  is `$key_timeout_partial`); `g?` has them all.
- **The cursor where the terminal's was**: move rextty's NORMAL mode cursor over a message
  or the list, press `i`, and NeoMutt's cursor (the message selected, in the list) is
  there. rextty sends `ESC [ 7701 ~ ROW ; COLUMN ;`, from 1.
- **Clickable links** (`$hyperlinks`): URLs in a message are sent as OSC 8 links, so
  the terminal can open them (rextty's `gx`, ctrl+click). In the reader, `gx` opens the
  link under the cursor (`<open-link>`): the same links, so what's shown is what opens. A
  web link goes to the browser through `xdg-open`, as its only argument, without a shell
  (and with `$ ( ) ! * '` percent-encoded, should anything after it use one); a `mailto:`
  starts a new message here. Links aren't links when their host is hidden behind a user
  name (`https://bank.example@evil.example`) or when they run into non-ASCII text.
- **Program status** (`$program_status_format`): in a Rex terminal (rextty), NeoMutt
  reports "Inbox · 3 unread" with OSC 7501. It never asks for attention.

Build: `./configure --gnutls --pcre2 --lmdb --zstd --disable-doc --disable-nls
--prefix=$HOME/.local && make`.


[![Stars](https://img.shields.io/github/stars/neomutt/neomutt.svg?style=social&label=Stars)](https://github.com/neomutt/neomutt "Give us a Star")
[![Twitter](https://img.shields.io/twitter/follow/NeoMutt_Org.svg?style=social&label=Follow)](https://twitter.com/NeoMutt_Org "Follow us on Twitter")
[![Contributors](https://img.shields.io/badge/Contributors-297-orange.svg)](https://github.com/neomutt/neomutt/blob/main/AUTHORS.md "All of NeoMutt's Contributors")
[![Release](https://img.shields.io/github/release/neomutt/neomutt.svg)](https://github.com/neomutt/neomutt/releases/latest "Latest Release Notes")
[![License: GPL v2](https://img.shields.io/badge/License-GPL%20v2-blue.svg)](https://github.com/neomutt/neomutt/blob/main/LICENSE.md "Copyright Statement")
[![Code build](https://github.com/neomutt/neomutt/actions/workflows/build-and-test.yml/badge.svg?branch=main&event=push)](https://github.com/neomutt/neomutt/actions/workflows/build-and-test.yml "Latest Automatic Code Build")
[![Coverity Scan](https://img.shields.io/coverity/scan/8495.svg)](https://scan.coverity.com/projects/neomutt-neomutt "Latest Code Static Analysis")
[![Website build](https://github.com/neomutt/neomutt.github.io/actions/workflows/pages/pages-build-deployment/badge.svg)](https://neomutt.org/ "Website Build")
[![Packaging status](https://repology.org/badge/tiny-repos/neomutt.svg)](https://repology.org/project/neomutt/versions "Packaging status across distros")

## What is NeoMutt?

NeoMutt is a project of projects:
* A place to gather all the patches against Mutt
* A place for all the developers to gather

This builds community and reduces duplicated effort.

NeoMutt was created when Richard Russon (@FlatCap) gathered all the old Mutt patches,
sorted through them, fixed them up, and documented them.

## What Features does NeoMutt have?

| Name                     | Description
| ------------------------ | ------------------------------------------------------
| Account Command          | Populate account credentials via an external command
| Attach Headers Color     | Color attachment headers using regex, just like mail bodies
| Command-line Crypto (-C) | Enable message security in modes that by default don't enable it
| Compose Message Preview  | Show a preview of the message in the Compose Dialog
| Compose to Sender        | Send new mail to the sender of the current mail
| Compressed Folders       | Read from/write to compressed mailboxes
| Conditional Dates        | Use rules to choose date format
| Custom Mailbox Tags      | Implements Notmuch tags and Imap keywords
| Encrypt-to-Self          | Save a self-encrypted copy of emails
| Fmemopen                 | Replace some temporary files with memory buffers
| Forgotten Attachment     | Alert the user when they forget to attach a file to an outgoing email
| Global Hooks             | Define actions to run globally within NeoMutt
| Header Cache Compression | Options for compressing the header cache files
| Ifdef                    | Conditional config options
| Index Color              | Custom rules for theming the email index
| Initials Expando         | Expando for author's initials
| Limit Current Thread     | Focus on one Email Thread
| LMDB                     | LMDB backend for the header cache
| Multiple FCC             | Save multiple copies of outgoing mail
| Nested If                | Allow complex nested conditions in format strings
| New Mail                 | Execute a command upon the receipt of new mail
| NNTP                     | Talk to a Usenet news server
| Notmuch                  | Email search engine
| Pager Read Delay         | Delay when the pager marks a previewed message as read
| Progress Bar             | Show a visual progress bar on slow operations
| Quasi-Delete             | Mark emails that should be hidden, but not deleted
| Reply With X-Original-To | Direct reply to email using X-Original-To header
| Sensible Browser         | Make the file browser behave
| Sidebar                  | Panel containing list of Mailboxes
| Skip Quoted              | Leave some context visible
| Status Color             | Custom rules for theming the status bar
| TLS-SNI                  | Negotiate with a server for a TLS/SSL certificate
| Trash Folder             | Automatically move deleted emails to a trash bin
| Use Threads              | Improve the experience with viewing threads in the index

## Contributed Scripts and Config

| Name                   | Description
| ---------------------- | ---------------------------------------------
| Header Cache Benchmark | Script to test the speed of the header cache
| Keybase                | Keybase Integration
| Useful programs        | List of useful programs interacting with NeoMutt
| Vi Keys                | Easy and clean Vi-keys for NeoMutt
| Vim Syntax             | Vim Syntax File

## How to Install NeoMutt

NeoMutt may be packaged for your distribution. If not, it can be
[built from source](https://dev.neomutt.org/build/build.html). Please refer to the
installation instructions on the [distro page](https://neomutt.org/distro.html).

## Where is NeoMutt?

- Source Code:     https://github.com/neomutt/neomutt
- Releases:        https://github.com/neomutt/neomutt/releases/latest
- Questions/Bugs:  https://github.com/neomutt/neomutt/issues
- Website:         https://neomutt.org
- IRC:             [irc://irc.libera.chat/neomutt](https://web.libera.chat/#neomutt "IRC Web Client") — please be patient,
  we're a small group, so responses may take some time
- Mailing Lists:   [neomutt-users](mailto:neomutt-users-request@neomutt.org?subject=subscribe)
  and [neomutt-devel](mailto:neomutt-devel-request@neomutt.org?subject=subscribe)
- Development:     https://neomutt.org/dev.html
- Contributors:    [Everyone who has helped NeoMutt](AUTHORS.md)

## Copyright

NeoMutt is released under the GPL v2+ (GNU General Public License);
see [LICENSE.md](LICENSE.md).

The principal authors of NeoMutt are:

- Copyright (C) 2015-2026 Richard Russon (@flatcap)
- Copyright (C) 2016-2026 Pietro Cerutti (@gahr)
- Copyright (C) 2023-2026 Dennis Schön (@roccoblues)
- Copyright (C) 2023-2026 Alejandro Colomar (@alejandro-colomar)
- Copyright (C) 2017-2025 Marius Gedminas (@mgedmin)
- Copyright (C) 2022-2023 Whitney Cumber (@whitney-cumber)
- Copyright (C) 2023-2026 Rayford Shireman (@rayfordshire)
- Copyright (C) 2017-2022 Austin Ray (@austin-ray)
- Copyright (C) 2017-2019 Mehdi Abaakouk (@sileht)
- Copyright (C) 2018-2020 Federico Kircheis (@fekir)

