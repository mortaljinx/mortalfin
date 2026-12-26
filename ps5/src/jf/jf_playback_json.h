/*
 * Reading the server's segment and trickplay answers. Kept apart from jf_playback_features.h because that one is included from
 * prelude.h (global scope), where json-c's forward declaration would clash with the copy jf_seerr.hpp pulls in inside the app namespace.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <string>

#include "jf_playback_features.h"

struct json_object;

namespace jfp
{

bool parseMediaSegment(json_object *response, const char *type, Segment *out);
bool parseTrickplayInfo(json_object *item, const std::string &mediaSourceId, TrickplayInfo *out);
bool parseTrickplayResponse(json_object *response, const std::string &itemId,
	const std::string &mediaSourceId, TrickplayInfo *out);

}
