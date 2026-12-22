/**
 * @file
 * Set the terminal title/icon
 *
 * @authors
 * Copyright (C) 2018 Richard Russon <rich@flatcap.org>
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

#ifndef MUTT_GUI_TERMINAL_H
#define MUTT_GUI_TERMINAL_H

#include <stdbool.h>

/// Most rows of the screen whose links are found across rows
#define LINK_MAX_ROWS 512

/**
 * enum LinkRow - How a row of the screen follows the one above, for the URLs on both
 */
enum LinkRow
{
  LINK_ROW_APART = 0, ///< No URL is on both
  LINK_ROW_WRAPPED,   ///< The same line, wrapped in the middle of a word
  LINK_ROW_NEXT,      ///< The next line of the text
};

bool mutt_ts_capability(void);
void mutt_ts_status(char *str);
void mutt_ts_icon(char *str);
bool mutt_program_status_capability(void);
void mutt_program_status(const char *msg);
void mutt_hyperlinks_area(int row, int col, int rows, int cols, int wrap_indent, const enum LinkRow *joins, const char *known, bool emit);
bool mutt_hyperlink_at(int row, int col, struct Buffer *url);
void mutt_hyperlinks_flush(void);
void mutt_clipboard_copy(const char *text);

const char *mutt_tigetstr(const char *name);

#endif /* MUTT_GUI_TERMINAL_H */
