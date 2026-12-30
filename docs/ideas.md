# Ideas

- 2026-12-30: read ahead what the game has queued to stream. After a level load it orders hundreds of textures and fetches them one after
  the other, 64 KB at a time (`AsyncReader_Queue` in bl2-decomp). On a SATA SSD, 300 random reads of 170 KB came at 32 to 37 MB/s that way
  and at 100 to 130 MB/s when the host heard of all of them first; reads of 32 KB gained nothing. In the game, with other programs on the
  drive, ten level loads showed no clear difference. To be measured on a quiet machine before it is built.
