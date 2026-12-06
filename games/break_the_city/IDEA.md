# Break the City: the idea

The smallest whole game made from a process diagram (task 209h): a generated city, a goal (half of
it down), a clock, and a way back when you fall. It is the "Break the city" goal of the kids' menu
(`kidsmenu.*`) as a finished game.

## Make a game like this

Copy the folder, open `process.gpmn.json` in the Game process window and change the goal: collect,
reach a place, beat enemies. The script only answers the steps the diagram asks for (`process.onStep`)
and tells it what happened in the world (`process.signal`, `process.fail`).
