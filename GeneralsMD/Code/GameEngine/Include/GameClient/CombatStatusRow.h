#pragma once
#include "Common/GameType.h"
#include <vector>

class Object;
class InGameUI;
class DisplayString;

class CombatStatusRow
{
public:
    void draw(InGameUI *ui);
    void clear();
private:
    struct Icon
    {
        int entry;
        unsigned int expiry;
        unsigned int fadeStart;
        bool fading;
    };
    void add(const char *key, unsigned int expiry);
    void collect(Object *object, unsigned int now);
    std::vector<Icon> m_active;
    std::vector<Icon> m_visible;
    std::vector<ObjectID> m_selection;
    DisplayString *m_text = nullptr;
    unsigned int m_frame = ~0u;
    int m_hover = -1;
    unsigned int m_hoverSince = 0;
};
