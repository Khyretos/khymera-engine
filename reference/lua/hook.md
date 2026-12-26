# hook

Run your functions when something happens (Think, Contact, Hit, ...); docs list every event.

Events, Garry's Mod style. The engine runs events by name (the full list with
their arguments is under Hooks); scripts add functions under an id of their own,
and can run events of their own between scripts. A script's hooks go away
when the script is reloaded or unloaded.


## hook.Add(event, name, fn)

Runs fn whenever event happens; the same event and id again replaces it.

Adds fn to the event under the id name. Adding the same name to the same event again replaces the old function, so a reloaded script never doubles up. Hooks run in the order they were added.
- `event` (HookName|string): The event: "Think", "Contact", or your own name
- `name` (any): An id for this hook, unique per event (usually a string like "mygame.score")
- `fn` (function): Called with the event's arguments

```lua
hook.Add("Contact", "crash.sound", function(e)
  if e.speed > 3 then audio.impact(e.pos, e.materialA, e.speed / 10) end
end)
```

## hook.GetTable() -> hooks

Every hook as {event = {id = fn, ...}, ...}; a copy, for looking only.

A new table of every event and the functions hooked to it by id. Changing it changes nothing.
- returns `hooks` (table<string, table>): {event = {id = fn}}

## hook.Remove(event, name)

Takes the hook with this id off the event.

Removes the function added under name from event. Nothing happens if there is none.
- `event` (HookName|string): The event
- `name` (any): The id it was added with

## hook.Run(event, ...) -> ...

Runs every function hooked to event; the first that returns a value stops the rest.

Calls each hook of the event in turn with the arguments. As in Garry's Mod, the
first hook that returns something (not nil) stops the others, and up to three of
its return values are the result. An error in one hook is reported and that hook
returns nothing; the rest still run.

- `event` (HookName|string): The event to run
- `...` (any): Arguments for the hooks
- returns `...` (any): What the first hook that returned something returned, else nothing

```lua
-- one script asks, another answers
hook.Add("CanOpen", "keys", function(door) if not hasKey then return false end end)
if hook.Run("CanOpen", door) ~= false then play.open(door) end
```
