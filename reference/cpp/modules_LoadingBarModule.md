# khy/modules/LoadingBarModule.h

A progress bar over the game while something builds in the background (task 217): the crowd demo's town while the title menu already runs at full speed. The engine's load screen (Application::reportLoading) covers the start; this covers work after it, which runs on a worker thread and hands its results over a little each frame.

- `class LoadingBarModule : public Module`: It sits at the top of the screen over the menus, says what is being made and how far it is, and fades out a moment after hide().
- `void show(const std::string& label, float fraction)`: Shows the bar with a label and how far it is.
- `void hide()`: Hides the bar.
- `bool shown() const`: True when the bar is shown.
- `float fraction() const`: How far it is, 0 to 1.
