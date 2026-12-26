# khy/LiveInstances.h

Every live object of a class, for tools that show or tune them while the game runs (the editor's Procedural animation page lists every CharacterIk this way and edits its Settings in place). A class derives from LiveInstances<itself>; a copy or a move is a new object and is listed too, an assignment changes nothing in the list. live() is a snapshot: use the pointers on the thread that owns the objects (the main thread).

- `class LiveInstances`: Every live object of a class, for tools that show or tune them while the game runs (the editor's Procedural animation page lists every CharacterIk this way and edits its Settings in place). A class derives from LiveInstances<itself>; a copy or a move is a new object and is listed too, an assignment changes nothing in the list. live() is a snapshot: use the pointers on the thread that owns the objects (the main thread).
- `static std::vector<T*> live()`: Every live object of the class, copied under the lock.
