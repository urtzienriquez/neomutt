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

/**
 * @page pager_quoted Quoted trail
 *
 * A reply usually ends with the conversation so far, which the conversation
 * page already shows.  This finds where that starts, so it can fold.
 *
 * The rules, in the text of the message (the first text part):
 *
 * - **"... wrote:"**: a line, or up to three wrapped ones, ending in ":", with
 *   a "wrote" word (in many languages) or an address and a date.  It counts
 *   only if all that follows is quoted: "> " lines (plain text) or lines
 *   indented deeper than it (HTML, as w3m shows a blockquote).
 * - **"----- Original Message -----"**, Outlook's "______" with "From:",
 *   "Sent:"... under it, or those headers alone: all that follows is the
 *   message before.
 * - **"> " lines down to the end**, with no "wrote:" line.
 *
 * Not a trail:
 *
 * - **Inline replies**: if any text of the reply comes after the quote starts,
 *   the quote is not at the end: nothing folds, except a quote after the last
 *   answer.
 * - **Forwarded messages**: they are the content.
 * - **A message that is only quotes**: there'd be nothing left to show.
 * - **Short quotes**: fewer than three lines.
 *
 * What follows the trail stays: a signature ("-- ") after it, the
 * attachments.  HTML shown by w3m ends with a list of the links, "[1] https:..."
 * ; the ones the reply uses stay, the rest fold with the trail.
 */

#include "config.h"
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "quoted.h"

/// Lines that are fewer than this don't fold
#define TRAIL_MIN_LINES 3

/**
 * struct QLine - A line of the text
 */
struct QLine
{
  size_t offset; ///< Where it starts in the text
  size_t skip;   ///< NeoMutt's invisible markers at its start, see osc_len()
  size_t len;    ///< Its length, without the newline and the spaces at the end
  int indent;    ///< Columns of space before it
  int depth;     ///< "> > ": 2
  bool blank;    ///< Nothing but space
};

/// "wrote", in many languages, in the "... wrote:" line
static const char *const WroteWords[] = {
  "wrote", "writes", "escribió", "escribio", "idatzi zuen", "idatzi du",
  "a écrit", "a ecrit", "schrieb", "ha scritto", "escreveu", "schreef",
  "skrev", "napisał", "napisal", "napsal", "napísal", "έγραψε", "написал",
  "написала", "написав", "написа", "írta", "yazdı", "kirjoitti", "scrisse",
  "va escriure", "skrifaði", "rakstīja", "kirjutas", "parašė", "napisao",
  "menulis", "viết", "写道", "寫道", "のメッセージ", "작성", "כתב", "كتب",
  NULL,
};

/// How a "... wrote:" line starts, when it's wrapped
static const char *const AttributionStarts[] = {
  "On ", "El ", "Le ", "Am ", "Il ", "Em ", "Op ", "Den ", "Dne ", "W dniu ",
  "Στις ", "В ", "Kun ", "Pe ", "Dana ", "A les ", "Quoting ", "Citando ",
  "Zitat von ", "Ar ", "*On ", NULL,
};

/// "----- Original Message -----", in many languages
static const char *const OriginalWords[] = {
  "original message", "original", "mensaje original", "message d'origine",
  "message original", "ursprüngliche nachricht", "originalnachricht",
  "messaggio originale", "mensagem original", "oorspronkelijk bericht",
  "oprindelig meddelelse", "ursprungligt meddelande", "opprinnelig melding",
  "alkuperäinen viesti", "wiadomość oryginalna", "oryginalna wiadomość",
  "původní zpráva", "eredeti üzenet", "исходное сообщение", "αρχικό μήνυμα",
  "jatorrizko mezua", "missatge original", "reply message", NULL,
};

/// "From:" in the headers of a quoted message, in many languages
static const char *const FromWords[] = {
  "from", "de", "von", "da", "van", "fra", "från", "od", "lähettäjä", "nork",
  "από", "от", "kimden", "feladó", "发件人", "寄件者", "差出人", "보낸 사람",
  "sender", "remitente", NULL,
};

/// "Subject:" in the headers of a quoted message, in many languages
static const char *const SubjectWords[] = {
  "subject", "asunto", "betreff", "objet", "oggetto", "assunto", "onderwerp",
  "emne", "ämne", "temat", "předmět", "tárgy", "тема", "θέμα", "gaia", "aihe",
  "konu", "主题", "主旨", "件名", "제목", NULL,
};

/// Forwarded messages: they are the content, not a trail
static const char *const ForwardWords[] = {
  "forwarded message", "begin forwarded message", "mensaje reenviado",
  "message transféré", "weitergeleitete nachricht", "messaggio inoltrato",
  "doorgestuurd bericht", "mensagem encaminhada", "birbidalitako mezua",
  "videresendt", "vidarebefordrat", "przekazana wiadomość",
  "пересылаемое сообщение", "προωθημένο μήνυμα", NULL,
};

/**
 * lower - Lower-case an ASCII letter
 */
static char lower(char c)
{
  return ((c >= 'A') && (c <= 'Z')) ? (char) (c - 'A' + 'a') : c;
}

/**
 * contains - Does some text contain a word?  (ASCII letters in any case)
 */
static bool contains(const char *s, size_t len, const char *word)
{
  const size_t wl = strlen(word);
  for (size_t i = 0; i + wl <= len; i++)
  {
    size_t k = 0;
    while ((k < wl) && (lower(s[i + k]) == word[k]))
      k++;
    if (k == wl)
      return true;
  }
  return false;
}

/**
 * contains_any - Does some text contain one of the words?
 */
static bool contains_any(const char *s, size_t len, const char *const *words)
{
  for (int i = 0; words[i]; i++)
    if (contains(s, len, words[i]))
      return true;
  return false;
}

/**
 * equals_any - Is some text one of the words?  (ASCII letters in any case)
 */
static bool equals_any(const char *s, size_t len, const char *const *words)
{
  for (int i = 0; words[i]; i++)
    if ((strlen(words[i]) == len) && contains(s, len, words[i]))
      return true;
  return false;
}

/**
 * is_space - Is this a space?  Returns its length in bytes, 0 if not
 */
static size_t is_space(const char *s, size_t len)
{
  if ((len >= 1) && ((s[0] == ' ') || (s[0] == '\t') || (s[0] == '\r')))
    return 1;
  if ((len >= 2) && ((unsigned char) s[0] == 0xC2) && ((unsigned char) s[1] == 0xA0))
    return 2; // no-break space
  return 0;
}

/**
 * osc_len - Length of the escape sequences at the start of a line
 *
 * NeoMutt marks some lines for the pager, invisibly: "ESC ] 9 ; 1234 BEL" before
 * an attachment's "[-- ... --]", "ESC ] 8 ; ..." before protected headers.
 */
static size_t osc_len(const char *s, size_t len)
{
  size_t i = 0;
  while ((i + 1 < len) && (s[i] == '\033') && (s[i + 1] == ']'))
  {
    size_t k = i + 2;
    while ((k < len) && (s[k] != '\a') && !((s[k] == '\033') && (k + 1 < len) && (s[k + 1] == '\\')))
      k++;
    if (k >= len)
      break;
    i = k + ((s[k] == '\a') ? 1 : 2);
  }
  return i;
}

/**
 * split_lines - Split the text into lines
 * @param[in]  text Text
 * @param[out] num  Number of lines
 * @retval ptr Lines (free() them)
 */
static struct QLine *split_lines(const char *text, int *num)
{
  int n = 1;
  for (const char *c = text; *c; c++)
    if (*c == '\n')
      n++;
  struct QLine *lines = calloc(n, sizeof(struct QLine));
  if (!lines)
    return NULL;

  int count = 0;
  const char *s = text;
  while (*s)
  {
    const char *eol = strchr(s, '\n');
    size_t len = eol ? (size_t) (eol - s) : strlen(s);
    struct QLine *l = &lines[count++];
    l->offset = s - text;
    l->skip = osc_len(s, len);
    const char *line_start = s;
    s += l->skip;
    len -= l->skip;

    // Spaces at the end don't count
    while (len > 0)
    {
      const char c = s[len - 1];
      if ((c == ' ') || (c == '\t') || (c == '\r'))
        len--;
      else if ((len >= 2) && ((unsigned char) s[len - 2] == 0xC2) &&
               ((unsigned char) s[len - 1] == 0xA0))
        len -= 2;
      else
        break;
    }
    l->len = len;

    size_t i = 0, sp = 0;
    while ((i < len) && ((sp = is_space(s + i, len - i)) > 0))
    {
      l->indent = (s[i] == '\t') ? ((l->indent / 8) + 1) * 8 : l->indent + 1;
      i += sp;
    }
    l->blank = (i == len);
    // "> > text": 2
    for (size_t k = i; k < len; k++)
    {
      if (s[k] == '>')
        l->depth++;
      else if (s[k] != ' ')
        break;
    }

    s = eol ? eol + 1 : line_start + strlen(line_start);
  }
  *num = count;
  return lines;
}

/**
 * text_of - The line's text, after its indentation
 */
static const char *text_of(const char *text, const struct QLine *l, size_t *len)
{
  const char *s = text + l->offset + l->skip;
  size_t n = l->len, sp = 0;
  while ((n > 0) && ((sp = is_space(s, n)) > 0))
  {
    s += sp;
    n -= sp;
  }
  *len = n;
  return s;
}

/**
 * is_marker - Is it one of NeoMutt's "[-- Attachment #2 --]" lines?
 */
static bool is_marker(const char *text, const struct QLine *l)
{
  const char *s = text + l->offset + l->skip;
  return (l->indent == 0) && (l->len >= 8) && (strncmp(s, "[-- ", 4) == 0) &&
         (strncmp(s + l->len - 4, " --]", 4) == 0);
}

/**
 * is_signature - Is it the line before a signature, "-- "?
 */
static bool is_signature(const char *text, const struct QLine *l)
{
  return (l->indent == 0) && (l->len == 2) && (strncmp(text + l->offset + l->skip, "--", 2) == 0);
}

/**
 * ends_in_colon - Does the line end in ":"?
 */
static bool ends_in_colon(const char *text, const struct QLine *l)
{
  const char *s = text + l->offset + l->skip;
  if ((l->len >= 1) && (s[l->len - 1] == ':'))
    return true;
  return (l->len >= 3) && (strncmp(s + l->len - 3, "：", 3) == 0); // full-width
}

/**
 * trim_rule - The words of a "----- Original Message -----" line
 * @param[in]  text  Text
 * @param[in]  l     Line
 * @param[out] len   Length of the words
 * @param[out] dashes Number of '-' or '_' around them
 * @retval ptr The words
 */
static const char *trim_rule(const char *text, const struct QLine *l, size_t *len, int *dashes)
{
  size_t n = 0;
  const char *s = text_of(text, l, &n);
  *dashes = 0;
  while ((n > 0) && ((*s == '-') || (*s == '_') || (*s == ' ') || (*s == '=')))
  {
    if (*s != ' ')
      (*dashes)++;
    s++;
    n--;
  }
  while ((n > 0) && ((s[n - 1] == '-') || (s[n - 1] == '_') || (s[n - 1] == ' ') ||
                     (s[n - 1] == ':') || (s[n - 1] == '=')))
  {
    if ((s[n - 1] == '-') || (s[n - 1] == '_') || (s[n - 1] == '='))
      (*dashes)++;
    n--;
  }
  *len = n;
  return s;
}

/**
 * is_original_rule - "----- Original Message -----"?
 */
static bool is_original_rule(const char *text, const struct QLine *l)
{
  size_t n = 0;
  int dashes = 0;
  const char *s = trim_rule(text, l, &n, &dashes);
  return (dashes >= 4) && (n > 0) && equals_any(s, n, OriginalWords);
}

/**
 * is_underscores - A long rule, as Outlook puts above the message it quotes?
 *
 * "______________________" in plain text; in HTML, its <hr>, which w3m draws
 * as "━━━━━━━━━━━━" (or "────", "════", "----").
 */
static bool is_underscores(const char *text, const struct QLine *l)
{
  size_t n = 0;
  const char *s = text_of(text, l, &n);
  while ((n > 0) && (s[n - 1] == ' '))
    n--;
  int count = 0;
  for (size_t i = 0; i < n;)
  {
    const unsigned char c = s[i];
    if ((c == '_') || (c == '-') || (c == '='))
    {
      i++;
    }
    else if ((c == 0xe2) && (i + 2 < n) &&
             (((s[i + 1] == (char) 0x94) && ((s[i + 2] == (char) 0x80) || (s[i + 2] == (char) 0x81))) ||
              ((s[i + 1] == (char) 0x95) && (s[i + 2] == (char) 0x90))))
    {
      i += 3; // ─ ━ ═
    }
    else
    {
      return false;
    }
    count++;
  }
  return count >= 20;
}

/**
 * header_key - Is the line a header, "From: Ana"?  Returns its name
 * @param[in]  text Text
 * @param[in]  l    Line
 * @param[out] klen Length of the name
 * @retval ptr Name, NULL if it isn't a header
 */
static const char *header_key(const char *text, const struct QLine *l, size_t *klen)
{
  size_t n = 0;
  const char *s = text_of(text, l, &n);
  while ((n > 0) && (*s == '*')) // *From:* Ana
    s++, n--;
  int words = 1;
  size_t i = 0;
  for (; (i < n) && (i < 40); i++)
  {
    const unsigned char c = s[i];
    if (c == ':')
      break;
    if (c == ' ')
      words++;
    else if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
               (c >= 0x80) || (c == '-')))
      return NULL;
  }
  if ((i == 0) || (i >= n) || (s[i] != ':'))
    return NULL;
  size_t k = i;
  if (s[k - 1] == ' ') // French: "Objet : ..."
  {
    k--;
    words--;
  }
  if ((k == 0) || (s[k - 1] == ' ') || (words > 3))
    return NULL;
  *klen = k;
  return s;
}

/**
 * is_from_header - "From: Ana <ana@x.org>", with more headers under it, a "Subject:" too?
 *
 * A header can go on over several lines (a long "Cc:", wrapped): those are
 * part of it.  Three headers at least, a "Subject:" among them.
 */
static bool is_from_header(const char *text, const struct QLine *lines, int i, int end)
{
  size_t klen = 0;
  const char *key = header_key(text, &lines[i], &klen);
  if (!key || !equals_any(key, klen, FromWords))
    return false;
  int count = 1;
  bool subject = false;
  int cont = 0; // lines in a row that go on the header above (a long "Cc:", wrapped)
  for (int k = i + 1; (k < end) && (k < i + 40); k++)
  {
    if (lines[k].blank || (lines[k].depth != lines[i].depth))
      break; // the end of the headers
    key = header_key(text, &lines[k], &klen);
    if (!key)
    {
      if (++cont > 8)
        break; // not a header block
      continue;
    }
    cont = 0;
    count++;
    subject |= equals_any(key, klen, SubjectWords);
    if (subject)
      break;
  }
  return (count >= 3) && subject;
}

/**
 * is_attribution - Do these lines say "On ..., Ana wrote:"?
 */
static bool is_attribution(const char *text, const struct QLine *lines, int first, int last)
{
  const char *s = text + lines[first].offset + lines[first].skip;
  const size_t len = lines[last].offset + lines[last].skip + lines[last].len -
                     (lines[first].offset + lines[first].skip);
  if (len > 500)
    return false;
  if (contains_any(s, len, WroteWords))
    return true;
  // "2026-12-10 18:56 GMT+01:00, ana@x.org:"
  bool at = false, digit = false;
  for (size_t i = 0; i < len; i++)
  {
    at |= (s[i] == '@');
    digit |= ((s[i] >= '0') && (s[i] <= '9'));
  }
  return at && digit;
}

/**
 * is_strong_attribution - "On Thu, 10 Dec 2026, Ana <ana@x.org> wrote:": a "wrote", and an address or a date
 */
static bool is_strong_attribution(const char *text, const struct QLine *lines, int first, int last)
{
  const char *s = text + lines[first].offset + lines[first].skip;
  const size_t len = lines[last].offset + lines[last].skip + lines[last].len -
                     (lines[first].offset + lines[first].skip);
  if ((len > 500) || !contains_any(s, len, WroteWords))
    return false;
  for (size_t i = 0; i < len; i++)
    if ((s[i] == '@') || ((s[i] >= '0') && (s[i] <= '9')))
      return true;
  return false;
}

/**
 * attribution_start - Where does a "... wrote:" ending on this line start?
 *
 * It may be wrapped over three lines: back to the start of its paragraph, or to
 * its "On ...", if it's close.
 */
static int attribution_start(const char *text, const struct QLine *lines, int last, int first_line)
{
  // The line saying "On ..."
  for (int k = last; (k >= first_line) && (k > last - 4); k--)
  {
    if ((k < last) && (lines[k].blank || (lines[k].indent != lines[last].indent)))
      break;
    size_t n = 0;
    const char *s = text_of(text, &lines[k], &n);
    for (int w = 0; AttributionStarts[w]; w++)
    {
      const size_t wl = strlen(AttributionStarts[w]);
      if ((n >= wl) && (strncmp(s, AttributionStarts[w], wl) == 0))
        return k;
    }
  }
  // Else the start of its paragraph, if it's short
  for (int k = last; (k >= first_line) && (k > last - 4); k--)
  {
    if ((k == first_line) || lines[k - 1].blank || (lines[k - 1].depth > 0) ||
        (lines[k - 1].indent != lines[k].indent))
    {
      return k;
    }
  }
  return last;
}

/**
 * ref_number - "[12] https://..."?  Returns 12, -1 if it isn't one
 */
static int ref_number(const char *text, const struct QLine *l)
{
  size_t n = 0;
  const char *s = text_of(text, l, &n);
  if ((n < 4) || (s[0] != '['))
    return -1;
  int num = 0;
  size_t i = 1;
  for (; (i < n) && (s[i] >= '0') && (s[i] <= '9') && (i < 7); i++)
    num = (num * 10) + (s[i] - '0');
  if ((i == 1) || (i >= n) || (s[i] != ']'))
    return -1;
  return num;
}

/// Where the "References:" lines are, for each line: worked out once
struct RefTables
{
  int *last_before; ///< For each line e: the last "References:" line before it, or -1
  int *first_ref;   ///< For each line k: the next line with text after it, if it's "[n] ...", else INT_MAX
};

/**
 * find_references - Where does w3m's list of links start?
 * @retval num Its "References:" line; @a end if there's none
 */
static int find_references(const struct RefTables *rt, int after, int end)
{
  // The last "References:" before the end, with "[1] ..." under it
  const int k = rt->last_before[end];
  if ((k > after) && (rt->first_ref[k] < end))
    return k;
  return end;
}

/**
 * ref_tables_new - Where the "References:" lines are, worked out once
 * @param text  Text
 * @param lines Lines
 * @param num   Number of lines
 * @param rt    Tables to fill
 * @retval true Done
 */
static bool ref_tables_new(const char *text, const struct QLine *lines, int num,
                           struct RefTables *rt)
{
  rt->last_before = calloc(num + 1, sizeof(int));
  rt->first_ref = calloc(num + 1, sizeof(int));
  if (!rt->last_before || !rt->first_ref)
    return false;

  // first_ref[k]: the next line with text after k, if it's "[n] ...", else none
  int next_text = num;
  for (int k = num - 1; k >= 0; k--)
  {
    rt->first_ref[k] = ((next_text < num) && (ref_number(text, &lines[next_text]) >= 0)) ?
                           next_text : INT_MAX;
    if (!lines[k].blank)
      next_text = k;
  }
  rt->first_ref[num] = INT_MAX;

  // last_before[e]: the last "References:" line before e, -1 if none
  rt->last_before[0] = -1;
  for (int e = 1; e <= num; e++)
  {
    const struct QLine *l = &lines[e - 1];
    const bool is_refs = (l->indent == 0) && (l->len == 11) &&
                         (strncmp(text + l->offset + l->skip, "References:", 11) == 0);
    rt->last_before[e] = is_refs ? (e - 1) : rt->last_before[e - 1];
  }
  return true;
}

/**
 * kept_references - The links of the list that the reply uses
 * @retval ptr "References:" and those links (free() it), NULL if none
 */
static char *kept_references(const char *text, size_t reply_len,
                             const struct QLine *lines, int refs, int end)
{
  size_t size = 32;
  for (int k = refs + 1; k < end; k++)
    size += lines[k].len + 1;
  char *kept = malloc(size);
  if (!kept)
    return NULL;
  strcpy(kept, "References:\n\n");
  size_t used = strlen(kept);
  bool any = false;

  // The numbers the reply uses, "[12]": found in one pass (numbers have <= 6 digits)
  unsigned char *used_nums = calloc((1000000 / 8) + 1, 1);
  if (!used_nums)
  {
    free(kept);
    return NULL;
  }
  for (size_t i = 0; i < reply_len; i++)
  {
    if (text[i] != '[')
      continue;
    size_t j = i + 1;
    int num = 0;
    while ((j < reply_len) && (j - i <= 6) && (text[j] >= '0') && (text[j] <= '9'))
      num = (num * 10) + (text[j++] - '0');
    if ((j > i + 1) && (j < reply_len) && (text[j] == ']'))
      used_nums[num / 8] |= (unsigned char) (1U << (num % 8));
  }

  for (int k = refs + 1; k < end; k++)
  {
    const int num = ref_number(text, &lines[k]);
    if ((num < 0) || (num >= 1000000))
      continue;
    // Does the reply say "[num]"?
    if (!(used_nums[num / 8] & (1U << (num % 8))))
      continue;
    memcpy(kept + used, text + lines[k].offset + lines[k].skip, lines[k].len);
    used += lines[k].len;
    kept[used++] = '\n';
    any = true;
  }
  kept[used] = '\0';
  free(used_nums);
  if (!any)
  {
    free(kept);
    return NULL;
  }
  return kept;
}

/**
 * try_trail - Is there a trail from here?
 * @param text       Text
 * @param lines      Lines
 * @param start      Where it'd start
 * @param head       Its last line that isn't quoted ("... wrote:", the headers)
 * @param end        End of the text part
 * @param num        Number of lines
 * @param next_sig   For each line, the next signature line ("-- ") after it, or @a end
 * @param quoted     Must all after @a head be quoted?  (else it's all the message before)
 * @param indented   Do lines indented deeper than @a start count as quoted?
 * @param qt         Trail, filled in if there's one
 * @retval true There's one
 */
static bool try_trail(const char *text, const struct QLine *lines, const int *next_sig,
                      const struct RefTables *rt, int start, int head, int end, int num,
                      bool quoted, bool indented, struct QuotedTrail *qt)
{
  // What follows a quote stays: a signature, under it
  const int stop = quoted ? next_sig[head] : end;
  const int refs = find_references(rt, head, stop);

  const int base = lines[start].indent;

  // HTML, as w3m shows it: quotes are indented, not "> "
  bool html = false;
  for (int k = head + 1; k < refs; k++)
  {
    if (lines[k].blank)
      continue;
    html = indented && (lines[k].depth == 0) && (lines[k].indent > base);
    break;
  }

  // In HTML, once the quote reaches an older message ("... wrote:" inside it),
  // what follows is history: the older messages' own HTML may have lost its
  // indentation there, and inline answers never come after it.
  bool history = false;

  int body = 0; // lines of the trail with text
  int last = start;
  for (int k = start; k < refs; k++)
  {
    if (lines[k].blank)
      continue;
    const bool inside = (lines[k].depth > 0) || (indented && (lines[k].indent > base));
    if (html && !history && (k > head) && inside)
    {
      if (is_original_rule(text, &lines[k]) || is_from_header(text, lines, k, refs) ||
          (ends_in_colon(text, &lines[k]) &&
           is_attribution(text, lines, attribution_start(text, lines, k, head + 1), k)))
      {
        history = true;
      }
    }
    if (quoted && !history && (k > head) && !inside)
      return false; // the reply goes on: an inline reply
    body++;
    last = k;
  }
  if ((last == head) || (body < TRAIL_MIN_LINES))
    return false;

  qt->start = lines[start].offset;
  qt->end = (stop < num) ? lines[stop].offset : strlen(text);
  qt->lines = last - start + 1;
  qt->kept = (refs < stop) ? kept_references(text, qt->start, lines, refs, stop) : NULL;
  return true;
}

/**
 * quoted_trail_find - Find what a reply quotes at its end
 * @param[in]  text Text of the message, as shown
 * @param[out] qt   The trail, if there's one
 * @retval true There's one
 */
bool quoted_trail_find(const char *text, struct QuotedTrail *qt)
{
  if (!text || !qt)
    return false;
  memset(qt, 0, sizeof(*qt));

  int n = 0;
  struct QLine *lines = split_lines(text, &n);
  if (!lines)
    return false;

  // The first text part: from its first line with text to the next "[-- ... --]"
  int first = 0;
  while ((first < n) && (lines[first].blank || is_marker(text, &lines[first])))
    first++;
  int end = first;
  while ((end < n) && !is_marker(text, &lines[end]))
    end++;

  int *next_sig = calloc(n + 1, sizeof(int));
  if (!next_sig)
  {
    free(lines);
    return false;
  }
  for (int k = end - 1, sig = end; k >= 0; k--)
  {
    next_sig[k] = sig;
    if ((k < end) && is_signature(text, &lines[k]))
      sig = k;
  }
  struct RefTables rt = { 0 };
  if (!ref_tables_new(text, lines, n, &rt))
  {
    free(rt.last_before);
    free(rt.first_ref);
    free(next_sig);
    free(lines);
    return false;
  }

  bool found = false;
  for (int i = first + 1; (i < end) && !found; i++)
  {
    const struct QLine *l = &lines[i];
    if (l->blank)
      continue;

    size_t len = 0;
    const char *s = text_of(text, l, &len);
    if ((l->depth == 0) && contains_any(s, len, ForwardWords) &&
        (ends_in_colon(text, l) || (s[0] == '-') || (s[0] == '_') || (s[0] == '=') ||
         (strncmp(s, "Begin", 5) == 0)))
    {
      break; // a forwarded message: the content
    }

    // ----- Original Message -----, or Outlook's headers
    if (is_original_rule(text, l))
    {
      found = try_trail(text, lines, next_sig, &rt, i, i, end, n, false, false, qt);
      continue;
    }
    if (is_underscores(text, l))
    {
      int k = i + 1;
      while ((k < end) && lines[k].blank)
        k++;
      if ((k < end) && is_from_header(text, lines, k, end))
        found = try_trail(text, lines, next_sig, &rt, i, i, end, n, false, false, qt);
      continue;
    }
    if (lines[i - 1].blank && (l->depth == 0) && is_from_header(text, lines, i, end))
    {
      found = try_trail(text, lines, next_sig, &rt, i, i, end, n, false, false, qt);
      continue;
    }

    // On ..., Ana wrote:
    if ((l->depth == 0) && ends_in_colon(text, l))
    {
      const int start = attribution_start(text, lines, i, first);
      if ((start > first) && is_attribution(text, lines, start, i))
      {
        found = try_trail(text, lines, next_sig, &rt, start, i, end, n, true, true, qt);
        if (found)
          continue;

        // Not indented, not "> ": HTML that quotes without indenting (Yahoo,
        // Outlook).  After a clear "... wrote:", the rest is the message before.
        int k = i + 1;
        while ((k < end) && lines[k].blank)
          k++;
        if ((k < end) && (lines[k].depth == 0) && (lines[k].indent <= lines[start].indent) &&
            is_strong_attribution(text, lines, start, i))
        {
          found = try_trail(text, lines, next_sig, &rt, start, i, end, n, false, false, qt);
          if (found)
            continue;
        }
      }
    }

    // > quoted, down to the end; with its "... wrote:" just above, if there's one
    if ((l->depth > 0) && (lines[i - 1].depth == 0))
    {
      int start = i;
      int prev = i - 1;
      while ((prev > first) && lines[prev].blank)
        prev--;
      if ((lines[prev].depth == 0) && ends_in_colon(text, &lines[prev]))
      {
        const int attr = attribution_start(text, lines, prev, first);
        if (is_attribution(text, lines, attr, prev))
          start = attr;
      }
      if (start > first)
        found = try_trail(text, lines, next_sig, &rt, start, i - 1, end, n, true, false, qt);
    }
  }

  free(rt.last_before);
  free(rt.first_ref);
  free(next_sig);
  free(lines);
  return found;
}
