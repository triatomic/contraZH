## Infantry Helix command layout

The Infantry Helix transport layout places Attack Move in slot 16 while other Helix command sets use slot 15. Use the same slot across layouts so a mixed selection has one Attack Move button. All ten passenger slots, Combat Drop, Guard and Stop keep their current assignments. This is a one-line Contra data change.

Apply git apply /path/to/data.patch from the extracted Contra data root containing data/ini/commandset.ini with LF line endings. Repack the changed file at the same path. Use git apply -R with the same patch to revert.
