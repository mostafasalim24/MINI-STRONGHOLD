MINI-STRONGHOLD - asset integration (Gemini sheets) - what is connected to the game
===================================================================================
All ten sheets were cut into transparent sprites (assets/tiles, bld, u2, w2, sg, an, ic, ui2, fx) and wired into the code.

TERRAIN        assets/tiles/atlas.png (36 tiles from the terrain sheet: sand, grass, steppe, dirt, water) -> drawGround (one texture atlas, culled to the view).
BUILDINGS      English set (player + English lords) / Arabian set (Arabian lords): castle, palace, fort, barracks, war tents, towers, blacksmith, armoury,
               market, granary/storage, garden, houses, bakeries, mill, woodcutter, quarry, mine, mosque, siege workshop.
               NEW buildings: Archery Range (archers, crossbowmen, longbowmen) and Stable (knights, horse archers) - Military tab, trainable x1/x5/All.
               Enemy buildings carry a faint team-colour mark on the ground; the keep keeps its team plate.
SOLDIERS       Sprite soldiers with idle / walk / attack frames, flipped by direction, bobbing while walking, team-colour ring under each unit, health bars as before:
               archer, longbow, spear, pike, sword, mace, crossbow, knight, Arabian swordsman/guard/archer, assassin, slave, engineer, catapult, ram, demolisher.
               (Horse archers, camel archers and cavalry keep their existing art.)
WORKERS        Woodcutter + 4 farm types (earlier sheets) plus: quarrymen, miners, blacksmiths, bakers, monks (church) and merchants (market).
               Up to 14 villagers walk around the keep (more peasants = more villagers).
ANIMALS        Deer, boar (muddy pig), pig, cow, chicken, camel, horse and the animated sheep are all huntable except horses.
               Cows / pigs / chickens / sheep graze around your farms and gardens; wild animals live on the map.
SCENERY        Cacti, dry bushes, palms (sand) and flowers, ferns, bushes (grass) scattered on free tiles.
EFFECTS        Animated fire + smoke on burning buildings, dust puffs (construction, fallen soldiers), explosions, wall/tower collapse, catapult rock impact,
               sword sparks, healing sparkles.
ICONS / UI     Resource icons in the top bar, custom cursors (reticle on the map, sword over enemies, gauntlet on menus), VICTORY wreath and DEFEAT shield screens.

NOT USED (and why): trebuchet / ballista / siege tower / supply carts (the game has no matching unit yet), snow / burnt / ruin / coast tiles (no such terrain in the game),
animated ice-water tiles (do not match the water style), flags, scroll panels, buttons, compass frame, upgrade panels (the game has no matching screens), dogs.
