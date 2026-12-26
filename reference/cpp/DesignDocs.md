# khy/DesignDocs.h

A game's own design documents (G454, Kees 2026-12-08: "the design documents of the game itself in the project of the game, with their pictures, so you don't have to look anywhere else, and the assistant can read them"): the project's notes (README.md, IDEA.md, TASKS.md...) and every page in its docs/ folder, with the pictures beside them. The editor's Docs panel shows them (its Game tab) and the assistant reads them with its `design` tool (tools/agent/khy_agent.py op_design lists them in the same order).

- `struct Picture`: A picture a page shows: what it is (the alt text) and the file or address as the page names it.
- `inline bool pictureLine(std::string_view line, Picture& out)`: A Markdown line that is only a picture: `![alt](path "title")` or `<img src="path" alt="...">`, spaces round it allowed. False for any other line (a picture inside a sentence stays text).
- `struct Span`: A piece of a Markdown line: plain text, or a link's text with where it goes. Links are `[text](target "title")`, `[text](<a target with spaces>)`, a picture inside a sentence `![alt](file)` (its alt text, linking the file) and `<https://...>`. A `[` with no `](...)` after it stays text.
- `inline std::vector<Span> spans(std::string_view line)`: A line cut into its plain text and its links, in order.
- `inline std::string unlinked(std::string_view line)`: The line as read: each link's text in place of its Markdown.
- `inline bool webTarget(std::string_view target)`: Whether a link leaves the project: a web or mail address (opened in the browser), not a page or file beside the page.
- `inline std::filesystem::path resolve(const std::filesystem::path& page, const std::string& ref)`: Where a picture a page names is on disk: beside the page (or under it), or the path itself when absolute. Empty for a web address (http://, https://, data:), which the editor does not fetch.
- `inline std::filesystem::path linkFile(const std::filesystem::path& page, std::string target)`: The file a page's link goes to: read beside the page, with its #part dropped. Empty for a web link or a bare #part.
- `inline std::vector<std::filesystem::path> pages(const std::filesystem::path& project)`: The design pages of a project folder: its own *.md by name, then every *.md under docs/ by path.
- `inline std::string title(const std::filesystem::path& page)`: A page's title: its first "# " heading, else its file name without .md.
