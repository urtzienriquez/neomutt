/**
 * @file
 * Attachment Selection Dialog
 *
 * @authors
 * Copyright (C) 2021 Pietro Cerutti <gahr@gahr.ch>
 * Copyright (C) 2021-2024 Richard Russon <rich@flatcap.org>
 * Copyright (C) 2023-2024 Tóth János <gomba007@gmail.com>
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
 * @page attach_dlg_attach Attachment Selection Dialog
 *
 * The Attachment Selection Dialog lets the user select an email attachment.
 *
 * This is a @ref gui_simple
 *
 * ## Windows
 *
 * | Name                        | Type          | See Also     |
 * | :-------------------------- | :------------ | :----------- |
 * | Attachment Selection Dialog | WT_DLG_ATTACH | dlg_attach() |
 *
 * **Parent**
 * - @ref gui_dialog
 *
 * **Children**
 * - See: @ref gui_simple
 *
 * ## Data
 * - #Menu
 * - #Menu::mdata
 * - #AttachCtx
 *
 * The @ref gui_simple holds a Menu.  The Attachment Selection Dialog stores
 * its data (#AttachCtx) in Menu::mdata.
 *
 * ## Events
 *
 * Once constructed, it is controlled by the following events:
 *
 * | Event Type  | Handler                  |
 * | :---------- | :----------------------- |
 * | #NT_CONFIG  | attach_config_observer() |
 * | #NT_WINDOW  | attach_window_observer() |
 *
 * The Attachment Selection Dialog doesn't have any specific colours, so it
 * doesn't need to support #NT_COLOR.
 *
 * The Attachment Selection Dialog does not implement MuttWindow::recalc() or
 * MuttWindow::repaint().
 *
 * Some other events are handled by the @ref gui_simple.
 */

#include "config.h"
#include <stdbool.h>
#include <stdio.h>
#include "mutt/lib.h"
#include "config/lib.h"
#include "email/lib.h"
#include "core/lib.h"
#include "gui/lib.h"
#include "lib.h"
#include "expando/lib.h"
#include "hooks/lib.h"
#include "key/lib.h"
#include "menu/lib.h"
#include "attach.h"
#include "commands.h"
#include "functions.h"
#include "module_data.h"
#include "mutt_logging.h"
#include "private_data.h"
#include "recvattach.h"
#include "gui/keyhelp.h"
#include "mx.h"
#include <string.h>

/// Help Bar for the Attachment selection dialog
static const struct Mapping AttachmentHelp[] = {
  // clang-format off
  { N_("Exit"),  OP_GDL_EXIT },
  { N_("Save"),  OP_ATS_SAVE_ATTACHMENT },
  { N_("Pipe"),  OP_GEN_PIPE_ENTRY },
  { N_("Print"), OP_GEN_PRINT_ENTRY },
  { N_("Help"),  OP_GGL_DISPLAY_HELP },
  { NULL, 0 },
  // clang-format on
};

/**
 * attach_config_observer - Notification that a Config Variable has changed - Implements ::observer_t - @ingroup observer_api
 *
 * The Address Book Window is affected by changes to `$sort_attach`.
 */
static int attach_config_observer(struct NotifyCallback *nc)
{
  if (nc->event_type != NT_CONFIG)
    return 0;
  if (!nc->global_data || !nc->event_data)
    return -1;

  struct EventConfig *ev_c = nc->event_data;

  if (!mutt_str_equal(ev_c->name, "attach_format") && !mutt_str_equal(ev_c->name, "message_format"))
    return 0;

  struct Menu *menu = nc->global_data;
  menu_queue_redraw(menu, MENU_REDRAW_FULL);
  mutt_debug(LL_DEBUG5, "config done, request WA_RECALC, MENU_REDRAW_FULL\n");

  return 0;
}

/**
 * attach_make_entry - Format an Attachment for the Menu - Implements Menu::make_entry() - @ingroup menu_make_entry
 *
 * @sa $attach_format
 */
static int attach_make_entry(struct Menu *menu, int line, int max_cols, struct Buffer *buf)
{
  struct AttachPrivateData *priv = menu->mdata;
  struct AttachCtx *actx = priv->actx;

  const bool c_arrow_cursor = cs_subset_bool(menu->sub, "arrow_cursor");
  if (c_arrow_cursor)
  {
    const char *const c_arrow_string = cs_subset_string(menu->sub, "arrow_string");
    if (max_cols > 0)
      max_cols -= (mutt_strwidth(c_arrow_string) + 1);
  }

  const struct Expando *c_attach_format = cs_subset_expando(NeoMutt->sub, "attach_format");
  return expando_filter(c_attach_format, AttachRenderCallbacks,
                        (actx->idx[actx->v2r[line]]), MUTT_FORMAT_ARROWCURSOR,
                        max_cols, NeoMutt->env, buf);
}

/**
 * attach_tag - Tag an attachment - Implements Menu::tag() - @ingroup menu_tag
 */
static int attach_tag(struct Menu *menu, int sel, int act)
{
  struct AttachPrivateData *priv = menu->mdata;
  struct AttachCtx *actx = priv->actx;

  struct Body *cur = actx->idx[actx->v2r[sel]]->body;
  bool ot = cur->tagged;

  cur->tagged = ((act >= 0) ? act : !cur->tagged);
  return cur->tagged - ot;
}

/**
 * attach_window_observer - Notification that a Window has changed - Implements ::observer_t - @ingroup observer_api
 *
 * This function is triggered by changes to the windows.
 *
 * - Delete (this window): clean up the resources held by the Help Bar
 */
static int attach_window_observer(struct NotifyCallback *nc)
{
  if (nc->event_type != NT_WINDOW)
    return 0;
  if (!nc->global_data || !nc->event_data)
    return -1;
  if (nc->event_subtype != NT_WINDOW_DELETE)
    return 0;

  struct MuttWindow *win_menu = nc->global_data;
  struct EventWindow *ev_w = nc->event_data;
  if (ev_w->win != win_menu)
    return 0;

  struct Menu *menu = win_menu->wdata;

  notify_observer_remove(NeoMutt->sub->notify, attach_config_observer, menu);
  notify_observer_remove(win_menu->notify, attach_window_observer, win_menu);

  mutt_debug(LL_DEBUG5, "window delete done\n");
  return 0;
}

/**
 * dlg_attach - Show the attachments in a Menu - @ingroup gui_dlg
 * @param sub        Config Subset
 * @param mv         Mailbox view
 * @param e          Email
 * @param fp         File with the content of the email, or NULL
 * @param attach_msg Are we in "attach message" mode?
 *
 * The Select Attachment dialog shows an Email's attachments.
 * They can be viewed using the Pager or Mailcap programs.
 * They can also be saved, printed, deleted, etc.
 */
void dlg_attach(struct ConfigSubset *sub, struct MailboxView *mv,
                struct Email *e, FILE *fp, bool attach_msg)
{
  if (!mv)
    return;
  dlg_attach_mailbox(sub, mv->mailbox, e, fp, attach_msg);
}

/**
 * dlg_attach_mailbox - Show the attachments of an Email in any Mailbox
 * @param sub        ConfigSubset
 * @param m          Mailbox the Email is in
 * @param e          Email
 * @param fp         File with the content of the email
 * @param attach_msg Are we in "attach message" mode?
 *
 * As dlg_attach(), for an Email that isn't in the open Mailbox, e.g. one of a
 * conversation's from another folder.
 */
void dlg_attach_mailbox(struct ConfigSubset *sub, struct Mailbox *m,
                        struct Email *e, FILE *fp, bool attach_msg)
{
  struct AttachModuleData *mod_data = neomutt_get_module_data(NeoMutt, MODULE_ID_ATTACH);
  ASSERT(mod_data);

  if (!m || !e || !fp)
    return;

  /* make sure we have parsed this message */
  mutt_parse_mime_message(e, fp);
  exec_message_hook(m, e, CMD_MESSAGE_HOOK);

  struct SimpleDialogWindows sdw = simple_dialog_new(mod_data->menu_attach,
                                                     WT_DLG_ATTACH, AttachmentHelp);
  struct Menu *menu = sdw.menu;
  menu->make_entry = attach_make_entry;
  menu->tag = attach_tag;

  struct AttachCtx *actx = mutt_actx_new();
  actx->email = e;
  actx->fp_root = fp;
  mutt_update_recvattach_menu(actx, menu, true);

  struct AttachPrivateData *priv = attach_private_data_new();
  priv->menu = menu;
  priv->actx = actx;
  priv->sub = sub;
  priv->mailbox = m;
  priv->attach_msg = attach_msg;
  menu->mdata = priv;
  menu->mdata_free = attach_private_data_free;

  // NT_COLOR is handled by the SimpleDialog
  notify_observer_add(NeoMutt->sub->notify, NT_CONFIG, attach_config_observer, menu);
  notify_observer_add(menu->win->notify, NT_WINDOW, attach_window_observer, menu->win);

  sbar_set_title(sdw.sbar, _("Attachments"));

  struct MuttWindow *old_focus = window_set_focus(menu->win);
  // ---------------------------------------------------------------------------
  // Event Loop
  int rc = 0;
  int op = OP_NULL;
  struct KeyEvent event = { 0, OP_NULL };
  do
  {
    menu_tagging_dispatcher(menu->win, &event);
    window_redraw(NULL);

    event = km_dokey(mod_data->menu_attach, GETCH_NONE);
    op = event.op;
    mutt_debug(LL_DEBUG1, "Got op %s (%d)\n", opcodes_get_name(op), op);
    if ((op == OP_ABORT) && menu_clear_selection(menu)) // Esc: the selection goes first
      continue;
    if (op == OP_ABORT) // Esc: close, as 'q'
    {
      op = OP_GDL_EXIT;
      event.op = op;
    }
    else if (op < 0)
      continue;
    if (op == OP_NULL)
    {
      km_error_key(mod_data->menu_attach);
      continue;
    }
    mutt_clear_error();

    rc = attach_function_dispatcher(sdw.dlg, &event);
    if (rc == FR_UNKNOWN)
      rc = menu_function_dispatcher(menu->win, &event);
    if (rc == FR_UNKNOWN)
      rc = global_function_dispatcher(menu->win, &event);
    menu_selection_done(menu, rc);

    if (rc == FR_CONTINUE)
    {
      event.op = priv->op;
    }

  } while (rc != FR_DONE);
  // ---------------------------------------------------------------------------

  window_set_focus(old_focus);
  simple_dialog_free(&sdw.dlg);
}

// -----------------------------------------------------------------------------
// The attachments as a pane under the reader, not a screen of their own

/**
 * struct AttachPane - The attachments of the message being read, in a pane below it
 */
static struct AttachPane
{
  struct MuttWindow *win;   ///< The pane: a bar and the list (#WT_DLG_ATTACH)
  struct MuttWindow *panel; ///< What it's in: the Pager panel
  struct Menu *menu;        ///< The list
  struct Mailbox *mailbox;  ///< Where the message is
  struct Email *email;      ///< The message
  struct Message *msg;      ///< Its file, open while the pane is
} Pane = { 0 };

static int attach_pane_observer(struct NotifyCallback *nc);

/**
 * attach_pane_watch - Start or stop watching the message and its mailbox
 * @param on Start?
 *
 * If either is about to go (expunged, the mailbox closed), the pane goes first:
 * its list points into the message.
 */
static void attach_pane_watch(bool on)
{
  if (on)
  {
    notify_observer_add(Pane.email->notify, NT_EMAIL, attach_pane_observer, NULL);
    notify_observer_add(Pane.mailbox->notify, NT_MAILBOX, attach_pane_observer, NULL);
  }
  else
  {
    notify_observer_remove(Pane.email->notify, attach_pane_observer, NULL);
    notify_observer_remove(Pane.mailbox->notify, attach_pane_observer, NULL);
  }
}

/**
 * attach_pane_observer - The message or its mailbox is going: close the pane - Implements ::observer_t - @ingroup observer_api
 */
static int attach_pane_observer(struct NotifyCallback *nc)
{
  const bool email_going = (nc->event_type == NT_EMAIL) &&
                           ((nc->event_subtype == NT_EMAIL_DELETE) ||
                            (nc->event_subtype == NT_EMAIL_DELETE_ALL));
  const bool mailbox_going = (nc->event_type == NT_MAILBOX) &&
                             ((nc->event_subtype == NT_MAILBOX_DELETE) ||
                              (nc->event_subtype == NT_MAILBOX_DELETE_ALL));
  if ((email_going || mailbox_going) && Pane.win)
    attach_pane_close();
  return 0;
}

/**
 * attach_pane_is_open - Is the attachments pane open?
 * @retval true It is
 */
bool attach_pane_is_open(void)
{
  return Pane.win != NULL;
}

/**
 * attach_pane_close - Close the attachments pane
 */
void attach_pane_close(void)
{
  if (!Pane.win)
    return;

  struct AttachPrivateData *priv = Pane.menu ? Pane.menu->mdata : NULL;
  if (priv && priv->actx)
  {
    // As leaving the attachments screen: remember deleted attachments
    struct AttachCtx *actx = priv->actx;
    actx->email->attach_del = false;
    for (int i = 0; i < actx->idxlen; i++)
    {
      if (actx->idx[i]->body && actx->idx[i]->body->deleted)
      {
        actx->email->attach_del = true;
        actx->email->changed = true;
        break;
      }
    }
    mutt_actx_free(&priv->actx);
  }

  attach_pane_watch(false);
  struct MuttWindow *dlg = dialog_find(Pane.panel);
  mutt_window_remove_child(Pane.panel, Pane.win);
  mutt_window_free(&Pane.win);
  if (Pane.msg)
    mx_msg_close(Pane.mailbox, &Pane.msg);
  memset(&Pane, 0, sizeof(Pane));

  if (dlg)
  {
    mutt_window_reflow(dlg);
    window_invalidate_all();
  }
}

/**
 * attach_pane_open - Show a message's attachments in a pane at the bottom of a panel
 * @param panel Panel, e.g. the Pager's
 * @param m     Mailbox the message is in
 * @param e     Message
 * @retval true The pane is open
 *
 * It replaces one that's open.  attach_pane_focus() works in it.
 */
bool attach_pane_open(struct MuttWindow *panel, struct Mailbox *m, struct Email *e)
{
  struct AttachModuleData *mod_data = neomutt_get_module_data(NeoMutt, MODULE_ID_ATTACH);
  if (!mod_data || !panel || !m || !e)
    return false;

  if (Pane.win && (Pane.email == e))
    return true;
  attach_pane_close();

  struct Message *msg = mx_msg_open(m, e);
  if (!msg)
    return false;
  mutt_parse_mime_message(e, msg->fp);
  exec_message_hook(m, e, CMD_MESSAGE_HOOK);

  struct AttachCtx *actx = mutt_actx_new();
  actx->email = e;
  actx->fp_root = msg->fp;

  // As tall as its list, up to a third of the panel
  struct MuttWindow *win_menu = menu_window_new(mod_data->menu_attach, NeoMutt->sub);
  struct Menu *menu = win_menu->wdata;
  menu->make_entry = attach_make_entry;
  menu->tag = attach_tag;
  mutt_update_recvattach_menu(actx, menu, true);

  const int max_rows = MAX(4, panel->state.rows / 3);
  const int rows = MIN(menu->max, max_rows - 1) + 1; // and its bar
  struct MuttWindow *win = mutt_window_new(WT_DLG_ATTACH, MUTT_WIN_ORIENT_VERTICAL,
                                           MUTT_WIN_SIZE_FIXED, MUTT_WIN_SIZE_UNLIMITED, rows);
  win->help_md = mod_data->menu_attach;
  win->help_data = AttachmentHelp;
  win->wdata = menu; // for the functions, as a dialog's
  win->focus = win_menu;

  struct AttachPrivateData *priv = attach_private_data_new();
  priv->menu = menu;
  priv->actx = actx;
  priv->sub = NeoMutt->sub;
  priv->mailbox = m;
  menu->mdata = priv;
  menu->mdata_free = attach_private_data_free;

  struct MuttWindow *win_sbar = sbar_new();
  char title[256] = { 0 };
  char files[64] = { 0 };
  const struct Address *from = e->env ? TAILQ_FIRST(&e->env->from) : NULL;
  const char *who = from ? (from->personal ? buf_string(from->personal) : buf_string(from->mailbox)) : NULL;
  /* L10N: How many attachments a message has, in the title of their pane */
  // The files: not the parts the message is made of (its text, multiparts)
  int nfiles = 0;
  for (int i = 0; i < actx->idxlen; i++)
  {
    const struct Body *b = actx->idx[i]->body;
    if (b && (b->type != TYPE_MULTIPART) &&
        (b->filename || b->d_filename || (b->disposition == DISP_ATTACH)))
    {
      nfiles++;
    }
  }
  snprintf(files, sizeof(files), ngettext("%d file", "%d files", nfiles), nfiles);
  if (who && (nfiles > 0))
    snprintf(title, sizeof(title), _("Attachments · %s · %s"), who, files);
  else if (who)
    snprintf(title, sizeof(title), _("Attachments · %s"), who);
  else
    snprintf(title, sizeof(title), _("Attachments"));
  sbar_set_title(win_sbar, title);
  // A rule, coloured as the attachments: where the message ends, the pane starts
  sbar_set_rule(win_sbar, "━", MT_COLOR_ATTACHMENT);
  mutt_window_add_child(win, win_sbar);
  mutt_window_add_child(win, win_menu);

  mutt_window_add_child(panel, win);
  Pane = (struct AttachPane) { win, panel, menu, m, e, msg };
  attach_pane_watch(true);

  struct MuttWindow *dlg = dialog_find(panel);
  if (dlg)
    mutt_window_reflow(dlg);
  return true;
}

/**
 * attach_pane_focus - Work in the attachments pane, until leaving it
 * @retval op What to do after, e.g. #OP_GGL_WINDOW_LEFT; #OP_NULL nothing
 *
 * Its keys are the attachments screen's: `l` or `Enter` opens, `s` saves...
 * `Ctrl-w k` goes back to the reader, the pane staying; `-` closes it.
 */
int attach_pane_focus(void)
{
  struct AttachModuleData *mod_data = neomutt_get_module_data(NeoMutt, MODULE_ID_ATTACH);
  if (!Pane.win || !mod_data)
    return OP_NULL;

  struct Menu *menu = Pane.menu;
  struct AttachPrivateData *priv = menu->mdata;
  struct MuttWindow *old_focus = window_set_focus(menu->win);
  const char *old_screen = keyhelp_set_screen("attach-pane");
  int result = OP_NULL;
  bool close = false;

  struct KeyEvent event = { 0, OP_NULL };
  while (true)
  {
    menu_tagging_dispatcher(menu->win, &event);
    window_redraw(NULL);

    event = km_dokey(mod_data->menu_attach, GETCH_NONE);
    const int op = event.op;
    if ((op == OP_ABORT) && menu_clear_selection(menu)) // Esc: the selection goes first
      continue;
    if (op == OP_ABORT) // Esc: close, as 'q'
    {
      close = true;
      break;
    }
    if (op < 0)
      continue;
    if (op == OP_NULL)
    {
      km_error_key(mod_data->menu_attach);
      continue;
    }
    mutt_clear_error();

    if (op == OP_GGL_WINDOW_UP)
      break;
    if (op == OP_GGL_WINDOW_LEFT)
    {
      result = op;
      break;
    }
    if ((op == OP_GGL_WINDOW_DOWN) || (op == OP_GGL_WINDOW_RIGHT))
      continue;
    if ((op == OP_GDL_EXIT) || (op == OP_GDL_QUIT) || (op == OP_ABORT))
    {
      close = true;
      break;
    }

    int rc = attach_function_dispatcher(Pane.win, &event);
    if (rc == FR_UNKNOWN)
      rc = menu_function_dispatcher(menu->win, &event);
    if (rc == FR_UNKNOWN)
      rc = global_function_dispatcher(menu->win, &event);
    if (!Pane.win) // closed meanwhile (the message went): priv went with it
      break;
    menu_selection_done(menu, rc);
    if (rc == FR_CONTINUE)
      event.op = priv->op;
    if (rc == FR_DONE)
    {
      close = true;
      break;
    }
  }

  keyhelp_set_screen(old_screen);
  window_set_focus(old_focus);
  if (close)
    attach_pane_close();
  return result;
}
