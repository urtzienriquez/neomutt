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

#ifndef MUTT_GUI_KEYHELP_H
#define MUTT_GUI_KEYHELP_H

#include <stdbool.h>

struct MuttWindow;
struct NotifyCallback;

void        keyhelp_cleanup     (void);
bool        keyhelp_draw_hints  (struct MuttWindow *win);
const char *keyhelp_set_screen  (const char *screen);
int  keyhelp_key_observer(struct NotifyCallback *nc);

#endif /* MUTT_GUI_KEYHELP_H */
