# khy/ScriptConsole.h

The developer console's Lua side (khy/DevConsole.h): console.command(name, help, fn), console.print(...), console.run(line) -> what it said, console.flag(name [, on]) -> bool, console.isOpen(); the ConsoleFlag(name, on) hook when a flag changes; and the commands lua, scene and reset_progress. ScriptModule binds it to its VM.

- `void bindDevConsole(ScriptVM& vm, DevConsole& console)`: Gives scripts the console.* calls on this console.
