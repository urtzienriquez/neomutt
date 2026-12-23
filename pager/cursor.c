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

/**
 * @page pager_cursor A Vim-like cursor in the Pager
 *
 * The cursor sits on a row of the Pager (an index into PagerPrivateData.lines,
 * so it stays on its text while the view scrolls) and a screen column.  It
 * moves as Vim's does: hjkl, w b e, 0 $, { }, gg G, with counts.  At the edge of
 * the screen it scrolls the view.  v and V select text, y copies it to the
 * terminal's clipboard (OSC 52).
 *
 * The rows on screen are known only after a repaint (PagerPrivateData.row_lines),
 * so a motion that leaves the screen scrolls and "pins" the cursor to the
 * first or last row; pager_cursor_place() resolves it after the next repaint.
 */

#include "config.h"
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mutt/lib.h"
#include "config/lib.h"
#include "email/lib.h"
#include "core/lib.h"
#include "gui/lib.h"
#include "cursor.h"
#include "lib.h"
#include "color/lib.h"
#include "index/lib.h"
#include "key/lib.h"
#include "send/lib.h"
#include "display.h"
#include "functions.h"
#include "private_data.h"

/// Most cells of a row the cursor knows about
#define MAX_ROW_CELLS 1024

/**
 * struct RowCells - The cells of a Pager row, as they are on screen
 */
struct RowCells
{
  wchar_t wc[MAX_ROW_CELLS];   ///< Character of each cell
  bool wide[MAX_ROW_CELLS];    ///< Second cell of a wide character
  int count;                   ///< Number of cells
  int text_start;              ///< First cell of text: 1 after $markers' '+'
};

/**
 * row_cells - Read the cells of a Pager row
 * @param priv Private Pager data
 * @param line Index of the row in PagerPrivateData.lines
 * @param rc   Cells, filled in
 *
 * The row's text comes from the Pager's file, as display_line() shows it:
 * escape sequences and overstrikes left out, tabs expanded.
 */
static void row_cells(struct PagerPrivateData *priv, int line, struct RowCells *rc)
{
  rc->count = 0;
  rc->text_start = 0;
  if (!priv->fp || (line < 0) || (line >= priv->lines_used))
    return;

  const bool c_markers = cs_subset_bool(NeoMutt->sub, "markers");
  if (priv->lines[line].cont_line && c_markers)
  {
    rc->wc[0] = L'+';
    rc->wide[0] = false;
    rc->count = rc->text_start = 1;
  }

  const LOFF_T start = priv->lines[line].offset;
  LOFF_T end = (line + 1 < priv->lines_used) ? priv->lines[line + 1].offset : priv->st.st_size;
  if (end - start > 16384)
    end = start + 16384;
  if (end <= start)
    return;

  char bytes[16384];
  // The Pager reads from where it left off (bytes_read): leave the file there
  const LOFF_T pos = ftello(priv->fp);
  if (!mutt_file_seek(priv->fp, start, SEEK_SET))
    return;
  const size_t len = fread(bytes, 1, end - start, priv->fp);
  if (pos >= 0)
    (void) mutt_file_seek(priv->fp, pos, SEEK_SET);

  mbstate_t mbstate = { 0 };
  for (size_t i = 0; (i < len) && (bytes[i] != '\n') && (rc->count < MAX_ROW_CELLS - 8);)
  {
    const unsigned char ch = bytes[i];
    if (ch == '\033') // CSI ... final byte, or OSC ... BEL/ST
    {
      i++;
      if ((i < len) && (bytes[i] == '['))
      {
        for (i++; (i < len) && !((bytes[i] >= 0x40) && (bytes[i] <= 0x7e)); i++)
          ; // parameters
        i++;
      }
      else if ((i < len) && (bytes[i] == ']'))
      {
        for (i++; (i < len) && (bytes[i] != '\a') && (bytes[i] != '\033'); i++)
          ; // the string
        i += ((i < len) && (bytes[i] == '\033')) ? 2 : 1;
      }
      continue;
    }
    if (ch == '\b') // overstrike: the next char replaces the last
    {
      if ((rc->count > rc->text_start) && rc->wide[rc->count - 1])
        rc->count--;
      if (rc->count > rc->text_start)
        rc->count--;
      i++;
      continue;
    }
    if (ch == '\t')
    {
      do
      {
        rc->wc[rc->count] = L' ';
        rc->wide[rc->count] = false;
        rc->count++;
      } while (((rc->count - rc->text_start) % 8) != 0);
      i++;
      continue;
    }
    if (ch < ' ')
    {
      i++;
      continue;
    }

    wchar_t wc = 0;
    size_t k = mbrtowc(&wc, bytes + i, len - i, &mbstate);
    if ((k == (size_t) -1) || (k == (size_t) -2) || (k == 0))
    {
      memset(&mbstate, 0, sizeof(mbstate));
      wc = L'?';
      k = 1;
    }
    i += k;

    int width = wcwidth(wc);
    if (width == 0)
      continue; // combining: it belongs to the cell before
    rc->wc[rc->count] = (width < 0) ? L'?' : wc;
    rc->wide[rc->count] = false;
    rc->count++;
    if (width == 2)
    {
      rc->wc[rc->count] = wc;
      rc->wide[rc->count] = true;
      rc->count++;
    }
  }
}

/**
 * cell_class - Vim's class of a character: blank, punctuation or word
 * @param wc Character
 * @retval 0 Blank
 * @retval 1 Punctuation
 * @retval 2 Word character
 */
static int cell_class(wchar_t wc)
{
  if (iswspace(wc))
    return 0;
  if (iswalnum(wc) || (wc == L'_') || (wc > 255))
    return 2;
  return 1;
}

/**
 * row_first_word - Start of the first word of a row
 * @param rc Cells of the row
 * @retval num Column
 */
static int row_first_word(const struct RowCells *rc)
{
  int i = rc->text_start;
  while ((i < rc->count) && (cell_class(rc->wc[i]) == 0))
    i++;
  return (i < rc->count) ? i : rc->text_start;
}

/**
 * row_first_word_end - End of the first word of a row
 * @param rc Cells of the row
 * @retval num Column
 */
static int row_first_word_end(const struct RowCells *rc)
{
  int i = row_first_word(rc);
  if (i >= rc->count)
    return rc->text_start;
  const int cls = cell_class(rc->wc[i]);
  while ((i + 1 < rc->count) && (cell_class(rc->wc[i + 1]) == cls))
    i++;
  return i;
}

/**
 * row_last_word - Start of the last word of a row
 * @param rc Cells of the row
 * @retval num Column
 */
static int row_last_word(const struct RowCells *rc)
{
  int i = rc->count - 1;
  while ((i >= rc->text_start) && (cell_class(rc->wc[i]) == 0))
    i--;
  if (i < rc->text_start)
    return rc->text_start;
  const int cls = cell_class(rc->wc[i]);
  while ((i - 1 >= rc->text_start) && (cell_class(rc->wc[i - 1]) == cls))
    i--;
  return i;
}

/**
 * cursor_screen_row - Row of the screen the cursor is on
 * @param priv Private Pager data
 * @retval num Row, or -1 if the cursor's line isn't on screen
 */
static int cursor_screen_row(const struct PagerPrivateData *priv)
{
  for (int r = 0; r < priv->row_count; r++)
    if (priv->row_lines[r] == priv->cursor_line)
      return r;
  return -1;
}

/**
 * pager_has_more_below - Is there text below the last row on screen?
 * @param priv Private Pager data
 * @retval true The Pager can scroll down
 */
static bool pager_has_more_below(const struct PagerPrivateData *priv)
{
  return priv->lines[priv->cur_line].offset < (priv->st.st_size - 1);
}

/**
 * cursor_rows_down - Move the cursor down some rows, scrolling at the bottom
 * @param priv  Private Pager data
 * @param count Number of rows
 * @retval true The cursor moved
 */
static bool cursor_rows_down(struct PagerPrivateData *priv, int count)
{
  int r = cursor_screen_row(priv);
  if (r < 0)
    return false;
  if (count < priv->row_count - r)
  {
    priv->cursor_line = priv->row_lines[r + count];
    return true;
  }
  if (!pager_has_more_below(priv))
  {
    if (r == priv->row_count - 1)
      return false;
    priv->cursor_line = priv->row_lines[priv->row_count - 1];
    return true;
  }
  const int scroll = count - (priv->row_count - 1 - r);
  priv->top_line = down_n_lines(scroll, priv->lines, priv->top_line,
                                priv->lines_used, priv->hide_quoted);
  priv->cursor_pin = CURSOR_PIN_BOTTOM;
  return true;
}

/**
 * cursor_rows_up - Move the cursor up some rows, scrolling at the top
 * @param priv  Private Pager data
 * @param count Number of rows
 * @retval true The cursor moved
 */
static bool cursor_rows_up(struct PagerPrivateData *priv, int count)
{
  int r = cursor_screen_row(priv);
  if (r < 0)
    return false;
  if (r - count >= 0)
  {
    priv->cursor_line = priv->row_lines[r - count];
    return true;
  }
  if (priv->top_line == 0)
  {
    if (r == 0)
      return false;
    priv->cursor_line = priv->row_lines[0];
    return true;
  }
  priv->top_line = up_n_lines(count - r, priv->lines, priv->top_line, priv->hide_quoted);
  priv->cursor_pin = CURSOR_PIN_TOP;
  return true;
}

static void cursor_moved(struct PagerPrivateData *priv);
static bool pager_cursor_is_on(void);

/**
 * pager_cursor_scroll - Move the cursor some rows, and the text with it (Ctrl-D, Ctrl-F...)
 * @param priv Private Pager data
 * @param rows Number of rows
 * @param down Down, else up
 * @retval true Done; false: the cursor is off, or can't move (the caller says so)
 *
 * As in Vim: the cursor moves, and the text with it, so it stays on its row of
 * the screen.  Where the text can't move (the top, the end), the cursor does.
 */
bool pager_cursor_scroll(struct PagerPrivateData *priv, int rows, bool down)
{
  if (!pager_cursor_is_on() || (rows <= 0))
    return false;
  const int r = cursor_screen_row(priv);
  if (r < 0)
    return false;

  if (down)
  {
    if (!pager_has_more_below(priv))
    {
      // The end is shown: the cursor goes down, to the last row at most
      if (!cursor_rows_down(priv, rows))
        return false;
    }
    else
    {
      priv->top_line = down_n_lines(rows, priv->lines, priv->top_line,
                                    priv->lines_used, priv->hide_quoted);
      priv->cursor_pin = CURSOR_PIN_ROW;
      priv->cursor_pin_row = r;
    }
  }
  else
  {
    // As far as the text can go up; the rest, the cursor does
    int moved = 0;
    int top = priv->top_line;
    while ((moved < rows) && (top > 0))
    {
      const int t = up_n_lines(1, priv->lines, top, priv->hide_quoted);
      if (t == top)
        break;
      top = t;
      moved++;
    }
    if ((moved == 0) && (r == 0))
      return false;
    priv->top_line = top;
    priv->cursor_pin = CURSOR_PIN_ROW;
    priv->cursor_pin_row = MAX(r - (rows - moved), 0);
  }
  priv->cursor_col_mode = CURSOR_COL_KEEP;
  cursor_moved(priv);
  return true;
}

/**
 * cursor_moved - Redraw the Pager after the cursor moved
 * @param priv Private Pager data
 */
static void cursor_moved(struct PagerPrivateData *priv)
{
  pager_queue_redraw(priv, PAGER_REDRAW_PAGER);
  // Only a scroll changes what the rest shows (the bar's percentage)
  if (priv->top_line != priv->old_top_line)
    notify_send(priv->notify, NT_PAGER, NT_PAGER_VIEW, priv);
}

/**
 * cursor_set_col - Put the cursor on a column of its row
 * @param priv Private Pager data
 * @param col  Column
 */
static void cursor_set_col(struct PagerPrivateData *priv, int col)
{
  priv->cursor_col = col;
  priv->cursor_want_col = col;
  priv->cursor_col_mode = CURSOR_COL_KEEP;
}

/**
 * pager_cursor_is_on - Is the Pager's cursor shown?
 * @retval true $pager_cursor is set
 */
static bool pager_cursor_is_on(void)
{
  return cs_subset_bool(NeoMutt->sub, "pager_cursor");
}

/**
 * pager_cursor_place - Put the cursor on screen, after a repaint
 * @param priv Private Pager data
 *
 * Resolves a pin (the cursor scrolled off screen), keeps the cursor on a row
 * that is shown, and fits its column to the row.
 */
void pager_cursor_place(struct PagerPrivateData *priv)
{
  if (priv->row_count == 0)
    return;

  const int last = priv->row_count - 1;
  if (priv->cursor_pin == CURSOR_PIN_TOP)
    priv->cursor_line = priv->row_lines[0];
  else if (priv->cursor_pin == CURSOR_PIN_BOTTOM)
    priv->cursor_line = priv->row_lines[last];
  else if (priv->cursor_pin == CURSOR_PIN_ROW)
    priv->cursor_line = priv->row_lines[MAX(MIN(priv->cursor_pin_row, last), 0)];
  else if (cursor_screen_row(priv) < 0)
    priv->cursor_line = (priv->cursor_line < priv->row_lines[0]) ? priv->row_lines[0] :
                                                                    priv->row_lines[last];
  priv->cursor_pin = CURSOR_PIN_NONE;

  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  switch (priv->cursor_col_mode)
  {
    case CURSOR_COL_KEEP:
      priv->cursor_col = priv->cursor_want_col;
      break;
    case CURSOR_COL_FIRST_WORD:
      priv->cursor_col = priv->cursor_want_col = row_first_word(&rc);
      break;
    case CURSOR_COL_FIRST_WORD_END:
      priv->cursor_col = priv->cursor_want_col = row_first_word_end(&rc);
      break;
    case CURSOR_COL_LAST_WORD:
      priv->cursor_col = priv->cursor_want_col = row_last_word(&rc);
      break;
  }
  priv->cursor_col_mode = CURSOR_COL_KEEP;

  const int max_col = MAX(rc.count - 1, rc.text_start);
  priv->cursor_col = MIN(priv->cursor_col, max_col);
  priv->cursor_col = MAX(priv->cursor_col, rc.text_start);
  while ((priv->cursor_col > rc.text_start) && (priv->cursor_col < rc.count) &&
         rc.wide[priv->cursor_col])
  {
    priv->cursor_col--; // onto the first cell of a wide char
  }
}

/**
 * pager_cursor_to_match - Put the cursor on the search match at the top line
 * @param priv Private Pager data
 *
 * Called by the search, before it scrolls up for $search_context.
 */
void pager_cursor_to_match(struct PagerPrivateData *priv)
{
  const struct Line *line = &priv->lines[priv->top_line];
  int row = priv->top_line;
  int col = 0;
  if (line->search_arr_size > 0)
  {
    // The match's place in the line; a wrapped line goes on in the rows below
    const LOFF_T at = line->offset + line->search[0].first;
    while ((row + 1 < priv->lines_used) && priv->lines[row + 1].cont_line &&
           (priv->lines[row + 1].offset <= at))
    {
      row++;
    }
    // A byte offset in the row: its column, for plain text (after $markers' '+')
    col = (int) (at - priv->lines[row].offset);
    if ((row != priv->top_line) && cs_subset_bool(NeoMutt->sub, "markers"))
      col++;
  }
  priv->cursor_line = row;
  priv->cursor_pin = CURSOR_PIN_NONE;
  priv->visual = 0;
  cursor_set_col(priv, col);
}

/**
 * cell_toggle_reverse - Swap a screen cell's foreground and background
 * @param y Screen row
 * @param x Screen column
 */
static void cell_toggle_reverse(int y, int x)
{
  cchar_t cc;
  wchar_t wch[CCHARW_MAX + 1] = { 0 };
  attr_t attrs = 0;
  short pair = 0;
  int ext_pair = 0;
  if (mvin_wch(y, x, &cc) == ERR)
    return;
  getcchar(&cc, wch, &attrs, &pair, &ext_pair);
  if (wch[0] == 0)
    wch[0] = L' ';
  if (ext_pair == 0)
    ext_pair = pair;
  setcchar(&cc, wch, attrs ^ A_REVERSE, (short) ext_pair, &ext_pair);
  mvadd_wch(y, x, &cc);
}

/**
 * selection_bounds - The visual selection, in reading order
 * @param[in]  priv Private Pager data
 * @param[out] sl   First line
 * @param[out] sc   First column
 * @param[out] el   Last line
 * @param[out] ec   Last column
 */
static void selection_bounds(const struct PagerPrivateData *priv, int *sl, int *sc, int *el, int *ec)
{
  const bool anchor_first = (priv->visual_line < priv->cursor_line) ||
                            ((priv->visual_line == priv->cursor_line) &&
                             (priv->visual_col <= priv->cursor_col));
  *sl = anchor_first ? priv->visual_line : priv->cursor_line;
  *sc = anchor_first ? priv->visual_col : priv->cursor_col;
  *el = anchor_first ? priv->cursor_line : priv->visual_line;
  *ec = anchor_first ? priv->cursor_col : priv->visual_col;
}

/**
 * pager_cursor_draw - Draw the cursor and the visual selection
 * @param priv Private Pager data
 *
 * The selection is the text's cells in reverse video, so they keep the text's
 * colours.  The cursor is the terminal's own: it shows on any colour, in a
 * selection or a search match too.
 */
void pager_cursor_draw(struct PagerPrivateData *priv)
{
  if (!pager_cursor_is_on() || (priv->row_count == 0))
    return;

  const struct WindowState *ws = &priv->pview->win_pager->state;
  int sl = 0, sc = 0, el = 0, ec = 0;
  if (priv->visual)
    selection_bounds(priv, &sl, &sc, &el, &ec);

  struct RowCells rc;
  for (int r = 0; r < priv->row_count; r++)
  {
    const int line = priv->row_lines[r];
    const bool selected = priv->visual && (line >= sl) && (line <= el);
    if (!selected)
      continue; // the cursor itself is the terminal's, see pager_cursor_screen()

    row_cells(priv, line, &rc);
    if (selected)
    {
      int from = rc.text_start;
      int to = MAX(rc.count - 1, rc.text_start); // inclusive
      if (priv->visual == 'v')
      {
        if (line == sl)
          from = sc;
        if (line == el)
          to = ec;
      }
      for (int c = from; (c <= to) && (c < ws->cols); c++)
        if ((c >= rc.count) || !rc.wide[c])
          cell_toggle_reverse(ws->row_offset + r, ws->col_offset + c);
    }
  }
}

/**
 * pager_cursor_screen - Where is the cursor on the screen?
 * @param[in]  priv Private Pager data
 * @param[out] row  Row, in the Pager Window
 * @param[out] col  Column
 * @retval true It's on screen
 */
bool pager_cursor_screen(const struct PagerPrivateData *priv, int *row, int *col)
{
  if (!pager_cursor_is_on() || !priv || !priv->pview || !priv->pview->win_pager)
    return false;
  const int r = cursor_screen_row(priv);
  if (r < 0)
    return false;
  *row = r;
  *col = MIN(priv->cursor_col, priv->pview->win_pager->state.cols - 1);
  return true;
}

/**
 * pager_cursor_put - Put the cursor on a cell of the screen
 * @param priv Private Pager data
 * @param row  Row of the screen
 * @param col  Column of the screen
 *
 * Below the text, it goes to the last row; outside the Pager, nowhere.
 */
void pager_cursor_put(struct PagerPrivateData *priv, int row, int col)
{
  if (!pager_cursor_is_on() || (priv->row_count == 0))
    return;

  const struct WindowState *state = &priv->pview->win_pager->state;
  row -= state->row_offset;
  col -= state->col_offset;
  if ((row < 0) || (row >= state->rows) || (col < 0) || (col >= state->cols))
    return;

  priv->cursor_line = priv->row_lines[MIN(row, priv->row_count - 1)];
  priv->cursor_pin = CURSOR_PIN_NONE;
  cursor_set_col(priv, col);
  cursor_moved(priv);
}

/**
 * op_cursor_down - Move the cursor down - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_down(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  const int count = MAX(event->count, 1);
  if (!pager_cursor_is_on())
  {
    if (!pager_has_more_below(priv))
      return FR_NO_ACTION;
    priv->top_line = down_n_lines(count, priv->lines, priv->top_line,
                                  priv->lines_used, priv->hide_quoted);
    cursor_moved(priv);
    return FR_SUCCESS;
  }
  if (!cursor_rows_down(priv, count))
    return FR_NO_ACTION;
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_up - Move the cursor up - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_up(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  const int count = MAX(event->count, 1);
  if (!pager_cursor_is_on())
  {
    if (priv->top_line == 0)
      return FR_NO_ACTION;
    priv->top_line = up_n_lines(count, priv->lines, priv->top_line, priv->hide_quoted);
    cursor_moved(priv);
    return FR_SUCCESS;
  }
  if (!cursor_rows_up(priv, count))
    return FR_NO_ACTION;
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_left - Move the cursor left - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_left(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  int col = priv->cursor_col;
  for (int i = MAX(event->count, 1); (i > 0) && (col > rc.text_start); i--)
  {
    col--;
    while ((col > rc.text_start) && (col < rc.count) && rc.wide[col])
      col--;
  }
  if (col == priv->cursor_col)
    return FR_NO_ACTION;
  cursor_set_col(priv, col);
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_right - Move the cursor right - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_right(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  int col = priv->cursor_col;
  for (int i = MAX(event->count, 1); (i > 0) && (col < rc.count - 1); i--)
  {
    col++;
    while ((col < rc.count - 1) && rc.wide[col])
      col++;
  }
  if (col == priv->cursor_col)
    return FR_NO_ACTION;
  cursor_set_col(priv, col);
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_word_next - Move the cursor to the next word (w) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_word_next(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  int i = priv->cursor_col;
  if (i < rc.count)
  {
    const int cls = cell_class(rc.wc[i]);
    if (cls != 0)
      while ((i < rc.count) && (cell_class(rc.wc[i]) == cls))
        i++;
    while ((i < rc.count) && (cell_class(rc.wc[i]) == 0))
      i++;
  }
  if (i < rc.count)
  {
    cursor_set_col(priv, i);
  }
  else
  {
    if (!cursor_rows_down(priv, 1))
      return FR_NO_ACTION;
    priv->cursor_col_mode = CURSOR_COL_FIRST_WORD;
  }
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_word_end - Move the cursor to the end of the word (e) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_word_end(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  int i = priv->cursor_col + 1;
  while ((i < rc.count) && (cell_class(rc.wc[i]) == 0))
    i++;
  if (i < rc.count)
  {
    const int cls = cell_class(rc.wc[i]);
    while ((i + 1 < rc.count) && (cell_class(rc.wc[i + 1]) == cls))
      i++;
    cursor_set_col(priv, i);
  }
  else
  {
    if (!cursor_rows_down(priv, 1))
      return FR_NO_ACTION;
    priv->cursor_col_mode = CURSOR_COL_FIRST_WORD_END;
  }
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_word_previous - Move the cursor to the previous word (b) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_word_previous(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  struct RowCells rc;
  row_cells(priv, priv->cursor_line, &rc);
  int i = MIN(priv->cursor_col, rc.count) - 1;
  while ((i >= rc.text_start) && (cell_class(rc.wc[i]) == 0))
    i--;
  if (i >= rc.text_start)
  {
    const int cls = cell_class(rc.wc[i]);
    while ((i - 1 >= rc.text_start) && (cell_class(rc.wc[i - 1]) == cls))
      i--;
    cursor_set_col(priv, i);
  }
  else
  {
    if (!cursor_rows_up(priv, 1))
      return FR_NO_ACTION;
    priv->cursor_col_mode = CURSOR_COL_LAST_WORD;
  }
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_line_start - Move the cursor to the start of the row (0) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_line_start(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  cursor_set_col(priv, 0); // pager_cursor_place() moves it past a marker
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_line_end - Move the cursor to the end of the row ($) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_line_end(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;
  cursor_set_col(priv, INT_MAX / 2); // stays at the end on j and k, as in Vim
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * line_exists - Is there a line, laying the text out down to it?
 * @param priv Private Pager data
 * @param line Index of the line
 * @retval true The line has text of the file
 */
static bool line_exists(struct PagerPrivateData *priv, int line)
{
  struct PagerView *pview = priv->pview;
  while (line >= priv->lines_used)
  {
    if (display_line(priv->fp, &priv->bytes_read, &priv->lines, priv->lines_used,
                     &priv->lines_used, &priv->lines_max,
                     priv->has_types | (pview->flags & MUTT_PAGER_NOWRAP),
                     &priv->quote_list, &priv->q_level, &priv->force_redraw,
                     &priv->search_re, pview->win_pager, &priv->ansi_list) < 0)
    {
      return false;
    }
  }
  return priv->lines[line].offset < priv->st.st_size;
}

/**
 * line_is_shown - Is a line shown, i.e. not hidden quoted text?
 * @param priv Private Pager data
 * @param line Index of the line, laid out
 * @retval true It's shown
 */
static bool line_is_shown(const struct PagerPrivateData *priv, int line)
{
  return !priv->hide_quoted || !COLOR_QUOTED(priv->lines[line].cid);
}

/**
 * line_step - The line of text after, or before, another
 * @param priv Private Pager data
 * @param line First row of a line of text
 * @param down After, else before
 * @retval num First row of the line, -1 if there is none
 *
 * The rows a line is wrapped onto are one line, as in Vim.
 */
static int line_step(struct PagerPrivateData *priv, int line, bool down)
{
  while (true)
  {
    line += down ? 1 : -1;
    if ((line < 0) || !line_exists(priv, line))
      return -1;
    if (!priv->lines[line].cont_line && line_is_shown(priv, line))
      return line;
  }
}

/**
 * line_is_blank - Is a line empty?
 * @param priv Private Pager data
 * @param line Index of the line
 * @retval true It's empty; as in Vim, a line of spaces isn't
 */
static bool line_is_blank(struct PagerPrivateData *priv, int line)
{
  struct RowCells rc;
  row_cells(priv, line, &rc);
  return rc.count == rc.text_start;
}

/**
 * cursor_show_line - Put the cursor on any line, scrolling as Vim does
 * @param priv Private Pager data
 * @param line Index of the line, laid out
 *
 * On screen, only the cursor moves.  Near it, the text scrolls just enough;
 * further away, the line goes to the middle of the screen.
 */
static void cursor_show_line(struct PagerPrivateData *priv, int line)
{
  const int rows = MAX(priv->pview->win_pager->state.rows, 1);
  priv->cursor_line = line;
  priv->cursor_pin = CURSOR_PIN_NONE;
  if (cursor_screen_row(priv) >= 0)
    return;

  const bool above = (line < priv->top_line);
  const int from = above ? line : priv->row_lines[MAX(priv->row_count - 1, 0)];
  const int to = above ? priv->top_line : line;
  const int near = above ? (rows / 2) - 1 : rows;
  int dist = 0;
  for (int i = from; (i < to) && (dist <= near); i++)
    if (line_is_shown(priv, i))
      dist++;

  int back = rows / 2; // rows to show above the line
  if (dist <= near)
    back = above ? 0 : rows - 1;
  priv->top_line = up_n_lines(back, priv->lines, line, priv->hide_quoted);
}

/**
 * op_cursor_paragraph - Move the cursor to the next (}) or previous ({) blank line - Implements ::pager_function_t - @ingroup pager_function_api
 *
 * As in Vim: blank lines the cursor is on are skipped first; with none left,
 * the cursor goes to the end, or the start, of the text.
 */
int op_cursor_paragraph(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  const bool down = (event->op == OP_PAG_CURSOR_PARAGRAPH_NEXT);
  const bool cursor = pager_cursor_is_on();

  int line = cursor ? priv->cursor_line : priv->top_line;
  if ((line < 0) || !line_exists(priv, line))
    return FR_NO_ACTION;
  while ((line > 0) && priv->lines[line].cont_line)
    line--;

  bool edge = false; // ran out of text
  for (int count = MAX(event->count, 1); count > 0; count--)
  {
    if (edge)
      return FR_NO_ACTION; // fewer paragraphs than asked for: stay, as Vim does
    bool text = !line_is_blank(priv, line);
    while (true)
    {
      const int next = line_step(priv, line, down);
      if (next < 0)
      {
        edge = true;
        break;
      }
      line = next;
      const bool blank = line_is_blank(priv, line);
      if (blank && text)
        break;
      text |= !blank;
    }
  }

  if (!cursor) // no cursor: the text scrolls to the paragraph
  {
    if ((line == priv->top_line) || (down && !pager_has_more_below(priv)))
      return FR_NO_ACTION;
    priv->top_line = line;
    cursor_moved(priv);
    return FR_SUCCESS;
  }

  int col = 0; // pager_cursor_place() moves it past a marker
  if (down && edge)
  {
    // The last character of the text, on the last row its line is wrapped onto
    while (line_exists(priv, line + 1) && priv->lines[line + 1].cont_line)
      line++;
    struct RowCells rc;
    row_cells(priv, line, &rc);
    col = MAX(rc.count - 1, 0);
  }
  if ((line == priv->cursor_line) && (col == priv->cursor_col))
    return FR_NO_ACTION;

  cursor_show_line(priv, line);
  cursor_set_col(priv, col);
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_top - Move the cursor to the first row (gg) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_top(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  priv->top_line = 0;
  priv->cursor_pin = CURSOR_PIN_TOP;
  priv->cursor_col_mode = CURSOR_COL_FIRST_WORD;
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_cursor_bottom - Move the cursor to the last row (G) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_cursor_bottom(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  jump_to_bottom(priv, priv->pview);
  priv->cursor_pin = CURSOR_PIN_BOTTOM;
  priv->cursor_col_mode = CURSOR_COL_FIRST_WORD;
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * op_visual_select - Select text (v), or whole rows (V) - Implements ::pager_function_t - @ingroup pager_function_api
 */
int op_visual_select(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;

  const char mode = (event->op == OP_PAG_VISUAL_SELECT_LINE) ? 'V' : 'v';
  if (priv->visual == mode)
  {
    priv->visual = 0;
    msgwin_clear_text(NULL);
  }
  else
  {
    if (!priv->visual)
    {
      priv->visual_line = priv->cursor_line;
      priv->visual_col = priv->cursor_col;
    }
    priv->visual = mode;
    mutt_message((mode == 'V') ? _("-- VISUAL LINE --") : _("-- VISUAL --"));
  }
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * row_text_add - Add some cells of a row to a text
 * @param buf  Text
 * @param rc   Cells of the row
 * @param from First cell
 * @param to   Last cell, inclusive
 */
static void row_text_add(struct Buffer *buf, const struct RowCells *rc, int from, int to)
{
  for (int c = MAX(from, rc->text_start); (c <= to) && (c < rc->count); c++)
  {
    if (rc->wide[c])
      continue;
    char mb[MB_LEN_MAX + 1] = { 0 };
    mbstate_t mbstate = { 0 };
    const size_t k = wcrtomb(mb, rc->wc[c], &mbstate);
    if (k != (size_t) -1)
      buf_addstr_n(buf, mb, k);
  }
}

/**
 * next_shown_line - The line shown after another
 * @param priv Private Pager data
 * @param line Line
 * @retval num Next line, skipping hidden quoted text
 */
static int next_shown_line(const struct PagerPrivateData *priv, int line)
{
  return down_n_lines(1, priv->lines, line, priv->lines_used, priv->hide_quoted);
}

/**
 * op_yank - Copy the selection, or the cursor's line, to the clipboard - Implements ::pager_function_t - @ingroup pager_function_api
 *
 * The text goes to the terminal, which puts it on the clipboard (OSC 52).
 * Rows that the Pager wrapped are joined again.
 */
int op_yank(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  if (!pager_cursor_is_on())
    return FR_NO_ACTION;

  int sl = priv->cursor_line, sc = 0, el = priv->cursor_line, ec = INT_MAX / 2;
  char mode = priv->visual;
  if (mode)
  {
    selection_bounds(priv, &sl, &sc, &el, &ec);
  }
  else
  {
    // The whole line, as Vim's yy: with the rows it was wrapped onto
    mode = 'V';
    while ((sl > 0) && priv->lines[sl].cont_line)
      sl--;
    while ((el + 1 < priv->lines_used) && priv->lines[el + 1].cont_line)
      el++;
  }

  struct Buffer *text = buf_pool_get();
  struct RowCells rc;
  int line_count = 1;
  for (int line = sl; line <= el;)
  {
    row_cells(priv, line, &rc);
    const int from = ((mode == 'v') && (line == sl)) ? sc : 0;
    const int to = ((mode == 'v') && (line == el)) ? ec : INT_MAX / 2;
    row_text_add(text, &rc, from, to);

    const int next = next_shown_line(priv, line);
    if ((next == line) || (next > el))
      break;
    if (!priv->lines[next].cont_line)
    {
      buf_addch(text, '\n');
      line_count++;
    }
    line = next;
  }
  if (mode == 'V')
    buf_addch(text, '\n');

  mutt_clipboard_copy(buf_string(text));
  if (mode == 'V')
    mutt_message(ngettext("%d line copied", "%d lines copied", line_count), line_count);
  else
    mutt_message(_("Copied"));
  buf_pool_release(&text);

  priv->visual = 0;
  cursor_moved(priv);
  return FR_SUCCESS;
}

/**
 * in_path - Is a program in $PATH?
 * @param name Program
 * @retval true It's there, and can be run
 */
static bool in_path(const char *name)
{
  const char *path = mutt_str_getenv("PATH");
  if (!path)
    return false;
  struct Buffer *file = buf_pool_get();
  bool found = false;
  for (const char *p = path; !found && *p;)
  {
    const size_t len = strcspn(p, ":");
    if (len > 0)
    {
      buf_printf(file, "%.*s/%s", (int) len, p, name);
      found = (access(buf_string(file), X_OK) == 0);
    }
    p += len;
    if (*p == ':')
      p++;
  }
  buf_pool_release(&file);
  return found;
}

/**
 * url_launch - Open a URL in the browser, with xdg-open
 * @param url URL: http or https, as mutt_hyperlink_at() found it
 * @retval true Started
 *
 * Without a shell: xdg-open gets the URL as its only argument, so nothing in
 * it is run, whatever it holds.  Also, the characters a URL doesn't need and a
 * shell would act on are percent-encoded ("$", "(", ...), should something
 * after xdg-open hand it to a shell.  It runs on its own: its own session, no
 * terminal, none of NeoMutt's files, nothing to wait for.
 */
static bool url_launch(const char *url)
{
  struct Buffer *safe = buf_pool_get();
  for (const unsigned char *p = (const unsigned char *) url; *p; p++)
  {
    if ((*p <= ' ') || (*p >= 0x7f) || strchr("$!*'()`\"\\<>{}|^", *p))
      buf_add_printf(safe, "%%%02X", *p);
    else
      buf_addch(safe, *p);
  }

  bool ok = false;
  pid_t pid = fork();
  if (pid == 0)
  {
    setsid();
    pid_t viewer = fork(); // so it's no child of ours: no zombie, no wait
    if (viewer != 0)
      _exit((viewer > 0) ? 0 : 1);

    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    for (int sig = 1; sig < NSIG; sig++)
      signal(sig, SIG_DFL);
    int fd = open("/dev/null", O_RDWR);
    if (fd >= 0)
    {
      dup2(fd, STDIN_FILENO);
      dup2(fd, STDOUT_FILENO);
      dup2(fd, STDERR_FILENO);
    }
    long max = sysconf(_SC_OPEN_MAX);
    if ((max < 0) || (max > 65536))
      max = 65536;
    for (int i = 3; i < max; i++)
      close(i);
    char *const argv[] = { "xdg-open", (char *) buf_string(safe), NULL };
    execvp(argv[0], argv);
    _exit(127);
  }
  if (pid > 0)
  {
    int status = 0;
    ok = (waitpid(pid, &status, 0) == pid) && WIFEXITED(status) && (WEXITSTATUS(status) == 0);
  }
  buf_pool_release(&safe);
  return ok;
}

/**
 * mailto_compose - Write a message to a mailto: link's address, here
 * @param url    mailto: URL
 * @param shared Shared Index data
 *
 * As the list actions do: the address, and what $mailto_allow lets the link
 * fill in (the subject, ...), in a new message: nothing is sent without you.
 */
static void mailto_compose(const char *url, struct IndexSharedData *shared)
{
  struct Email *e = email_new();
  e->env = mutt_env_new();
  char *body = NULL;
  if (!mutt_parse_mailto(e->env, &body, url) || TAILQ_EMPTY(&e->env->to))
  {
    mutt_error(_("Could not parse mailto: URI"));
    FREE(&body);
    email_free(&e);
    return;
  }

  e->body = mutt_body_new();
  char ctype[] = "text/plain";
  mutt_parse_content_type(ctype, e->body);
  e->body->use_disp = false;
  e->body->disposition = DISP_INLINE;

  struct Buffer *tempfile = buf_pool_get();
  buf_mktemp_draft(tempfile);
  FILE *fp = mutt_file_fopen(buf_string(tempfile), "w+");
  if (!fp)
  {
    mutt_perror("%s", buf_string(tempfile));
    FREE(&body);
    email_free(&e);
    buf_pool_release(&tempfile);
    return;
  }
  if (body)
    fprintf(fp, "%s\n", body);
  mutt_file_fclose(&fp);
  FREE(&body);
  e->body->filename = buf_strdup(tempfile);
  e->body->unlink = true;
  buf_pool_release(&tempfile);

  mutt_send_message(SEND_DRAFT_FILE, e, NULL, shared ? shared->mailbox : NULL, NULL, NeoMutt->sub);
}

/**
 * op_open_link - Open the link under the cursor - Implements ::pager_function_t - @ingroup pager_function_api
 *
 * The one Ctrl+click opens (see mutt_hyperlink_at()): what's shown is what
 * opens.  A web link in the browser (xdg-open), a mailto: here, as a new message.
 */
int op_open_link(struct PagerFunctionData *fdata, const struct KeyEvent *event)
{
  struct PagerPrivateData *priv = fdata->priv;
  int row = 0, col = 0;
  if (!pager_cursor_screen(priv, &row, &col))
  {
    mutt_error(_("Put the cursor on a link"));
    return FR_NO_ACTION;
  }
  const struct WindowState *ws = &priv->pview->win_pager->state;
  struct Buffer *url = buf_pool_get();
  int rc = FR_NO_ACTION;
  if (!mutt_hyperlink_at(ws->row_offset + row, ws->col_offset + col, url))
  {
    mutt_error(_("No link here"));
  }
  else if (mutt_istr_startswith(buf_string(url), "mailto:"))
  {
    mailto_compose(buf_string(url), fdata->shared);
    pager_queue_redraw(priv, PAGER_REDRAW_PAGER);
    rc = FR_SUCCESS;
  }
  else if (!in_path("xdg-open"))
  {
    mutt_error(_("Can't open links: xdg-open isn't installed"));
  }
  else if (url_launch(buf_string(url)))
  {
    mutt_message(_("Opening %s"), buf_string(url));
    rc = FR_SUCCESS;
  }
  else
  {
    mutt_error(_("Can't open %s"), buf_string(url));
  }
  buf_pool_release(&url);
  return rc;
}
