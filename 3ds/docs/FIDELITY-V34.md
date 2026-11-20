# Bottom screen in play (v34)

- Health and magic share a panel that keeps the same position up to 16 hearts. Low health is shown in words as well as with a colored border. Empty hearts now use the correct sprite even when several hearts have been lost.
- The supply row shows rupees, keys, bombs and arrows. The item card names the equipped variant where applicable, shows its remaining stock or charges when available, and shows the assigned use button. Tap the card to cycle items.
- The mini-map has its own area. A hollow square marks the player and a cross marks the exit when its location is known. Pickups and curse tasks have their own rows so both can be read at once. The second row can also show the nearby-secret hint or bag capacity.
- Inventory, Map and Pause have touch targets with physical button labels. Once the full map has opened, the Map target closes it. These shortcuts respect the HUD preference, dialogues and other states that block touch. Physical controls and save format 32 are unchanged.

The release builds as `doi3ds.3dsx`. The 47 host tests pass, including touch hit testing and disabled shortcuts. In Azahar, a dedicated scene was used to check 16 hearts (including partial and empty hearts), magic, stocked resources, the fire rod, the mini-map, and simultaneous curse and pickup messages. The hidden HUD and its pickup notice were also checked in Azahar. Touch input was tested by the host suite; this build was not tested on a physical 3DS.
