/**
 * @file
 * Test code for quoted_trail_find()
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

#define TEST_NO_MAIN
#include "config.h"
#include "acutest.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pager/quoted.h"

/**
 * struct TrailTest - A message, and where its trail is
 */
struct TrailTest
{
  const char *name;  ///< What it tests
  const char *text;  ///< The message
  const char *start; ///< The trail's first line, NULL if there's none
  const char *end;   ///< The first line after it, NULL if it goes to the end
  const char *kept;  ///< The links kept, NULL if none
};

/**
 * same_line - Does the text at this point start with this line?
 */
static bool same_line(const char *at, const char *line)
{
  const size_t len = strlen(line);
  return (strncmp(at, line, len) == 0) &&
         ((at[len] == '\n') || (at[len] == '\r') || (at[len] == '\0'));
}

void test_quoted_trail_find(void)
{
  // bool quoted_trail_find(const char *text, struct QuotedTrail *qt);

  static const struct TrailTest tests[] = {
    { "gmail_plain",
      "Yes, Friday works.\n"
      "\n"
      "Urtzi\n"
      "\n"
      "On Thu, 10 Dec 2026 at 18:56, Ana <ana@x.org> wrote:\n"
      "\n"
      "> Shall we meet on Friday?\n"
      "> I can do the morning.\n"
      ">\n"
      "> Ana\n"
      "",
      "On Thu, 10 Dec 2026 at 18:56, Ana <ana@x.org> wrote:", NULL, NULL },
    { "gmail_wrapped",
      "Yes.\n"
      "\n"
      "On Thu, 10 Dec 2026 at 18:56, Ana Garc\xc3""\xad""a Etxeberria <\n"
      "ana.garcia@some-long-domain.example.org> wrote:\n"
      "\n"
      "> Shall we meet on Friday?\n"
      "> I can do the morning.\n"
      ">\n"
      "> Ana\n"
      "",
      "On Thu, 10 Dec 2026 at 18:56, Ana Garc\xc3""\xad""a Etxeberria <", NULL, NULL },
    { "no_blank_before",
      "Thanks!\n"
      "Urtzi\n"
      "On Mon, 7 Dec 2026, Ana <ana@x.org> wrote:\n"
      "> Shall we meet on Friday?\n"
      "> I can do the morning.\n"
      ">\n"
      "> Ana\n"
      "",
      "On Mon, 7 Dec 2026, Ana <ana@x.org> wrote:", NULL, NULL },
    { "inline_plain",
      "Hi Ana,\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> Shall we meet on Friday?\n"
      "\n"
      "Yes, at 10.\n"
      "\n"
      "> Can you bring the files?\n"
      "\n"
      "Sure.\n"
      "\n"
      "Urtzi\n"
      "",
      NULL, NULL, NULL },
    { "inline_with_tail",
      "Hi,\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> Shall we meet on Friday?\n"
      "\n"
      "Yes, at 10.\n"
      "\n"
      "> Also, the budget:\n"
      "> - travel 300\n"
      "> - hotel 200\n"
      "> - food 100\n"
      "",
      "> Also, the budget:", NULL, NULL },
    { "inline_short_tail",
      "Hi,\n"
      "\n"
      "> Shall we meet?\n"
      "\n"
      "Yes.\n"
      "\n"
      "> Thanks,\n"
      "> Ana\n"
      "",
      NULL, NULL, NULL },
    { "bottom_post",
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> q1\n"
      "> q2\n"
      "> q3\n"
      "\n"
      "My answer, below.\n"
      "",
      NULL, NULL, NULL },
    { "only_quote",
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "",
      NULL, NULL, NULL },
    { "proton_plain",
      "Sounds good.\n"
      "\n"
      "Sent with Proton Mail secure email.\n"
      "\n"
      "------- Original Message -------\n"
      "On Thursday, December 10th, 2026 at 09:35, Tasos <t@x.org> wrote:\n"
      "\n"
      "\n"
      "> Hi Urtzi,\n"
      "> reminder\n"
      "> Tasos\n"
      "",
      "------- Original Message -------", NULL, NULL },
    { "outlook_rule",
      "Ok, thanks.\n"
      "\n"
      "________________________________\n"
      "From: Ana Garc\xc3""\xad""a <ana@x.org>\n"
      "Sent: Monday, December 7, 2026 15:46\n"
      "To: Urtzi <me@x.org>\n"
      "Subject: Meeting\n"
      "\n"
      "Hi Urtzi,\n"
      "Can we meet?\n"
      "",
      "________________________________", NULL, NULL },
    { "outlook_es_noruler",
      "Vale.\n"
      "\n"
      "De: Ana Garc\xc3""\xad""a <ana@x.org>\n"
      "Enviado el: lunes, 7 de diciembre de 2026 15:46\n"
      "Para: Urtzi\n"
      "Asunto: Reuni\xc3""\xb3""n\n"
      "\n"
      "Hola,\n"
      "\xc2""\xbf""Quedamos?\n"
      "",
      "De: Ana Garc\xc3""\xad""a <ana@x.org>", NULL, NULL },
    { "outlook_old",
      "See below.\n"
      "\n"
      "-----Original Message-----\n"
      "From: Ana\n"
      "Sent: Monday\n"
      "To: Urtzi\n"
      "Subject: x\n"
      "\n"
      "text\n"
      "",
      "-----Original Message-----", NULL, NULL },
    { "android",
      "OK\n"
      "\n"
      "-------- Original message --------\n"
      "From: Ana <ana@x.org>\n"
      "Date: 12/10/26 18:56\n"
      "To: me\n"
      "Subject: Re: x\n"
      "\n"
      "yes\n"
      "",
      "-------- Original message --------", NULL, NULL },
    { "itinerary",
      "The plan:\n"
      "\n"
      "From: Bilbao\n"
      "To: Madrid\n"
      "Date: Friday 10:00\n"
      "Seat: 12A\n"
      "",
      NULL, NULL, NULL },
    { "forwarded",
      "FYI, see below.\n"
      "\n"
      "---------- Forwarded message ---------\n"
      "From: Ana <ana@x.org>\n"
      "Date: Thu, 10 Dec 2026\n"
      "Subject: Report\n"
      "To: me\n"
      "\n"
      "The report is attached.\n"
      "It has the numbers.\n"
      "Ana\n"
      "",
      NULL, NULL, NULL },
    { "apple_forward",
      "FYI\n"
      "\n"
      "Begin forwarded message:\n"
      "\n"
      "From: Ana <ana@x.org>\n"
      "Subject: Report\n"
      "Date: 10 December 2026\n"
      "To: me\n"
      "\n"
      "The report.\n"
      "> quoted in it\n"
      "> more\n"
      "> more\n"
      "",
      NULL, NULL, NULL },
    { "apple_quoted_attr",
      "Great!\n"
      "\n"
      "Sent from my iPhone\n"
      "\n"
      "> On 10 Dec 2026, at 18:56, Ana <ana@x.org> wrote:\n"
      "> \n"
      "> Shall we meet?\n"
      "> Ana\n"
      "",
      "> On 10 Dec 2026, at 18:56, Ana <ana@x.org> wrote:", NULL, NULL },
    { "sig_after_quote",
      "Fine.\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> a line\n"
      "> another\n"
      "> third\n"
      "\n"
      "-- \n"
      "Urtzi\n"
      "https://example.org\n"
      "",
      "On Thu, Ana <ana@x.org> wrote:", "-- ", NULL },
    { "sig_above_attr",
      "Fine.\n"
      "-- \n"
      "Urtzi\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> a line\n"
      "> another\n"
      "> third\n"
      "",
      "On Thu, Ana <ana@x.org> wrote:", NULL, NULL },
    { "attach_after",
      "See attached.\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "\n"
      "[-- Attachment #2: report.pdf --]\n"
      "[-- Type: application/pdf, Encoding: base64, Size: 100K --]\n"
      "",
      "On Thu, Ana <ana@x.org> wrote:", "[-- Attachment #2: report.pdf --]", NULL },
    { "german",
      "Passt.\n"
      "\n"
      "Am 10.12.2026 um 18:56 schrieb Ana <ana@x.org>:\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "",
      "Am 10.12.2026 um 18:56 schrieb Ana <ana@x.org>:", NULL, NULL },
    { "spanish",
      "Vale.\n"
      "\n"
      "El jue, 10 dic 2026 a las 18:56, Ana (<ana@x.org>) escribi\xc3""\xb3"":\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "",
      "El jue, 10 dic 2026 a las 18:56, Ana (<ana@x.org>) escribi\xc3""\xb3"":", NULL, NULL },
    { "basque",
      "Ados.\n"
      "\n"
      "Ana <ana@x.org> erabiltzaileak hau idatzi du (2026 abe. 10, og. 18:56):\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "",
      "Ana <ana@x.org> erabiltzaileak hau idatzi du (2026 abe. 10, og. 18:56):", NULL, NULL },
    { "french",
      "Oui.\n"
      "\n"
      "Le jeu. 10 d\xc3""\xa9""c. 2026 \xc3""\xa0"" 18:56, Ana <ana@x.org> a \xc3""\xa9""crit :\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "",
      "Le jeu. 10 d\xc3""\xa9""c. 2026 \xc3""\xa0"" 18:56, Ana <ana@x.org> a \xc3""\xa9""crit :", NULL, NULL },
    { "config_not_quote",
      "Here is the config:\n"
      "\n"
      "    set a = 1\n"
      "    set b = 2\n"
      "    set c = 3\n"
      "",
      NULL, NULL, NULL },
    { "prose_wrote",
      "Ana wrote: we should go.\n"
      "I agree.\n"
      "See you.\n"
      "",
      NULL, NULL, NULL },
    { "short_trail",
      "Yes.\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> ok?\n"
      "",
      NULL, NULL, NULL },
    { "crlf",
      "Yes.\r\n"
      "\r\n"
      "On Thu, Ana <ana@x.org> wrote:\r\n"
      "> a\r\n"
      "> b\r\n"
      "> c\r\n"
      "",
      "On Thu, Ana <ana@x.org> wrote:", NULL, NULL },
    { "list_footer",
      "Agreed.\n"
      "\n"
      "On Thu, Ana <ana@x.org> wrote:\n"
      "> a\n"
      "> b\n"
      "> c\n"
      "\n"
      "_______________________________________________\n"
      "dev mailing list\n"
      "dev@lists.example.org\n"
      "",
      NULL, NULL, NULL },
    { "html_inline",
      "[-- Autoview using w3m --]\n"
      "Hi Ana,\n"
      "\n"
      "On Thu, Ana <[1]ana@x.org> wrote:\n"
      "\n"
      "    Shall we meet?\n"
      "\n"
      "Yes, at 10.\n"
      "\n"
      "    Bring the files?\n"
      "\n"
      "Sure.\n"
      "\n"
      "References:\n"
      "\n"
      "[1] mailto:ana@x.org\n"
      "",
      NULL, NULL, NULL },
    { "html_refs_kept",
      "[-- Autoview using w3m --]\n"
      "Hey Ana, see [1]this.\n"
      "Cheers\n"
      "\n"
      "On Thu, 10 Dec 2026 at 18:56, Bob <[2]bob@x.org> wrote:\n"
      "\n"
      "    Hi!\n"
      "    Some [3]link\n"
      "    On Wed, Ana <ana@x.org> wrote:\n"
      "\n"
      "        Deep one\n"
      "        more\n"
      "\n"
      "\n"
      "References:\n"
      "\n"
      "[1] https://a.example/x\n"
      "[2] mailto:bob@x.org\n"
      "[3] https://b.example/\n"
      "",
      "On Thu, 10 Dec 2026 at 18:56, Bob <[2]bob@x.org> wrote:", NULL, "References:\n"
      "\n"
      "[1] https://a.example/x\n"
      "" },
    { "html_inline_tail_deeper",
      "Hi,\n"
      "\n"
      "On Thu, Ana <[1]ana@x.org> wrote:\n"
      "\n"
      "    Question?\n"
      "\n"
      "Answer.\n"
      "\n"
      "    Rest of it\n"
      "    On Wed, Bob <bob@x.org> wrote:\n"
      "\n"
      "        older 1\n"
      "        older 2\n"
      "        older 3\n"
      "",
      "    On Wed, Bob <bob@x.org> wrote:", NULL, NULL },
    { "html_lost_indent",
      "Hi Tasos!\n"
      "\n"
      "Cheers,\n"
      "\n"
      "Urtzi\n"
      "\n"
      "On Thursday, December 10th, 2026 at 09:35, Tasos <[1]t@x.org> wrote:\n"
      "\n"
      "    Hi Urtzi,\n"
      "    reminder\n"
      "\n"
      "    \xce""\xa3""\xcf""\x84""\xce""\xb9""\xcf""\x82"" \xce""\xa4""\xcf""\x81""\xce""\xaf"" 8 \xce""\x94""\xce""\xb5""\xce""\xba"" 2026 \xcf""\x83""\xcf""\x84""\xce""\xb9""\xcf""\x82"" 11:48 \xcf""\x80"".\xce""\xbc""., \xce""\xbf""/\xce""\xb7"" Tasos <[2]t@x.org> \xce""\xad""\xce""\xb3""\xcf""\x81""\xce""\xb1""\xcf""\x88""\xce""\xb5"":\n"
      "\n"
      "        older\n"
      "\n"
      "                                        See u tmrrw!\n"
      "\n"
      "                                        Sent from [3]Proton Mail for Android.\n"
      "\n"
      "                                        -------- Original Message --------\n"
      "On Oct 6, 2026, 18:00, Tasos < t@x.org> wrote:\n"
      "\n"
      "A table cell at column 0\n"
      "| a | b |\n"
      "\n"
      "References:\n"
      "\n"
      "[1] mailto:t@x.org\n"
      "[2] mailto:t@x.org\n"
      "[3] https://proton.me\n"
      "",
      "On Thursday, December 10th, 2026 at 09:35, Tasos <[1]t@x.org> wrote:", NULL, NULL },
    { "html_bottom_answer_level1",
      "Hi\n"
      "\n"
      "On Thu, Ana <[1]a@x.org> wrote:\n"
      "\n"
      "    Question one?\n"
      "    Question two?\n"
      "\n"
      "My answer after the quote.\n"
      "",
      NULL, NULL, NULL },
    { "attach_marker_after_html_quote",
      "\x1b""]9;1234567\x07""[-- Attachment #1 --]\n"
      "\x1b""]9;1234567\x07""[-- Type: multipart/related, Encoding: 7bit, Size: 0.8K --]\n"
      "\n"
      "\x1b""]9;1234567\x07""[-- Autoview using w3m --]\n"
      "Thanks Ana.\n"
      "Tasos\n"
      "\n"
      "On Thu, 17 Dec 2026, Ana <ana@x.org> wrote:\n"
      "\n"
      "    Here is the report.\n"
      "    It is long.\n"
      "    Ana\n"
      "\n"
      "\n"
      "\x1b""]9;1234567\x07""[-- Attachment #2: image001.png --]\n"
      "\x1b""]9;1234567\x07""[-- Type: image/png, Encoding: base64, Size: 0.4K --]\n"
      "",
      "On Thu, 17 Dec 2026, Ana <ana@x.org> wrote:", "\x1b""]9;1234567\x07""[-- Attachment #2: image001.png --]", NULL },
    { "french_outlook",
      "Merci.\n"
      "\n"
      "De : Ana Garc\xc3""\xad""a <ana@x.org>\n"
      "Envoy\xc3""\xa9"" : jeudi 17 d\xc3""\xa9""cembre 2026 10:00\n"
      "\xc3""\x80"" : Urtzi\n"
      "Objet : Rapport\n"
      "\n"
      "Bonjour,\n"
      "Voici le rapport.\n"
      "",
      "De : Ana Garc\xc3""\xad""a <ana@x.org>", NULL, NULL },
    { "yahoo_unindented",
      "Sounds good!\n"
      "\n"
      "On Thursday, December 17, 2026, 10:00:00 AM GMT+1, Ana <ana@x.org> wrote:\n"
      "\n"
      "Here is the report.\n"
      "It is long.\n"
      "Ana\n"
      "",
      "On Thursday, December 17, 2026, 10:00:00 AM GMT+1, Ana <ana@x.org> wrote:", NULL, NULL },
    { "attribution_4_lines",
      "Ok.\n"
      "\n"
      "On Thursday, November 12th, 2026 at 10:55,\n"
      "Ana Garc\xc3""\xad""a Etxeberria-Goikoetxea\n"
      "<ana.garcia@some-very-long-domain.example.org>\n"
      "wrote:\n"
      "\n"
      "    one\n"
      "    two\n"
      "    three\n"
      "",
      "On Thursday, November 12th, 2026 at 10:55,", NULL, NULL },
    { "as_john_wrote",
      "As John wrote:\n"
      "we should go early.\n"
      "I agree with him.\n"
      "See you.\n"
      "",
      NULL, NULL, NULL },
    { "outlook_html_hr",
      "Oh no! Sorry I was too late!\n"
      "I agree.\n"
      "\n"
      "We're in touch!!\n"
      "Best\n"
      "Anamarija\n"
      "\n"
      "\xc2""\xa0""\n"
      "\n"
      "\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\n"
      "From: urtzi <u@x.org>\n"
      "Sent: Thursday, December 10, 2026 12:02 PM\n"
      "To: Anamarija <a@x.si>\n"
      "Subject: Re: interesting paper\n"
      "\xc2""\xa0""\n"
      "Hi Anamarija!\n"
      "\n"
      "Thanks a lot for your comments!\n"
      "\n"
      "Cheers,\n"
      "\n"
      "Urtzi\n"
      "\n"
      "\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\n"
      "From: Anamarija <a@x.si>\n"
      "Sent: Wednesday\n"
      "To: urtzi\n"
      "Subject: interesting paper\n"
      "\n"
      "Hi!\n"
      "",
      "\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""\xe2""\x94""\x81""", NULL, NULL },
    { "dash_rule_not_outlook",
      "Results:\n"
      "------------------------------\n"
      "From: the table below\n"
      "we see that it works.\n"
      "",
      NULL, NULL, NULL },
    { "user_report",
      "[-- Attachment #1 --]\n"
      "[-- Type: multipart/related, Encoding: 7bit, Size: 581K --]\n"
      "\n"
      "[-- Attachment #1 --]\n"
      "[-- Type: text/html; charset=utf-8, Encoding: quoted-printable, Size: 79K --]\n"
      "\n"
      "[-- Autoview using w3m -I 'utf-8' -T text/html -cols 100 -dump -o display_image=false --]\n"
      "Hey Urtzi,\n"
      "\n"
      "Sorry for taking so long to upload the files you requested. I was working on the ES&T review\n"
      "report. I just uploaded them to GitHub as \"Files for Urtzi.zip\". If anything is missing, let me\n"
      "know. I will now focus on the review of our paper for EEP. \n"
      "\n"
      "Cheers,\n"
      "\n"
      "Tasos\n"
      "\n"
      "\xce""\xa3""\xcf""\x84""\xce""\xb9""\xcf""\x82"" \xce""\xa0""\xce""\xad""\xce""\xbc"" 10 \xce""\x94""\xce""\xb5""\xce""\xba"" 2026 \xcf""\x83""\xcf""\x84""\xce""\xb9""\xcf""\x82"" 6:56 \xce""\xbc"".\xce""\xbc""., \xce""\xbf""/\xce""\xb7"" urtzi enriquez <[1]me@example.invalid> \xce""\xad""\xce""\xb3""\xcf""\x81""\xce""\xb1""\xcf""\x88""\xce""\xb5"":\n"
      "\n"
      "    Hi Tasos!\n"
      "\n"
      "    Yeah yeah. sorry for the slow reply. See you tomorrow at my 10h.\n"
      "\n"
      "    On Thursday, December 10th, 2026 at 09:35, Tasos Limnios <[2]t@example.invalid> wrote:\n"
      "\n"
      "        Hi Urtzi,\n"
      "\n"
      "        \xce""\xa3""\xcf""\x84""\xce""\xb9""\xcf""\x82"" \xce""\xa4""\xcf""\x81""\xce""\xaf"" 8 \xce""\x94""\xce""\xb5""\xce""\xba"" 2026 \xcf""\x83""\xcf""\x84""\xce""\xb9""\xcf""\x82"" 11:48 \xcf""\x80"".\xce""\xbc""., \xce""\xbf""/\xce""\xb7"" Tasos Limnios <[4]t@example.invalid> \xce""\xad""\xce""\xb3""\xcf""\x81""\xce""\xb1""\xcf""\x88""\xce""\xb5"":\n"
      "\n"
      "            Hey Urtzi,\n"
      "\n"
      "                On Monday, December 7th, 2026 at 15:46, Tasos Limnios <[6]t@example.invalid>\n"
      "                wrote:\n"
      "\n"
      "                    \xce""\xa3""\xcf""\x84""\xce""\xb9""\xcf""\x82"" \xce""\x94""\xce""\xb5""\xcf""\x85"" 16 \xce""\x9d""\xce""\xbf""\xce""\xb5"" 2026 \xcf""\x83""\xcf""\x84""\xce""\xb9""\xcf""\x82"" 3:11 \xce""\xbc"".\xce""\xbc""., \xce""\xbf""/\xce""\xb7"" Tasos Limnios <[7]\n"
      "                    t@example.invalid> \xce""\xad""\xce""\xb3""\xcf""\x81""\xce""\xb1""\xcf""\x88""\xce""\xb5"":\n"
      "\n"
      "                                        On Thursday, November 12th, 2026 at 09:53, Tasos Limnios <\n"
      "                                        [12]t@example.invalid> wrote:\n"
      "\n"
      "                                        No worries Urtzi! Unfortunately, I have some tutoring\n"
      "                                        responsibilities later in the afternoon.\n"
      "\n"
      "                                        Sent from [28]Proton Mail for Android.\n"
      "\n"
      "\n"
      "References:\n"
      "\n"
      "[1] mailto:me@example.invalid\n"
      "[2] mailto:t@example.invalid\n"
      "[4] mailto:t@example.invalid\n"
      "[6] mailto:t@example.invalid\n"
      "[7] mailto:t@example.invalid\n"
      "[12] mailto:t@example.invalid\n"
      "[28] https://proton.me/mail/home\n"
      "",
      "\xce""\xa3""\xcf""\x84""\xce""\xb9""\xcf""\x82"" \xce""\xa0""\xce""\xad""\xce""\xbc"" 10 \xce""\x94""\xce""\xb5""\xce""\xba"" 2026 \xcf""\x83""\xcf""\x84""\xce""\xb9""\xcf""\x82"" 6:56 \xce""\xbc"".\xce""\xbc""., \xce""\xbf""/\xce""\xb7"" urtzi enriquez <[1]me@example.invalid> \xce""\xad""\xce""\xb3""\xcf""\x81""\xce""\xb1""\xcf""\x88""\xce""\xb5"":", NULL, NULL },
  };

  {
    struct QuotedTrail qt = { 0 };
    TEST_CHECK(!quoted_trail_find(NULL, &qt));
    TEST_CHECK(!quoted_trail_find("text", NULL));
    TEST_CHECK(!quoted_trail_find("", &qt));
  }

  for (size_t i = 0; i < (sizeof(tests) / sizeof(tests[0])); i++)
  {
    const struct TrailTest *t = &tests[i];
    TEST_CASE(t->name);
    struct QuotedTrail qt = { 0 };
    const bool found = quoted_trail_find(t->text, &qt);
    if (!TEST_CHECK(found == (t->start != NULL)))
      continue;
    if (!found)
      continue;
    TEST_CHECK(same_line(t->text + qt.start, t->start));
    if (t->end)
      TEST_CHECK(same_line(t->text + qt.end, t->end));
    else
      TEST_CHECK(qt.end == strlen(t->text));
    TEST_CHECK(qt.lines >= 3);
    if (t->kept)
      TEST_CHECK(qt.kept && (strcmp(qt.kept, t->kept) == 0));
    else
      TEST_CHECK(qt.kept == NULL);
    free(qt.kept);
  }
}
