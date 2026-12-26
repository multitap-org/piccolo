#pragma once

// A crash on Windows leaves a report: which module, the stack with functions
// and lines, in piccolo-debug.RPT next to piccolo-debug.exe (Dr. Mingw's exchndl). Only in
// a build with MULTITAP_DRMINGW (tools/build-windows.sh --drmingw), for
// testing (Andrés, 2026-12-25); in any other this does nothing.

// The first thing the program does: only what crashes after it is reported.
void crash_log_start();
