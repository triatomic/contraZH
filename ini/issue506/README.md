# Sell Buildings rule

Apply the four `.ini` patches to the mod's `Data/INI` directory with `git apply` after installing an
engine built from this PR. Older engines stop at `NEEDS_SELL_RULE` and the `*SellBuildings_*` keys while loading.
Apply the two `.wnd` patches to `Window/Menus`.
Apply the two `Maps-*.patch` files to the `Maps` folder.

* `Command_Sell` gets `NEEDS_SELL_RULE`, and buildings get it in slot 17. Buildings with a Disassemble button there keep that button.
* `GameData.ini` allows selling on Easy in campaign and challenge missions, and not on Normal or Hard.
* `Boss_GLAArmsDealerCommandSet` loses the Rocket Truck, and the Scorpion Rocket upgrade takes its slot 10.
* `Slth_GLATunnelNetworkCommandSet` loses the exit buttons in slots 15 and 16, and Camo Netting moves to 15.
* `Command_UpgradeGLATunnelGun` moves to slot 18.
* Every other button from slot 17 moves to slot 18, or to a free slot from 13 to 16 where 18 is taken.
* `GLA06` and `GLA07` allow selling on Normal and Hard too, for the player, the enemy and `PLAYER_SELL_EVERYTHING`. Buildings that the map marks Unsellable still cannot be sold.
* The two Boss EMP towers get `GenericNoButtonsCommandSet`, because they had no command set to hold the button.
* The Skirmish and LAN lobbies get `CheckSellBuildings`. The LAN rules move closer together to fit a fifth row.

Civilian and tech buildings, aircraft carriers, minefields and supply beacons get no sell button.
Buildings that already share a command set with these, such as `Boss_AmericaFireBase` and `MSA_Tech_Firebase`, get it together.

## Strings

| Label | Text |
|---|---|
| `GUI:SellBuildings` | Sell Buildings |
| `TOOLTIP:SellBuildings` | Players can sell their buildings. |
| `GUI:SellBuildingsEnabled` | %ls has enabled Sell Buildings. |
