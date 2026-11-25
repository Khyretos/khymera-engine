# Connect a big hosted AI to the assistant (the easy way)

**Who this is for:** anyone. It takes about five minutes and needs no extra programs, only the engine and an account with an AI company.

The assistant (the chat at the editor's lower right) needs a brain. The easiest brain is one of the big hosted models, such as Claude or
ChatGPT's models. You get a secret key from the company, put it in one small file, and tell the assistant where it is.

**What it costs and what it shares.** The company charges for every question (an *API key* is billed separately from a chat subscription:
look at the company's price page before you start, and set a spending limit in their account if they offer one). What you ask, and the
parts of your game the assistant reads to answer, are sent to that company. If that is not what you want, use a model on your own
computer instead ([advanced: a local model](assistant-local.md)).

## Steps

1. **Get a key.** Sign in at the company's developer page and make an API key: Claude at <https://platform.claude.com>, OpenAI at
   <https://platform.openai.com>. Copy the key. Treat it like a password: never paste it in a chat, a forum or a game folder.
2. **Save it in a file.** Make the folder `.config/kke` in your home folder (on Windows: `C:\Users\<you>\.config\kke`). Inside it make a
   text file called `claude.key` (or `openai.key`) that holds the key and nothing else, on one line.
3. **Copy the example settings.** Copy `tools/agent/assistant.example.yaml` (in the engine folder) to `.config/kke/assistant.yaml`.
4. **Fill in your model.** Open `assistant.yaml` (in the editor: the **gear** button in the assistant panel opens the file in use).
   Delete the models you don't use and keep one of these:

   ```yaml
   models:
     - name: Claude
       provider: anthropic
       model: claude-sonnet-5-5          # a model name from your Claude account
       apiKeyFile: ~/.config/kke/claude.key
       roles: [chat]
       contextTokens: 200000
   ```

   or, for OpenAI:

   ```yaml
   models:
     - name: OpenAI
       provider: openai
       model: <a model name from your OpenAI account>
       apiBase: https://api.openai.com/v1
       apiKeyFile: ~/.config/kke/openai.key
       roles: [chat]
   ```
5. **Press reload** (the circular arrow in the assistant panel), then **Test connection** (the plug button next to it). It asks the model one
   short question and says in plain words what works and what does not.
6. **Say hello** in the chat: "What can you do for me?"

## If the test says there is a problem

| It says | What to do |
|---|---|
| refused the key | The key file must hold only the key: no quotes, no spaces, no second line. Make a new key if unsure. |
| nothing is at that address (404) | For OpenAI the address must be exactly `https://api.openai.com/v1`; check the model name too. |
| asking too often or out of credit (429) | Wait a minute, then look at your account's credit. |
| can't reach | Your internet is off, or a firewall blocks the editor's helper (Python). |
| no assistant config / no models listed | Step 3 and 4: the file must be at `.config/kke/assistant.yaml` and list at least one model. |

## What was actually tried

- [proven] The settings above are read by the assistant, and **Test connection** reports each case in the table (key refused, wrong address,
  nothing running, all fine), with an automatic test against a stand-in server (`tools/agent/test_kke_assistant.py`, class `ConnectionTest`).
- [proven] The panel's Test connection button compiles (syntax check with the system compiler; not yet linked and clicked in the editor).
- [theory] A real question to Claude or OpenAI was not made while writing this page (no key here). The model names, the sign-in pages and the
  billing note come from the companies' public documentation and may have changed: their pages are the final word.
