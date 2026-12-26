# khy/TooltipAudit.h

Tooltip audit (task 158-11, docs/EDITOR.md "Tooltips everywhere"): which editor controls say nothing when the mouse rests on them.

- `struct Gap`: One control that has no tooltip: its window and name.
- `void start()`: forget what was seen, start listening
- `void stop()`: stop listening (what was seen stays)
- `bool active()`: listening now (between start and stop)
- `void noteTip()`: the last item drawn has a tooltip (call right after the item, hovered or not)
- `std::vector<Gap> gaps()`: controls seen without a tooltip, sorted by panel then label
- `size_t controlsSeen()`: controls seen since start, with or without a tooltip
- `[[nodiscard]] bool writeReport(const std::string& file, std::string* summary = nullptr)`: A Markdown report of the gaps (per panel, then each one); `summary` = "N controls seen, M without a tooltip".
