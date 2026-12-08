// What the app module calls. (Proposed public home: shiba/ui/accounts.hpp.)
//
//   ui::initAccounts();            after ui::init() and app().stores are set,
//                                  before the first frame (idempotent; the auth
//                                  gate also calls it lazily on the first frame)
//   ui::accountsOnWindowHidden();  window hidden to the tray / minimised
//                                  (TS visibilitychange -> hidden)
//   ui::accountsOnQuit();          before quitting (TS beforeunload): blocks
//                                  for one leaderboard flush
//   ui::shutdownAccounts();        after the loop, before ui::shutdown()
//
// The deep link is not called directly: publish core::topics::kAuthDeepLink
// with the URL string as payload and this module completes the sign-in.
#pragma once

// The declarations live in the public header.
#include "shiba/ui/accounts.hpp"
