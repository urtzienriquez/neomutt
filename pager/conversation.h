/**
 * @file
 * Read a whole conversation on one page
 *
 * @authors
 * Copyright (C) 2026 NeoMutt contributors
 *
 * @copyright
 * This program is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 2 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef MUTT_PAGER_CONVERSATION_H
#define MUTT_PAGER_CONVERSATION_H

#include <stdbool.h>
#include <sys/types.h>
#include <time.h>
#include "mutt/lib.h"

struct Address;
struct Email;
struct IndexSharedData;
struct KeyEvent;
struct Mailbox;
struct MuttWindow;
struct PagerPrivateData;

/**
 * struct ConvEntry - One message of a conversation
 */
struct ConvEntry
{
  struct Mailbox *mailbox; ///< Where it is
  struct Email *email;     ///< The email; use conv_entry_email(), it may have gone
  size_t seq;              ///< Its Email's sequence number: the same email, not a new one at its address
  char *id;                ///< Its Message-ID, to find it again
  time_t date;             ///< When it was sent
  bool local;              ///< In the list's mailbox: reply, delete, etc. work on it
  bool expanded;           ///< Shown in full, else on one line
  char *body;              ///< Its text, as rendered (cached)
  char *trail;             ///< What it quotes at the end (earlier messages), folded
  char *trail_kept;        ///< While that's folded: the links the text uses (w3m's list)
  char *after;             ///< What follows the trail: a signature, the attachments
  int trail_lines;         ///< Lines in the trail
  bool show_trail;         ///< Show the trail
  LOFF_T trail_offset;     ///< Where the trail's line is, -1 if none
  LOFF_T trail_end;        ///< Where the trail ends on the page
  LOFF_T body_offset;      ///< Where its text starts on the page, -1 if it's folded
  LOFF_T offset;           ///< Where it starts on the page (its rule)
  LOFF_T head;             ///< Where its header line is
};
ARRAY_HEAD(ConvEntryArray, struct ConvEntry);

/**
 * struct ConvAuthor - Someone who wrote in a conversation
 */
struct ConvAuthor
{
  const struct Address *addr; ///< Their address
  time_t date;                ///< Their first message
};
ARRAY_HEAD(ConvAuthorArray, struct ConvAuthor);

/**
 * struct Conversation - A conversation, as the reader shows it
 */
/**
 * struct ConvAnchor - A place on the page, that stays when the page is built again
 *
 * Offsets on the page move whenever anything before them changes size (a
 * message opens, the screen is narrower): a place is kept relative to its
 * message instead.
 */
struct ConvAnchor
{
  int entry;    ///< Its message
  int part;     ///< 0: the rule above it (delta -1) or its header line, 1: its text, 2: its quoted text
  LOFF_T delta; ///< How far into that part
};

struct Conversation
{
  struct ConvEntryArray entries; ///< Its messages, oldest first
  struct Mailbox *mailbox;       ///< The list's mailbox
  char *title;                   ///< Subject, without "Re:"
  int start;                     ///< Message the page opens on
  bool rerender;                 ///< Build the page again (a message opened or closed)
  bool keep_view;                ///< After building it again: show what was shown
  struct ConvAnchor view_top;    ///< ...from what was at the top of the screen
  struct ConvAnchor view_cursor; ///< ...with the cursor where it was
  int view_row;                  ///< ...on the same row of the screen
};

int  mutt_display_conversation(struct MuttWindow *win_index, struct IndexSharedData *shared);
bool conversation_pager_event (struct PagerPrivateData *priv, struct IndexSharedData *shared, const struct KeyEvent *event);
void conversation_pager_start (struct PagerPrivateData *priv);
bool conversation_pager_target(struct PagerPrivateData *priv, struct IndexSharedData *shared);
bool conversation_op_on_message(int op);
void conversation_pager_refresh(struct PagerPrivateData *priv);
void conversation_pager_resized(struct PagerPrivateData *priv);
void conversation_cleanup     (void);
void conversation_authors     (struct Mailbox *m_cur, struct Email *e, struct ConvAuthorArray *authors);
int  conversation_count       (struct Mailbox *m_cur, struct Email *e);
bool conversation_map_update  (struct Mailbox *m_cur, bool force);

#endif /* MUTT_PAGER_CONVERSATION_H */
