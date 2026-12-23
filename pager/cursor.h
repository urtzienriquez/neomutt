/**
 * @file
 * A Vim-like cursor in the Pager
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

#ifndef MUTT_PAGER_CURSOR_H
#define MUTT_PAGER_CURSOR_H

#include <stdbool.h>

struct KeyEvent;
struct PagerFunctionData;
struct PagerPrivateData;

/**
 * enum CursorPin - Where the cursor goes after the Pager scrolled for it
 */
enum CursorPin
{
  CURSOR_PIN_NONE = 0, ///< Stay on its line, or the nearest one on screen
  CURSOR_PIN_TOP,      ///< The first row on screen
  CURSOR_PIN_BOTTOM,   ///< The last row on screen
  CURSOR_PIN_ROW,      ///< The row it was on (PagerPrivateData.cursor_pin_row): the text moved under it
};

/**
 * enum CursorColumn - Which column the cursor takes on the row it lands on
 */
enum CursorColumn
{
  CURSOR_COL_KEEP = 0,       ///< The column it wants (Vim's curswant)
  CURSOR_COL_FIRST_WORD,     ///< The start of the row's first word (w)
  CURSOR_COL_FIRST_WORD_END, ///< The end of the row's first word (e)
  CURSOR_COL_LAST_WORD,      ///< The start of the row's last word (b)
};

void pager_cursor_place(struct PagerPrivateData *priv);
void pager_cursor_draw (struct PagerPrivateData *priv);
void pager_cursor_put  (struct PagerPrivateData *priv, int row, int col);
bool pager_cursor_screen(const struct PagerPrivateData *priv, int *row, int *col);
void pager_cursor_to_match(struct PagerPrivateData *priv);

int op_cursor_down        (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_up          (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_left        (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_right       (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_word_next   (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_word_end    (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_word_previous(struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_line_start  (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_line_end    (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_paragraph   (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_top         (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_cursor_bottom      (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_visual_select      (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_open_link          (struct PagerFunctionData *fdata, const struct KeyEvent *event);
int op_yank               (struct PagerFunctionData *fdata, const struct KeyEvent *event);
bool pager_cursor_scroll(struct PagerPrivateData *priv, int rows, bool down);

#endif /* MUTT_PAGER_CURSOR_H */
