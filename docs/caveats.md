# Caveats

- **Missions while players are apart** (2026-12-31, plan 0053): alone in a region, a player follows their own character's story, as in a
  game of their own. A step counts for the other player only when their mission is at the same step, and a mission taken on or failed
  is not passed on. To recheck when somebody plays a whole mission apart.
- **Loading a region while apart holds up the other player's picture** (2026-12-31, plan 0053): the longest frame of a journey was 1.3 s
  for the first one and about 0.5 s for later ones, on the development PC. Lifted by spreading the load over more frames.
