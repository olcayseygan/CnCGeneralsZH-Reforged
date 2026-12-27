/*
** Which of the art's textures hold lights: the night sheets of buildings, whose lit windows are bright
** paint, and the small lamp sheets.  The answer goes by the file's name, since nothing in a W3D says it.
** Header only, so test_ffshader runs it without a device.
**
** Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
*/

#ifndef SELFLIT_H
#define SELFLIT_H

#include <string.h>

enum SelfLitKind
{
	SELF_LIT_NONE = 0,
	// Lights only in a pass drawn without the sun, black but for its windows.  Every night sheet EA
	// shipped has such a pass; one a mod draws in the sun's light alone is a painted wall and gives none.
	SELF_LIT_NIGHT_SHEET = 1,
	SELF_LIT_LAMP = 2		// a light in any pass
};

inline SelfLitKind SelfLit_Kind_Of_Texture(const char * file_name)
{
	const size_t LONGEST_NAME = 63;
	const size_t LONGEST_NIGHT_SUFFIX = 4;	// _dsng: damaged, snow, night, garrisoned
	static const char * const LAMP_SHEETS[] = { "pmyelolite", "pmbluelite" };
	// Bright all over at night too: flags, rubble, the skies ("ts...", _n is north), a wreck, the subway
	// and bare metal.
	static const char * const PAINT_ANYWHERE[] = { "flag", "rubble" };
	static const char * const PAINT_AT_FRONT[] = { "ts", "cbsovrdio_dng", "cbnsubst_", "ntdarkmetal" };

	char stem[LONGEST_NAME + 1];
	size_t length = 0;
	for (const char * letter = file_name; *letter != '\0' && *letter != '.'; ++letter) {
		if (length == LONGEST_NAME) {
			return SELF_LIT_NONE;
		}
		stem[length++] = (*letter >= 'A' && *letter <= 'Z') ? static_cast<char>(*letter + ('a' - 'A')) : *letter;
	}
	stem[length] = '\0';

	// A rebuilt model's sheet keeps the original's name with _r behind it.
	if (length > 2 && strcmp(stem + length - 2, "_r") == 0) {
		stem[length - 2] = '\0';
	}
	for (const char * lamp : LAMP_SHEETS) {
		if (strcmp(stem, lamp) == 0) {
			return SELF_LIT_LAMP;
		}
	}

	const char * const underscore = strrchr(stem, '_');
	if (underscore == NULL) {
		return SELF_LIT_NONE;
	}
	const char * const suffix = underscore + 1;
	if (strchr(suffix, 'n') == NULL || strlen(suffix) > LONGEST_NIGHT_SUFFIX
			|| strspn(suffix, "dsgn") != strlen(suffix)) {
		return SELF_LIT_NONE;
	}
	for (const char * paint : PAINT_ANYWHERE) {
		if (strstr(stem, paint) != NULL) {
			return SELF_LIT_NONE;
		}
	}
	for (const char * paint : PAINT_AT_FRONT) {
		if (strncmp(stem, paint, strlen(paint)) == 0) {
			return SELF_LIT_NONE;
		}
	}
	return SELF_LIT_NIGHT_SHEET;
}

#endif // SELFLIT_H
