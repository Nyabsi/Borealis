# Contributing to Borealis

Borealis is firmware. Every change ends up running on hardware that people own and wear, and a mistake can stop a device from tracking, mishandle its battery or leave it unusable until it is reflashed. Contributions are held to that standard. Read this page in full before you open a pull request; pull requests that do not follow it are closed.

## Reporting a problem

If something does not work, open an issue and attach your logs. Describe what happened as well as you can, or give the steps that make it happen again, so that we can help you without guessing.

## Before you start

Open an issue and tell us what you want to change and why. A change that works on your device can break another one.

## A patch is a commitment

Once your change is merged, you look after it: questions, the bugs it causes, and keeping it working. Do not send code you are not prepared to maintain.

## Sign your commits

Every commit needs a sign-off line:

```
Signed-off-by: Your Name <you@example.org>
```

`git commit -s` adds it. It means you wrote the change, or have the right to contribute it, under this project's licence. See the [Developer's Certificate of Origin](https://developercertificate.org/). Commits without it are not merged.

You may sign off under a pseudonym, but the address must be one where you can be reached: it has to be linked to your GitHub account, and it has to stay active. Sign-offs from anonymous or no-reply addresses, such as GitHub's `users.noreply.github.com`, are not accepted.

## No slop

Use whatever tools help you, but do not send work you have not understood and tested yourself. We follow the [Linux kernel's rule](https://docs.kernel.org/process/generated-content.html):

> You are expected to understand and to be able to defend everything you submit. If you are unable to do so, then do not submit the resulting changes.

Write the pull request description yourself. A pull request with an AI-written description is closed immediately.

The same goes for issues. An issue that reads as AI-generated is closed at the reviewer's discretion, and that decision is final.

## Test on a real device

Code that has not been run on real hardware is not accepted. Compiling is not testing. Tell us which device you tested on and what you tried.

## Commits

One change per commit, with a one-line message:

```
fix: stop the LED blinking while the battery is full
```

If one line is not enough to say what the commit does, split it into smaller commits.

## Code style

Run `make format` before you commit; it takes care of the layout. The snippets below show the rest.

**Top of every file.** Add your name when you change a file:

```c
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	First Author <first@example.org>
 *	Your Name <you@example.org>
 */
```

**Headers**

```c
#ifndef WIDGET_H
#define WIDGET_H

#include "common.h"

void widget_start(void);
bool widget_set(uint8_t id, uint16_t level);

#endif
```

**Macros**

```c
#define WIDGETS 4
#define WAKE_MS 20 /* the chip ignores requests sooner than this */
#define LEVEL_MV(level) ((level) * 125u / 100)

/* clang-format off */
#define SWAP(a, b)               \
        do {                     \
                uint8_t t = (a); \
                (a) = (b);       \
                (b) = t;         \
        } while (0)
/* clang-format on */
```

The backslashes of a macro stay in one column. Indent its lines with spaces and switch the formatter off around it, so that it stays that way.

**Function names.** The first two are called from other files, so they carry the name of their file, `widget.c`. The third is not:

```c
void widget_start(void);
bool widget_set(uint8_t id, uint16_t level);

static bool known(uint8_t id);
```

**Braces**

```c
bool widget_set(uint8_t id, uint16_t level)
{
	if (!known(id))
		return false;

	if (level > LEVEL_MOST) {
		debug_log("Widget: level %u is too high\n", level);
		level = LEVEL_MOST;
	} else
		widgets[id].on = true;

	for (int i = 0; i < WIDGETS; i++)
		widgets[i].changed = i == id;

	widgets[id].level = level;
	return true;
}
```

**Switch**

```c
void widget_event(uint8_t what)
{
	switch (what) {
	case WIDGET_ON:
		wake();
		break;
	case WIDGET_OFF:
		rest();
		break;
	default:
		break;
	}
}
```

**Enums and structs**

```c
enum {
	WIDGET_OFF,
	WIDGET_ON
};

struct widget {
	uint16_t level;
	bool on, changed;
};

static struct widget widgets[WIDGETS];
```

**Comments.** After the thing they explain, or inside the function at the step they explain:

```c
static uint8_t retries; /* since the last answer */

static void wake(void)
{
	pin_set(PIN_WIDGET, true);
	/* it answers nothing until its clock is steady */
	delay_ms(WAKE_MS);
}
```

Never above a function:

```c
/* Wakes the widget. */
static void wake(void)
```

## Licence

Borealis is published under the [Mozilla Public License 2.0](LICENSE), and so is your contribution.
