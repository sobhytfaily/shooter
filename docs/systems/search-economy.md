# Money and shop in Search and Destroy

Counter-Strike 2 rules, only in this mode. Everything is decided by the server; a client only asks.

| Where | What |
|---|---|
| `Search/SearchShop.*` | all prices, rewards and times, the list of goods, what is taken off the maps |
| `Search/SearchMoney.*` | the server's books: accounts, pay, orders, what survivors keep, the bots' shopping |
| `Search/SearchHands.*` | gives, takes, swaps and counts things in somebody's hands |
| `Search/PlayerPurse.*` | component on the player controller: own money and the mates' (owner only), orders, opens the menu |
| `HUD/BuyMenu.*` | the panel; `HUD/MatchHudMoney.cpp`: money over the gun block, "B BUY", the line after a round |
| `Dev/EconomyTest.cpp` | `eco.Buy`, `eco.Back`, `eco.Money`, `eco.Look`, `eco.Map`, `eco.Menu`, `eco.Plant` (not in Shipping) |

- Start 800, most 16,000. Win 3,250, by bomb or defuse 3,500. Loss 1,400 to 3,400, one step (500) up per loss, one down per win. Planted and lost +800. Attackers alive when time runs out: nothing.
- Buying: the whole countdown (15 s, `PrepareSeconds`) and the first 20 s, within 11 m of the own spawn. What was bought can be given back until then, at the full price.
- An order that comes while hands are busy waits up to 1.5 s. Money leaves the account only in the moment the thing is in the hand, so nothing can be lost or doubled.
- Best of 12: sides switch after 6 rounds, the first to 7 wins. At 6 to 6 one last round decides, with full money (16,000) for everybody. For tests: `-SearchWins= -SearchHalf= -SearchTime=`.
- Bots make room for a joining player only between rounds (`MayBotsLeave`).
- Survivors keep guns, grenades and kit; everybody has full magazines and reserve at the start of a round. The sides switch: 800 for all.
- Grenades come only from the shop. One carries 2 HE grenades and two more, smokes or flashbangs in any mix (`SearchShop::MostOf`, `MostTactical`).
- A bought gun wears the buyer's camo and attachments, and keeps them when dropped (`AWeapon::bKeepsLook`).
- Money belongs to the person, not to the seat: whoever leaves and comes back finds the old balance; a newcomer gets what the poorest mate has.
- Racks, ammo cases, grenade boxes and waiting guns are removed by code when a match of this mode begins (`SearchShop::ClearMap`), on every machine. The maps are untouched.
- Bots decide as a team: pistols, save, half or full buy. Look for `[Money]` in the log: a table line per player and round.
- Defusing takes `DefuseSeconds`, with a kit `KitDefuseSeconds`.
