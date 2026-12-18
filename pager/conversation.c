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

/**
 * @page pager_conversation Read a whole conversation on one page
 *
 * As webmail shows a thread: every message of it on one page, oldest first,
 * mine included.  The ones already read are folded to one line, the others
 * and the latest are open; Enter (or o) opens or folds the one under the
 * cursor, J and K go to the next and previous message.
 *
 * My replies usually aren't in the mailbox being read (Inbox), but in another
 * ($conversation_mailbox, e.g. Proton Bridge's "All Mail", else $record).  That
 * one is opened read-only, once, on its own connection, so the list stays as
 * it is; it is only looked at when a thread shows signs of messages elsewhere.
 *
 * Functions of the list (reply, forward, delete, ...) work on the message
 * under the cursor, or on the nearest one of the list's mailbox.
 */

#include "config.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "mutt/lib.h"
#include "address/lib.h"
#include "config/lib.h"
#include "email/lib.h"
#include "core/lib.h"
#include "alias/lib.h"
#include "gui/lib.h"
#include "mutt.h"
#include "conversation.h"
#include "quoted.h"
#include "lib.h"
#include "attach/lib.h"
#include "hooks/lib.h"
#include "imap/lib.h"
#include "index/lib.h"
#include "key/lib.h"
#include "display.h"
#include "message.h"
#include "muttlib.h"
#include "mutt_logging.h"
#include "mx.h"
#include "private_data.h"

/// The mailbox with my replies, open read-only on its own connection
static void conv_clean(char *s);

static struct Mailbox *ConvSource = NULL;
/// A message's hooks ran (for its text): the opened one's go back after
static bool ConvHooksRun = false;
/// Its path, as configured (the IMAP code rewrites the mailbox's own)
static char *ConvSourcePath = NULL;

/**
 * conversation_cleanup - Close the mailbox with my replies
 */
void conversation_cleanup(void)
{
  if (!ConvSource)
    return;
  struct Account *a = ConvSource->account;
  ConvSource->visible = true; // stay in the account, which frees it
  // Closing it must not send IMAP's CLOSE: it removes, for good, what's marked
  // deleted there (by another program, maybe a moment ago).  NeoMutt skips it
  // when it counts deleted messages; the connection is logged out just after.
  ConvSource->msg_deleted = MAX(ConvSource->msg_deleted, 1);
  while (ConvSource->opened > 0)
    mx_fastclose_mailbox(ConvSource, true);
  account_free(&a); // frees the mailbox, and the connection
  ConvSource = NULL;
  FREE(&ConvSourcePath);
}

/**
 * conv_source - Get the mailbox with my replies
 * @param m_cur The list's mailbox
 * @retval ptr  Mailbox, open
 * @retval NULL None, or it is the list's mailbox
 */
static struct Mailbox *conv_source(struct Mailbox *m_cur)
{
  const char *c_mailbox = cs_subset_string(NeoMutt->sub, "conversation_mailbox");
  if (!c_mailbox)
    c_mailbox = cs_subset_string(NeoMutt->sub, "record");
  if (!c_mailbox || !m_cur)
    return NULL;

  struct Buffer *path = buf_pool_get();
  buf_strcpy(path, c_mailbox);
  expand_path(path, false);
  struct Mailbox *m = mailbox_new();
  buf_copy(&m->pathbuf, path);
  buf_pool_release(&path);
  const char *const c_folder = cs_subset_string(NeoMutt->sub, "folder");
  if ((mx_path_canon2(m, c_folder) < 0) || (m->type <= MUTT_UNKNOWN) ||
      mutt_str_equal(m->realpath, m_cur->realpath))
  {
    mailbox_free(&m);
    return NULL;
  }

  // Already open: just catch up with it
  if (ConvSource && mutt_str_equal(ConvSourcePath, m->realpath))
  {
    mailbox_free(&m);
    if (mx_mbox_check(ConvSource) == MX_STATUS_ERROR)
    {
      conversation_cleanup();
      return NULL;
    }
    return ConvSource;
  }
  conversation_cleanup();
  char *wanted = mutt_str_dup(m->realpath);

  // An account of its own: a connection of its own, and not in the sidebar
  struct Account *a = account_new(NULL, NeoMutt->sub);
  a->type = m->type;
  // "Visible", so a failed open or a close leaves it in its account, which frees it
  m->visible = true;
  if (!mx_ac_add(a, m))
  {
    FREE(&wanted);
    mailbox_free(&m);
    account_free(&a);
    return NULL;
  }
  mutt_message(_("Looking for the rest of the conversation..."));
  mutt_refresh();
  // Not read-only: what's read here is read there too (one message, many folders)
  if (!mx_mbox_open(m, MUTT_QUIET))
  {
    FREE(&wanted);
    account_free(&a);
    return NULL;
  }
  mutt_clear_error();
  ConvSource = m;
  ConvSourcePath = wanted;
  return m;
}

/**
 * conv_source_save_read - Tell the other folder which of its messages were read
 *
 * Only that: nothing there is deleted or rewritten from here.  Not even what
 * another program marked as deleted there (a full save would purge it).
 */
static void conv_source_save_read(void)
{
  struct Mailbox *m = ConvSource;
  if (!m || !m->changed || m->readonly)
    return;

  bool any_deleted = false;
  for (int i = 0; i < m->msg_count; i++)
  {
    struct Email *e = m->emails[i];
    if (!e)
      break;
    e->attach_del = false; // attachments aren't removed from messages there
    if (e->deleted)
      any_deleted = true;
  }

  if (m->type == MUTT_IMAP)
    imap_sync_mailbox(m, false, false); // flags only, never EXPUNGE
  else if (!any_deleted)
    mx_mbox_sync(m);
}

/**
 * conv_email_date - When a message was sent, but not after it arrived
 *
 * A date in the future, which anyone can write, doesn't make a message the
 * latest of the conversation (the one that's open).
 */
static time_t conv_email_date(const struct Email *e)
{
  return (e->received && (e->received < e->date_sent)) ? e->received : e->date_sent;
}

/**
 * conv_entry_email - The email of a conversation entry, if it is still there
 * @param ce Entry
 * @retval ptr Email
 */
static struct Email *conv_entry_email(struct ConvEntry *ce)
{
  struct Mailbox *m = ce->mailbox;
  if (!m || !m->emails)
    return NULL;
  // The same email, still there (a message with the same Message-ID, which
  // anyone can write, isn't it)
  for (int i = 0; i < m->msg_count; i++)
  {
    struct Email *e = m->emails[i];
    if (e && (e == ce->email) && (e->sequence == ce->seq) && e->env &&
        (!ce->id || mutt_str_equal(e->env->message_id, ce->id)))
    {
      return e;
    }
  }
  if (!ce->id)
    return NULL;

  // The folder was loaded again (a reconnect): the one with its Message-ID and
  // date, if only one has them
  struct Email *found = NULL;
  for (int i = 0; i < m->msg_count; i++)
  {
    struct Email *e = m->emails[i];
    if (!e || !e->env || !mutt_str_equal(e->env->message_id, ce->id) ||
        (conv_email_date(e) != ce->date))
    {
      continue;
    }
    if (found)
      return NULL;
    found = e;
  }
  ce->email = found;
  ce->seq = found ? found->sequence : 0;
  return found;
}

/**
 * conv_has_copy - Is a copy of this message in the conversation already?
 * @retval true One with its Message-ID, sender and date (another folder's copy)
 */
static bool conv_has_copy(const struct Conversation *conv, const struct Email *f)
{
  const struct Address *ff = TAILQ_FIRST(&f->env->from);
  const struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    const struct Email *e = ce->email;
    if (!ce->id || !e || !e->env || !mutt_str_equal(ce->id, f->env->message_id))
      continue;
    const struct Address *ef = TAILQ_FIRST(&e->env->from);
    const time_t d = e->date_sent - f->date_sent;
    if (ef && ff && mutt_istr_equal(buf_string(ef->mailbox), buf_string(ff->mailbox)) &&
        (d < 60) && (d > -60))
    {
      return true;
    }
  }
  return false;
}

/**
 * conv_add - Add an email to the conversation
 */
static void conv_add(struct Conversation *conv, struct Mailbox *m, struct Email *e, bool local)
{
  struct ConvEntry ce = { 0 };
  ce.mailbox = m;
  ce.email = e;
  ce.seq = e->sequence;
  ce.id = mutt_str_dup(e->env ? e->env->message_id : NULL);
  ce.date = conv_email_date(e);
  ce.local = local;
  ARRAY_ADD(&conv->entries, ce);
}

/**
 * struct ConvIds - What a conversation's messages are, and refer to, to look up at once
 */
struct ConvIds
{
  struct HashTable *ids;  ///< Message-IDs of its messages
  struct HashTable *refd; ///< Message-IDs its messages refer to
};

/**
 * conv_ids_add - Note a message's Message-ID, and those it refers to
 */
static void conv_ids_add(struct ConvIds *ci, const struct Email *e)
{
  if (!e || !e->env)
    return;
  const char *id = e->env->message_id;
  if (id && !mutt_hash_find(ci->ids, id))
    mutt_hash_insert(ci->ids, id, (void *) e);
  struct ListNode *np = NULL;
  STAILQ_FOREACH(np, &e->env->references, entries)
    if (np->data && !mutt_hash_find(ci->refd, np->data))
      mutt_hash_insert(ci->refd, np->data, (void *) e);
  STAILQ_FOREACH(np, &e->env->in_reply_to, entries)
    if (np->data && !mutt_hash_find(ci->refd, np->data))
      mutt_hash_insert(ci->refd, np->data, (void *) e);
}

/**
 * conv_refers - Does an email refer to a message of the conversation, or a message to it?
 */
static bool conv_refers(const struct ConvIds *ci, const struct Email *e)
{
  struct ListNode *np = NULL;
  STAILQ_FOREACH(np, &e->env->references, entries)
    if (np->data && mutt_hash_find(ci->ids, np->data))
      return true;
  STAILQ_FOREACH(np, &e->env->in_reply_to, entries)
    if (np->data && mutt_hash_find(ci->ids, np->data))
      return true;
  return e->env->message_id && mutt_hash_find(ci->refd, e->env->message_id);
}

/**
 * conv_misses_messages - Does the conversation seem to have messages elsewhere?
 * @retval true A message was answered, or refers to one that isn't here
 */
static bool conv_misses_messages(const struct Conversation *conv, const struct ConvIds *ci)
{
  const struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    const struct Email *e = ce->email;
    if (!e || !e->env)
      continue;
    if (e->replied)
      return true;
    struct ListNode *np = NULL;
    STAILQ_FOREACH(np, &e->env->references, entries)
      if (np->data && !mutt_hash_find(ci->ids, np->data))
        return true;
    STAILQ_FOREACH(np, &e->env->in_reply_to, entries)
      if (np->data && !mutt_hash_find(ci->ids, np->data))
        return true;
  }
  return false;
}

/**
 * conv_entry_sort - Oldest first - Implements ::sort_t - @ingroup sort_api
 */
static int conv_entry_sort(const void *a, const void *b, void *sdata)
{
  const struct ConvEntry *x = a;
  const struct ConvEntry *y = b;
  if (x->date != y->date)
    return (x->date < y->date) ? -1 : 1;
  return (int) y->local - (int) x->local;
}

/**
 * conversation_free - Free a Conversation
 */
static void conversation_free(struct Conversation **ptr)
{
  if (!ptr || !*ptr)
    return;
  struct Conversation *conv = *ptr;
  struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    FREE(&ce->id);
    FREE(&ce->body);
    FREE(&ce->trail);
    FREE(&ce->trail_kept);
    FREE(&ce->after);
  }
  ARRAY_FREE(&conv->entries);
  FREE(&conv->title);
  FREE(ptr);
}

/**
 * conversation_new - Gather the conversation of an email
 * @param m Mailbox of the list
 * @param e Email
 * @retval ptr Conversation
 */
static struct Conversation *conversation_new(struct Mailbox *m, struct Email *e)
{
  struct Conversation *conv = MUTT_MEM_CALLOC(1, struct Conversation);
  conv->mailbox = m;

  // Its thread here, all of it, even what's folded or filtered out
  // (A message put in it only for its subject, anyone can write: it isn't)
  if (mutt_using_threads() && e->thread)
  {
    struct MuttThread *top = e->thread;
    while (top->parent && !top->fake_thread)
      top = top->parent;
    struct MuttThread *t = top;
    while (t)
    {
      if (t->message)
        conv_add(conv, m, t->message, true);
      struct MuttThread *c = t->child;
      while (c && c->fake_thread)
        c = c->next;
      if (c)
      {
        t = c;
        continue;
      }
      // The next one that's linked
      while (t != top)
      {
        struct MuttThread *n = t->next;
        while (n && n->fake_thread)
          n = n->next;
        if (n)
        {
          t = n;
          break;
        }
        t = t->parent;
      }
      if (t == top)
        break;
    }
  }
  if (ARRAY_EMPTY(&conv->entries))
    conv_add(conv, m, e, true);

  // The rest of it, my replies: what refers to it, or it refers to.  (Looked
  // up in tables: a long thread, or a long References, is still quick)
  struct ConvIds ci = { mutt_hash_new(128, MUTT_HASH_NONE), mutt_hash_new(512, MUTT_HASH_NONE) };
  struct ConvEntry *cx = NULL;
  ARRAY_FOREACH(cx, &conv->entries)
    conv_ids_add(&ci, cx->email);
  if (conv_misses_messages(conv, &ci))
  {
    struct Mailbox *src = conv_source(m);
    for (int round = 0; src && (round < 4); round++)
    {
      bool added = false;
      for (int i = 0; i < src->msg_count; i++)
      {
        struct Email *f = src->emails[i];
        if (!f || !f->env || !f->env->message_id)
          continue;
        // Only mine: what others wrote is in the list already, or isn't
        // for this conversation (spam can name any Message-ID)
        if (!mutt_addr_is_user(TAILQ_FIRST(&f->env->from)))
          continue;
        if (!conv_refers(&ci, f))
          continue;
        if (mutt_hash_find(ci.ids, f->env->message_id) && conv_has_copy(conv, f))
          continue;
        conv_add(conv, src, f, false);
        conv_ids_add(&ci, f);
        added = true;
      }
      if (!added)
        break;
    }
  }
  mutt_hash_free(&ci.ids);
  mutt_hash_free(&ci.refd);

  ARRAY_SORT(&conv->entries, conv_entry_sort, NULL);

  // The title is the subject of the message opened
  const char *subj = e->env ? e->env->real_subj : NULL;
  conv->title = mutt_str_dup((subj && *subj) ? subj : _("(no subject)"));
  conv_clean(conv->title);

  // Open what's unread, and the latest; start at the first unread
  const int last = ARRAY_SIZE(&conv->entries) - 1;
  conv->start = -1;
  struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    // Unread, here or elsewhere (a reply seen from Sent): reading it marks it read
    const bool unread = !ce->email->read;
    ce->expanded = unread || (ARRAY_FOREACH_IDX_ce == last);
    if (unread && (conv->start < 0))
      conv->start = ARRAY_FOREACH_IDX_ce;
  }
  if (conv->start < 0)
    conv->start = last;

  return conv;
}

// -----------------------------------------------------------------------------
// The page

/**
 * conv_clean - Make a name or address safe to put on the page
 * @param s String, changed in place
 *
 * Control characters become '?': the pager would act on them (a backspace
 * writes over the character before it: an address could show as another).
 */
static void conv_clean(char *s)
{
  for (; s && *s; s++)
    if (((unsigned char) *s < 0x20) || (*s == 0x7f))
      *s = '?';
}

/**
 * put_bold - Write text in bold, as the pager reads it (overstrike)
 */
static void put_bold(FILE *fp, const char *s)
{
  mbstate_t mbs = { 0 };
  size_t left = mutt_str_len(s);
  while (left > 0)
  {
    size_t n = mbrlen(s, left, &mbs);
    if ((n == (size_t) -1) || (n == (size_t) -2) || (n == 0))
    {
      memset(&mbs, 0, sizeof(mbs));
      n = 1;
    }
    fwrite(s, 1, n, fp);
    fputc('\b', fp);
    fwrite(s, 1, n, fp);
    s += n;
    left -= n;
  }
}

/**
 * trim_text - Copy some text, without blank lines at its end, ending in one newline
 * @retval ptr Text, NULL if it's blank
 */
static char *trim_text(const char *text, size_t len)
{
  while ((len > 0) && ((text[len - 1] == '\n') || (text[len - 1] == ' ') ||
                       (text[len - 1] == '\r') || (text[len - 1] == '\t')))
  {
    len--;
  }
  size_t first = 0;
  while ((first < len) && (text[first] == '\n'))
    first++;
  if (first == len)
    return NULL;
  char *copy = mutt_mem_malloc(len - first + 2);
  memcpy(copy, text + first, len - first);
  copy[len - first] = '\n';
  copy[len - first + 1] = '\0';
  return copy;
}

/**
 * find_in - Find some text in the first len bytes of another
 */
static const char *find_in(const char *s, size_t len, const char *needle)
{
  const size_t nl = strlen(needle);
  for (size_t i = 0; i + nl <= len; i++)
    if (memcmp(s + i, needle, nl) == 0)
      return s + i;
  return NULL;
}

/**
 * marker_inner - Is it one of NeoMutt's "[-- ... --]" lines?  Returns what's inside
 * @param[in]  line Line
 * @param[in]  len  Its length
 * @param[out] ilen Length of what's inside
 * @retval ptr What's inside, NULL if it isn't one
 */
static const char *marker_inner(const char *line, size_t len, size_t *ilen)
{
  // NeoMutt's invisible marker before it, "ESC ] 9 ; <random> BEL": only its
  // own lines have it.  The same text written by the sender is the sender's.
  const char *mk = state_attachment_marker();
  const size_t mlen = strlen(mk);
  if ((len < mlen) || (strncmp(line, mk, mlen) != 0))
    return NULL;
  line += mlen;
  len -= mlen;
  while ((len > 0) && ((line[len - 1] == ' ') || (line[len - 1] == '\r')))
    len--;
  if ((len < 8) || (strncmp(line, "[-- ", 4) != 0) || (strncmp(line + len - 4, " --]", 4) != 0))
    return NULL;
  *ilen = len - 8;
  return line + 4;
}

/**
 * conv_looks_ours - Does a line of a message start as the page's own lines do?
 */
static bool conv_looks_ours(const char *line, size_t len)
{
  static const char *const starts[] = { "─", "▾", "▸", "━", "—" };
  for (size_t i = 0; i < countof(starts); i++)
  {
    const size_t n = strlen(starts[i]);
    if ((len >= n) && (strncmp(line, starts[i], n) == 0))
      return true;
  }
  const char *const c_attach_char = cs_subset_string(NeoMutt->sub, "conversation_attach_char");
  const size_t n = mutt_str_len(c_attach_char);
  return (n > 0) && (len >= n) && (strncmp(line, c_attach_char, n) == 0);
}

/**
 * conv_tidy - Tidy NeoMutt's "[-- ... --]" lines in a message's text
 * @param text Text
 * @retval ptr Tidied text (free it)
 *
 * They describe how the message is put together: what matters is which files
 * are attached.  So: a file becomes one line, "▪ report.pdf · application/pdf ·
 * 100K" (see $conversation_attach_char); the parts that make up the text (multipart, the text itself, which
 * program showed the HTML, "unsupported: use 'v'") go.  Anything else, like
 * signatures and errors, stays as it is.
 */
static char *conv_tidy(const char *text)
{
  struct Buffer *out = buf_pool_get();
  const char *line = text;
  bool skip_blank = false; // after a line that went: no blank line in its place
  while (line && *line)
  {
    const char *eol = strchr(line, '\n');
    const size_t len = eol ? (size_t) (eol - line) : strlen(line);
    const char *next = eol ? eol + 1 : NULL;
    size_t ilen = 0;
    const char *in = marker_inner(line, len, &ilen);

    if (in && (ilen > 12) && (strncmp(in, "Attachment #", 12) == 0))
    {
      // "Attachment #2: report.pdf", then "Type: application/pdf, Encoding: base64, Size: 100K"
      const char *colon = memchr(in + 12, ':', ilen - 12);
      // The name after ": ", if there's one (the line can be anything: it may
      // be text the sender wrote, not NeoMutt's marker)
      const char *name = (colon && (colon + 2 < in + ilen)) ? colon + 2 : NULL;
      const size_t nlen = name ? (size_t) (in + ilen - name) : 0;

      char type[128] = { 0 };
      char size[32] = { 0 };
      size_t tlen = 0;
      const char *tin = NULL;
      const char *teol = next ? strchr(next, '\n') : NULL;
      if (next && (tin = marker_inner(next, teol ? (size_t) (teol - next) : strlen(next), &tlen)) &&
          (tlen > 6) && (strncmp(tin, "Type: ", 6) == 0))
      {
        size_t k = 6;
        while ((k < tlen) && (tin[k] != ',') && (tin[k] != ';') && (k - 6 < sizeof(type) - 1))
          k++;
        mutt_str_copy(type, tin + 6, k - 6 + 1);
        const char *sz = find_in(tin, tlen, "Size: ");
        if (sz)
          mutt_str_copy(size, sz + 6, MIN((size_t) (tin + tlen - sz - 6) + 1, sizeof(size)));
        next = teol ? teol + 1 : NULL; // the Type line goes too
      }

      const bool multipart = mutt_istr_startswith(type, "multipart/");
      const bool text_part = mutt_istr_startswith(type, "text/") || (type[0] == '\0');
      if (multipart || (text_part && !name))
      {
        skip_blank = true; // a part of the text: nothing to say
      }
      else
      {
        buf_addstr(out, state_attachment_marker()); // coloured as an attachment
        const char *const c_attach_char = cs_subset_string(NeoMutt->sub, "conversation_attach_char");
        if (c_attach_char && *c_attach_char)
          buf_add_printf(out, "%s ", c_attach_char);
        if (name)
          buf_addstr_n(out, name, nlen);
        else
          buf_addstr(out, type);
        if (name && type[0])
          buf_add_printf(out, " · %s", type);
        if (size[0])
          buf_add_printf(out, " · %s", size);
        buf_addch(out, '\n');
        skip_blank = false;
      }
      line = next;
      continue;
    }

    if (in && (find_in(in, ilen, "Autoview using ") == in ||
               find_in(in, ilen, " is unsupported (use '") ||
               find_in(in, ilen, "This is an attachment ")))
    {
      skip_blank = true;
      line = next;
      continue;
    }

    // w3m's mark for an inline image without a name: the image has its own line
    if ((len == 5) && (strncmp(line, "[cid]", 5) == 0))
    {
      line = next;
      continue;
    }

    if ((len == 0) && skip_blank)
    {
      line = next;
      continue;
    }
    skip_blank = false;
    // A line of the text that starts as the page's own (a rule, a message's
    // header, an attachment, a fold) would pass for one: one space before it
    if (conv_looks_ours(line, len))
      buf_addch(out, ' ');
    buf_addstr_n(out, line, len);
    if (eol)
      buf_addch(out, '\n');
    line = next;
  }

  char *tidy = buf_strdup(out);
  buf_pool_release(&out);
  return tidy ? tidy : MUTT_MEM_CALLOC(1, char);
}

/**
 * conv_attach_label - The attachment a "▪ report.pdf · application/pdf · 100K" line names
 * @param[in]  priv Private Pager data
 * @param[in]  line Line of the page
 * @param[out] buf  What names it: "report.pdf", or the type of a nameless one
 * @param[in]  size Size of buf
 * @retval true It's an attachment's line
 */
static bool conv_attach_label(struct PagerPrivateData *priv, int line, char *buf, size_t size)
{
  const char *const c_attach_char = cs_subset_string(NeoMutt->sub, "conversation_attach_char");
  if (!priv->fp || !c_attach_char || !*c_attach_char)
    return false;

  // Read the line without disturbing the pager's position in the file
  const LOFF_T saved = ftello(priv->fp);
  char text[1024] = { 0 };
  bool ok = (fseeko(priv->fp, priv->lines[line].offset, SEEK_SET) == 0) &&
            fgets(text, sizeof(text), priv->fp);
  fseeko(priv->fp, saved, SEEK_SET);
  if (!ok)
    return false;

  // Ours start with the attachment marker: the sender's text can't have it
  const char *mk = state_attachment_marker();
  const size_t mlen = strlen(mk);
  if (strncmp(text, mk, mlen) != 0)
    return false;
  const char *s = text + mlen;
  const size_t clen = mutt_str_len(c_attach_char);
  if ((strncmp(s, c_attach_char, clen) != 0) || (s[clen] != ' '))
    return false;
  s += clen + 1;
  const char *end = strstr(s, " · ");
  if (!end)
    end = s + strcspn(s, "\n");
  mutt_str_copy(buf, s, MIN((size_t) (end - s) + 1, size));
  return buf[0] != '\0';
}

/**
 * conv_open_attachment - Open the attachment of a "▪ report.pdf" line, as Enter in `a` would
 * @param priv  Private Pager data
 * @param ce    Entry the line is in
 * @param label Its name, see conv_attach_label()
 */
static void conv_open_attachment(struct PagerPrivateData *priv, struct ConvEntry *ce, const char *label)
{
  struct Email *e = conv_entry_email(ce);
  struct Message *msg = e ? mx_msg_open(ce->mailbox, e) : NULL;
  if (!msg)
    return;

  mutt_parse_mime_message(e, msg->fp);
  struct AttachCtx *actx = mutt_actx_new();
  actx->email = e;
  actx->fp_root = msg->fp;
  mutt_generate_recvattach_list(actx, e, e->body, msg->fp, -1, 0, false);

  struct AttachPtr *found = NULL;
  for (int i = 0; !found && (i < actx->idxlen); i++)
  {
    struct Body *b = actx->idx[i]->body;
    if (b->type == TYPE_MULTIPART)
      continue;
    // As the "[-- Attachment #2: ... --]" line names it
    const char *name = b->description ? b->description :
                       b->filename    ? b->filename :
                                        b->form_name;
    char type[128] = { 0 };
    snprintf(type, sizeof(type), "%s/%s", BODY_TYPE(b), NONULL(b->subtype));
    if (name ? mutt_str_equal(name, label) : mutt_istr_equal(type, label))
      found = actx->idx[i];
  }

  if (found)
    mutt_view_attachment(found->fp, found->body, MUTT_VA_REGULAR, e, actx,
                         priv->pview->win_pager);
  else
    mutt_error(_("Can't find the attachment %s: press 'a'"), label);

  mutt_actx_free(&actx);
  mx_msg_close(ce->mailbox, &msg);
  pager_queue_redraw(priv, PAGER_REDRAW_PAGER);
}

/**
 * link_host - The host a URL, or a text that looks like one, names
 * @param[in]  s    Text: "https://www.bank.example/x", "bank.example"
 * @param[in]  len  Its length
 * @param[out] host Host, lower case, without "www."
 * @param[in]  size Size of host
 * @retval true It names one
 */
static bool link_host(const char *s, size_t len, char *host, size_t size)
{
  const char *end = s + len;
  const char *scheme = find_in(s, len, "://");
  if (scheme)
  {
    s = scheme + 3;
  }
  else
  {
    // Text without a scheme: only if it's a domain, "bank.example" (an address,
    // "ana@x.org", is a mailto)
    if (memchr(s, '@', len))
      return false;
  }
  size_t hlen = 0;
  while ((s + hlen < end) && !strchr("/?#:", s[hlen]))
    hlen++;
  const char *at = memchr(s, '@', hlen); // user@host: the host
  if (at)
  {
    hlen -= (at + 1 - s);
    s = at + 1;
  }
  if ((hlen < 4) || (hlen >= size) || !memchr(s, '.', hlen))
    return false;
  for (size_t i = 0; i < hlen; i++)
  {
    if (!isalnum((unsigned char) s[i]) && (s[i] != '.') && (s[i] != '-'))
      return false;
    host[i] = tolower((unsigned char) s[i]);
  }
  host[hlen] = '\0';
  // The last part, a word: "example", not "1" of an IP or a version "2.0"
  const char *tld = strrchr(host, '.') + 1;
  if ((strlen(tld) < 2) || !isalpha((unsigned char) tld[0]))
    return false;
  if (mutt_str_startswith(host, "www."))
    memmove(host, host + 4, strlen(host + 4) + 1);
  return true;
}

/**
 * conv_check_links - Say where a link goes, when its text names another site
 * @param text Text of a message, as w3m shows HTML: "https://bank.example[1]",
 *             and at the end, "References:", "[1] https://evil.example/"
 * @retval ptr Text with "[1] (⚠ evil.example)" there, or NULL if all agree
 *
 * A link's text can be anything: an address it doesn't go to is how phishing
 * works.  The same site, or a part of it ("bank.example" going to
 * "mail.bank.example"), is fine.
 */
static char *conv_check_links(const char *text)
{
  const char *refs = NULL;
  for (const char *p = strstr(text, "\nReferences:\n"); p; p = strstr(p + 1, "\nReferences:\n"))
    refs = p;
  if (!refs)
    return NULL;

  // The list: [n] URL
  enum { MAX_REFS = 1024 };
  char(*hosts)[128] = mutt_mem_calloc(MAX_REFS, sizeof(*hosts));
  bool any = false;
  for (const char *line = refs + 13; line && *line;)
  {
    const char *eol = strchr(line, '\n');
    const size_t len = eol ? (size_t) (eol - line) : strlen(line);
    if ((len > 3) && (line[0] == '['))
    {
      char *end = NULL;
      const long n = strtol(line + 1, &end, 10);
      if ((n > 0) && (n < MAX_REFS) && (end < line + len) && (end[0] == ']'))
      {
        const char *url = end + 1;
        while ((url < line + len) && (*url == ' '))
          url++;
        if (link_host(url, line + len - url, hosts[n], sizeof(hosts[n])))
          any = true;
      }
    }
    line = eol ? eol + 1 : NULL;
  }
  if (!any)
  {
    FREE(&hosts);
    return NULL;
  }

  struct Buffer *out = buf_pool_get();
  bool changed = false;
  const char *done = text;
  for (const char *p = text; p < refs; p++)
  {
    if (*p != '[')
      continue;
    char *end = NULL;
    const long n = strtol(p + 1, &end, 10);
    if (!isdigit((unsigned char) p[1]) || (n <= 0) || (n >= MAX_REFS) ||
        (end[0] != ']') || !hosts[n][0])
    {
      continue;
    }
    // The text of the link: the word after "[n]" (w3m: "[1]https://..."), or
    // before it ("https://...[1]")
    const char *w = NULL;
    const char *wend = NULL;
    if ((end + 1 < refs) && !isspace((unsigned char) end[1]))
    {
      w = end + 1;
      wend = w;
      while ((wend < refs) && !isspace((unsigned char) *wend))
        wend++;
    }
    else if ((p > text) && !isspace((unsigned char) p[-1]))
    {
      wend = p;
      w = p;
      while ((w > text) && !isspace((unsigned char) w[-1]))
        w--;
    }
    else
    {
      continue;
    }
    while ((w < wend) && strchr("(<\"'", *w))
      w++;
    const char *after = (wend == p) ? end + 1 : wend; // where the warning goes
    char host[128] = { 0 };
    if (!link_host(w, wend - w, host, sizeof(host)))
      continue;
    const char *ref = hosts[n];
    const size_t hl = strlen(host);
    const size_t rl = strlen(ref);
    const bool same = mutt_str_equal(host, ref) ||
                      ((rl > hl) && (ref[rl - hl - 1] == '.') && mutt_str_equal(ref + rl - hl, host));
    if (same)
      continue;
    buf_addstr_n(out, done, after - done);
    buf_add_printf(out, " (⚠ %s)", ref);
    done = after;
    p = after - 1;
    changed = true;
  }
  char *res = NULL;
  if (changed)
  {
    buf_addstr(out, done);
    res = buf_strdup(out);
  }
  buf_pool_release(&out);
  FREE(&hosts);
  return res;
}

/**
 * conv_split_trail - Fold what a message quotes at its end
 * @param ce Entry, with its body
 *
 * Replies usually end with the messages before them, which are on the page
 * already: they fold to one line, Enter shows them.  See quoted_trail_find().
 */
static void conv_split_trail(struct ConvEntry *ce)
{
  struct QuotedTrail qt = { 0 };
  if (!quoted_trail_find(ce->body, &qt))
    return;

  ce->trail = trim_text(ce->body + qt.start, qt.end - qt.start);
  ce->after = trim_text(ce->body + qt.end, mutt_str_len(ce->body + qt.end));
  ce->trail_kept = qt.kept ? mutt_str_dup(qt.kept) : NULL;
  free(qt.kept);
  ce->trail_lines = qt.lines;

  char *body = trim_text(ce->body, qt.start);
  FREE(&ce->body);
  ce->body = body ? body : MUTT_MEM_CALLOC(1, char);
}

/**
 * conv_body - The text of a message, as the pager shows it
 * @param ce   Entry
 * @param e    Its email
 * @param cols Width of the screen
 */
static void conv_body(struct ConvEntry *ce, struct Email *e, int cols)
{
  if (ce->body)
    return;

  struct Message *msg = mx_msg_open(ce->mailbox, e);
  if (!msg)
  {
    ce->body = mutt_str_dup(_("(This message could not be opened)\n"));
    return;
  }
  struct Buffer *tempfile = buf_pool_get();
  CopyMessageFlags cmflags = MUTT_CM_DECODE | MUTT_CM_DISPLAY | MUTT_CM_CHARCONV;
  // Shown with its own message-hooks, as the pager shows a message: not with
  // those of the message the conversation was opened on
  exec_message_hook(ce->mailbox, e, CMD_MESSAGE_HOOK);
  ConvHooksRun = true;
  const int rc_copy = email_to_file(msg, tempfile, ce->mailbox, e, NULL, cols, &cmflags);
  if (rc_copy >= 0)
  {
    struct Buffer *all = buf_pool_get();
    FILE *fp = mutt_file_fopen(buf_string(tempfile), "r");
    char chunk[8192];
    size_t got = 0;
    while (fp && ((got = fread(chunk, 1, sizeof(chunk), fp)) > 0))
      buf_addstr_n(all, chunk, got);
    mutt_file_fclose(&fp);
    char *text = buf_strdup(all);
    buf_pool_release(&all);
    if (text)
    {
      // With $weed the headers are on the message's own line; else they stay
      const bool c_weed = cs_subset_bool(NeoMutt->sub, "weed");
      const char *body = text;
      if (c_weed)
      {
        const char *end = strstr(text, "\n\n");
        body = end ? end + 2 : text;
      }
      ce->body = conv_check_links(body);
      if (!ce->body)
        ce->body = mutt_str_dup(body);
      // One newline at the end: the gap before the next message is ours
      size_t len = mutt_str_len(ce->body);
      while ((len > 0) && ((ce->body[len - 1] == '\n') || (ce->body[len - 1] == ' ')))
        ce->body[--len] = '\0';
      MUTT_MEM_REALLOC(&ce->body, len + 2, char);
      ce->body[len] = '\n';
      ce->body[len + 1] = '\0';
      FREE(&text);
      conv_split_trail(ce);
      // Then NeoMutt's "[-- ... --]" lines: their attachments, as one line each
      char **parts[] = { &ce->body, &ce->trail, &ce->after };
      for (size_t i = 0; i < countof(parts); i++)
      {
        if (!*parts[i])
          continue;
        char *tidy = conv_tidy(*parts[i]);
        FREE(parts[i]);
        *parts[i] = trim_text(tidy, mutt_str_len(tidy));
        FREE(&tidy);
        if ((i == 0) && !*parts[i])
          *parts[i] = MUTT_MEM_CALLOC(1, char); // the text: may be empty
      }
    }
    mutt_file_unlink(buf_string(tempfile));
  }
  mx_msg_close(ce->mailbox, &msg);
  buf_pool_release(&tempfile);
  if (!ce->body)
    ce->body = MUTT_MEM_CALLOC(1, char);
}

/**
 * addr_full - "Name <address>", "address", or "me <address>"
 */
static void addr_full(const struct Address *a, struct Buffer *buf)
{
  const bool me = mutt_addr_is_user(a);
  // A name that looks like another address isn't shown: the address is
  const bool has_name = a->personal && !buf_is_empty(a->personal) &&
                        !mutt_addr_name_misleads(a);
  if (me)
    buf_addstr(buf, _("me"));
  else if (has_name)
    buf_addstr(buf, buf_string(a->personal));
  if (a->mailbox)
  {
    if (me || has_name)
      buf_add_printf(buf, " <%s>", buf_string(a->mailbox));
    else
      buf_addstr(buf, buf_string(a->mailbox));
  }
  conv_clean(buf->data);
}

/**
 * put_trunc - Write text cut to a width, with "…" if it was cut
 * @retval num Columns written
 */
static int put_trunc(FILE *fp, const char *s, int width, bool bold)
{
  if (width <= 0)
    return 0;
  const int w = mutt_strwidth(s);
  char cut[1024] = { 0 };
  const char *out = s;
  int used = w;
  if (w > width)
  {
    size_t cw = 0;
    size_t n = mutt_wstr_trunc(s, sizeof(cut) - 4, MAX(width - 1, 0), &cw);
    memcpy(cut, s, n);
    mutt_str_copy(cut + n, "…", sizeof(cut) - n);
    out = cut;
    used = cw + 1;
  }
  if (bold)
    put_bold(fp, out);
  else
    fputs(out, fp);
  return used;
}

/**
 * addr_fit - An address that fits a width: what's cut is its local part, never its domain
 * @param buf     Result: " <ana@x.org>", or "ana@x.org" without bracket
 * @param mailbox Address
 * @param width   Width
 * @param bracket Put it in " <...>", after a name
 */
static void addr_fit(struct Buffer *buf, const char *mailbox, int width, bool bracket)
{
  const char *open = bracket ? " <" : "";
  const char *close = bracket ? ">" : "";
  const int extra = bracket ? 3 : 0;
  buf_reset(buf);
  if (mutt_strwidth(mailbox) + extra <= width)
  {
    buf_printf(buf, "%s%s%s", open, mailbox, close);
    return;
  }
  const char *at = strrchr(mailbox, '@');
  const char *domain = at ? at : "";
  char local[256] = { 0 };
  mutt_str_copy(local, mailbox, MIN((size_t) (at ? at - mailbox : 0) + 1, sizeof(local)));
  if (!at)
    mutt_str_copy(local, mailbox, sizeof(local));
  // Room for the start of the local part, and "…"; at least a character
  const int keep = MAX(width - extra - 1 - mutt_strwidth(domain), 1);
  size_t cw = 0;
  const size_t n = mutt_wstr_trunc(local, sizeof(local) - 1, keep, &cw);
  local[n] = '\0';
  buf_printf(buf, "%s%s…%s%s", open, local, domain, close);
}

/**
 * put_header_line - Write the first line of a message: who, and when
 *
 * ▾ Ana García <ana@x.org> ★                          Thu 17 Dec 2026, 11:00
 *
 * The name is bold; what doesn't fit is cut, the name last.
 */
static void put_header_line(FILE *fp, struct ConvEntry *ce, struct Email *e, int width)
{
  char date[64] = { 0 };
  mutt_date_localtime_format(date, sizeof(date), "%a %d %b %Y, %H:%M", ce->date);
  const int date_w = mutt_strwidth(date);

  // A domain with letters from other alphabets can look like another ("bаnk",
  // with a Cyrillic 'а'): marked
  const struct Address *from0 = TAILQ_FIRST(&e->env->from);
  const char *at = (from0 && from0->mailbox) ? strrchr(buf_string(from0->mailbox), '@') : NULL;
  bool intl = false;
  for (const char *p = at; p && *p && !intl; p++)
    intl = ((unsigned char) *p >= 0x80) || mutt_istr_startswith(p, "@xn--") ||
           mutt_istr_startswith(p, ".xn--");
  char flags[64] = { 0 };
  snprintf(flags, sizeof(flags), "%s%s%s", intl ? " ⚠" : "", e->flagged ? " ★" : "",
           e->deleted ? _("  (deleted)") : "");
  const int flags_w = mutt_strwidth(flags);

  struct Buffer *name = buf_pool_get();
  struct Buffer *mbox = buf_pool_get();
  const struct Address *from = TAILQ_FIRST(&e->env->from);
  if (from)
  {
    if (mutt_addr_is_user(from))
      buf_addstr(name, _("me"));
    else if (from->personal && !buf_is_empty(from->personal) && !mutt_addr_name_misleads(from))
      buf_addstr(name, buf_string(from->personal));
    if (from->mailbox)
      buf_addstr(mbox, buf_string(from->mailbox));
  }
  conv_clean(name->data);
  conv_clean(mbox->data);
  if (buf_is_empty(name) && buf_is_empty(mbox))
    buf_addstr(name, _("(nobody)"));

  fputs(ce->expanded ? "▾ " : "▸ ", fp);
  int room = MAX(width - 2 - flags_w - 2 - date_w, 10); // name, address
  int used = 2;
  if (buf_is_empty(mbox))
  {
    used += put_trunc(fp, buf_string(name), room, true);
  }
  else
  {
    // The address is always shown, whole, or with the start of its local part
    // only: the name is what's cut, and goes if there's no room for it
    const bool bracket = !buf_is_empty(name);
    const int name_w = mutt_strwidth(buf_string(name));
    const int addr_room = bracket ? MAX(room - MIN(name_w, room / 2), room / 2) : room;
    struct Buffer *addr = buf_pool_get();
    addr_fit(addr, buf_string(mbox), addr_room, bracket);
    const int addr_w = mutt_strwidth(buf_string(addr));
    if (bracket && (room - addr_w >= 4))
      used += put_trunc(fp, buf_string(name), room - addr_w, true);
    if (bracket)
      fputs(buf_string(addr), fp);
    else
      put_bold(fp, buf_string(addr));
    used += addr_w;
    buf_pool_release(&addr);
  }
  fputs(flags, fp);
  used += flags_w;
  fprintf(fp, "%*s%s\n", MAX(width - used - date_w, 2), "", date);

  buf_pool_release(&name);
  buf_pool_release(&mbox);
}

/**
 * put_recipients - Write "To" or "Cc" and its addresses, wrapped
 *
 *   To  me <me@x.org>, John Smith <john@x.org>,
 *       Ana García <ana@x.org>  +4 more
 *
 * At most 3 lines: H shows all the headers.
 */
static void put_recipients(FILE *fp, const char *label, const struct AddressList *al, int width)
{
  if (TAILQ_EMPTY(al))
    return;

  const int indent = 6;
  const int max_lines = 3;
  const int more_w = 10; // room for "  +99 more"
  int total = 0;
  struct Address *a = NULL;
  TAILQ_FOREACH(a, al, entries)
    total++;

  struct Buffer *item = buf_pool_get();
  fprintf(fp, "  %-*s", indent - 2, label);
  int col = indent;
  int line = 1;
  int shown = 0;
  TAILQ_FOREACH(a, al, entries)
  {
    buf_reset(item);
    addr_full(a, item);
    if (buf_is_empty(item))
      continue;
    const bool last = (shown == total - 1);
    if (!last)
      buf_addch(item, ',');
    const int w = mutt_strwidth(buf_string(item));
    // On the last line, keep room for "+N more"
    int reserve = ((line == max_lines) && !last) ? more_w : 0;

    if ((shown > 0) && (col + 1 + w + reserve > width))
    {
      if (line == max_lines)
        break;
      fprintf(fp, "\n%*s", indent, "");
      col = indent;
      line++;
      reserve = ((line == max_lines) && !last) ? more_w : 0;
    }
    else if (shown > 0)
    {
      fputc(' ', fp);
      col++;
    }
    col += put_trunc(fp, buf_string(item), width - col - reserve, false);
    shown++;
  }
  if (shown < total)
    fprintf(fp, _("  +%d more"), total - shown);
  fputc('\n', fp);
  buf_pool_release(&item);
}

/**
 * conv_render - Write the page
 * @param conv Conversation
 * @param path File to write
 * @param cols Width of the page
 * @retval true Done
 *
 * Each message's lines of who and when start with the "protected header"
 * marker: the pager colours them as headers ($color hdrdefault), up to the
 * blank line after them, and doesn't show the marker.
 */
static bool conv_render(struct Conversation *conv, const char *path, int cols)
{
  FILE *fp = mutt_file_fopen(path, "w");
  if (!fp)
    return false;

  const int width = MAX(cols - 1, 30);
  const char *marker = state_protected_header_marker();
  const bool c_weed = cs_subset_bool(NeoMutt->sub, "weed");
  bool first = true;

  struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    struct Email *e = conv_entry_email(ce);
    if (!e || !e->env)
    {
      ce->offset = ce->head = ftello(fp);
      ce->body_offset = ce->trail_offset = ce->trail_end = -1;
      continue;
    }

    // A rule between messages; the first starts the page
    if (!first)
    {
      fputc('\n', fp);
      ce->offset = ftello(fp);
      fputs(marker, fp); // the rule too is the page's own: coloured as the header
      for (int i = 0; i < width; i++)
        fputs("─", fp);
      fputc('\n', fp);
      ce->head = ftello(fp);
      fputs(marker, fp);
    }
    else
    {
      ce->offset = ce->head = ftello(fp); // the first line is a header anyway
    }
    first = false;

    put_header_line(fp, ce, e, width);
    ce->body_offset = -1;
    ce->trail_offset = -1;
    ce->trail_end = -1;
    if (!ce->expanded)
      continue;

    put_recipients(fp, _("To"), &e->env->to, width);
    put_recipients(fp, _("Cc"), &e->env->cc, width);
    fputc('\n', fp);

    conv_body(ce, e, cols);
    ce->body_offset = ftello(fp);
    if (!c_weed && ce->body[0])
      fputs(marker, fp); // all the headers, coloured as such
    fputs(ce->body, fp);
    ce->trail_offset = -1;
    ce->trail_end = -1;
    if (ce->trail)
    {
      if (ce->body[0])
        fputc('\n', fp);
      ce->trail_offset = ftello(fp);
      if (ce->show_trail)
      {
        fprintf(fp, _("▾ ··· quoted text\n"));
        fputs(ce->trail, fp);
        ce->trail_end = ftello(fp);
      }
      else
      {
        fprintf(fp, ngettext("▸ ··· quoted text (%d line)\n", "▸ ··· quoted text (%d lines)\n",
                             ce->trail_lines), ce->trail_lines);
        ce->trail_end = ftello(fp);
        if (ce->trail_kept)
        {
          fputc('\n', fp);
          fputs(ce->trail_kept, fp); // the links the text uses
        }
      }
      if (ce->after)
      {
        fputc('\n', fp);
        fputs(ce->after, fp);
      }
    }

    // Opening it reads it, wherever it is.  (Fetching it may have reconnected,
    // which reloads the folder: look for it again, the old one is gone.)
    e = conv_entry_email(ce);
    if (e && !e->read && !ce->mailbox->readonly)
      mutt_set_flag(ce->mailbox, e, MUTT_READ, true, true);
  }

  // The settings of the message the conversation is on, as before
  if (ConvHooksRun)
  {
    ConvHooksRun = false;
    struct ConvEntry *cur = ARRAY_GET(&conv->entries, conv->start);
    struct Email *e = cur ? conv_entry_email(cur) : NULL;
    if (e)
      exec_message_hook(cur->mailbox, e, CMD_MESSAGE_HOOK);
  }

  return mutt_file_fclose(&fp) == 0;
}

// -----------------------------------------------------------------------------
// In the pager

/**
 * conv_entry_at_cursor - The message under the cursor
 * @retval num Index into the entries
 */
static int conv_entry_at_cursor(struct PagerPrivateData *priv)
{
  struct Conversation *conv = priv->pview->conv;
  if (!priv->lines || (priv->lines_used == 0))
    return conv->start;
  const int line = MIN(MAX(priv->cursor_line, 0), priv->lines_used - 1);
  const LOFF_T offset = priv->lines[line].offset;
  int found = 0;
  struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
    if (ce->offset <= offset)
      found = ARRAY_FOREACH_IDX_ce;
  return found;
}

/**
 * conv_line_at - The line where some text of the page is, laying it out down to there
 * @param priv   Pager private data
 * @param offset Where the text is in the page
 * @retval num Line
 */
static int conv_line_at(struct PagerPrivateData *priv, LOFF_T offset)
{
  struct PagerView *pview = priv->pview;
  for (int line = 0;; line++)
  {
    // Lay the line out, if it isn't yet: then its offset is known
    if ((line >= priv->lines_used) &&
        (display_line(priv->fp, &priv->bytes_read, &priv->lines, line,
                      &priv->lines_used, &priv->lines_max,
                      priv->has_types | (pview->flags & MUTT_PAGER_NOWRAP),
                      &priv->quote_list, &priv->q_level, &priv->force_redraw,
                      &priv->search_re, pview->win_pager, &priv->ansi_list) < 0))
    {
      return MAX(priv->lines_used - 1, 0); // the end of the page
    }
    if (priv->lines[line].offset == offset)
      return line;
    if (priv->lines[line].offset > offset)
    {
      return MAX(line - 1, 0); // the line holding it
    }
  }
}

/**
 * conv_show - Show the page from a line, with the cursor on another
 */
static void conv_show(struct PagerPrivateData *priv, int top, int cursor)
{
  priv->top_line = MAX(top, 0);
  priv->cursor_line = MAX(cursor, 0);
  priv->cursor_want_col = 0;
  priv->cursor_col = 0;
  priv->cursor_pin = CURSOR_PIN_NONE;
  pager_queue_redraw(priv, PAGER_REDRAW_PAGER);
  notify_send(priv->notify, NT_PAGER, NT_PAGER_VIEW, priv);
}

/**
 * conv_goto - Put a message at the top of the screen, and the cursor on its name
 * @param priv Pager private data
 * @param ce   Message
 */
static void conv_goto(struct PagerPrivateData *priv, const struct ConvEntry *ce)
{
  const int line = conv_line_at(priv, ce->head);
  // Its rule stays in sight above it
  conv_show(priv, (ce->head > ce->offset) ? line - 1 : line, line);
}

/**
 * conv_anchor - Where is this offset of the page, relative to its message?
 */
static struct ConvAnchor conv_anchor(const struct Conversation *conv, LOFF_T off)
{
  struct ConvAnchor an = { 0, 0, 0 };
  const struct ConvEntry *ce = NULL;
  ARRAY_FOREACH(ce, &conv->entries)
  {
    if ((ce->offset > off) && (ARRAY_FOREACH_IDX_ce > 0))
      break;
    an.entry = ARRAY_FOREACH_IDX_ce;
  }
  ce = ARRAY_GET(&conv->entries, an.entry);
  if (!ce)
    return an;
  if ((ce->trail_offset >= 0) && (off >= ce->trail_offset))
  {
    an.part = 2;
    an.delta = off - ce->trail_offset;
  }
  else if ((ce->body_offset >= 0) && (off >= ce->body_offset))
  {
    an.part = 1;
    an.delta = off - ce->body_offset;
  }
  else
  {
    an.part = 0;
    an.delta = (off < ce->head) ? -1 : 0; // the rule, or the header
  }
  return an;
}

/**
 * conv_anchor_offset - Where is this place on the page now?
 */
static LOFF_T conv_anchor_offset(const struct Conversation *conv, struct ConvAnchor an)
{
  const struct ConvEntry *ce = ARRAY_GET(&conv->entries, an.entry);
  if (!ce)
    return 0;
  // The part may be gone (the quote, or the message, folded): the closest that's there
  if ((an.part == 2) && (ce->trail_offset < 0))
  {
    an.part = 1;
    an.delta = LLONG_MAX;
  }
  if ((an.part == 1) && (ce->body_offset < 0))
  {
    an.part = 0;
    an.delta = 0;
  }

  const struct ConvEntry *next = ARRAY_GET(&conv->entries, an.entry + 1);
  const LOFF_T limit = next ? next->offset - 1 : LLONG_MAX; // its last line
  LOFF_T off = 0;
  switch (an.part)
  {
    case 2:
      off = ce->trail_offset + an.delta;
      break;
    case 1:
      off = (an.delta > limit - ce->body_offset) ? limit : ce->body_offset + an.delta;
      break;
    default:
      off = (an.delta < 0) ? ce->offset : ce->head;
      break;
  }
  return MIN(off, limit);
}

/**
 * conversation_pager_start - Open the page where it should be
 *
 * After it was built again: as it was.  Else on the message it opens on, with
 * the folded ones before it in sight, if they fit in the top half.
 */
void conversation_pager_start(struct PagerPrivateData *priv)
{
  struct Conversation *conv = priv->pview->conv;
  if (conv->keep_view)
  {
    conv->keep_view = false;
    // The cursor on its text, on the same row of the screen: nothing moves
    const int cursor = conv_line_at(priv, conv_anchor_offset(conv, conv->view_cursor));
    conv_show(priv, cursor - conv->view_row, cursor);
    return;
  }

  struct ConvEntry *ce = ARRAY_GET(&conv->entries, conv->start);
  if (!ce)
    return;
  const int line = conv_line_at(priv, ce->head);
  const int rows = priv->pview->win_pager->state.rows;
  if (line < rows / 2)
    conv_show(priv, 0, line);
  else
    conv_goto(priv, ce);
}

/**
 * conv_keep_view - Build the page again, the screen and the cursor as they are
 * @param priv   Pager private data
 * @param cursor Where the cursor will be, on this page
 */
static void conv_keep_view(struct PagerPrivateData *priv, LOFF_T cursor)
{
  struct Conversation *conv = priv->pview->conv;
  conv->view_top = conv_anchor(conv, priv->lines[priv->top_line].offset);
  conv->view_cursor = conv_anchor(conv, cursor);
  // The row the cursor is on; if it moves to the start of its message, that row
  int line = priv->cursor_line;
  while ((line > priv->top_line) && (priv->lines[line].offset > cursor))
    line--;
  conv->view_row = MAX(line - priv->top_line, 0);
  conv->keep_view = true;
  conv->rerender = true;
  priv->loop = PAGER_LOOP_RELOAD;
}

/**
 * conversation_pager_refresh - A message changed (deleted, starred...): show it, the view as it is
 * @param priv Pager private data
 */
void conversation_pager_refresh(struct PagerPrivateData *priv)
{
  if (!priv || !priv->pview || !priv->pview->conv || (priv->cursor_line < 0))
    return;
  conv_keep_view(priv, priv->lines[priv->cursor_line].offset);
}

/**
 * conversation_pager_resized - The screen is wider or narrower: build the page again
 * @param priv Pager private data
 *
 * Its rules and headers are as wide as the screen was.
 */
void conversation_pager_resized(struct PagerPrivateData *priv)
{
  if ((priv->cursor_line < 0) || (priv->cursor_line >= priv->lines_used))
    return;
  // The texts again, at the new width (HTML, flowed text are laid out to it)
  struct Conversation *conv = priv->pview->conv;
  struct ConvEntry *each = NULL;
  ARRAY_FOREACH(each, &conv->entries)
  {
    FREE(&each->body);
    FREE(&each->trail);
    FREE(&each->trail_kept);
    FREE(&each->after);
  }
  conv_keep_view(priv, priv->lines[priv->cursor_line].offset);
  mutt_push_macro_event(0, OP_TIMEOUT); // so the page gives way now, not at the next key
}

/**
 * conversation_pager_target - Point the list's functions at the message under the cursor
 *
 * If it is from elsewhere (one of my replies), at the nearest one of the list's
 * mailbox, the latest before it if there is one.
 */
bool conversation_pager_target(struct PagerPrivateData *priv, struct IndexSharedData *shared)
{
  struct Conversation *conv = priv->pview->conv;
  const int cur = conv_entry_at_cursor(priv);
  const int n = ARRAY_SIZE(&conv->entries);
  for (int d = 0; d < n; d++)
  {
    const int candidates[2] = { cur - d, cur + d };
    for (int c = 0; c < 2; c++)
    {
      struct ConvEntry *ce = ARRAY_GET(&conv->entries, candidates[c]);
      if (!ce || !ce->local)
        continue;
      struct Email *e = conv_entry_email(ce);
      if (e && (shared->mailbox == ce->mailbox))
      {
        index_shared_data_set_email_quiet(shared, e); // quietly: the page stays as it is
        return (d == 0);
      }
    }
  }
  return false;
}

/**
 * conversation_op_on_message - Does a function of the list work on the message itself?
 * @param op Function
 * @retval true It does (delete, move, star, forward...): on one of my replies,
 *              from another folder, it would work on another message.  A reply
 *              (to the conversation) doesn't.
 */
bool conversation_op_on_message(int op)
{
  switch (op)
  {
    case OP_IND_DELETE_MESSAGE:
    case OP_IND_DELETE_SUBTHREAD:
    case OP_IND_DELETE_THREAD:
    case OP_IND_UNDELETE_MESSAGE:
    case OP_IND_UNDELETE_SUBTHREAD:
    case OP_IND_UNDELETE_THREAD:
    case OP_IND_PURGE_MESSAGE:
    case OP_IND_PURGE_SUBTHREAD:
    case OP_IND_PURGE_THREAD:
    case OP_IND_COPY_MESSAGE:
    case OP_IND_COPY_MESSAGE_DECODED:
    case OP_IND_COPY_MESSAGE_DECRYPTED:
    case OP_IND_MOVE_MESSAGE:
    case OP_IND_MOVE_MESSAGE_DECODED:
    case OP_IND_MOVE_MESSAGE_DECRYPTED:
    case OP_IND_SET_FLAG:
    case OP_IND_UNSET_FLAG:
    case OP_IND_TOGGLE_IMPORTANT_FLAG:
    case OP_IND_TOGGLE_NEW_FLAG:
    case OP_IND_MARK_SUBTHREAD_READ:
    case OP_IND_MARK_THREAD_READ:
    case OP_IND_EDIT_RAW_MESSAGE:
    case OP_IND_EDIT_RAW_MESSAGE_READONLY:
    case OP_IND_EDIT_TAGS:
    case OP_IND_EDIT_TAGS_THEN_HIDE:
    case OP_IND_EDIT_X_LABEL:
    case OP_IND_HIDE_MESSAGE:
    case OP_IND_BREAK_THREAD:
    case OP_IND_LINK_THREADS:
    case OP_IND_CREATE_ALIAS:
    case OP_IND_DISPLAY_MESSAGE_HEADERS:
    case OP_IND_VIEW_ATTACHMENTS:
    case OP_IND_VIEW_LIST_ACTIONS:
    case OP_IND_SHOW_SENDER_ADDRESS:
    case OP_INM_FORWARD_MESSAGE:
    case OP_INM_BOUNCE_MESSAGE:
    case OP_INM_RESEND_MESSAGE:
    case OP_INM_COMPOSE_TO_SENDER:
    case OP_INM_EXTRACT_KEYS:
    case OP_GEN_PIPE_ENTRY:
    case OP_GEN_PRINT_ENTRY:
    case OP_GTG_TOGGLE_TAG:
    case OP_GTR_TOGGLE_TAG_TREE:
      return true;
    default:
      return false;
  }
}

/**
 * conversation_pager_event - Handle a key that means something else on the page
 * @retval true Handled
 *
 * - J K: next, previous message
 * - Enter, o: open or fold the message
 * - H: all the headers
 * - a: its attachments
 */
bool conversation_pager_event(struct PagerPrivateData *priv,
                              struct IndexSharedData *shared, const struct KeyEvent *event)
{
  struct Conversation *conv = priv->pview->conv;
  if (!conv)
    return false;

  const int cur = conv_entry_at_cursor(priv);
  struct ConvEntry *ce = ARRAY_GET(&conv->entries, cur);
  if (!ce)
    return false;
  const int op = event->op;
  const bool enter = ((op == OP_PAG_CURSOR_DOWN) &&
                      ((event->ch == '\n') || (event->ch == '\r') || (event->ch == KEY_ENTER)));

  // ]] [[: the cursor to the next/previous message's name; nothing opens or folds
  if ((op == OP_PAG_NEXT_HEADER) || (op == OP_PAG_PREVIOUS_HEADER))
  {
    const bool next = (op == OP_PAG_NEXT_HEADER);
    int count = MAX(event->count, 1);
    struct ConvEntry *target = NULL;
    int target_line = -1;
    struct ConvEntry *each = NULL;
    ARRAY_FOREACH(each, &conv->entries)
    {
      const int line = conv_line_at(priv, each->head);
      if (next && (line > priv->cursor_line))
      {
        target = each;
        target_line = line;
        if (--count == 0)
          break;
      }
      if (!next && (line < priv->cursor_line))
      {
        target = each;
        target_line = line;
      }
    }
    if (!next && target && (count > 1))
    {
      // [[ with a count: back that many headers
      const int idx = ARRAY_IDX(&conv->entries, target) - (count - 1);
      target = ARRAY_GET(&conv->entries, MAX(idx, 0));
      target_line = conv_line_at(priv, target->head);
    }
    if (!target)
    {
      mutt_message(next ? _("This is the last message of the conversation") :
                          _("This is the first message of the conversation"));
      return true;
    }
    // On screen: only the cursor moves.  Else the page scrolls to it.
    const int rows = priv->pview->win_pager->state.rows;
    if ((target_line >= priv->top_line) && (target_line < priv->top_line + rows))
      conv_show(priv, priv->top_line, target_line);
    else
      conv_goto(priv, target);
    return true;
  }

  if ((op == OP_IND_SELECT_NEXT_IN_THREAD) || (op == OP_IND_SELECT_PREVIOUS_IN_THREAD))
  {
    const bool next = (op == OP_IND_SELECT_NEXT_IN_THREAD);
    const int step = MIN(MAX(event->count, 1), (int) ARRAY_SIZE(&conv->entries));
    int target = cur + (next ? step : -step);
    // K on a message read halfway goes back to its start
    if (!next && (priv->cursor_line > 0) && (priv->lines[priv->cursor_line].offset > ce->head))
    {
      target = cur;
    }
    if ((target < 0) || (target >= (int) ARRAY_SIZE(&conv->entries)))
    {
      mutt_message(next ? _("This is the last message of the conversation") :
                          _("This is the first message of the conversation"));
      return true;
    }
    // Like an accordion: the message you go to opens, the others fold
    bool changed = false;
    struct ConvEntry *each = NULL;
    ARRAY_FOREACH(each, &conv->entries)
    {
      const bool want = (ARRAY_FOREACH_IDX_each == target);
      if (each->expanded != want)
      {
        each->expanded = want;
        changed = true;
      }
    }
    if (changed)
    {
      conv->start = target;
      conv->rerender = true;
      priv->loop = PAGER_LOOP_RELOAD;
    }
    else
    {
      conv_goto(priv, ARRAY_GET(&conv->entries, target));
    }
    return true;
  }

  if (enter || (op == OP_IND_DISPLAY_MESSAGE) || (op == OP_IND_CONVERSATION))
  {
    const LOFF_T at = priv->lines[priv->cursor_line].offset;
    // On the quoted text's line: show or hide it (in it, Enter moves down)
    int row_start = priv->cursor_line;
    while ((row_start > 0) && priv->lines[row_start].cont_line)
      row_start--;
    if (ce->expanded && (ce->trail_offset >= 0) &&
        (priv->lines[row_start].offset == ce->trail_offset))
    {
      ce->show_trail = !ce->show_trail;
      conv_keep_view(priv, ce->trail_offset);
      return true;
    }
    // On an attachment's line: open it
    char label[256] = { 0 };
    if (enter && ce->expanded && conv_attach_label(priv, row_start, label, sizeof(label)))
    {
      conv_open_attachment(priv, ce, label);
      return true;
    }
    // In the text: Enter moves down, as in Vim
    if (enter && ce->expanded && (at > ce->head) &&
        !color_is_header(priv->lines[priv->cursor_line].cid))
    {
      return false;
    }
    ce->expanded = !ce->expanded;
    conv_keep_view(priv, ce->head);
    return true;
  }

  if (op == OP_IND_DISPLAY_MESSAGE_HEADERS)
  {
    bool_str_toggle(NeoMutt->sub, "weed", NULL);
    struct ConvEntry *each = NULL;
    ARRAY_FOREACH(each, &conv->entries)
    {
      FREE(&each->body);
      FREE(&each->trail);
      FREE(&each->trail_kept);
      FREE(&each->after);
    }
    ce->expanded = true;
    conv_keep_view(priv, ce->head);
    return true;
  }

  // a: the message's attachments in a pane below, the message still in sight;
  // Ctrl-w j goes (back) to them, Ctrl-w k up here
  if ((op == OP_IND_VIEW_ATTACHMENTS) || ((op == OP_GGL_WINDOW_DOWN) && attach_pane_is_open()))
  {
    if (op == OP_IND_VIEW_ATTACHMENTS)
    {
      struct Email *e = conv_entry_email(ce);
      struct MuttWindow *panel = priv->pview->win_pager->parent;
      if (!e || !attach_pane_open(panel, ce->mailbox, e))
        return true;
    }
    const int after = attach_pane_focus();
    if (after != OP_NULL)
      mutt_push_macro_event(0, after);
    pager_queue_redraw(priv, PAGER_REDRAW_PAGER);
    return true;
  }

  return false;
}

/**
 * mutt_display_conversation - Read the conversation of the current email
 * @param win_index Index Window
 * @param shared    Shared Index data
 * @retval num What the pager returned
 */
int mutt_display_conversation(struct MuttWindow *win_index, struct IndexSharedData *shared)
{
  if (!shared->mailbox || !shared->email)
    return -1;

  struct MuttWindow *dlg = dialog_find(win_index);
  struct MuttWindow *win_pager = window_find_child(dlg, WT_CUSTOM);
  struct MuttWindow *win_pbar = window_find_child(dlg, WT_STATUS_BAR);
  struct Mailbox *m = shared->mailbox;

  struct Conversation *conv = conversation_new(m, shared->email);
  squash_index_panel(m, win_index, win_pager);

  struct Buffer *tempfile = buf_pool_get();
  int rc = 0;
  do
  {
    conv->rerender = false;
    buf_mktemp(tempfile);
    const int cols = (win_pager->state.cols > 0) ? win_pager->state.cols : win_index->state.cols;
    if (!conv_render(conv, buf_string(tempfile), cols))
    {
      mutt_file_unlink(buf_string(tempfile)); // what was written of it
      mutt_error(_("Could not create temporary file"));
      break;
    }

    // The list's functions work on the message the page opens on
    struct ConvEntry *start = ARRAY_GET(&conv->entries, conv->start);
    struct Email *e_start = start ? conv_entry_email(start) : NULL;
    if (e_start && start->local)
      index_shared_data_set_email_quiet(shared, e_start);
    if (!shared->email)
    {
      mutt_file_unlink(buf_string(tempfile)); // the page: its messages, decoded
      break;
    }

    struct PagerData pdata = { 0 };
    struct PagerView pview = { &pdata };
    pdata.fname = buf_string(tempfile);
    pview.mode = PAGER_MODE_EMAIL;
    pview.flags = MUTT_PAGER_MESSAGE;
    pview.win_index = win_index;
    pview.win_pbar = win_pbar;
    pview.win_pager = win_pager;
    pview.conv = conv;

    rc = dlg_pager(&pview);
    mutt_file_unlink(buf_string(tempfile));
  } while ((rc == PAGER_LOOP_RELOAD) && conv->rerender && (shared->mailbox == m));
  attach_pane_close(); // its message isn't on screen any more
  // What was read from the other folder: tell it (IMAP: the server)
  conv_source_save_read();

  expand_index_panel(win_index, win_pager);
  buf_pool_release(&tempfile);
  conversation_free(&conv);
  return (rc == PAGER_LOOP_RELOAD) ? 0 : rc;
}
