#include "PreRTS.h"
#include "GameClient/CombatStatusRow.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BuffEffectHelper.h"
#include "GameLogic/Module/FlammableUpdate.h"
#include "GameLogic/Module/PoisonedBehavior.h"
#include "GameLogic/Module/StatusDamageHelper.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/TempWeaponBonusHelper.h"

namespace
{
struct StatusPresentation
{
	const char *key;
	const char *name;
	const char *icon;
	const char *detail;
	Int disposition;
	UnsignedInt level;
};

const StatusPresentation STATUS_PRESENTATION[] =
{
	{ "HORDE", "Horde", "SSNationalism", "Nearby infantry provide the horde bonus.", 1, 0 },
	{ "CONTINUOUS_FIRE_MEAN", "Firing acceleration", "SSAutoLoader", "Sustained firing increases the weapon's rate of fire.", 1, 0 },
	{ "CONTINUOUS_FIRE_FAST", "Firing acceleration", "SSAutoLoader", "Sustained firing increases the weapon's rate of fire.", 1, 0 },
	{ "NATIONALISM", "Nationalism", "SSNationalism", "Improved horde performance from nationalism.", 1, 0 },
	{ "DRONE_SPOTTING", "Drone spotting", "SSSpySat", "A spotting drone assists this weapon.", 1, 0 },
	{ "DEMORALIZED_OBSOLETE", "Demoralized", "SUDemoralize", "Demoralization reduces combat performance.", -1, 0 },
	{ "DEMORALIZED", "Demoralized", "SUDemoralize", "Demoralization reduces combat performance.", -1, 0 },
	{ "ENTHUSIASTIC", "Propaganda", "SNPropSpeaker", "This unit is under a propaganda effect.", 1, 0 },
	{ "SUBLIMINAL", "Enhanced propaganda", "SNTCProp", "An upgraded propaganda aura adds a further weapon damage bonus.", 1, 0 },
	{ "FANATICISM", "Fanaticism", "SSFanaticism", "Improved horde performance from fanaticism.", 1, 0 },
	{ "TARGET_FAERIE_FIRE", "Target marked", "SSSeekDestroy", "This unit has been marked for enemy weapons.", -1, 0 },
	{ "BATTLEPLAN_BOMBARDMENT", "Bombardment plan", "SSBombardment", "Bombardment battle plan is applied.", 1, 0 },
	{ "BATTLEPLAN_BOMBARDMENT_TWO", "Bombardment plan", "SSBombardment", "Bombardment battle plan is applied.", 1, 2 },
	{ "BATTLEPLAN_HOLDTHELINE", "Hold the line", "SSHoldLine", "Hold the line battle plan is applied.", 1, 0 },
	{ "BATTLEPLAN_HOLDTHELINE_TWO", "Hold the line", "SSHoldLine", "Hold the line battle plan is applied.", 1, 2 },
	{ "BATTLEPLAN_SEARCHANDDESTROY", "Search and destroy", "SSSeekDestroy", "Search and destroy battle plan is applied.", 1, 0 },
	{ "BATTLEPLAN_SEARCHANDDESTROY_TWO", "Search and destroy", "SSSeekDestroy", "Search and destroy battle plan is applied.", 1, 2 },
	{ "FRENZY_ONE", "Frenzy", "SNFrenzy03", "Temporary combat enhancement.", 1, 1 },
	{ "FRENZY_TWO", "Frenzy", "SNFrenzy03", "Temporary combat enhancement.", 1, 2 },
	{ "FRENZY_THREE", "Frenzy", "SNFrenzy03", "Temporary combat enhancement.", 1, 3 },
	{ "FRENZY_FOUR", "Frenzy", "SNFrenzy03", "Temporary combat enhancement.", 1, 4 },
	{ "FRENZY_FIVE", "Frenzy", "SNFrenzy03", "Temporary combat enhancement.", 1, 5 },
	{ "DEMORALIZED_ONE", "Demoralized", "SUDemoralize", "Demoralization reduces combat performance.", -1, 1 },
	{ "DEMORALIZED_TWO", "Demoralized", "SUDemoralize", "Demoralization reduces combat performance.", -1, 2 },
	{ "DEMORALIZED_THREE", "Demoralized", "SUDemoralize", "Demoralization reduces combat performance.", -1, 3 },
	{ "TARGET_PAINT_ONE", "Target marked", "SSSeekDestroy", "This unit has been marked for enemy weapons.", -1, 1 },
	{ "TARGET_PAINT_TWO", "Target marked", "SSSeekDestroy", "This unit has been marked for enemy weapons.", -1, 2 },
	{ "TARGET_PAINT_THREE", "Target marked", "SSSeekDestroy", "This unit has been marked for enemy weapons.", -1, 3 },
	{ "CRYO_ONE", "Cryogenic slow", "SASaturnStun", "Cryogenic effects reduce this unit's performance.", -1, 1 },
	{ "CRYO_TWO", "Cryogenic slow", "SASaturnStun", "Cryogenic effects reduce this unit's performance.", -1, 2 },
	{ "CRYO_THREE", "Cryogenic slow", "SASaturnStun", "Cryogenic effects reduce this unit's performance.", -1, 3 },
	{ "DISABLED_HACKED", "Hacked", "SSVehicleHack", "Enemy hacking disables this unit.", -1, 0 },
	{ "DISABLED_EMP", "EMP", "SSEMP", "Electromagnetic disruption disables this unit.", -1, 0 },
	{ "DISABLED_PARALYZED", "Paralyzed", "SASaturnStun", "The unit is temporarily unable to act.", -1, 0 },
	{ "DISABLED_AWESTRUCK", "Awestruck", "SASaturnStun", "The unit is temporarily unable to act.", -1, 0 },
	{ "DISABLED_BRAINWASHED", "Mind controlled", "SSBLCapture", "Control of this unit is disrupted.", -1, 0 },
	{ "DISABLED_SUBDUED", "Subdued", "SASaturnStun", "The unit is temporarily unable to act.", -1, 0 },
	{ "DISABLED_CHRONO", "Chrono disruption", "SATeleport", "A chrono effect suspends this unit.", -1, 0 },
	{ "DISABLED_FROZEN", "Frozen", "SASaturnStun", "Cryogenic effects reduce this unit's performance.", -1, 0 },
	{ "Poison", "Poisoned", "SSFireToxin", "Poison continues to damage this unit.", -1, 0 },
	{ "Burning", "Burning", "SSBlackNapalm", "Fire continues to damage this unit.", -1, 0 },
	{ "Stealth", "Stealth", "SUcamo", "The unit is concealed unless detected.", 1, 0 },
	{ "Detected", "Detected", "SUcamo", "Stealth detection reveals this unit.", -1, 0 },
	{ "SupW_BuffForceShieldOne", "Force-field slow", "SAActivateShield", "The force field restricts movement.", -1, 0 },
	{ "SupW_BuffCryoBombSlow", "Cryogenic slow", "SASaturnStun", "Cryogenic effects reduce this unit's performance.", -1, 0 },
	{ "AFLAME", "Burning", "SSBlackNapalm", "Fire continues to damage this unit.", -1, 0 },
	{ "POISONED", "Poisoned", "SSFireToxin", "Poison continues to damage this unit.", -1, 0 },
};
}

void CombatStatusRow::clear()
{
    m_selection.clear();
    m_visible.clear();
    m_active.clear();
    m_frame = ~0u;
    m_hover = -1;
    if (m_text && TheDisplayStringManager)
    {
        TheDisplayStringManager->freeDisplayString(m_text);
    }
    m_text = nullptr;
}

void CombatStatusRow::add(const char *key, unsigned int expiry)
{
    if (!key)
    {
        return;
    }
    for (int i = 0; i < (int)ARRAY_SIZE(STATUS_PRESENTATION); ++i)
    {
        const StatusPresentation &item = STATUS_PRESENTATION[i];
        if (strcmp(item.key, key) != 0)
        {
            continue;
        }
        for (size_t j = 0; j < m_active.size(); ++j)
        {
            Icon &existing = m_active[j];
            const StatusPresentation &old = STATUS_PRESENTATION[existing.entry];
            if (old.disposition == item.disposition && strcmp(old.name, item.name) == 0)
            {
                if (expiry && (!existing.expiry || expiry < existing.expiry))
                {
                    existing.expiry = expiry;
                }
                if (item.level > old.level)
                {
                    existing.entry = i;
                }
                return;
            }
        }
        Icon icon = {i, expiry, 0, false};
        m_active.push_back(icon);
        return;
    }
}

void CombatStatusRow::collect(Object *obj, unsigned int now)
{
    const BuffEffectHelper *buffs = obj->getBuffEffectHelper();
    if (buffs)
    {
        const std::vector<BuffEffectTracker> &effects = buffs->getActiveEffects();
        for (size_t i = 0; i < effects.size(); ++i)
        {
            const BuffEffectTracker &effect = effects[i];
            if (effect.m_isActive && effect.m_template && effect.m_frameToRemove > now)
            {
                add(effect.m_template->getName().str(), effect.m_frameToRemove == FOREVER ? 0 : effect.m_frameToRemove);
            }
        }
    }
    for (int i = 0; i < DISABLED_COUNT; ++i)
    {
        const DisabledType type = (DisabledType)i;
        if (obj->isDisabledByType(type))
        {
            const unsigned int expiry = obj->getDisabledUntil(type);
            add(DisabledMaskType::getNameFromSingleBit(i), expiry == FOREVER ? 0 : expiry);
        }
    }
    const TempWeaponBonusHelper *temp = obj->getTempWeaponBonusHelper();
    const WeaponBonusConditionFlags bonuses = obj->getWeaponBonusCondition();
    const WeaponBonusConditionFlags against = obj->getWeaponBonusConditionAgainst();
    for (int i = 0; i < WEAPONBONUSCONDITION_COUNT; ++i)
    {
        if (bonuses.test(i) || against.test(i))
        {
            const unsigned int expiry = temp && temp->getBonus() == i ? temp->getExpiryFrame() : 0;
            add(WeaponBonusConditionFlags::getNameFromSingleBit(i), expiry == FOREVER ? 0 : expiry);
        }
    }
    const StatusDamageHelper *damage = obj->getStatusDamageHelper();
    if (damage && damage->getExpiryFrame() > now && damage->getStatus() != OBJECT_STATUS_NONE && obj->testStatus(damage->getStatus()))
    {
        add(ObjectStatusMaskType::getNameFromSingleBit(damage->getStatus()), damage->getExpiryFrame());
    }
    const PoisonedBehavior *poison = static_cast<const PoisonedBehavior *>(obj->findUpdateModule(NAMEKEY("PoisonedBehavior")));
    if (poison && poison->getPoisonExpiryFrame() > now)
    {
        add("Poison", poison->getPoisonExpiryFrame());
    }
    if (obj->testStatus(OBJECT_STATUS_AFLAME))
    {
        const FlammableUpdate *fire = static_cast<const FlammableUpdate *>(obj->findUpdateModule(NAMEKEY("FlammableUpdate")));
        add("Burning", fire ? fire->getFlameExpiryFrame() : 0);
    }
    const StealthUpdate *stealth = obj->getStealth();
    if (obj->testStatus(OBJECT_STATUS_STEALTHED))
    {
        add("Stealth", stealth ? stealth->getTemporaryStealthExpiry() : 0);
    }
    if (obj->testStatus(OBJECT_STATUS_DETECTED))
    {
        add("Detected", stealth ? stealth->getDetectionExpiry() : 0);
    }
}

void CombatStatusRow::draw(InGameUI *ui)
{
    if (!ui->getInputEnabled() || ui->isQuitMenuVisible() || (TheShell && TheShell->isShellActive()) ||
        !TheWindowManager || !TheControlBar || !ThePlayerList || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
    {
        clear();
        return;
    }
    const NameKeyType moneyID = TheNameKeyGenerator->nameToKey("ControlBar.wnd:MoneyDisplay");
    GameWindow *money = TheWindowManager->winGetWindowFromId(nullptr, moneyID);
    if (!money || money->winIsHidden())
    {
        clear();
        return;
    }
    Drawable *focus = TheControlBar->getSmartSelectionFocusDrawable();
    const DrawableList *selected = ui->getAllSelectedDrawables();
    std::vector<ObjectID> ids;
    for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
    {
        Object *obj = (*it)->getObject();
        if ((!focus || *it == focus) && obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == ThePlayerList->getLocalPlayer())
        {
            ids.push_back(obj->getID());
        }
    }
    const unsigned int now = TheGameLogic->getFrame();
    const unsigned int wall = timeGetTime();
    if (m_selection != ids)
    {
        m_visible.clear();
        m_selection.swap(ids);
        m_frame = ~0u;
        m_hover = -1;
    }
    if (m_frame != now)
    {
        m_frame = now;
        m_active.clear();
        for (size_t i = 0; i < m_selection.size(); ++i)
        {
            Object *obj = TheGameLogic->findObjectByID(m_selection[i]);
            if (obj)
            {
                collect(obj, now);
            }
        }
        for (size_t i = 0; i < m_visible.size(); ++i)
        {
            if (!m_visible[i].fading)
            {
                m_visible[i].fading = true;
                m_visible[i].fadeStart = wall;
            }
        }
        for (size_t i = 0; i < m_active.size(); ++i)
        {
            size_t j = 0;
            while (j < m_visible.size() && m_visible[j].entry != m_active[i].entry)
            {
                ++j;
            }
            if (j == m_visible.size())
            {
                m_visible.push_back(m_active[i]);
            }
            else
            {
                m_visible[j] = m_active[i];
            }
        }
    }
    for (size_t i = m_visible.size(); i > 0; --i)
    {
        if (m_visible[i - 1].fading && wall - m_visible[i - 1].fadeStart >= 180)
        {
            m_visible.erase(m_visible.begin() + i - 1);
        }
    }
    if (m_visible.empty())
    {
        m_hover = -1;
        return;
    }
    int x, y, w, h;
    money->winGetScreenPosition(&x, &y);
    money->winGetSize(&w, &h);
    const Real scale = TheDisplay->getHeight() / 900.0f;
    const int size = MAX(16, (int)(28 * scale));
    const int step = size + MAX(2, (int)(3 * scale));
    const int columns = MAX(1, MIN((int)m_visible.size(), TheDisplay->getWidth() / step));
    const int left = MAX(0, MIN(TheDisplay->getWidth() - columns * step, x + w / 2 - columns * step / 2));
    y -= MAX(4, (int)(16 * scale)) + size;
    const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
    int hover = -1, hoverY = 0;
    for (size_t i = 0; i < m_visible.size(); ++i)
    {
        const Icon &icon = m_visible[i];
        const StatusPresentation &data = STATUS_PRESENTATION[icon.entry];
        x = left + ((int)i % columns) * step;
        const int top = y - ((int)i / columns) * step;
        const Real t = icon.fading ? MIN(1.0f, (wall - icon.fadeStart) / 180.0f) : 0.0f;
        const unsigned int alpha = (unsigned int)(255 * (1.0f - t * t * (3.0f - 2.0f * t))) << 24;
        const Color rim = alpha | (data.disposition < 0 ? 0xDE6658 : 0x87CF5A);
        const Image *image = TheMappedImageCollection->findImageByName(data.icon);
        const int cx = x + size / 2, cy = top + size / 2;
        TheDisplay->drawImageCircle(nullptr, cx, cy, size / 2, rim);
        TheDisplay->drawImageCircle(image, cx, cy, size / 2 - 2, image ? alpha | 0xFFFFFF : alpha | 0x363C42);
        if (!icon.fading && mouse.x >= x && mouse.x < x + size && mouse.y >= top && mouse.y < top + size)
        {
            hover = (int)i;
            hoverY = top;
        }
    }
    const int hoveredEntry = hover >= 0 ? m_visible[hover].entry : -1;
    if (m_hover != hoveredEntry)
    {
        m_hover = hoveredEntry;
        m_hoverSince = wall;
    }
    if (hover < 0 || wall - m_hoverSince < 1000)
    {
        return;
    }
    if (!m_text)
    {
        m_text = TheDisplayStringManager->newDisplayString();
        m_text->setFont(TheWindowManager->winFindFont("Tahoma", MAX(10, (int)(12 * scale)), TRUE));
    }
    const Icon &icon = m_visible[hover];
    const StatusPresentation &data = STATUS_PRESENTATION[icon.entry];
    UnicodeString text;
    if (icon.expiry && icon.expiry > now && icon.expiry != FOREVER)
    {
        text.format(L"%hs  %.1f s\n%hs", data.name, (icon.expiry - now) / (Real)LOGICFRAMES_PER_SECOND, data.detail);
    }
    else
    {
        text.format(L"%hs\n%hs", data.name, data.detail);
    }
    m_text->setText(text);
    m_text->getSize(&w, &h);
    x = MAX(4, MIN(mouse.x - w / 2, TheDisplay->getWidth() - w - 4));
    y = MAX(4, hoverY - h - 9);
    TheDisplay->drawFillRect(x - 4, y - 3, w + 8, h + 6, 0xF0242525);
    m_text->draw(x, y, 0xFFFFFFFF, 0xFF101010);
}
