# Level-up card odds: research

Status: weights chosen and written in `host/survivors_levelup.c` (2026-12-07). Not built or played.

## What we do now

Code: `host/survivors_levelup.c`, `lv_roll` and `lv_rarity`.

- A level up shows 4 cards (`levelup_choices=4`).
- Every card that can still be picked has the same chance. There are no weights.
- Each card shown rolls its tier by chance: common, uncommon or rare. The cards already taken do not set the tier.
- The tier sets the size of the boost: common 1x, uncommon 2x, rare 3x the card's step. Example: Sword Damage is
  +20%, +40% or +60%. This is Brotato's rule (Attack Speed +5 / +10 / +15 / +20% by tier).
- The odds grow with Link's level (Brotato ramps its tiers the same way). See "Tier odds (2026-12-10)" below.
- Legendary is not rolled any more.
- Stat cards show no level. Their card shows the tier's boost ("1x boost", "2x boost", "3x boost"). The pause tip
  shows the total ("In all: +80% sword damage.").
- Weapons have no levels. A weapon card gives the weapon once; after that only stat cards (Count, Damage, Size, Speed,
  Time, Pierce) change it. See "Stat cards" below.
- Roll Charges is always common: +1 a card.

## What other survivor games do

### Vampire Survivors

Source: [Passive items](https://vampire.survivors.wiki/w/Passive_items), [Level up](https://vampire.survivors.wiki/w/Level_up).

Each item has a weight called "rarity". Higher means more often.
The chance of an item is its rarity divided by the sum of the rarities of all items that can be offered.
Choices are drawn without repeats.

| Item | Effect | Rarity |
|---|---|---|
| Spinach | +10% damage (Might) | 100 |
| Armor | +1 armour | 100 |
| Candelabrador | +10% area | 100 |
| Bracer | +10% projectile speed | 100 |
| Spellbinder | +10% duration | 100 |
| Attractorb | pickup range (magnet) | 100 |
| Clover | +10% luck | 100 |
| Hollow Heart | +20% max health | 90 |
| Pummarola | +0.2 health regen | 90 |
| Crown | +8% XP | 70 |
| Stone Mask | +10% gold | 70 |
| Empty Tome | -8% cooldown | 50 |
| Wings | +10% move speed | 50 |
| Duplicator | +1 projectile, max 2 | 50 |
| Skull O'Maniac | +10% enemy strength (curse) | 40 |
| Tirajisú | 1 revive, max 2 | 40 |

Weapons: Whip, Magic Wand, Knife 100; King Bible, Fire Wand 80; Garlic 70.

Other rules:
- The game first tries to offer items you already own. Luck makes this more likely.
- Maxed items are not offered.

### HoloCure

Source: [Level Up (wiki.gg)](https://holocure.wiki.gg/wiki/Level_Up), [Level Up (fandom)](https://holocure.fandom.com/wiki/Level_Up).

Weights go from 1 (rarest) to 4 (most common).

| Stat card | Weight |
|---|---|
| SPD Up (move speed) | 4 |
| Pick Up Range (magnet) | 4 |
| ATK Up (damage) | 3 |
| Crit Up | 3 |
| Max HP Up | 2 |
| Haste Up (attack speed) | 2 |

Other rules:
- All main weapons have weight 3.
- The game makes separate lists for owned and new weapons and items.
- After a reroll, the cards just shown get a lower weight until the next level up.
- Fandom wiki gives category odds: skill 7/20, weapon 7/20, item 5/20, stat 1/20. wiki.gg does not confirm this.

### Megabonk

Source: [megabonkinfo.org Luck](https://www.megabonkinfo.org/player-stats/luck), [Steam guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3588811651), [Agility Tome](https://megabonk.org/database/tomes/agility-tome).

- Rarity weights from fan datamining (not from the developers): Common 70, Rare 15, Epic 6, Legendary 1.5.
- That is about 75.7% / 16.2% / 6.5% / 1.6%.
- Luck raises the higher tiers. At 100% luck, Legendary is about 4.7%.
- The Agility Tome (move speed, +15% a level) is a default tome. Tier lists call it close to a must-pick.
- Not found: a weight for each tome. The wikis (wiki.gg, fandom) refused automated reads.

### Brotato

Source: [Upgrades](https://brotato.wiki.spellsandguns.com/Upgrades), [Shop](https://brotato.wiki.spellsandguns.com/Shop).

- Rarity grows with level. It is not a flat roll.
- Shop tier formula, used for level ups by level instead of wave:
  - Tier 2: from level 2, +6% a level, max 60%.
  - Tier 3: from level 4, +2% a level, max 25%.
  - Tier 4: from level 8, +0.23% a level, max 8%.
- Fixed levels: level 5 is always Tier 2. Levels 10, 15, 20 are always Tier 3. Level 25 and each 5th level after are Tier 4.
- A higher tier gives a bigger number for the same stat (Speed 3 / 6 / 9 / 12%). It does not give more levels.
- Not found: weights for each stat in a tier.

### Halls of Torment

Source: [Tips for Everyone](https://steamcommunity.com/sharedfiles/filedetails/?id=2984278062), [Celxius traits primer](https://celxiusgaming.com/halls-of-torment/traits/).

- Basic stat traits have the highest "Value" in the pool, so they show most often.
- Ability traits come next. Advanced traits are low.
- Stronger trait ranks only show after a hero level.
- Not found: the numbers.

### Deep Rock Galactic: Survivor, 20 Minutes Till Dawn

- DRG Survivor: luck raises the tier. One tier up is about +50% to the stat. No odds found.
- 20 Minutes Till Dawn: upgrades are trees. A base upgrade unlocks the next ones. No odds found.

## What works (seen in more than one game)

1. **A weight for each card.** Vampire Survivors and HoloCure both do this. Simple stat cards are the most common.
2. **Move speed, damage, magnet and area are common.** HoloCure puts move speed and magnet at the top (4). Vampire Survivors puts damage, area and magnet at the top (100). Vampire Survivors has move speed at 50, so the two games differ on move speed.
3. **"+1 of a thing, max 2" cards are rare.** Vampire Survivors: Duplicator (+1 projectile, max 2) 50, Tirajisú (revive, max 2) 40.
4. **Cooldown and attack speed are rarer.** Vampire Survivors: Empty Tome 50. HoloCure: Haste 2.
5. **Max health is in the middle.** Vampire Survivors 90, HoloCure 2.
6. **Rarity makes the number bigger, not the level count.** Brotato and DRG Survivor do this. Our game gives more levels instead, which is why Roll Charges jumps to max.
7. **Rarity grows over the run.** Brotato ramps with level and has fixed levels. Megabonk's base legendary is only 1.6%. Ours is a flat 3% from level 1.
8. **Owned items come first.** Vampire Survivors and HoloCure both favour weapons you already have.

## Our cards next to the nearest card in another game

Scale: 100 is the most common. HoloCure 1 to 4 is shown as 25 to 100.
"None" means no game had a close match, so a number is still to be picked.

| Our card | Nearest match | Their weight |
|---|---|---|
| Sword Damage | VS Spinach 100, HC ATK 75 | 75 to 100 |
| Power (item damage) | VS Spinach 100 | 100 |
| Sword Reach | VS Candelabrador (area) 100 | 100 |
| Magnet | VS Attractorb 100, HC Pick Up 100 | 100 |
| Pegasus Step (move) | HC SPD 100, VS Wings 50 | 50 to 100 |
| Heart Container | VS Hollow Heart 90, HC Max HP 50 | 50 to 90 |
| Critical Hits | HC Crit 75 | 75 |
| Token Hunter | VS Stone Mask (gold) 70 | 70 |
| Quick Hands (item cooldown) | VS Empty Tome 50 | 50 |
| Sword Speed | HC Haste 50 | 50 |
| Roll Charges (+1, max 2) | VS Duplicator (+1, max 2) 50 | 50 |
| Weapon upgrades | VS weapons 70 to 100, HC 75 | 70 to 100 |
| Hit Protection | none (VS Armor 100 is not the same) | none |
| Executioner, Boss Slayer, Stun | none | none |
| Quick Roll, Roll Speed, Roll Damage, Roll Knockback | none | none |
| Spin Cooldown, Spin Damage | none | none |

Note: a weight of 50 only halves the chance against a 100 card. With about 20 cards in the pool and 4 shown, Roll Charges shows in about 1 of 5 level ups now. At weight 50 against an average near 80, it is about 1 of 8. The bigger fix is point 6: Roll Charges should give +1 for each card, whatever its rarity.

## Chosen for our mod

Each card's `weight` in `ups[]` (`host/survivors_levelup.c`). 100 is the most common.

| Weight | Cards | Why |
|---|---|---|
| 100 | Sword Damage, Power, Sword Reach, Magnet, Pegasus Step, every weapon | VS Spinach, Candelabrador, Attractorb, main weapons 100; HC SPD and Pick Up 4 |
| 90 | Heart Container | VS Hollow Heart 90 |
| 75 | Critical Hits | HC Crit 3 of 4 |
| 70 | Token Hunter | VS Stone Mask (gold) 70 |
| 70 | Executioner, Boss Slayer, Stun, Hit Protection, Roll Speed, Roll Damage, Roll Knockback, Spin Damage | No match. Each helps only one case, so the "niche" tier of VS (Crown, Stone Mask 70) |
| 50 | Sword Speed, Quick Hands, Quick Roll, Spin Cooldown | VS Empty Tome (cooldown) 50; HC Haste 2 of 4 |
| 50 | Roll Charges | VS Duplicator (+1, max 2) 50 |

Other changes:
- Rarity: replaced on 2026-12-10 by "Tier odds" below. Before, 865 / 100 / 30 / 5 of 1000 (2026-12-09), and before
  that 140 / 30 / 12 / 3 of 185 (Megabonk's).

## Tier odds (2026-12-10)

The user: "all cards should be on a probability ... level 1 is say +5% level 2 is +10% and level 3 is +15%. level 1 is
common, 2 uncommon, 3 rare."

What other games do (read 2026-12-10):

- Brotato ([Upgrades](https://brotato.wiki.spellsandguns.com/Upgrades)): 4 tiers. A higher tier gives a bigger number
  for the same stat: Max HP +3 / +6 / +9 / +12, Attack Speed +5 / +10 / +15 / +20%. The tier chance grows with the
  player's level and Luck ([Shop](https://brotato.wiki.spellsandguns.com/Shop): tier 2 from wave 2, +6% a wave, max 60%;
  tier 3 from wave 4, +2% a wave, max 25%).
- Megabonk ([gurugamer guide](https://gurugamer.com/pc-console/megabonk-complete-weapon-and-tome-upgrades-guide-25658)):
  "Rarity affects the size of the stat improvement via a multiplier factor": Common 1x, Uncommon 1.2x, Rare 1.4x,
  Epic 1.6x, Legendary 2x. Luck raises the chance of the better rarities.

Our rule (`lv_rarity_odds` and `lv_rarity` in `host/survivors_levelup.c`), per card, of 1000:

| Link's level | Common | Uncommon | Rare |
|---|---|---|---|
| 1 | 82% | 15% | 3% |
| 5 | 70% | 23% | 7% |
| 10 | 55% | 33% | 12% |
| 16 | 37% | 45% | 18% |
| 18 and up | 35% | 45% | 20% |

- Uncommon: 15% at level 1, +2% a level, max 45%. Rare: 3% at level 1, +1% a level, max 20%.
- Boost size: common 1x, uncommon 2x, rare 3x the card's step (the user's +5 / +10 / +15% example; Brotato's ratio).
- A tier that would go past the card's top drops to the next lower tier.
- The top of each stat card is the same as before (5 steps, `max` where set). A rare card takes 3 of them.
- Not built or played.
- Roll Charges is always Common, so a card gives +1, as Duplicator does.
- A chest's new weapon has no rarity (2026-12-07, the user): its card shows no rarity name (`lv_rarity`: rarity -1;
  `draw_survivors_levels` leaves the name out for rarity -1). When Link owns every weapon, a chest offers level-up
  cards, and those still roll a rarity.
- Pegasus Step is 100, as HoloCure has it and as you asked. Vampire Survivors has it at 50.

## Stat cards (2026-12-10, compiled, not built or played)

The user: no levels for items. Each item gets separate stat cards, small steps, and uncommon and rare are only a
little bigger than common.

- Draw weight: each weapon stat card has 35% of the item's weight, and a Count card has 10% (the user: one more shot is
  about double the damage, so Count is the least common card).
- A Count card is shown as Legendary and gives +1. The user: Count is already rare, so it is a rare or legendary card.
  The numbers: the general cards a run starts with weigh 1285 in all, and each owned weapon adds about 115 (bombs: 3 x 35
  + 10). With 2 weapons, a card slot is a Count card about 20 / 1515 = 1.3% of the time. A rare tier is rolled 3% of the
  time at level 1 (up to 20%), so a Count card is rarer than a rare: Legendary (no other card rolls Legendary).
- Getting a weapon is one card (no rarity). After that, the weapon has one card for each stat it has
  (`ws_mask` in `host/survivors_levelup.c`). Each stat card can be taken 4 times. A count card can be taken until the
  count reaches the weapon's `count_max` (`ups[]`; Nayru's Love: 4 cards).
- The tier multiplies the step: common 1, uncommon 1.2, rare 1.5. A whole step (one more bomb, one more pierce, a heart,
  a roll charge, Din's Second Wave) has no tier: it is always common.
- The card shows the rarity, the icon, the name (for example `Bombs: Damage`) and the step. It shows no level and no
  boost line.

| Stat | Common step | Uncommon | Rare | Most cards |
|---|---|---|---|---|
| Count | +1 | +1 | +1 | `count_max` |
| Damage | +10% | +12% | +15% | 4 |
| Size (blast, range, reach, circle) | +8% | +9.6% | +12% | 4 |
| Speed (used more often) | +8% | +9.6% | +12% | 4 |
| Time (stun, stop, shield) | +10% | +12% | +15% | 4 |
| Pierce (boomerang) | +1 enemy | +1 | +1 | 4 |

| Weapon | Count | Damage | Size | Speed | Time | Pierce |
|---|---|---|---|---|---|---|
| Bombs | yes (to 3) | blast | blast size | yes | | |
| Boomerang | yes (to 3) | yes | throw length | yes | | yes |
| Slingshot | yes (to 4) | yes | range | yes | | |
| Din's Fire | | blast | | yes | | |
| Deku Stick, Fire Arrows | yes (to 4) | yes | circle size | | | |
| Bombchus | yes (to 3) | blast | range | yes | | |
| Megaton Hammer | | yes | reach | yes | | |
| Deku Nuts | | yes | reach | yes | stun | |
| Light Arrows | yes (to 4) | yes | | yes | | |
| Nayru's Love | strength +1/4 heart (4) | | | yes | shield time | |
| Hookshot | yes (to 5) | yes | reach | yes | | |
| Fairy Bow | | yes | range | yes | | |
| Ice Arrows | yes (to 4) | yes | | yes | stop | |

Blast damage: bombs, bombchus and Din's Fire hurt with the game's own blast, and the host cannot tell which item hit.
So their damage cards add to one multiplier for all three (`survivors_blast_cards`).

Balance (Bombs as the example): four common cards of each stat give +40% damage, +32% size and +32% speed; four rare
cards give +60%, +48% and +48%; Count cards give +2 bombs.

The general stat cards (Power, Critical Hits, Roll Speed and the others) keep their steps. Their tier multiplies the step
by the same 1, 1.2 or 1.5 (Power: +15%, +18%, +22.5%).

The pause tips show a weapon's numbers now, with no "Level n/m". The HUD item row shows how many stat cards were taken for
the item (no number when none).
