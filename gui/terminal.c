/**
 * @file
 * Set the terminal title/icon
 *
 * @authors
 * Copyright (C) 2018-2023 Richard Russon <rich@flatcap.org>
 * Copyright (C) 2020-2025 Pietro Cerutti <gahr@gahr.ch>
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
 * @page gui_terminal Set the terminal title/icon
 *
 * Set the terminal title/icon
 */

#include "config.h"
#include <stdbool.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include "mutt/lib.h"
#include "color/lib.h"
#include "terminal.h"
#include "mutt_curses.h"

/*
 * The inclusion logic must be kept in sync with that of gui/mutt_curses.h.
 * We aren't including term.h there because it pollutes the global name space
 * with a lot of common names that we use in our source code, e.g., `pad_char`,
 * so we'd like to scope its inclusion to this source file.
 */
#ifdef HAVE_NCURSESW_NCURSES_H
#include <ncursesw/term.h>
#elif defined(HAVE_NCURSES_NCURSES_H)
#include <ncurses/term.h>
#elif defined(HAVE_NCURSES_H)
#include <term.h>
#else
#include <term.h>
#endif

/* de facto standard escapes for tsl/fsl */
/// TSL: to_status_line - Sent before the terminal title
static const char *TSL = "\033]0;"; // Escape
/// FSL: from_status_line - Sent after the terminal title
static const char *FSL = "\007"; // Ctrl-G (BEL)

/**
 * mutt_tigetstr - Get terminal capabilities
 * @param name Name of capability
 * @retval str Capability
 *
 * @note Do not free the returned string
 */
const char *mutt_tigetstr(const char *name)
{
  char *cap = tigetstr(name);
  if (!cap || (cap == (char *) -1) || (*cap == '\0'))
    return NULL;

  return cap;
}

/**
 * mutt_ts_capability - Check terminal capabilities
 * @retval true Terminal is capable of having its title/icon set
 *
 * @note This must happen after the terminfo has been initialised.
 */
bool mutt_ts_capability(void)
{
  static const char *known[] = {
    "color-xterm", "cygwin", "eterm",  "kterm", "nxterm",
    "putty",       "rxvt",   "screen", "xterm", NULL,
  };

#ifdef HAVE_USE_EXTENDED_NAMES
  /* If tsl is set, then terminfo says that status lines work. */
  const char *tcaps = mutt_tigetstr("tsl");
  if (tcaps)
  {
    /* update the static definitions of tsl/fsl from terminfo */
    TSL = tcaps;

    tcaps = mutt_tigetstr("fsl");
    if (tcaps)
      FSL = tcaps;

    return true;
  }

  /* If XT (boolean) is set, then this terminal supports the standard escape. */
  /* Beware: tigetflag returns -1 if XT is invalid or not a boolean. */
  int tcapi = tigetflag("XT");
  if (tcapi == 1)
    return true;
#endif

  /* Check term types that are known to support the standard escape without
   * necessarily asserting it in terminfo. */
  const char *term = mutt_str_getenv("TERM");
  for (const char **termp = known; *termp; termp++)
  {
    if (term && mutt_istr_startswith(term, *termp))
      return true;
  }

  return false;
}

/**
 * mutt_ts_status - Set the text of the terminal title bar
 * @param str Text to set
 *
 * @note To clear the text, set the title to a single space.
 */
/**
 * ts_clean - Make a title safe to send to the terminal
 * @param str Title
 * @param buf Result: control characters (C0, DEL, C1) as '?'
 *
 * A title can show a folder's name, or with a $ts_status_format of one's own,
 * a subject: an escape in it must not end the title and start something else.
 */
static void ts_clean(const char *str, struct Buffer *buf)
{
  for (const unsigned char *p = (const unsigned char *) str; *p; p++)
  {
    if ((*p < 0x20) || (*p == 0x7f))
      buf_addch(buf, '?');
    else if ((p[0] == 0xc2) && (p[1] >= 0x80) && (p[1] <= 0x9f)) // U+0080-U+009F
    {
      buf_addch(buf, '?');
      p++;
    }
    else
      buf_addch(buf, *p);
  }
}

void mutt_ts_status(char *str)
{
  if (!str || (*str == '\0'))
    return;

  struct Buffer *buf = buf_pool_get();
  ts_clean(str, buf);
  fprintf(stderr, "%s%s%s", TSL, buf_string(buf), FSL);
  buf_pool_release(&buf);
}

/**
 * mutt_ts_icon - Set the icon in the terminal title bar
 * @param str Icon string
 *
 * @note To clear the icon, set it to a single space.
 */
void mutt_ts_icon(char *str)
{
  if (!str || (*str == '\0'))
    return;

  /* icon setting is not supported in terminfo, so hardcode the escape */
  struct Buffer *buf = buf_pool_get();
  ts_clean(str, buf);
  fprintf(stderr, "\033]1;%s\007", buf_string(buf)); // Escape
  buf_pool_release(&buf);
}

/**
 * mutt_program_status_capability - Does the terminal take program status reports?
 * @retval true The terminal understands OSC 7501 (the Program Status Protocol)
 *
 * Rex's terminals (rextty, the Rex apps) do: their terminfo entry has the
 * `Pst` capability, and their programs see $REX_BLOCK.
 *
 * @note This must happen after the terminfo has been initialised.
 */
bool mutt_program_status_capability(void)
{
#ifdef HAVE_USE_EXTENDED_NAMES
  if (mutt_tigetstr("Pst"))
    return true;
#endif
  return mutt_str_getenv("REX_BLOCK") != NULL;
}

/**
 * mutt_program_status - Report NeoMutt's status to the terminal (OSC 7501)
 * @param msg One line describing the status, e.g. "Inbox · 3 unread"
 *
 * The state is always "idle": the report says what's there, it never asks
 * for attention, so the terminal shows it but doesn't notify.
 */
void mutt_program_status(const char *msg)
{
  if (!msg)
    return;

  // Base64 keeps the report escape-sequence safe, whatever the text holds
  const size_t len = mutt_str_len(msg);
  const size_t enc_len = ((len + 2) / 3) * 4 + 1;
  char *enc = mutt_mem_malloc(enc_len);
  mutt_b64_encode(msg, len, enc, enc_len);
  fprintf(stderr, "\033]7501;state=idle:app=neomutt:msg=%s\033\\", enc);
  fflush(stderr);
  FREE(&enc);
}

/**
 * struct LinkArea - An area of the screen whose URLs are links
 */
struct LinkArea
{
  int row, col, rows, cols;
  int wrap_indent; ///< Cells before a wrapped line's text (the '+' of $markers)
  enum LinkRow joins[LINK_MAX_ROWS]; ///< How each row follows the one above
  bool emit;                         ///< Send them to the terminal (OSC 8)
};

/// Screen area whose URLs become links at the next refresh (rows == 0: none)
static struct LinkArea HyperlinkArea = { 0 };
/// The area as it is on the screen now, for mutt_hyperlink_at()
static struct LinkArea HyperlinkShown = { 0 };
/// The URLs of w3m's list of links in the text shown, one per line; may be NULL
static char *HyperlinkKnown = NULL;

/**
 * hyperlink_color_sgr - Add the SGR parameters of a colour
 * @param buf   Buffer for the SGR parameters
 * @param color Curses colour: -1 default, 0-255 palette, else 0xRRGGBB
 * @param base  30 for the foreground, 40 for the background
 */
static void hyperlink_color_sgr(struct Buffer *buf, int color, int base)
{
  if (color < 0)
    buf_add_printf(buf, ";%d", base + 9);
  else if (color < 8)
    buf_add_printf(buf, ";%d", base + color);
  else if (color < 16)
    buf_add_printf(buf, ";%d", base + 60 + color - 8);
  else if (color < 256)
    buf_add_printf(buf, ";%d;5;%d", base + 8, color);
  else
    buf_add_printf(buf, ";%d;2;%d;%d;%d", base + 8, (color >> 16) & 0xff,
                   (color >> 8) & 0xff, color & 0xff);
}

/**
 * hyperlink_cell_sgr - Write a screen cell's attributes as an SGR sequence
 * @param buf Buffer for the sequence
 * @param cc  Cell, as curses holds it
 */
static void hyperlink_cell_sgr(struct Buffer *buf, const cchar_t *cc)
{
  wchar_t wch[CCHARW_MAX + 1] = { 0 };
  attr_t attrs = 0;
  short pair_short = 0;
  int pair = 0;
  getcchar(cc, wch, &attrs, &pair_short, &pair);
  if (pair == 0)
    pair = pair_short;

  buf_addstr(buf, "\033[0");
  if (attrs & A_BOLD)
    buf_addstr(buf, ";1");
  if (attrs & A_DIM)
    buf_addstr(buf, ";2");
#ifdef A_ITALIC
  if (attrs & A_ITALIC)
    buf_addstr(buf, ";3");
#endif
  if (attrs & A_UNDERLINE)
    buf_addstr(buf, ";4");
  if (attrs & A_REVERSE)
    buf_addstr(buf, ";7");

  int fg = -1, bg = -1;
  if (pair > 0)
    extended_pair_content(pair, &fg, &bg);
  hyperlink_color_sgr(buf, fg, 30);
  hyperlink_color_sgr(buf, bg, 40);
  buf_addch(buf, 'm');
}

static int hyperlink_trim(const char *url, int len);

/**
 * hyperlink_scheme_len - Length of the scheme at the start of some text
 * @param text Text
 * @retval num Length of "https://", "http://" or "mailto:", 0 if there is none
 */
static int hyperlink_scheme_len(const char *text)
{
  static const char *schemes[] = { "https://", "http://", "mailto:", NULL };
  for (const char **scheme = schemes; *scheme; scheme++)
    if (mutt_istr_startswith(text, *scheme))
      return (int) mutt_str_len(*scheme);
  return 0;
}

/**
 * hyperlink_run_len - Length of the characters of a URL at the start of some text
 * @param text Text, one char per screen cell (non-ASCII cells are '\x01')
 * @retval num Length, with the punctuation after the URL: see hyperlink_trim()
 */
static int hyperlink_run_len(const char *text)
{
  int len = 0;
  while ((text[len] > ' ') && (text[len] < 0x7f) && !strchr("<>\"'`{}|\\^", text[len]))
    len++;
  return len;
}

/// Where w3m breaks a URL that doesn't fit on a line: after these, and before '&'
#define LINK_BREAKS "/=&?#;"

/**
 * hyperlink_is_broken - Does a URL carry on, on the line after it?
 * @param url  URL up to the end of its line, untrimmed
 * @param room Columns left on its line (0: the line is longer than the screen)
 * @param next What the next line begins with
 * @param len  Length of the characters of a URL there
 * @retval true They're one URL, broken by w3m
 *
 * w3m puts a line break in a URL that doesn't fit.  But words after a URL can
 * begin a line, too: "see https://example.com/" and "internationalisation".
 * The list of links that w3m puts at the end tells which.  A URL that isn't in
 * it (it's only text in the HTML) carries on if w3m would have broken it here,
 * and what follows looks like a part of a URL, not like a word.
 */
static bool hyperlink_is_broken(const char *url, int room, const char *next, int len)
{
  const size_t ulen = mutt_str_len(url);
  if ((ulen == 0) || (len == 0))
    return false;
  const char last = url[ulen - 1];
  if (!strchr(LINK_BREAKS, last) && (next[0] != '&'))
    return false;

  const int trimmed = hyperlink_trim(url, (int) ulen);
  bool whole = false;
  for (const char *k = HyperlinkKnown; k && *k;)
  {
    const size_t klen = strcspn(k, "\n");
    if ((klen > ulen) && mutt_strn_equal(k, url, ulen))
    {
      const size_t rest = MIN(klen - ulen, (size_t) len);
      if (mutt_strn_equal(k + ulen, next, rest))
        return true;
    }
    if (((klen == ulen) || (klen == (size_t) trimmed)) && mutt_strn_equal(k, url, klen))
      whole = true;
    k += klen + (k[klen] == '\n');
  }
  if (whole)
    return false;

  // Would w3m have broken it here?  Only if what comes before its next chance didn't fit
  int chunk = 1;
  while ((chunk < len) && (next[chunk] != '&') &&
         ((next[chunk - 1] == '&') || !strchr(LINK_BREAKS, next[chunk - 1])))
  {
    chunk++;
  }
  if (chunk < room)
    return false;

  if ((next[0] == '[') || (next[0] == '(') || memchr(next, '@', len) ||
      (hyperlink_scheme_len(next) > 0) || mutt_istr_startswith(next, "www."))
  {
    return false;
  }
  if ((last == '=') || (last == '&') || (next[0] == '&'))
    return true;
  const int word = hyperlink_trim(next, len);
  for (int i = 0; i < word; i++)
    if (isdigit((unsigned char) next[i]) || strchr("/=&?%_#~+.", next[i]))
      return true;
  return word >= 30;
}

/**
 * hyperlink_trim - Length of a URL without what follows it in the text
 * @param url URL, as found in the text
 * @param len Its length
 * @retval num Length without the punctuation that ends a sentence, the bracket
 *             around it, or w3m's "[1]" after a link's text
 */
static int hyperlink_trim(const char *url, int len)
{
  for (bool more = true; more;)
  {
    more = false;
    // "[12]": w3m's number of the link (its target is in the list at the end)
    if ((len > 2) && (url[len - 1] == ']'))
    {
      int i = len - 2;
      while ((i > 0) && isdigit((unsigned char) url[i]))
        i--;
      if ((i < len - 2) && (url[i] == '['))
      {
        len = i;
        more = true;
      }
    }
    while ((len > 0) && strchr(".,;:!?)]", url[len - 1]))
    {
      // A closing bracket that opened in the URL is part of it: ".../Python_(language)"
      const char close = url[len - 1];
      if ((close == ')') || (close == ']'))
      {
        const char open = (close == ')') ? '(' : '[';
        int depth = 0;
        for (int i = 0; i < len; i++)
          depth += (url[i] == open) - (url[i] == close);
        if (depth >= 0)
          break;
      }
      len--;
      more = true;
    }
  }
  return len;
}

/**
 * hyperlink_url_ok - Can a URL be a link?
 * @param url URL
 * @retval false It names a user before its host, "https://bank.example@evil.example/":
 *               what it opens isn't what it seems to
 */
static bool hyperlink_url_ok(const char *url)
{
  const char *auth = strstr(url, "://");
  if (!auth)
    return true; // mailto:
  auth += 3;
  const size_t alen = strcspn(auth, "/?#");
  return !memchr(auth, '@', alen);
}

/**
 * area_text - The text of an area of the screen, one char per cell
 * @param a Area
 * @retval ptr Rows of a->cols chars, each ended by a NUL; non-ASCII cells are '\x01'
 */
static char *area_text(const struct LinkArea *a)
{
  char *text = mutt_mem_calloc(a->rows, a->cols + 1);
  for (int y = 0; y < a->rows; y++)
  {
    char *line = text + (y * (a->cols + 1));
    for (int x = 0; x < a->cols; x++)
    {
      cchar_t cc = { 0 };
      wchar_t wch[CCHARW_MAX + 1] = { 0 };
      attr_t attrs = 0;
      short pair = 0;
      if (mvwin_wch(stdscr, a->row + y, a->col + x, &cc) == OK)
        getcchar(&cc, wch, &attrs, &pair, NULL);
      line[x] = ((wch[0] > ' ') && (wch[0] < 0x7f)) ? (char) wch[0] :
                                                      ((wch[0] == ' ') ? ' ' : '\x01');
    }
  }
  return text;
}

/**
 * struct AreaLink - A link found in an area
 */
struct AreaLink
{
  int row;                 ///< Row where it starts
  int rows;                ///< How many rows it's on
  int from[LINK_MAX_ROWS]; ///< On each of them: the column where it starts
  int to[LINK_MAX_ROWS];   ///< ...and the column after its end
};

/**
 * area_link_rows - Find the rows a URL carries on onto
 * @param[in]     a    Area
 * @param[in]     text Its text, see area_text()
 * @param[in,out] url  The URL, up to the end of its first row; then, all of it
 * @param[in,out] al   Where it is
 * @retval false A character that isn't ASCII follows it
 *
 * Only the rows that the pager wrapped, and the lines that w3m broke: another
 * line isn't part of the URL.
 */
static bool area_link_rows(const struct LinkArea *a, const char *text,
                           struct Buffer *url, struct AreaLink *al)
{
  while (true)
  {
    const int y = al->row + al->rows - 1;
    const int end = al->to[al->rows - 1];
    const char *line = text + (y * (a->cols + 1));
    // "https://bаnk..." with a Cyrillic 'а': the link would be only a part of
    // what's shown.  None.
    if (line[end] == '\x01')
      return false;
    if ((y + 1 >= a->rows) || (y + 1 >= LINK_MAX_ROWS) || (al->rows >= LINK_MAX_ROWS))
      return true;

    const char *next = line + a->cols + 1;
    int from = a->wrap_indent;
    int len = 0;
    if (a->joins[y + 1] == LINK_ROW_WRAPPED)
    {
      if ((end < a->cols) || (from >= a->cols))
        return true;
      len = hyperlink_run_len(next + from);
      if (len == 0)
        return next[from] != '\x01';
    }
    else if (a->joins[y + 1] == LINK_ROW_NEXT)
    {
      if (line[end + strspn(line + end, " ")] != '\0')
        return true; // something else follows it
      from = (int) strspn(next, " ");
      len = hyperlink_run_len(next + from);
      const int room = (a->joins[y] == LINK_ROW_WRAPPED) ? 0 : a->cols - end;
      if (!hyperlink_is_broken(buf_string(url), room, next + from, len))
        return true;
    }
    else
    {
      return true;
    }

    buf_addstr_n(url, next + from, len);
    al->from[al->rows] = from;
    al->to[al->rows] = from + len;
    al->rows++;
  }
}

/**
 * area_next_link - Find the next link in an area
 * @param[in]     a    Area
 * @param[in]     text Its text, see area_text()
 * @param[in,out] cell Cell to look from (row * cols + col); then, the cell after the link
 * @param[out]    url  The link's URL
 * @param[out]    al   Where it is
 * @retval true One was found
 *
 * Ctrl+click (OSC 8) and gx open the same links: those found here.
 */
static bool area_next_link(const struct LinkArea *a, const char *text,
                           int *cell, struct Buffer *url, struct AreaLink *al)
{
  const int cols = a->cols;
  // Walk the area's cells in reading order: cell = y * cols + x
  for (; *cell < a->rows * cols; (*cell)++)
  {
    const int y = *cell / cols;
    const int x = *cell % cols;
    const char *line = text + (y * (cols + 1));
    if ((x > 0) && isalnum((unsigned char) line[x - 1]))
      continue;
    const int scheme = hyperlink_scheme_len(line + x);
    if (scheme == 0)
      continue;

    const int len = hyperlink_run_len(line + x);
    buf_reset(url);
    buf_addstr_n(url, line + x, len);
    al->row = y;
    al->rows = 1;
    al->from[0] = x;
    al->to[0] = x + len;
    if (!area_link_rows(a, text, url, al))
      continue;

    // What follows it in the text goes, now that its end is known: a '.' at the
    // end of a row can be in the middle of the URL
    int cut = (int) buf_len(url);
    const int trimmed = hyperlink_trim(buf_string(url), cut);
    cut -= trimmed;
    if (trimmed <= scheme)
      continue;
    buf_seek(url, trimmed);
    url->data[trimmed] = '\0';
    while (cut >= al->to[al->rows - 1] - al->from[al->rows - 1])
    {
      cut -= al->to[al->rows - 1] - al->from[al->rows - 1];
      al->rows--;
    }
    al->to[al->rows - 1] -= cut;

    *cell = ((y + al->rows - 1) * cols) + al->to[al->rows - 1]; // go on after it
    if (!hyperlink_url_ok(buf_string(url)))
    {
      (*cell)--; // (the loop's step)
      continue;
    }
    return true;
  }
  return false;
}

/**
 * area_carry_color - Give all of a link the colour of its start
 * @param a Area, drawn but not refreshed yet
 *
 * The colours of the text ("color body") are found a line at a time, so the
 * rest of a URL that w3m broke has none.  What a search found keeps its own,
 * and what's selected stays reversed.
 */
static void area_carry_color(const struct LinkArea *a)
{
  if ((a->rows <= 0) || (a->cols <= 0) || (a->cols > 1024))
    return;

  const struct AttrColor *ac_search = simple_color_get(MT_COLOR_SEARCH);
  const int search = (ac_search && ac_search->curses_color) ? ac_search->curses_color->index : 0;
  int cy = 0, cx = 0;
  getyx(stdscr, cy, cx);

  char *text = area_text(a);
  struct Buffer *url = buf_pool_get();
  struct AreaLink al = { 0 };
  for (int cell = 0; area_next_link(a, text, &cell, url, &al);)
  {
    bool known = false; // the colour of the link's start
    attr_t link_attrs = 0;
    int link_pair = 0;
    for (int i = 0; (i < al.rows) && (al.rows > 1); i++)
    {
      for (int c = al.from[i]; c < al.to[i]; c++)
      {
        cchar_t cc = { 0 };
        wchar_t wch[CCHARW_MAX + 1] = { 0 };
        attr_t attrs = 0;
        short pair_short = 0;
        int pair = 0;
        if (mvin_wch(a->row + al.row + i, a->col + c, &cc) == ERR)
          continue;
        getcchar(&cc, wch, &attrs, &pair_short, &pair);
        if (pair == 0)
          pair = pair_short;
        if ((search > 0) && (pair == search))
          continue;
        if (i == 0)
        {
          link_attrs = attrs & ~A_REVERSE;
          link_pair = pair;
          known = true;
          break;
        }
        if (!known)
          break;
        setcchar(&cc, wch, link_attrs | (attrs & A_REVERSE), (short) link_pair, &link_pair);
        mvadd_wch(a->row + al.row + i, a->col + c, &cc);
      }
    }
  }
  buf_pool_release(&url);
  FREE(&text);
  move(cy, cx);
}

/**
 * mutt_hyperlinks_area - Make the URLs in an area of the screen clickable
 * @param row  First screen row
 * @param col  First screen column
 * @param rows Number of rows
 * @param cols Number of columns
 * @param wrap_indent Cells before the text of a wrapped line, e.g. 1 for $markers' '+'
 * @param joins       For each row: how it follows the row above; may be NULL
 * @param known       URLs of the text's links, one per line (see pager_known_links()); may be NULL
 * @param emit        Send them to the terminal; else only mutt_hyperlink_at() finds them
 *
 * After the next refresh, the URLs shown in the area are sent again as OSC 8
 * hyperlinks, so the terminal can open them (rextty's gx, ctrl+click).
 *
 * Call it once the area is drawn, before the refresh.
 */
void mutt_hyperlinks_area(int row, int col, int rows, int cols, int wrap_indent,
                          const enum LinkRow *joins, const char *known, bool emit)
{
  // Only what's on the screen
  if ((row < 0) || (col < 0) || (row >= LINES) || (col >= COLS))
    rows = 0;
  rows = MIN(rows, LINES - row);
  cols = MIN(cols, COLS - col);
  memset(HyperlinkArea.joins, 0, sizeof(HyperlinkArea.joins));
  for (int i = 0; joins && (i < rows) && (i < LINK_MAX_ROWS); i++)
    HyperlinkArea.joins[i] = joins[i];
  if (!mutt_str_equal(HyperlinkKnown, known))
    mutt_str_replace(&HyperlinkKnown, known);
  HyperlinkArea.wrap_indent = wrap_indent;
  HyperlinkArea.row = row;
  HyperlinkArea.col = col;
  HyperlinkArea.rows = rows;
  HyperlinkArea.cols = cols;
  HyperlinkArea.emit = emit;
  area_carry_color(&HyperlinkArea);
}

/**
 * mutt_hyperlinks_flush - Send the URLs of the hyperlink area as OSC 8 links
 *
 * Call it right after a refresh. Each link's cells are written again, as they
 * are on screen, between OSC 8 sequences; DECSC/DECRC keep the cursor and the
 * attributes where curses left them, so curses' idea of the screen still holds.
 */
void mutt_hyperlinks_flush(void)
{
  if (HyperlinkArea.rows <= 0)
    return;

  HyperlinkShown = HyperlinkArea;
  const struct LinkArea *a = &HyperlinkShown;
  HyperlinkArea.rows = 0;
  if ((a->cols <= 0) || (a->cols > 1024))
  {
    HyperlinkShown.rows = 0;
    return;
  }
  if (!a->emit)
    return;

  char *text = area_text(a);
  struct Buffer *out = buf_pool_get();
  struct Buffer *url = buf_pool_get();
  struct AreaLink al = { 0 };
  int id = 0;
  for (int cell = 0; area_next_link(a, text, &cell, url, &al);)
  {
    // Write the cells again, inside the link
    id++;
    buf_reset(out);
    buf_printf(out, "\0337\033]8;id=neomutt%d;%s\033\\", id, buf_string(url));
    for (int i = 0; i < al.rows; i++)
    {
      const int r = al.row + i;
      buf_add_printf(out, "\033[%d;%dH", a->row + r + 1, a->col + al.from[i] + 1);
      for (int c = al.from[i]; c < al.to[i]; c++)
      {
        cchar_t cc = { 0 };
        if (mvwin_wch(stdscr, a->row + r, a->col + c, &cc) == OK)
          hyperlink_cell_sgr(out, &cc);
        buf_addch(out, text[r * (a->cols + 1) + c]);
      }
    }
    buf_addstr(out, "\033]8;;\033\\\0338");
    fputs(buf_string(out), stdout);
  }
  fflush(stdout);
  buf_pool_release(&out);
  buf_pool_release(&url);
  FREE(&text);
}

/**
 * mutt_hyperlink_at - The link at a place on the screen
 * @param[in]  row Screen row
 * @param[in]  col Screen column
 * @param[out] url Its URL
 * @retval true There's one
 *
 * The same links Ctrl+click opens: a link's target is what's shown, and only
 * http, https or mailto.  See area_next_link(), hyperlink_url_ok().
 */
bool mutt_hyperlink_at(int row, int col, struct Buffer *url)
{
  const struct LinkArea *a = &HyperlinkShown;
  if ((a->rows <= 0) || (a->cols <= 0) || (a->cols > 1024) || !url)
    return false;
  const int y = row - a->row;
  const int x = col - a->col;
  if ((y < 0) || (y >= a->rows) || (x < 0) || (x >= a->cols))
    return false;

  char *text = area_text(a);
  struct AreaLink al = { 0 };
  bool found = false;
  for (int cell = 0; !found && area_next_link(a, text, &cell, url, &al);)
  {
    const int i = y - al.row;
    found = (i >= 0) && (i < al.rows) && (x >= al.from[i]) && (x < al.to[i]);
  }
  FREE(&text);
  if (!found)
    buf_reset(url);
  return found;
}

/**
 * mutt_clipboard_copy - Put some text on the terminal's clipboard (OSC 52)
 * @param text Text to copy
 */
void mutt_clipboard_copy(const char *text)
{
  if (!text)
    return;

  const size_t len = mutt_str_len(text);
  const size_t enc_len = ((len + 2) / 3) * 4 + 1;
  char *enc = mutt_mem_malloc(enc_len);
  mutt_b64_encode(text, len, enc, enc_len);
  fprintf(stdout, "\033]52;c;%s\033\\", enc);
  fflush(stdout);
  FREE(&enc);
}
