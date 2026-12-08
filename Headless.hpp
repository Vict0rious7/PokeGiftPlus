/*
 * This file is part of PokeGiftPlus.
 * Headless mode (docs/DESIGN.md): the servers with no window, one stdout line per session step.
 * Used by the emulator harness (Linux container), a Raspberry Pi, CI.
 */

#ifndef HEADLESS_HPP
#define HEADLESS_HPP

#include <QStringList>

// Runs until SIGINT/SIGTERM; returns the process exit code.
int runHeadless(const QStringList &arguments);

#endif
