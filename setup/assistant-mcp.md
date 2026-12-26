# Advanced: the engine's MCP server

**Who this is for:** people who use a second AI program next to the engine (Claude Code, Claude Desktop, Zed, Continue, a chat program with
MCP) or run the model on another machine. The editor's own assistant does **not** need it: the engine's tools are built into it.

**What it is.** MCP ("Model Context Protocol") is a standard way to give an AI program a list of tools. The engine's server (`khy mcp`)
gives any MCP-capable AI the same tools the editor assistant has: look things up in the manual, read and change a game's files, build, run,
take a picture, run the checks. **An AI works better with these tools than without**: it can look things up and check its own work instead
of guessing.

It is one small Python file with nothing to install except Python 3: `tools/agent/khy_mcp.py`. It talks over standard input and output, so
the AI program starts it itself.

## Steps (on the computer that has the engine)

1. Make sure `python3 --version` works in a terminal (Windows: `python --version`).
2. In the AI program, add an MCP server whose command is `python3` and whose argument is the full path to `tools/agent/khy_mcp.py` in your
   engine folder (Windows: `python` and `C:\path\to\engine\tools\agent\khy_mcp.py`). Claude Code reads the engine folder's `.mcp.json` by
   itself: just approve the "khy" server when it asks. [docs/AGENT_TOOLS.md](../AGENT_TOOLS.md) has the exact lines for each program.
3. Ask the AI: "Which engine projects exist?" It should answer with a list (it called the `projects` tool).

For the **editor's** assistant to use a server that runs somewhere else, add it to `assistant.yaml` (**gear** button):

```yaml
mcpServers:
  - name: Engine on my server
    urlFile: ~/.config/khy/khy-mcp.md   # a note holding the server's address; keep it out of any project
```

Then **reload** and **Test connection**: it starts every server in the list and says how many tools it offers.

**The model on another machine than the engine?** Run the server on the engine's computer and let the AI program start it through a
secure shell (`ssh`), so nothing is opened to the network. The command is `ssh -T <user>@<engine-computer> <the same command>`; it needs
an SSH key login. Ask a technical friend if the words mean nothing to you: this part is not beginner material.

## What was actually tried

- [proven] The server starts over standard input and output and lists its tools (43 tools in this version), and the assistant's
  **Test connection** reports it as "43 tools" (test `test_the_engine_mcp_server_starts_and_lists_tools`).
- [theory] Not run while writing this: adding it to Claude Code, Claude Desktop, Zed or Continue, and the `ssh` route. The command shapes are
  those the engine's own page shows (docs/AGENT_TOOLS.md); each program's own menus move, so use its documentation for where the setting is.
