/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SHELL_COMMANDS_H
#define SHELL_COMMANDS_H

#include "common.h"

void shell_command(int argc, char **argv);
const char *built(void);

#endif
