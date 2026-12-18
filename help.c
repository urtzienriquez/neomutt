/**
 * @file
 * Generate the help-page and GUI display it
 *
 * @authors
 * Copyright (C) 1996-2009 Michael R. Elkins <me@mutt.org>
 * Copyright (C) 2017-2026 Richard Russon <rich@flatcap.org>
 * Copyright (C) 2018-2020 Pietro Cerutti <gahr@gahr.ch>
 * Copyright (C) 2020 Yousef Akbar <yousef@yhakbar.com>
 * Copyright (C) 2021 Ihor Antonov <ihor@antonovs.family>
 * Copyright (C) 2023 Tóth János <gomba007@gmail.com>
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
 * @page main_help Generate the help-page and GUI display it
 *
 * Generate and help-page and GUI display it
 */

#include "config.h"
#include <stdbool.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "mutt/lib.h"
#include "config/lib.h"
#include "core/lib.h"
#include "gui/lib.h"
#include "index/lib.h"
#include "key/lib.h"
#include "pager/lib.h"

/**
 * FlagCharsDesc - Descriptions of the $flag_chars flags
 *
 * This must be in the same order as #FlagChars
 */
static void help_heading(FILE *fp, const char *title);

static const char *FlagCharsDesc[] = {
  N_("message is tagged"),
  N_("message is flagged"),
  N_("message is deleted"),
  N_("attachment is deleted"),
  N_("message has been replied to"),
  N_("message is unread"),
  N_("message is new, unread"),
  N_("thread has unread messages"),
  N_("thread has new messages"),
  N_("message is read (%S expando)"),
  N_("message is read"),
};

/**
 * CryptCharsDesc - Descriptions of the $crypt_chars flags
 *
 * This must be in the same order as #CryptChars
 */
static const char *CryptCharsDesc[] = {
  N_("message signed with a verified key"),
  N_("message is PGP-encrypted"),
  N_("message is signed"),
  N_("message contains a PGP key"),
  N_("message has no cryptography information"),
};

/**
 * ToCharsDesc - Descriptions of the $to_chars flags
 *
 * This must be in the same order as #ToChars
 */
static const char *ToCharsDesc[] = {
  N_("message is not To: you"),
  N_("message is To: you and only you"),
  N_("message is To: you"),
  N_("message is Cc: to you"),
  N_("message is From: you"),
  N_("message is sent to a subscribed mailing list"),
  N_("you are in the Reply-To: list"),
};

/**
 * dump_message_flags - Write out all the message flags
 * @param md Menu Definition
 * @param fp File to write to
 *
 * Display a quick reminder of all the flags in the config options:
 * - $crypt_chars
 * - $flag_chars
 * - $to_chars
 */
static void dump_message_flags(const struct MenuDefinition *md, FILE *fp)
{
  const struct MenuDefinition *md_index = index_get_menu_definition();
  if (md != md_index)
    return;

  const char *flag = NULL;
  int cols;

  help_heading(fp, _("What the symbols in the list mean"));

  const struct MbTable *c_flag_chars = cs_subset_mbtable(NeoMutt->sub, "flag_chars");
  
  for (int i = FLAG_CHAR_TAGGED; i <= FLAG_CHAR_ZEMPTY; i++)
  {
    if (i == FLAG_CHAR_SEMPTY) // the list shows %Z
      continue;
    flag = mbtable_get_nth_wchar(c_flag_chars, i);
    cols = mutt_strwidth(flag);
    fprintf(fp, "    '%s'%*s  %s\n", flag, 4 - cols, "", _(FlagCharsDesc[i]));
  }

  const struct MbTable *c_crypt_chars = cs_subset_mbtable(NeoMutt->sub, "crypt_chars");
  fprintf(fp, "\n");
  for (int i = FLAG_CHAR_CRYPT_GOOD_SIGN; i <= FLAG_CHAR_CRYPT_NO_CRYPTO; i++)
  {
    flag = mbtable_get_nth_wchar(c_crypt_chars, i);
    cols = mutt_strwidth(flag);
    fprintf(fp, "    '%s'%*s  %s\n", flag, 4 - cols, "", _(CryptCharsDesc[i]));
  }

  const struct MbTable *c_to_chars = cs_subset_mbtable(NeoMutt->sub, "to_chars");
  if (c_to_chars && (c_to_chars->len > 0))
    fprintf(fp, "\n");
  for (int i = FLAG_CHAR_TO_NOT_IN_THE_LIST; c_to_chars && (i < c_to_chars->len) && (i <= FLAG_CHAR_TO_REPLY_TO); i++)
  {
    flag = mbtable_get_nth_wchar(c_to_chars, i);
    cols = mutt_strwidth(flag);
    fprintf(fp, "    '%s'%*s  %s\n", flag, 4 - cols, "", _(ToCharsDesc[i]));
  }

  fprintf(fp, "\n");
}

/**
 * help_fit - Cut a description to a width, with "…"
 * @param desc  Description, edited in place
 * @param width Columns
 */
static void help_fit(char *desc, int width)
{
  if (mutt_strwidth(desc) <= width)
    return;
  // Drop whole characters until it fits, with room for the ellipsis
  size_t len = strlen(desc);
  while ((len > 0) && (mutt_strnwidth(desc, len) > width - 1))
  {
    len--;
    while ((len > 0) && (((unsigned char) desc[len] & 0xC0) == 0x80))
      len--; // not in the middle of a character
  }
  while ((len > 0) && (desc[len - 1] == ' '))
    len--;
  strcpy(desc + len, "…");
}

/**
 * help_gist - A function's description without what's in brackets, which is for the manual
 * @param desc  Description
 * @param buf   Buffer for the gist
 * @param size  Size of buf
 * @param width Columns it may take
 */
static void help_gist(const char *desc, char *buf, size_t size, int width)
{
  mutt_str_copy(buf, NONULL(desc), size - 4); // room for the ellipsis
  char *paren = strstr(buf, " (");
  if (paren && (buf[strlen(buf) - 1] == ')'))
    *paren = '\0';
  help_fit(buf, width);
}

/**
 * struct HelpSection - A section of the help page, and the functions in it
 */
struct HelpSection
{
  const char *title;     ///< Heading
  const char *patterns;  ///< Parts of opcode names that belong here, separated by spaces
};

/// The sections of the help page, in order; a function goes in the first that matches
static const struct HelpSection HelpSections[] = {
  // clang-format off
  { N_("Reading"),           "OP_IND_DISPLAY OP_IND_VIEW_ATTACH OP_IND_CONVERSATION OP_PAG_SKIP OP_PAG_TOGGLE OP_PAG_VISUAL OP_PAG_YANK OP_GEN_PRINT OP_GEN_PIPE OP_GDL_EXIT" },
  { N_("Moving around"),     "OP_PAG_CURSOR OP_GSL_ OP_IND_SELECT OP_GSC_ JUMP" },
  { N_("Writing"),           "OP_INM_REPLY OP_INM_FORWARD OP_INM_BOUNCE OP_INM_RESEND OP_IND_COMPOSE OP_IND_RECALL OP_IND_EDIT_RAW OP_IND_CREATE_MESSAGE" },
  { N_("Organising"),        "DELETE UNDELETE OP_IND_MOVE OP_IND_COPY FLAG IMPORTANT MARK_ OP_IND_SYNC ALIAS LABEL HIDE" },
  { N_("Selecting"),         "TAG" },
  { N_("Threads"),           "OP_GTR_ THREAD" },
  { N_("Search and filter"), "OP_GSR_ OP_GVW_" },
  { N_("Folders"),           "MAILBOX OP_SID_ FETCH NEWSGROUP BROWSE" },
  { N_("Panels: the sidebar, the reader, the attachments"), "OP_GGL_WINDOW" },
  { N_("Other"),             "" },
  // clang-format on
};

/**
 * help_section_of - Which section of the help a function belongs to
 * @param op Opcode
 * @retval num Index into HelpSections
 */
static int help_section_of(int op)
{
  const char *name = opcodes_get_name(op);
  const int last = (int) countof(HelpSections) - 1;
  for (int i = 0; i < last; i++)
  {
    char patterns[256];
    mutt_str_copy(patterns, HelpSections[i].patterns, sizeof(patterns));
    for (char *pat = strtok(patterns, " "); pat; pat = strtok(NULL, " "))
      if (strstr(name, pat))
        return i;
  }
  return last;
}

/**
 * help_function_name - The current name of a function
 * @param md Menu Definition
 * @param op Opcode
 * @retval str Name, e.g. "display-message", or NULL
 */
static const char *help_function_name(const struct MenuDefinition *md, int op)
{
  struct SubMenu **smp = NULL;
  ARRAY_FOREACH(smp, &md->submenus)
  {
    const struct MenuFuncOp *funcs = (*smp)->functions;
    for (int i = 0; funcs[i].name; i++)
      if ((funcs[i].op == op) && !(funcs[i].flags & MFF_DEPRECATED))
        return funcs[i].name;
  }
  return NULL;
}

/**
 * struct HelpEntry - One line of the help: a function or a macro, and its keys
 */
struct HelpEntry
{
  int op;                 ///< Opcode, OP_MACRO for a macro
  const char *macro;      ///< Macro text (OP_MACRO)
  const char *desc;       ///< What it does
  struct Buffer *keys;    ///< Its keys, "j  ↓"
};
ARRAY_HEAD(HelpEntryArray, struct HelpEntry);

/**
 * help_heading - Write a heading, in bold (an overstrike the pager shows bold)
 * @param fp    File
 * @param title Heading
 */
static void help_heading(FILE *fp, const char *title)
{
  fputs("\n  ", fp);
  for (const char *c = title; *c; c++)
  {
    if ((unsigned char) *c < 0x80)
      fprintf(fp, "%c\b%c", *c, *c);
    else
      fputc(*c, fp);
  }
  fputs("\n\n", fp);
}

/**
 * help_key_rank - How early a key comes in its section
 * @param keys Keys of a line, e.g. "Ctrl-d"
 * @retval num Rank: plain letters first, Ctrl and Alt last
 */
static int help_key_rank(const char *keys)
{
  if (mutt_str_startswith(keys, "Alt-"))
    return 5;
  if (mutt_str_startswith(keys, "Ctrl-"))
    return 4;
  if (isalpha((unsigned char) keys[0]) && ((keys[1] == '\0') || (keys[1] == ' ')))
    return islower((unsigned char) keys[0]) ? 0 : 1;
  if (isalpha((unsigned char) keys[0]))
    return 2;
  return 3;
}

/**
 * help_entry_sort - Compare two help lines - Implements ::sort_t - @ingroup sort_api
 */
static int help_entry_sort(const void *a, const void *b, void *sdata)
{
  const struct HelpEntry *x = a;
  const struct HelpEntry *y = b;
  const char *kx = buf_string(x->keys);
  const char *ky = buf_string(y->keys);
  const int rank = help_key_rank(kx) - help_key_rank(ky);
  if (rank != 0)
    return rank;
  const int ci = strcasecmp(kx, ky);
  return (ci != 0) ? ci : strcmp(kx, ky);
}

/**
 * help_menu_title - What a menu is called in the help
 * @param md Menu Definition
 * @retval str Title, e.g. "Message list" for the index
 */
static const char *help_menu_title(const struct MenuDefinition *md)
{
  static const char *names[][2] = {
    { "index", N_("Message list") }, { "pager", N_("Reading a message") },
    { "attach", N_("Attachments") }, { "compose", N_("Writing a message") },
    { "browser", N_("Folders") },    { "alias", N_("Contacts") },
    { "query", N_("Address search") }, { "postpone", N_("Drafts") },
  };
  for (size_t i = 0; i < countof(names); i++)
    if (mutt_str_equal(md->name, names[i][0]))
      return _(names[i][1]);
  return md->name;
}

/**
 * mutt_help - Display the Help Page
 * @param md Menu Definition
 *
 * The keys that work here, grouped by what they do, each function once with
 * all its keys; then the shortcuts (macros), the functions without a key, and
 * what the symbols in the list mean.
 */
void mutt_help(const struct MenuDefinition *md)
{
  struct HelpEntryArray entries = ARRAY_HEAD_INITIALIZER;
  struct StringArray seen_keys = ARRAY_HEAD_INITIALIZER;
  struct Buffer *raw = buf_pool_get();
  struct Buffer *pretty = buf_pool_get();
  struct Buffer *banner = buf_pool_get();
  struct Buffer *tempfile = buf_pool_get();

  // ---------------------------------------------------------------------------
  // The keys that work here: a key bound in an earlier submenu hides the later

  struct SubMenu **smp = NULL;
  ARRAY_FOREACH(smp, &md->submenus)
  {
    struct Keymap *map = NULL;
    STAILQ_FOREACH(map, &(*smp)->keymaps, entries)
    {
      buf_reset(raw);
      keymap_expand_key(map, raw);

      bool seen = false;
      const char **sk = NULL;
      ARRAY_FOREACH(sk, &seen_keys)
      {
        if (mutt_str_equal(*sk, buf_string(raw)))
        {
          seen = true;
          break;
        }
      }
      if (seen)
        continue;
      ARRAY_ADD(&seen_keys, buf_strdup(raw));

      if (map->op == OP_NULL)
        continue;

      keymap_pretty_key(buf_string(raw), pretty);

      // A function's keys go on one line; each macro has its own
      struct HelpEntry *he = NULL;
      if (map->op != OP_MACRO)
      {
        ARRAY_FOREACH(he, &entries)
          if (he->op == map->op)
            break;
        if (he && (he->op != map->op))
          he = NULL;
      }
      if (!he)
      {
        struct HelpEntry new_entry = { map->op, map->macro, NULL, buf_pool_get() };
        if (map->op == OP_MACRO)
          new_entry.desc = map->desc ? map->desc : map->macro;
        else
          new_entry.desc = _(opcodes_get_description(map->op));
        ARRAY_ADD(&entries, new_entry);
        he = ARRAY_LAST(&entries);
      }
      else
      {
        // Two keys that name the same key (Enter, Return): show it once
        bool dup = false;
        const char *k = buf_string(he->keys);
        const size_t len = buf_len(pretty);
        for (const char *found = strstr(k, buf_string(pretty)); found;
             found = strstr(found + 1, buf_string(pretty)))
        {
          if (((found == k) || (found[-1] == ' ')) && ((found[len] == '\0') || (found[len] == ' ')))
            dup = true;
        }
        if (dup)
          continue;
        buf_addstr(he->keys, "  ");
      }
      buf_addstr(he->keys, buf_string(pretty));
    }
  }

  ARRAY_SORT(&entries, help_entry_sort, NULL);

  // ---------------------------------------------------------------------------
  // Write the page

  buf_mktemp(tempfile);
  FILE *fp = mutt_file_fopen(buf_string(tempfile), "w");
  if (!fp)
  {
    mutt_perror("%s", buf_string(tempfile));
    goto cleanup;
  }

  int key_width = 6;
  struct HelpEntry *he = NULL;
  ARRAY_FOREACH(he, &entries)
    key_width = MAX(key_width, mutt_strwidth(buf_string(he->keys)));
  key_width = MIN(key_width, 22);

  fprintf(fp, "  %s\n", _("Keys that work here, by what they do. q closes this page, / searches it, :q quits NeoMutt."));

  for (size_t section = 0; section < countof(HelpSections); section++)
  {
    bool heading = false;
    ARRAY_FOREACH(he, &entries)
    {
      if ((he->op == OP_MACRO) || (help_section_of(he->op) != (int) section))
        continue;
      if (!heading)
      {
        help_heading(fp, _(HelpSections[section].title));
        heading = true;
      }
      const char *keys = buf_string(he->keys);
      const int pad = MAX(key_width - (int) mutt_strwidth(keys), 0);
      const char *name = help_function_name(md, he->op);
      char desc[256];
      help_gist(he->desc, desc, sizeof(desc), 52);
      const int dpad = MAX(52 - mutt_strwidth(desc), 0);
      fprintf(fp, "    %s%*s  %s%*s  <%s>\n", keys, pad, "", desc, dpad, "", NONULL(name));
    }
  }

  bool heading = false;
  ARRAY_FOREACH(he, &entries)
  {
    if (he->op != OP_MACRO)
      continue;
    if (!heading)
    {
      help_heading(fp, _("Shortcuts"));
      heading = true;
    }
    const char *keys = buf_string(he->keys);
    const int pad = MAX(key_width - (int) mutt_strwidth(keys), 0);
    fprintf(fp, "    %s%*s  %s\n", keys, pad, "", NONULL(he->desc));
  }

  struct BindingInfoArray bia_unbound = ARRAY_HEAD_INITIALIZER;
  gather_unbound(md, &bia_unbound);
  ARRAY_SORT(&bia_unbound, binding_sort, NULL);
  if (!ARRAY_EMPTY(&bia_unbound))
  {
    help_heading(fp, _("Without a key: bind one in your neomuttrc, e.g. bind index X <function>"));
    struct BindingInfo *bi = NULL;
    ARRAY_FOREACH(bi, &bia_unbound)
    {
      char desc[256];
      help_gist(bi->a[2], desc, sizeof(desc), 70);
      fprintf(fp, "    %-32s  %s\n", bi->a[1], desc);
    }
  }
  ARRAY_FREE(&bia_unbound);

  dump_message_flags(md, fp);
  mutt_file_fclose(&fp);

  // ---------------------------------------------------------------------------
  // Display data

  struct PagerData pdata = { 0 };
  struct PagerView pview = { &pdata };

  pview.mode = PAGER_MODE_HELP;
  pview.flags = MUTT_PAGER_MARKER | MUTT_PAGER_NOWRAP | MUTT_SHOWCOLOR;

  buf_printf(banner, _("Help · %s"), help_menu_title(md));
  pdata.fname = buf_string(tempfile);
  pview.banner = buf_string(banner);
  mutt_do_pager(&pview, NULL);

cleanup:
  ARRAY_FOREACH(he, &entries)
    buf_pool_release(&he->keys);
  ARRAY_FREE(&entries);
  const char **sk = NULL;
  ARRAY_FOREACH(sk, &seen_keys)
    FREE(sk);
  ARRAY_FREE(&seen_keys);
  buf_pool_release(&raw);
  buf_pool_release(&pretty);
  buf_pool_release(&banner);
  buf_pool_release(&tempfile);
}
