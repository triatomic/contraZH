# Money transfer plane fly-off

Apply the three patches to the mod's `Data/INI` directory with `git apply` after installing an
engine built from this PR. Older engines stop at `FlyOffTime` and `SET_FLYOFF` while loading.

* `SUPERWEAPON_MoneyTransferUSA`, `SUPERWEAPON_MoneyTransferChina` and `SUPERWEAPON_MoneyTransferGLA` use `FlyOffTime = 5000`.
* `CargoPlaneFlyOffLocomotor` is a copy of `B52Locomotor` that climbs at up to 90 per second with its nose raised.
* The USA, China and GLA immortal cargo planes use it as `SET_FLYOFF`.

Other powers that use these planes keep their normal exit until their OCL sets `FlyOffTime`.
