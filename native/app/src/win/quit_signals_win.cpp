#include "quit_signals.hpp"

// Windows delivers close requests as window messages; SDL turns them into events.
void watchQuitSignals() {}
