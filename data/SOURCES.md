# Sources and methodology

Scope: named, verifiable locations for **Ghost of Tsushima** and the **Iki Island** expansion only. Data was compiled on 2026-12-23 from public guide pages and wiki articles; no game files, extracted assets, or game execution were used. This file documents the `source` keys used by `data/locations.csv`, what each source supports, and known gaps.

## CSV conventions

- Header: `id,island,category,name,x,y,source`
- `island`: `Tsushima` or `Iki` only.
- `category`: `exploration`, `liberation`, or `collectibles`.
  - `exploration`: regions, prefectures, named areas/landscapes, towns, temples, and non-hostile settlements/landmarks.
  - `liberation`: Mongol-occupied territories (camps, farms, forts, strongholds, villages, and other occupied sites).
  - `collectibles`: named collectible sites (lighthouses, Shinto shrines, haiku sites, hot springs, bamboo strikes, Wind Shrines, and Memories of Your Father).
- `id`: stable ASCII key in the form `{island}_{category}_{slug}`; lowercase letters, digits, and underscores only.
- `name`: ASCII display name from the cited source. No embedded commas or double quotes. Apostrophes are preserved where they are part of the name.
- `x`,`y`: intentionally blank. No calibrated reference screenshots or georeferencing transform exist yet, so no coordinates were invented, estimated, or copied from guide map images.
- `source`: one short key from the table below. Every row has exactly one key.

## Source keys used in the CSV

| Key | Source | URL | Used for |
|---|---|---|---|
| `fandom_tsushima` | Fandom, "Tsushima" | https://ghostoftsushima.fandom.com/wiki/Tsushima | Three Tsushima region names: Izuhara, Toyotama, Kamiagata |
| `fandom_izuhara` | Fandom, "Izuhara" | https://ghostoftsushima.fandom.com/wiki/Izuhara | Izuhara prefectures, named areas, non-hostile settlements; also the normalized names Hiyoshi Springs Haiku, Rising Trees Hot Spring, and Hiyoshi Bamboo Strike |
| `fandom_toyotama` | Fandom, "Toyotama" | https://ghostoftsushima.fandom.com/wiki/Toyotama | Toyotama prefectures, named areas, and non-hostile settlements |
| `fandom_kamiagata` | Fandom, "Kamiagata" | https://ghostoftsushima.fandom.com/wiki/Kamiagata | Kamiagata prefectures, named areas, and non-hostile settlements |
| `fandom_mt` | Fandom, "Mongol Territories" | https://ghostoftsushima.fandom.com/wiki/Mongol_Territories | 57 Tsushima and 6 Iki liberation rows |
| `fandom_iki` | Fandom, "Iki" | https://ghostoftsushima.fandom.com/wiki/Iki | Iki prefectures, named areas, settlements, and four Iki bamboo strikes |
| `fandom_lighthouses` | Fandom, "Lighthouses" | https://ghostoftsushima.fandom.com/wiki/Lighthouses | Two Iki lighthouses: Thieves Rest Lighthouse, Yahata Lighthouse |
| `fandom_wind` | Fandom, "Wind Shrines" | https://ghostoftsushima.fandom.com/wiki/Wind_Shrines | Forbidden Shrine |
| `pp_lh` | PowerPyx, "All Lighthouse Locations" | https://www.powerpyx.com/ghost-of-tsushima-all-lighthouses-locations/ | Eight Tsushima lighthouses |
| `pp_shrine` | PowerPyx, "All Shinto Shrines Locations" | https://www.powerpyx.com/ghost-of-tsushima-all-shinto-shrines-locations/ | 16 Tsushima Shinto shrines and Nakajima Shrine on Iki |
| `pp_haiku` | PowerPyx, "All Haiku Locations" | https://www.powerpyx.com/ghost-of-tsushima-all-haiku-locations/ | 15 named Tsushima haiku sites and three Iki haiku sites |
| `pp_hotspring` | PowerPyx, "All Hot Springs Locations" | https://www.powerpyx.com/ghost-of-tsushima-all-hot-springs-locations/ | 17 Tsushima hot springs and two Iki hot springs |
| `pp_bamboo` | PowerPyx, "All Bamboo Strikes Locations" | https://www.powerpyx.com/ghost-of-tsushima-all-bamboo-strikes-locations/ | 15 named Tsushima bamboo strikes |
| `pp_iki_forgotten` | PowerPyx, "Iki Island All Forgotten Shrine Solutions & Locations (Wind Shrines)" | https://www.powerpyx.com/ghost-of-tsushima-iki-island-all-forgotten-shrine-solutions-locations-wind-shrines/ | Shrine of Ash, Shrine in Shadow, Blood-Stained Shrine |
| `pp_iki_memories` | PowerPyx, "Iki Island All Memories of Your Father Locations" | https://www.powerpyx.com/ghost-of-tsushima-iki-island-all-memories-of-your-father-locations/ | Five named Memories of Your Father |

Fandom pages were read through the site's public MediaWiki API on 2026-12-23; the URLs above are the canonical article pages. PowerPyx pages were fetched on the same date.

## Coverage in the CSV

| Island | exploration | liberation | collectibles | Total |
|---|---:|---:|---:|---:|
| Tsushima | 160 | 57 | 74 | 291 |
| Iki | 40 | 6 | 21 | 67 |
| **Total** | **200** | **63** | **95** | **358** |

What the rows cover:

- **Tsushima exploration (160):** 3 regions, 16 prefectures, 119 named areas/landscapes, and 22 non-hostile settlements or landmarks.
- **Iki exploration (40):** 2 prefectures, 32 named areas/landscapes, and 6 settlements/landmarks.
- **Tsushima liberation (57):** 24 Izuhara, 18 Toyotama, and 15 Kamiagata Mongol Territories.
- **Iki liberation (6):** Katayama Market, Saruiwa Overlook, Sentinel's Peak, Zasho River Crossing, Fort Sakai, Kazumasa's End.
- **Tsushima collectibles (74):** 8 lighthouses, 16 Shinto shrines, 16 named haiku sites, 18 hot springs, and 16 bamboo strikes.
- **Iki collectibles (21):** 2 lighthouses, 1 Shinto shrine, 3 haiku sites, 2 hot springs, 4 bamboo strikes, 4 Wind Shrines, and 5 Memories of Your Father.

## Name normalization and guide discrepancies

- **Liberation counts:** Fandom lists 57 Tsushima Mongol Territories (24/18/15); PowerPyx lists 56 (24/17/15). The difference is **Yarikawa Stronghold**, omitted from PowerPyx's list but documented by Fandom, so it is included from `fandom_mt`. For Iki, Fandom lists 6 Mongol Territories, while PowerPyx's trophy roadmap describes 4 enemy camps for the liberation trophy. The 4 camps are included, plus story-related **Fort Sakai** and **Kazumasa's End** from Fandom.
- **Wind Shrines:** PowerPyx documents 3 Forgotten Shrines (Shrine of Ash, Shrine in Shadow, Blood-Stained Shrine). Fandom documents a fourth, **Forbidden Shrine**, in Raider's Promontory, and lists 4 total Wind Shrines. All 4 are included.
- **Rising Trees Hot Spring:** PowerPyx prints "Rising Tress Hot Spring"; Fandom uses "Rising Trees Hot Spring". The Fandom spelling is used and sourced to `fandom_izuhara`.
- **Hiyoshi Springs names:** PowerPyx identifies the hidden haiku and bamboo strike by the settlement name "Hiyoshi Springs"/"Hiyoshi"; Fandom names them "Hiyoshi Springs Haiku" and "Hiyoshi Bamboo Strike". Those normalized names are sourced to `fandom_izuhara`.
- **Other spelling differences:** "Castle Lookout Hot Spring" follows PowerPyx and the Fandom category list, while the Fandom Izuhara page calls it "Castle Hill Hot Spring". "Hiyoshi Springs Hot Spring" follows PowerPyx; the Fandom Izuhara page calls it "Hiyoshi Inn Hot Spring". "Iijima Farmstead" follows the Fandom page title (the list text says "Ijima Farmstead"). "Mongol Shipyard" follows Fandom (PowerPyx's objective says "Destroy Shipyard"). "General Bartu's Camp" and "General Dogshin's Camp" follow Fandom; PowerPyx phrases the objectives as "Kill General Bartu" and "Kill General Dogshin".
- **Gonoura / Conoura:** Fandom uses "Gonoura"; PowerPyx's Blood-Stained Shrine text says "Conoura Cape". The CSV uses "Gonoura" and "Gonoura Cape Hot Spring".
- **Haiku count:** Guides list 19 Tsushima haiku, but two are automatic story rewards and one is a side-tale reward without a unique site name. The CSV includes the 16 named regional/haiku sites; the three unnamed ones are omitted rather than assigned invented names.
- **Names were checked against sources:** Every CSV name was verified as a substring of the cited source text after normalizing non-breaking spaces. No name, count, or coordinate was invented.

## Known gaps and deliberately omitted rows

- **Coordinates:** all `x` and `y` values are blank. Guide screenshots and maps were used only to understand what exists; they were not digitized, and no game assets were copied or extracted. Any future coordinate pass should record a calibrated reference image and transform per island before filling these fields.
- **Tsushima collectibles not included as rows:** Pillars of Honor (23) and Hidden Altars (10). For numbered items see the supplement below. The table and name verification above refer only to the original named subset.
- **Iki collectibles/activities not included as rows:** Animal Sanctuaries (9), Archery Challenges (8), Unwritten Tales (6), and Sakai Banners (30). The PowerPyx guides identify sanctuaries and archery challenges only as numbered entries ("Deer Sanctuary #1", "Archery Challenge #1"), and the unwritten tales are described by activity rather than official place name.
- **Tales and duels:** Main tales, side tales, mythic tales, and duels are quests or encounters, not fixed named map locations, and are not included as rows.
- **Area lists are guide-derived:** Fandom's prefecture/area lists are the most complete public lists found within the timebox, but they may not capture every minor in-game landmark or may include names that are not surfaced as map labels. Additional named locations can be appended later with a new or existing source key and a stable ID.
- **No exhaustive verification of every minor collectible:** Counts above reflect the cited guides and are not a claim of complete 100% in-game coverage.

## Additional references consulted for counts and gap notes

These were used to cross-check totals or confirm why items were omitted; they are not `source` keys in the CSV.

- PowerPyx, "All Mongol Territories Locations": https://www.powerpyx.com/ghost-of-tsushima-all-mongol-territories-locations-occupied-areas-outposts/
- PowerPyx, "Iki Island DLC Trophy Guide Roadmap": https://www.powerpyx.com/ghost-of-tsushima-iki-island-dlc-trophy-guide-roadmap/
- PowerPyx, "All Collectibles Locations Guide": https://www.powerpyx.com/ghost-of-tsushima-all-collectibles-locations/
- PowerPyx, "Iki Island All Animal Sanctuary Locations": https://www.powerpyx.com/ghost-of-tsushima-iki-island-all-animal-sanctuary-locations/
- PowerPyx, "Iki Island All Archery Challenge Locations": https://www.powerpyx.com/ghost-of-tsushima-iki-island-all-archery-challenge-locations/
- PowerPyx, "Iki Island All Unwritten Tales Locations": https://www.powerpyx.com/ghost-of-tsushima-iki-island-all-unwritten-tales-locations/
- PowerPyx, "All Pillars of Honor Locations": https://www.powerpyx.com/ghost-of-tsushima-all-pillars-of-honor-locations/
- PowerPyx, "All Inari Shrines Locations (Fox Dens)": https://www.powerpyx.com/ghost-of-tsushima-all-inari-shrines-locations-fox-dens/
- PowerPyx, "All Records Locations": https://www.powerpyx.com/ghost-of-tsushima-all-records-locations/
- PowerPyx, "All Mongol Artifacts Locations": https://www.powerpyx.com/ghost-of-tsushima-all-mongol-artifacts-locations/
- PowerPyx, "All Singing Crickets Locations": https://www.powerpyx.com/ghost-of-tsushima-all-singing-crickets-locations/
- PowerPyx, "All Sashimono Banners Locations": https://www.powerpyx.com/ghost-of-tsushima-all-sashimono-banners-locations/
- PowerPyx, "Hidden Altars Locations": https://www.powerpyx.com/ghost-of-tsushima-hidden-altars-locations/

## Numbered guide supplement

In addition to the 358 named entries above, 239 Tsushima entries use the following PowerPyx guide-specific numbers (not in-game IDs). The combined catalog has 597 entries. Banner numbers 1–34 are grouped by stronghold. No coordinates have been inferred.

- pp_fox: https://www.powerpyx.com/ghost-of-tsushima-all-inari-shrines-locations-fox-dens/ (49 entries)
- pp_record: https://www.powerpyx.com/ghost-of-tsushima-all-records-locations/ (40 entries)
- pp_artifact: https://www.powerpyx.com/ghost-of-tsushima-all-mongol-artifacts-locations/ (50 entries)
- pp_cricket: https://www.powerpyx.com/ghost-of-tsushima-all-singing-crickets-locations/ (20 entries)
- pp_banner: https://www.powerpyx.com/ghost-of-tsushima-all-sashimono-banners-locations/ (80 entries)
