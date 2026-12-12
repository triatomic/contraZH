#pragma once

#include "Common/GlobalData.h"
#include "GameLogic/GameLogic.h"

inline Bool instantLocalGameMenus()
{
    return TheGameLogic &&
        TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}
