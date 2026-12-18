/**
 * @file
 * Helpers of the message pager, also used by the conversation reader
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

#ifndef MUTT_PAGER_MESSAGE_H
#define MUTT_PAGER_MESSAGE_H

#include "email/lib.h"

struct Buffer;
struct Email;
struct Mailbox;
struct Message;
struct MuttWindow;

int  email_to_file     (struct Message *msg, struct Buffer *tempfile, struct Mailbox *m, struct Email *e, const char *header, int wrap_len, CopyMessageFlags *cmflags);
void squash_index_panel(struct Mailbox *m, struct MuttWindow *win_index, struct MuttWindow *win_pager);
void expand_index_panel(struct MuttWindow *win_index, struct MuttWindow *win_pager);

#endif /* MUTT_PAGER_MESSAGE_H */
