// Accounts module lifecycle, called by the app (see ui/src/accounts/).
#pragma once

namespace shiba::ui {

void initAccounts();            // after ui::init, before the event loop
void accountsOnWindowHidden();  // main window hidden to the tray: flush leaderboards
void accountsOnQuit();          // quit requested: final flush
void shutdownAccounts();        // before ui::shutdown(): joins worker threads

}  // namespace shiba::ui
