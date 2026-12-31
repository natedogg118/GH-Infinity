// ps5_title - what other files use of ps5_title.cpp.
#pragma once

namespace ghwor::ps5 {

/** One line to /app0/boot.txt and to klog. Safe before main. */
void Breadcrumb(const char* line);
/** What the game did last (src/problem_notes.h), to boot.txt. Safe in a signal handler. */
void WriteActivity();
/** Sets the NAME=value lines of a file as environment variables. `replace`: also those that are set already. */
void ReadEnvFile(const char* path, bool replace);

}  // namespace ghwor::ps5
