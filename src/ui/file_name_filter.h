#pragma once

// FILTER's rule (LOAD GAME, FILE MANAGER), with no GUI: `name` has `filter`
// in it, any case (ASCII letters; other characters as they are). An empty
// filter matches everything.
bool file_name_matches(const char* name, const char* filter);
