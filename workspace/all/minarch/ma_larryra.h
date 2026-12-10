// Larry Boy Advanced: what the game's achievements screen adds.
//
// LarryRA_comments shows an achievement's comments from RetroAchievements
// (larry-sync reads them, with the web API key in retroachievements.txt).
// LarryRA_contract shows the RomM TV contract running on the game being
// played, refreshing it meanwhile. LarryRA_hasContract says whether there is
// one, from what was last seen.
#ifndef MA_LARRYRA_H
#define MA_LARRYRA_H

#include <stdint.h>

void LarryRA_comments(uint32_t achievement_id, const char* title);
int LarryRA_hasContract(void);
void LarryRA_contract(void);

#endif
