/**
 * @file
 * Make the keys discoverable: hints in the message line, and "which key"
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
 * @page gui_keyhelp Make the keys discoverable
 *
 * Two quiet helps, neither of which takes room or asks for anything:
 *
 * - **Hints** ($key_hints): while the message line is empty, it shows the main
 *   keys of the screen, as they are bound: "Enter read  r reply  ...  g? all keys".
 *   Any message takes the line; the hints come back when it goes.
 *
 * - **Which key** ($which_key): after a prefix key (g, z, *, ...) and a pause
 *   ($key_timeout_partial), a small panel lists what can follow.  It goes with
 *   the next key; Esc cancels.  It is drawn in a window of its own, over the
 *   screen, so taking it away doesn't redraw anything.
 */

#include "config.h"
#include <stdbool.h>
#include <string.h>
#include "mutt/lib.h"
#include "config/lib.h"
#include "core/lib.h"
#include "keyhelp.h"
#include "color/lib.h"
#include "key/lib.h"
#include "curs_lib.h"
#include "mutt_curses.h"
#include "mutt_window.h"
#include "msgwin.h"
#include "opcodes.h"

// -----------------------------------------------------------------------------
// Hints

/**
 * struct KeyHint - A function worth knowing on a screen
 */
struct KeyHint
{
  const char *menu;  ///< Menu name, e.g. "index"
  int op;            ///< Function
  const char *label; ///< What to call it, short
};

/// The main keys of each screen, in order of use
static const struct KeyHint KeyHints[] = {
  // clang-format off
  { "index",    OP_IND_CONVERSATION,              N_("read") },
  { "index",    OP_INM_REPLY_TO_SENDER,           N_("reply") },
  { "index",    OP_IND_COMPOSE_MESSAGE,           N_("new") },
  { "index",    OP_IND_DELETE_MESSAGE,            N_("delete") },
  { "index",    OP_GTG_TOGGLE_TAG,                N_("select") },
  { "index",    OP_GVW_SORT_ENTRIES,              N_("sort") },
  { "index",    OP_GVW_LIMIT_ENTRIES,             N_("filter") },
  { "index",    OP_GSR_SEARCH_FORWARD,            N_("search") },
  { "pager",    OP_IND_SELECT_NEXT_IN_THREAD,     N_("next") },
  { "pager",    OP_IND_SELECT_PREVIOUS_IN_THREAD, N_("previous") },
  { "pager",    OP_INM_REPLY_TO_SENDER,           N_("reply") },
  { "pager",    OP_INM_REPLY_TO_ALL,              N_("reply all") },
  { "pager",    OP_INM_FORWARD_MESSAGE,           N_("forward") },
  { "pager",    OP_IND_DELETE_MESSAGE,            N_("delete") },
  { "pager",    OP_IND_VIEW_ATTACHMENTS,          N_("attachments") },
  { "pager",    OP_GDL_EXIT,                      N_("back") },
  { "attach",   OP_ATS_DISPLAY_ATTACHMENT_DEFAULT, N_("open") },
  { "attach",   OP_ATS_DISPLAY_ATTACHMENT_MAILCAP, N_("in its app") },
  { "attach",   OP_ATS_SAVE_ATTACHMENT,           N_("save") },
  { "attach",   OP_GTG_TOGGLE_TAG,                N_("select") },
  { "attach",   OP_GDL_QUIT,                      N_("back") }, // "q", as elsewhere (h too)
  { "compose",  OP_COM_SEND_MESSAGE,              N_("send") },
  { "compose",  OP_ATT_ATTACH_FILE,               N_("attach") },
  { "compose",  OP_COE_EDIT_TO,                   N_("to") },
  { "compose",  OP_COE_EDIT_SUBJECT,              N_("subject") },
  { "compose",  OP_COM_POSTPONE_MESSAGE,          N_("save draft") },
  { "compose",  OP_GTG_TOGGLE_TAG,                N_("select") },
  { "compose",  OP_GDL_QUIT,                      N_("cancel") },
  { "browser",  OP_GSL_ACTIVATE_ENTRY,            N_("open") },
  { "browser",  OP_GTG_TOGGLE_TAG,                N_("select") },
  { "browser",  OP_BRO_DISPLAY_FILE,              N_("view") },
  { "browser",  OP_GSR_SEARCH_FORWARD,            N_("search") },
  { "browser",  OP_GDL_EXIT,                      N_("back") },
  { "alias",    OP_GSL_ACTIVATE_ENTRY,            N_("choose") },
  { "alias",    OP_GTG_TOGGLE_TAG,                N_("select") },
  { "alias",    OP_GDL_EXIT,                      N_("back") },
  { "query",    OP_GSL_ACTIVATE_ENTRY,            N_("choose") },
  { "query",    OP_GTG_TOGGLE_TAG,                N_("select") },
  { "query",    OP_GDL_EXIT,                      N_("back") },
  { "postpone", OP_GSL_ACTIVATE_ENTRY,            N_("edit") },
  { "postpone", OP_GTG_TOGGLE_TAG,                N_("select") },
  { "postpone", OP_GDL_EXIT,                      N_("back") },
  // The attachments pane, under the reader
  { "attach-pane", OP_ATS_DISPLAY_ATTACHMENT_DEFAULT, N_("open") },
  { "attach-pane", OP_ATS_DISPLAY_ATTACHMENT_MAILCAP, N_("in its app") },
  { "attach-pane", OP_ATS_SAVE_ATTACHMENT,         N_("save") },
  { "attach-pane", OP_GGL_WINDOW_UP,               N_("reader") },
  { "attach-pane", OP_GDL_QUIT,                    N_("close") },
  // The sidebar, after Ctrl-w h
  { "sidebar",  OP_GSL_SELECT_NEXT_ENTRY,         N_("down") },
  { "sidebar",  OP_GSL_SELECT_PREVIOUS_ENTRY,     N_("up") },
  { "sidebar",  OP_GSL_ACTIVATE_ENTRY,            N_("open") },
  { "sidebar",  OP_GGL_WINDOW_RIGHT,              N_("back") },
  // The pager, showing something other than a message: help, an attachment
  { "view",     OP_GSR_SEARCH_FORWARD,            N_("search") },
  { "view",     OP_GDL_EXIT,                      N_("back") },
  // clang-format on
};

/// What the screen is, when its menu doesn't say, e.g. "view" for the pager showing help
static const char *HintScreen = NULL;

/**
 * keyhelp_set_screen - Say what the screen is, for its hints
 * @param screen Name, e.g. "view"; NULL: the menu's
 * @retval ptr The one before, to put back
 */
const char *keyhelp_set_screen(const char *screen)
{
  const char *old = HintScreen;
  HintScreen = screen;
  if (!mutt_str_equal(old, screen)) // the hints change with it
  {
    struct MuttWindow *win_msg = msgwin_get_window();
    if (win_msg)
      win_msg->actions |= WA_REPAINT;
  }
  return old;
}

/**
 * key_for_op - The key that does a function on a screen, as people name it
 * @param md  Menu Definition
 * @param op  Function
 * @param buf Buffer for the key, e.g. "Enter"
 * @retval true A key does it
 *
 * The shortest of its keys that isn't taken, in that screen, by something else.
 */
static bool key_for_op(const struct MenuDefinition *md, int op, struct Buffer *buf)
{
  struct Buffer *raw = buf_pool_get();
  struct Buffer *pretty = buf_pool_get();
  buf_reset(buf);

  struct SubMenu **smp = NULL;
  ARRAY_FOREACH(smp, &md->submenus)
  {
    struct Keymap *map = NULL;
    STAILQ_FOREACH(map, &(*smp)->keymaps, entries)
    {
      if (map->op != op)
        continue;

      // The key does this here, not something bound before it?
      struct KeymapMatchArray kma = ARRAY_HEAD_INITIALIZER;
      gather_functions(md, map->keys, map->len, &kma);
      bool effective = false;
      struct KeymapMatch *km = NULL;
      ARRAY_FOREACH(km, &kma)
      {
        if (km->flags == KEY_GATHER_MATCH)
        {
          effective = (km->keymap == map);
          break;
        }
      }
      ARRAY_FREE(&kma);
      if (!effective)
        continue;

      buf_reset(raw);
      keymap_expand_key(map, raw);
      keymap_pretty_key(buf_string(raw), pretty);
      if (buf_is_empty(buf) || (mutt_strwidth(buf_string(pretty)) < mutt_strwidth(buf_string(buf))))
        buf_copy(buf, pretty);
    }
  }

  buf_pool_release(&raw);
  buf_pool_release(&pretty);
  return !buf_is_empty(buf);
}

/**
 * q_closes - Does q close this screen?
 * @param md     Menu Definition
 * @param screen Screen, as the hints name it
 * @retval true q is bound to exit or quit, and does it here
 */
static bool q_closes(const struct MenuDefinition *md, const char *screen)
{
  struct KeymapMatchArray kma = ARRAY_HEAD_INITIALIZER;
  const keycode_t q = 'q';
  gather_functions(md, &q, 1, &kma);
  bool closes = false;
  struct KeymapMatch *km = NULL;
  ARRAY_FOREACH(km, &kma)
  {
    if (km->flags == KEY_GATHER_MATCH)
    {
      closes = (km->keymap->op == OP_GDL_EXIT) || (km->keymap->op == OP_GDL_QUIT);
      break;
    }
  }
  ARRAY_FREE(&kma);
  return closes;
}

/// The keys of a screen's hints, worked out once: finding them means going through its keymaps
struct HintKeys
{
  const struct MenuDefinition *md; ///< Menu
  const char *screen;              ///< Screen, as the hints name it (a constant)
  unsigned int generation;         ///< #KeymapGeneration they were worked out for
  char *help;                      ///< Key for all the keys, or NULL
  char *keys[countof(KeyHints)];   ///< Key of each hint of the screen, or NULL
};

/// A few screens' worth: the list, the reader, a panel, ...
static struct HintKeys HintCache[8];

/**
 * hint_keys_free - Forget a screen's keys
 * @param hk Keys
 */
static void hint_keys_free(struct HintKeys *hk)
{
  FREE(&hk->help);
  for (size_t i = 0; i < countof(KeyHints); i++)
    FREE(&hk->keys[i]);
  hk->md = NULL;
}

/**
 * keyhelp_cleanup - Forget every screen's keys
 */
void keyhelp_cleanup(void)
{
  for (size_t i = 0; i < countof(HintCache); i++)
    hint_keys_free(&HintCache[i]);
}

/**
 * hint_keys_get - The keys of a screen's hints
 * @param md     Menu Definition
 * @param screen Screen, as the hints name it
 * @retval ptr Keys
 */
static const struct HintKeys *hint_keys_get(const struct MenuDefinition *md, const char *screen)
{
  struct HintKeys *hk = NULL;
  for (size_t i = 0; i < countof(HintCache); i++)
  {
    struct HintKeys *c = &HintCache[i];
    if ((c->md == md) && mutt_str_equal(c->screen, screen) && (c->generation == KeymapGeneration))
      return c;
    if (!hk && (!c->md || (c->generation != KeymapGeneration)))
      hk = c;
  }
  if (!hk) // all taken: make room
  {
    static size_t next = 0;
    hk = &HintCache[next++ % countof(HintCache)];
  }
  hint_keys_free(hk);
  hk->md = md;
  hk->screen = screen;
  hk->generation = KeymapGeneration;

  struct Buffer *key = buf_pool_get();
  struct Buffer *alt = buf_pool_get();
  if (key_for_op(md, OP_GGL_DISPLAY_HELP, key))
    hk->help = buf_strdup(key);
  const bool q_back = q_closes(md, screen);
  for (size_t i = 0; i < countof(KeyHints); i++)
  {
    if (!mutt_str_equal(KeyHints[i].menu, screen))
      continue;
    bool found = key_for_op(md, KeyHints[i].op, key);
    // Going back: "q", whether it exits or quits there
    if (((KeyHints[i].op == OP_GDL_EXIT) || (KeyHints[i].op == OP_GDL_QUIT)) && q_back)
    {
      buf_strcpy(key, "q");
      found = true;
    }
    else if ((KeyHints[i].op == OP_GDL_EXIT) || (KeyHints[i].op == OP_GDL_QUIT))
    {
      const int other = (KeyHints[i].op == OP_GDL_EXIT) ? OP_GDL_QUIT : OP_GDL_EXIT;
      if (!mutt_str_equal(buf_string(key), "q") && key_for_op(md, other, alt) &&
          (!found || mutt_str_equal(buf_string(alt), "q")))
      {
        buf_copy(key, alt);
        found = true;
      }
    }
    if (found)
      hk->keys[i] = buf_strdup(key);
  }
  buf_pool_release(&key);
  buf_pool_release(&alt);
  return hk;
}

/**
 * keyhelp_draw_hints - Draw the main keys of the screen
 * @param win Window, the message line
 * @retval true Drawn
 */
bool keyhelp_draw_hints(struct MuttWindow *win)
{
  const bool c_key_hints = cs_subset_bool(NeoMutt->sub, "key_hints");
  const struct MenuDefinition *md = km_current_menu();
  if (!c_key_hints || !md || !win || (win->state.cols < 20))
    return false;

  const char *screen = (HintScreen && (mutt_str_equal(md->name, "pager") ||
                                       mutt_str_equal(md->name, "generic") ||
                                       mutt_str_equal(md->name, "attach"))) ?
                           HintScreen : md->name;
  const struct HintKeys *hk = hint_keys_get(md, screen);
  const char *help_label = _("all keys");
  const int help_w = hk->help ? mutt_strwidth(hk->help) + 1 + mutt_strwidth(help_label) : 0;

  int col = 1;
  bool drawn = false;
  mutt_window_move(win, 0, 0);
  mutt_curses_set_color_by_id(MT_COLOR_NORMAL);
  mutt_window_addstr(win, " ");

  for (size_t i = 0; i < countof(KeyHints); i++)
  {
    const char *key = hk->keys[i];
    if (!key)
      continue;
    const char *label = _(KeyHints[i].label);
    const int w = mutt_strwidth(key) + 1 + mutt_strwidth(label) + 3;
    if (col + w + help_w > win->state.cols)
      break;

    attron(A_BOLD);
    mutt_window_addstr(win, key);
    attroff(A_BOLD);
    attron(A_DIM);
    mutt_window_printf(win, " %s   ", label);
    attroff(A_DIM);
    col += w;
    drawn = true;
  }

  if (drawn && hk->help && (col + help_w < win->state.cols))
  {
    attron(A_BOLD);
    mutt_window_addstr(win, hk->help);
    attroff(A_BOLD);
    attron(A_DIM);
    mutt_window_printf(win, " %s", help_label);
    attroff(A_DIM);
  }

  return drawn;
}

// -----------------------------------------------------------------------------
// Which key

/// The panel, while it is shown
static WINDOW *WhichKeyWin = NULL;

/**
 * struct WhichKeyItem - What a key does, after the prefix
 */
struct WhichKeyItem
{
  char key[32];   ///< Next key, e.g. "g"
  char desc[64];  ///< What it does
  bool more;      ///< It is a prefix itself
};
ARRAY_HEAD(WhichKeyItemArray, struct WhichKeyItem);

/**
 * which_key_hide - Take the panel away
 */
static void which_key_hide(void)
{
  if (!WhichKeyWin)
    return;
  delwin(WhichKeyWin);
  WhichKeyWin = NULL;
  // What was under it is still in stdscr: show it again, as it was
  touchwin(stdscr);
  wnoutrefresh(stdscr);
  doupdate();
}

/**
 * which_key_sort - Letters first, then the rest - Implements ::sort_t - @ingroup sort_api
 */
static int which_key_sort(const void *a, const void *b, void *sdata)
{
  const struct WhichKeyItem *x = a;
  const struct WhichKeyItem *y = b;
  const bool xa = isalpha((unsigned char) x->key[0]) && !x->key[1];
  const bool ya = isalpha((unsigned char) y->key[0]) && !y->key[1];
  if (xa != ya)
    return xa ? -1 : 1;
  const int ci = strcasecmp(x->key, y->key);
  return (ci != 0) ? ci : strcmp(x->key, y->key);
}

/**
 * which_key_frame - Draw the frame of the panel
 * @param win Curses window
 *
 * box() switches the terminal to its line-drawing charset and sends letters.
 * Some terminals show just those: "lqqqk".  So, send the lines themselves, as
 * the thread tree does.
 */
static void which_key_frame(WINDOW *win)
{
  if (cs_subset_bool(NeoMutt->sub, "ascii_chars"))
  {
    wborder(win, '|', '|', '-', '-', '+', '+', '+', '+');
    return;
  }
#ifdef WACS_VLINE
  wborder_set(win, WACS_VLINE, WACS_VLINE, WACS_HLINE, WACS_HLINE,
              WACS_ULCORNER, WACS_URCORNER, WACS_LLCORNER, WACS_LRCORNER);
#else
  box(win, 0, 0);
#endif
}

/**
 * which_key_show - Show what can follow the keys typed so far
 * @param ev_k Keys typed
 */
static void which_key_show(const struct EventKeyProgress *ev_k)
{
  which_key_hide();
  if (!ev_k->md || (ev_k->key_len == 0))
    return;

  struct KeymapMatchArray kma = ARRAY_HEAD_INITIALIZER;
  gather_functions(ev_k->md, ev_k->keys, ev_k->key_len, &kma);

  struct WhichKeyItemArray items = ARRAY_HEAD_INITIALIZER;
  struct Buffer *name = buf_pool_get();
  struct Buffer *pretty = buf_pool_get();
  struct KeymapMatch *km = NULL;
  ARRAY_FOREACH(km, &kma)
  {
    const struct Keymap *map = km->keymap;
    if (map->len <= ev_k->key_len)
      continue;

    buf_reset(name);
    keymap_get_name(map->keys[ev_k->key_len], name);
    keymap_pretty_key(buf_string(name), pretty);

    // The first binding of a key is the one that works
    bool seen = false;
    struct WhichKeyItem *it = NULL;
    ARRAY_FOREACH(it, &items)
    {
      if (mutt_str_equal(it->key, buf_string(pretty)))
      {
        seen = true;
        break;
      }
    }
    if (seen || (map->op == OP_NULL))
      continue;

    struct WhichKeyItem item = { 0 };
    mutt_str_copy(item.key, buf_string(pretty), sizeof(item.key));
    item.more = (map->len > ev_k->key_len + 1);
    const char *desc = NULL;
    if (item.more)
      desc = _("more...");
    else if (map->op == OP_MACRO)
      desc = map->desc ? map->desc : map->macro;
    else
      desc = _(opcodes_get_description(map->op));
    // The gist: what's in brackets is for the manual
    mutt_str_copy(item.desc, NONULL(desc), sizeof(item.desc));
    char *paren = strstr(item.desc, " (");
    if (paren)
      *paren = '\0';
    ARRAY_ADD(&items, item);
  }
  ARRAY_FREE(&kma);
  buf_pool_release(&pretty);

  if (ARRAY_EMPTY(&items))
  {
    buf_pool_release(&name);
    ARRAY_FREE(&items);
    return;
  }
  ARRAY_SORT(&items, which_key_sort, NULL);

  // Lay it out: columns of "key  what it does"
  const int desc_max = 30;
  int key_w = 1;
  int desc_w = 1;
  struct WhichKeyItem *it = NULL;
  ARRAY_FOREACH(it, &items)
  {
    key_w = MAX(key_w, mutt_strwidth(it->key));
    desc_w = MAX(desc_w, MIN(mutt_strwidth(it->desc), desc_max));
  }
  const int n = ARRAY_SIZE(&items);
  const int col_w = key_w + 2 + desc_w;
  const int gap = 4;
  int ncols = MAX(1, MIN(3, (COLS - 6 + gap) / (col_w + gap)));
  int nrows = (n + ncols - 1) / ncols;
  while ((nrows + 3 > LINES) && (ncols > 1))
    ncols--, nrows = (n + ncols - 1) / ncols;
  nrows = MIN(nrows, MAX(LINES - 4, 1));
  const int width = MIN(ncols * col_w + (ncols - 1) * gap + 4, COLS);
  const int height = nrows + 2;
  const int y = MAX(LINES - 1 - height, 0); // above the message line
  const int x = MAX(COLS - width - 1, 0);

  WhichKeyWin = newwin(height, width, y, x);
  if (!WhichKeyWin)
  {
    buf_pool_release(&name);
    ARRAY_FREE(&items);
    return;
  }

  wattrset(WhichKeyWin, A_NORMAL);
  werase(WhichKeyWin);
  which_key_frame(WhichKeyWin);

  // The prefix, in the frame
  buf_reset(name);
  struct Buffer *prefix = buf_pool_get();
  for (int i = 0; i < ev_k->key_len; i++)
    keymap_get_name(ev_k->keys[i], name);
  keymap_pretty_key(buf_string(name), prefix);
  wattron(WhichKeyWin, A_BOLD);
  mvwprintw(WhichKeyWin, 0, 2, " %s… ", buf_string(prefix));
  wattroff(WhichKeyWin, A_BOLD);
  buf_pool_release(&prefix);
  buf_pool_release(&name);

  ARRAY_FOREACH(it, &items)
  {
    const int i = ARRAY_FOREACH_IDX_it;
    if (i >= nrows * ncols)
      break;
    const int row = 1 + (i % nrows);
    const int col = 2 + (i / nrows) * (col_w + gap);

    wattron(WhichKeyWin, A_BOLD);
    mvwaddstr(WhichKeyWin, row, col, it->key);
    wattroff(WhichKeyWin, A_BOLD);

    char cut[128] = { 0 };
    size_t cw = 0;
    size_t len = mutt_wstr_trunc(it->desc, sizeof(cut) - 4, desc_w, &cw);
    memcpy(cut, it->desc, len);
    if (len < mutt_str_len(it->desc))
    {
      len = mutt_wstr_trunc(it->desc, sizeof(cut) - 4, desc_w - 1, &cw);
      memcpy(cut, it->desc, len);
      mutt_str_copy(cut + len, "…", sizeof(cut) - len);
    }
    if (it->more)
      wattron(WhichKeyWin, A_DIM);
    mvwaddstr(WhichKeyWin, row, col + key_w + 2, cut);
    if (it->more)
      wattroff(WhichKeyWin, A_DIM);
  }

  ARRAY_FREE(&items);
  wnoutrefresh(WhichKeyWin);
  doupdate();
}

/**
 * keyhelp_key_observer - Notification that key progress has changed - Implements ::observer_t - @ingroup observer_api
 */
int keyhelp_key_observer(struct NotifyCallback *nc)
{
  if ((nc->event_type != NT_KEY) || (nc->event_subtype != NT_KEY_PROGRESS))
    return 0;
  const struct EventKeyProgress *ev_k = nc->event_data;
  if (!ev_k)
    return -1;

  if (ev_k->stalled)
    which_key_show(ev_k);
  else
    which_key_hide();
  return 0;
}
