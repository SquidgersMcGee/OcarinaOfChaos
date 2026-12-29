# Shop costs: medallions and tokens

Status: written in `host/survivors_shop.c` (2026-12-07). Not built or played.

## The rule

- Each card has a `price` (`ShopUp.price`). Rank n costs n x price. Vampire Survivors uses the same ramp: a PowerUp's
  base cost is its initial price x (1 + ranks already bought) ([PowerUps](https://vampire.survivors.wiki/w/PowerUps)).
- Before: every medallion card cost 1, 2, 3 and every token card 5, 10, 15. Revive cost the same as Stun.

## What a run pays (from the code)

- Medallions: only for a win (`survivors_level_won`). Normal 2, Heroic 3, Master 5, +1 the first time a difficulty is
  beaten on that level. Each level pays one medallion: Lost Woods Forest, Death Mountain Fire, Zora's Domain Water, Bottom
  of the Well Shadow, Desert Colossus Spirit, Hyrule Field Light.
- First wins of all three difficulties on one level: 3 + 4 + 6 = 13 medallions.
- Tokens: a killed enemy drops one 0.4% of the time (`FOE_TOKEN_CHANCE`), a boss always, 5% of pots (`pot_token`).
- Not measured: tokens per run. No run log yet has a token pickup or a win.
- Ranks are per character (`upgrades[character]`). Vampire Survivors' PowerUps are for every character.

## The scale

1 medallion = 5 tokens = one rank of Vampire Survivors' Might (+5% damage, 200 gold).
Reason: our cheapest card, Shot Damage, is +15% for 2 weapons. Vampire Survivors counts 6 weapons, so that is +5% for all.
That is one Might rank, and it keeps the cheapest card at 1.

Vampire Survivors initial prices, as ranks of Might (200 gold):

| PowerUp | Effect a rank | Price | Ranks of Might |
|---|---|---|---|
| Might | +5% damage | 200 | 1 |
| Max Health | +10% | 200 | 1 |
| Greed | +10% gold | 200 | 1 |
| Magnet | +25% pickup | 300 | 1.5 |
| Area | +5% | 300 | 1.5 |
| Armor | +1 | 600 | 3 |
| Move Speed | +5% | 600 | 3 |
| Luck | +10% (more card choices) | 600 | 3 |
| Cooldown | -2.5%, all weapons | 900 | 4.5 |
| Growth | +3% XP | 900 | 4.5 |
| Reroll | +2 | 1000 | 5 |
| Skip, Banish | +2 | 100 | 0.5 |
| Amount | +1 projectile, all weapons | 5000 | 25 |
| Revival | +1 revive | 10000 | 50 |

HoloCure prices attack speed (Haste, 400) at 1.33 x damage (ATK, 300)
([Upgrade](https://holocure.wiki.gg/wiki/Upgrade)).

Two more rules for our cards:
- **One weapon:** a card for one or two weapons is scaled by how many of Vampire Survivors' 6 weapons it touches.
  +1 seed doubles the slingshot (+100% on 1 weapon). Shot Damage is +15% on 2 (= 30). So +1 seed is about 3 Shot Damage
  ranks: 3.
- **Top price 6** (the payout of a first Master win). Vampire Survivors' 50 x would put Revive at 50 medallions, more
  than all first wins of a level (13) together, for each character.
- **Unlocks** (a new weapon or attack) cost 3, the payout of a first Normal win. Vampire Survivors gives weapons for
  free (achievements). Megabonk sells them for 9 to 14 silver
  ([Megabonk unlocks](https://survivorsdb.com/megabonk/unlocks)).
- **No match:** the cheapest price (1 medallion, 5 tokens) unless the card says otherwise below.

## Medallion cards

| Sage | Card | Ranks | Price | Total | From |
|---|---|---|---|---|---|
| Saria | Extra Seed / Extra Arrow | 3 | 3 | 18 | one weapon x2 |
| Saria | Extra Boomerang / Longshot | 3 | 3 | 18 | one weapon x2 (hookshot: 1 chain to 2) |
| Saria | Shot Damage | no limit | 1 | - | Might |
| Saria | Stun | 3 | 1 | 6 | VS Defang (10 gold): cheapest |
| Saria | Deku Stick | 1 | 3 | 3 | unlock |
| Darunia | Extra Bomb | 3 | 3 | 18 | one weapon x2 |
| Darunia | Blast Damage | no limit | 1 | - | Might |
| Darunia | Blast Cooldown | 3 | 5 | 30 | VS Cooldown: -8% on 2 of 6 weapons = 4.8 |
| Darunia | Megaton Hammer | 1 | 3 | 3 | unlock |
| Darunia | Bombchus | 1 | 3 | 3 | unlock (was 15 tokens at the Skulltula) |
| Ruto | Hit Protection | 3 | 3 | 18 | VS Armor |
| Ruto | Revive | 1 | 6 | 6 | VS Revival, top price |
| Ruto | Emergency Heal | 3 | 1 | 6 | VS Max Health; once a run only |
| Ruto | Nayru's Love | 1 | 3 | 3 | unlock |
| Ruto | Escape | 1 | 4 | 4 | no match: below Revive (was Saria's) |
| Impa | Critical Hits | 3 | 1 | 6 | +5% average damage: Might |
| Impa | Executioner | no limit | 1 | - | no match |
| Impa | Freeze | 3 | 1 | 6 | VS Defang: cheapest |
| Impa | Roll Attack | 1 | 3 | 3 | unlock |
| Impa | Deku Nuts | 1 | 3 | 3 | unlock (was Saria's) |
| Nabooru | Extra Chest | 3 | 3 | 18 | no match: a weapon, as an unlock |
| Nabooru | Extra Choice | 3 | 3 | 18 | VS Luck |
| Nabooru | Boss Chest | 2 | 2 | 6 | VS Luck, boss chests only |
| Nabooru | Reflect | 1 | 3 | 3 | unlock |
| Nabooru | Boss Damage | no limit | 1 | - | no match (was Rauru's) |
| Rauru | Item Cooldown | 3 | 6 | 36 | VS Cooldown: -5% all = 9, top price |
| Rauru | Head Start | 3 | 4 | 24 | VS Growth (XP) |
| Rauru | Armed Start | 3 | 3 | 18 | no match: a weapon, as an unlock |
| Rauru | Spin Attack | 1 | 3 | 3 | unlock |
| Rauru | Light Arrows | 1 | 3 | 3 | unlock |

Totals for one character, cards with a limit: Forest 45, Fire 54, Water 37, Shadow 18, Spirit 45, Light 84.
Before the 2026-12-07 move of 4 cards (5 cards at every sage, `docs/survivors-hub.md`): Forest 52, Fire 51, Water 33,
Shadow 15, Spirit 45, Light 84. Before the new prices: Forest 21, Fire 13, Water 14, Shadow 13, Spirit 16, Light 20.

## Token cards

### Tokens per run (measured 2026-12-10)

Sources of tokens (code):
- A killed enemy: 0.4% (`FOE_TOKEN_CHANCE`, `host/survivors_perks.c`), x (1 + Token Drops).
- A boss or mini-boss: always. **This did not work before 2026-12-10**: `survivors_combat.c` cleared the foe's `chest`
  flag on the frame it died, and `foe_tokens` read that flag, so a boss only had the 0.4% roll. Now combat sets
  `boss_died` and `foe_tokens` reads it.
- A pot: 5% (`pot_token`); about one pot every 35 s (`pot_every`).
- A broken box (`Obj_BrokenBox_*`): always.

The last run's log (`triforce_log.txt`, 2026-12-10, Lost Woods): the wave clock reached 2:40, Link was at about 100 XP
(about 90 kills, since nearly all rupees were green), and 1 token was picked up. No box broke.

A full 10-minute win, from the code:

| Source | Tokens |
|---|---|
| Kills (about 300 to 900 kills x 0.4%) | 1 to 4 |
| 2 mini-bosses and the boss | 3 |
| Pots (about 17, 5%) | 0 to 1 |
| Boxes | 0 in the logged runs |
| **A full win** | **about 5 to 8** |
| A death in the first 3 minutes | 0 to 1 |

The kill count over 10 minutes is not measured: the log keeps no kill count. The range above is from the early rate in the
last run (about 0.6 kills a second) up to about 1.5 a second as the waves grow.

### The new prices (2026-12-10)

The user: "skultula tokens arent that common yet a simple +5% is 14 tokens. we need to rethink how much the items cost
based on how many tokens we might get per run".

Rule: every token price is one fifth of what it was (rounded, at least 1). So 1 token = one rank of Vampire Survivors'
Might, and the cards keep their prices relative to each other. Rank n still costs n x price.

- The first rank of a cheap card (1 token) is about one fifth of a full win. The first rank of the dearest card (Roll
  Cooldown, 5) is about one full win.
- The whole token shop is 285 tokens for one character: about 35 to 55 full wins. Before: 1335, about 170 to 270 wins.

| Card | Ranks | Price | Total | Before |
|---|---|---|---|---|
| Attack Speed | 5 | 1 | 15 | 7 |
| Attack Damage | 5 | 1 | 15 | 5 |
| Attack Range | 5 | 2 | 30 | 8 |
| Item Damage | 5 | 2 | 30 | 10 |
| Pickup Range | 3 | 1 | 6 | 6 |
| Max Hearts | 8 | 1 | 36 | 5 |
| Move Speed | 3 | 3 | 18 | 15 |
| Token Drops | 3 | 3 | 18 | 13 |
| Reroll | 3 | 3 | 18 | 13 |
| Skip | 3 | 1 | 6 | 1 |
| Banish | 3 | 1 | 6 | 1 |
| Roll Cooldown | 3 | 5 | 30 | 23 |
| Roll Charges | 2 | 3 | 9 | 15 |
| Roll Speed | 3 | 1 | 6 | 5 |
| Spin Cooldown | 3 | 4 | 24 | 18 |
| Spin Damage | 3 | 1 | 6 | 5 |
| Roll Damage | 3 | 1 | 6 | 5 |
| Roll Knockback | 3 | 1 | 6 | 5 |

Not built or played.

## Open

- Tokens per full win are estimated from the code and one short run (see "Tokens per run"). A full win's log will show
  the real count (`survivors: tokens: +`, and `survivors: tokens: a boss dropped a token`).
- A reset pays back at today's price, so a rank bought before 2026-12-10 pays back less than was paid.
- A reset or a removed rank pays back at today's price. A rank bought before this change at the old price pays back more
  than was paid (Revive: 1 paid, 6 back).
