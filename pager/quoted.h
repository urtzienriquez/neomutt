/**
 * @file
 * Find what a reply quotes at its end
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

#ifndef MUTT_PAGER_QUOTED_H
#define MUTT_PAGER_QUOTED_H

#include <stdbool.h>
#include <stddef.h>

/**
 * struct QuotedTrail - The earlier messages a reply quotes at its end
 *
 * The text is: [0, start) the reply, [start, end) the trail, [end, ...) what
 * follows it and always shows (a signature, the attachments).
 */
struct QuotedTrail
{
  size_t start;  ///< Where the trail starts (its "... wrote:" line)
  size_t end;    ///< Where it ends
  int lines;     ///< Its lines, without the link list
  char *kept;    ///< While it's folded: the link list's lines the reply uses, or NULL (free() it)
};

bool quoted_trail_find(const char *text, struct QuotedTrail *qt);

#endif /* MUTT_PAGER_QUOTED_H */
