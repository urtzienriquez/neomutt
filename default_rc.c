/**
 * @file
 * The settings NeoMutt starts with, before any config file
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
 * @page neo_default_rc The settings NeoMutt starts with
 *
 * A modern look out of the box: the terminal's own colours (so light and dark
 * themes both work), the newest mail first, a sidebar with unread counts, and
 * Vim's keys.  They are config commands, read before the system's and the
 * user's config files, so any of them can be changed there as usual.
 */

#include "config.h"
#include <stddef.h>
#include "default_rc.h"

/// Config commands read at startup, before any config file
const char *const DefaultRc[] = {
  // ---- Look: a clean list, the newest mail first
  "ifdef lmdb \"set header_cache_backend = lmdb\"",
  "set use_threads = threads",
  "set sort = reverse-last-date",
  "set collapse_all",
  "set sort_aux = date",
  "set thread_subject_split", // a reply with a new subject: a thread of its own, as in Proton
  // Replies and forwards as other programs mark them ("RE:", Outlook's "TR:",
  // "AW:", "WG:", ...): threaded with the rest of their conversation, as webmail does
  "set reply_regex = '^((re|aw|sv|vs|antw|odp|fwd?|tr|wg)(\\[[0-9]+\\])*[[:space:]]*:[[:space:]]*)*'",
  "set index_format = \"%Z   %-24.24{thread-authors}  %<zC?[%zC] &>%s%>  %<[d?%[%H:%M]&%<[y?%[%d %b]&%[%d/%m/%y]>>  \"",
  "set flag_chars = \"✓★✗d↩●●●●- \"",
  "set compose_format = \"  New message    %l  \"", // as $status_format: plain words, no dashes
  "set attach_format = \" %t%D %T%d%>  %m/%M  %s  \"", // the name, the type, the size
  "set mailbox_folder_format = \"  %i%> %<n?%n · &>%m  \"", // as the sidebar: Inbox  2 · 24
  "set reflow_wrap = 0",
  // ---- Privacy
  "unset use_domain", // a name with no domain isn't sent to someone at $hostname
  "unset local_date_header", // the Date of what you send doesn't tell your time zone
  "unset idn_decode", // international domains as they really are, "xn--...": a look-alike shows // flowed text: as wide as the window, no fixed limit
  "set resolve = no", // the cursor moves only when I move it: F, d, x, I... stay on the message
  "set to_chars = \"\"", // no T/C/F letters: the column shows only a status (unread, flagged...)
  "set mark_old = no",
  "set narrow_tree",
  "set menu_scroll",
  "set uncollapse_jump",
  "set date_format = \"%a %d %b %Y, %H:%M\"",
  "set status_on_top",
  "unset help",
  "set status_format = \"  %D    %<u?%u unread&no unread>    %<V?%M of &>%m total%<F?    ★ %F&>%<t?    ✓ %t selected&>%<d?    ✗ %d to delete&>%<V?    filter: %V&>  \"",
  "set ts_enabled",
  "set ts_status_format = \"NeoMutt · %<u?%u unread&no unread>\"",
  // ---- Sidebar: every folder with its unread count
  "set mail_check_stats",
  "set mail_check_stats_interval = 15", // the sidebar's counts: soon after reading elsewhere
  "set sidebar_visible",
  "set sidebar_width = 24",
  "set sidebar_short_path",
  "set sidebar_format = \" %D%* %<N?%N · &>%S \"",
  "set sidebar_divider_char = \"│\"",
  "set sidebar_indicator_char = \"▶\"", // the sidebar's cursor: an arrow, not a coloured line
  // ---- Reading
  "ignore *",
  "unignore from: to: cc: date: subject: reply-to:",
  "hdr_order from: to: cc: date: subject:",
  "alternative_order text/plain text/enriched text/html",
  "auto_view text/html",
  // A file attached is an attachment: its line, not its content in the text
  "set honor_disposition",
  "set pager_format = \"  %s%*  %n    %<X?%X attached    &>%[%a %d %b %Y, %H:%M]  \"",
  "set pager_context = 3",
  "set pager_stop",
  "set markers = no",
  "set tilde",
  // ---- Writing and quiet prompts
  "set edit_headers",
  "set fast_reply",
  "set include = yes",
  "set sleep_time = 0",
  "set key_timeout_partial = 500", // after g, z, ...: the which-key panel
  "set wait_key = no",
  "set confirm_append = no",
  "set abort_key = \"<Esc>\"",
  "set auto_tag",
  "set attach_save_dir = \"~/Downloads\"",
  "set alias_sort = alias",
  "set reverse_alias",
  // ---- Colours: only the terminal's palette, so light and dark themes both work
  "color normal default default",
  "color error bold red default",
  "color status bold default default",
  "color indicator reverse default default",
  "color tree cyan default",
  "color search reverse cyan default",
  "color tilde blue default",
  "color markers blue default",
  "color index default default \"~A\"",
  "color index_author default default \"~A\"",
  "color index_subject default default \"~A\"",
  "color index_date default default \"~A\"",
  "color index_flags default default \"~A\"",
  "color index bold yellow default \"~U\"",
  "color index_author bold yellow default \"~U\"",
  "color index_subject bold yellow default \"~U\"",
  "color index_date bold yellow default \"~U\"",
  "color index_flags bold yellow default \"~U\"",
  // A collapsed thread with unread mail in it (new replies): its row, like an unread one
  "color index bold yellow default \"~v ~(~U)\"",
  "color index_author bold yellow default \"~v ~(~U)\"",
  "color index_subject bold yellow default \"~v ~(~U)\"",
  "color index_date bold yellow default \"~v ~(~U)\"",
  "color index_flags bold yellow default \"~v ~(~U)\"",
  "color index italic red default \"~D\"",
  "color index_author italic red default \"~D\"",
  "color index_subject italic red default \"~D\"",
  "color index_date italic red default \"~D\"",
  "color index_flags italic red default \"~D\"",
  "color index bold magenta default \"~T\"",
  "color index_author bold magenta default \"~T\"",
  "color index_subject bold magenta default \"~T\"",
  "color index_date bold magenta default \"~T\"",
  "color index_flags bold magenta default \"~T\"",
  "color sidebar_highlight bold blue default", // the arrow
  "color sidebar_indicator bold default default", // the open mailbox's name
  "color sidebar_unread bold yellow default",
  "color sidebar_divider blue default",
  "color hdrdefault blue default",
  "color header bold default default \"^(From|Subject):\"",
  "color quoted green default",
  "color quoted1 cyan default",
  "color quoted2 magenta default",
  "color signature italic default default",
  "color attachment magenta default",
  "color body underline blue default \"(https?|ftp)://[^ \\t\\n<>\\\"]+\"",
  "color body blue default \"[-a-z_0-9.%$+]+@[-a-z_0-9.]+\\\\.[a-z][a-z]+\"",
  // ---- Keys: as Vim's
  "macro index *a \"<tag-pattern>~A<enter>\" \"Select all\"",
  "macro index *n \"<untag-pattern>~A<enter>\" \"Select none\"",
  "macro index *r \"<tag-pattern>~R<enter>\" \"Select the read ones\"",
  "macro index *u \"<tag-pattern>~U<enter>\" \"Select the unread ones\"",
  "macro index,pager I \"<clear-flag>N\" \"Mark as read\"",
  "macro index,pager U \"<set-flag>N\" \"Mark as unread\"",
  "macro index zt \"<enter-command>set use_threads=threads sort=reverse-last-date<enter><toggle-all-trees>\" \"Show the list as threads\"",
  "macro index zf \"<enter-command>set use_threads=flat sort=reverse-date<enter>\" \"Show the list flat\"",
  "bind index,pager B sidebar-toggle-visible",
  "bind generic q noop", // - goes back, :q quits
  // q closes what opens over the screen: lists, help, an attachment (not the list,
  // the reader or a message being written)
  "bind attach,browser,alias,query,postpone,list,pgp,smime,pager q exit",
  "bind attach l display-attachment-default",
  "bind attach h exit",
  "bind browser l activate-entry",
  "bind browser h goto-parent",
  NULL,
};
