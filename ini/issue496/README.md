# Hero icons

Apply `Object.patch` to the mod's `Data/INI` directory with `git apply` after installing an engine
with `OnlyVisibleToAllies` and `IgnoreMousePicking`. Older engines reject the new keys.

* The patch changes the 21 `ModuleTag_MyAwesomeIcon01` draw modules in 19 object files.
* The icons stay upright when the unit tilts.
* The owner, allies and observers see the icons. Enemies do not.
* Clicks pass through the icons.
