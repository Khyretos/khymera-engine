# city

Worlds demo town dressing

Dresses the generated town of the worlds demo with pack models. A demo table, not the engine.

## city.clear()

Removes every piece of the dressed town.

Deletes the model instances city.kit made and empties the queue.


## city.kit(command, opts?) -> n, why

Queues the town made by a gen.start city command to be dressed with models.

Takes the kit of the most recent town built with that command and queues its pieces (walls, roofs, props), spawned perFrame per frame so the game does not stall. Watch city.pending.

- `command` (string): The command given to gen.start("city", ...)
- `opts` (table, optional): {storeys (default all), inside (true), roofs (true), perFrame (1500, 50 to 100000)}
- returns `n` (integer): Pieces queued; 0 with why when no such town was made
- returns `why` (string): Why not (only with 0)

## city.pending() -> n

How many queued town pieces are still to be placed.

Counts down to 0 as city.kit's pieces spawn.

- returns `n` (integer): Pieces still waiting

## city.stats() -> stats

What the dressed town is made of.

Counts for a debug overlay or a test.

- returns `stats` (table): {pieces, fromPack, standIns, officeWalls}: pieces placed, from the real pack, boxes standing in for missing models, office walls
