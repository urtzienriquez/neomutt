/**
 * @file
 * Test code for the IMAP MSN helper functions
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
#include <stddef.h>
#include "mutt/lib.h"
#include "email/lib.h"
#include "imap/lib.h"
#include "imap/mdata.h"
#include "imap/msn.h"
#include "test_common.h"

void test_imap_msn_shrink(void)
{
  // size_t imap_msn_shrink(struct MSNArray *msn, size_t num);

  struct Email e[3] = { 0 };

  TEST_CASE("removed entries don't come back");
  {
    struct MSNArray msn = ARRAY_HEAD_INITIALIZER;
    imap_msn_reserve(&msn, 3);
    for (size_t i = 0; i < 3; i++)
      imap_msn_set(&msn, i, &e[i]);

    imap_msn_shrink(&msn, 3);
    TEST_CHECK(imap_msn_highest(&msn) == 0);

    // The server may send the last message first
    imap_msn_set(&msn, 2, &e[2]);
    TEST_CHECK(imap_msn_highest(&msn) == 3);
    TEST_CHECK(imap_msn_get(&msn, 0) == NULL);
    TEST_CHECK(imap_msn_get(&msn, 1) == NULL);
    TEST_CHECK(imap_msn_get(&msn, 2) == &e[2]);
    imap_msn_free(&msn);
  }

  TEST_CASE("the other entries stay");
  {
    struct MSNArray msn = ARRAY_HEAD_INITIALIZER;
    for (size_t i = 0; i < 3; i++)
      imap_msn_set(&msn, i, &e[i]);

    imap_msn_shrink(&msn, 1);
    TEST_CHECK(imap_msn_highest(&msn) == 2);
    TEST_CHECK(imap_msn_get(&msn, 0) == &e[0]);
    TEST_CHECK(imap_msn_get(&msn, 1) == &e[1]);
    imap_msn_free(&msn);
  }

  TEST_CASE("more than there are");
  {
    struct MSNArray msn = ARRAY_HEAD_INITIALIZER;
    imap_msn_shrink(&msn, 1);
    TEST_CHECK(imap_msn_highest(&msn) == 0);

    imap_msn_set(&msn, 0, &e[0]);
    imap_msn_shrink(&msn, 5);
    TEST_CHECK(imap_msn_highest(&msn) == 0);
    imap_msn_free(&msn);
  }
}
