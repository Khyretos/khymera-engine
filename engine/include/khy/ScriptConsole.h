#pragma once

// The developer console's Lua side (khy/DevConsole.h): console.command(name, help, fn), console.print(...),
// console.run(line) -> what it said, console.flag(name [, on]) -> bool, console.isOpen(); the ConsoleFlag(name, on)
// hook when a flag changes; and the commands lua, scene and reset_progress. ScriptModule binds it to its VM.
//
// A script's command runs through the hook "ConsoleCommand:<name>" with the words after the name in a table, so a
// reloaded script takes it with it (its owner is "lua:<script>"); the engine's here are owned by "lua:engine".
// The console keeps pointers to `vm`: remove the "lua:" owners (DevConsole::removeOwnersStartingWith) and the flag
// listener before the vm goes.

namespace khy {

class DevConsole;
class ScriptVM;

// Gives scripts the console.* calls on this console.
void bindDevConsole(ScriptVM& vm, DevConsole& console);

} // namespace khy
