# Advanced: a model and speech on your own computer

**Who this is for:** people comfortable installing a program and typing a few commands. If you just want the assistant to work, use
[a hosted model](assistant-frontier.md) instead. Nothing you ask leaves your computer with this setup, and it costs nothing per question.

**Be realistic.** A model small enough for a normal PC (about 9 billion "parameters") follows simple jobs well (explain a script, change a
colour, fix a typo) and is weaker at big jobs (a whole enemy with behaviour). It also needs a lot of memory: roughly 10 GB free (graphics-card
memory is best) for the 9B model in the example. [theory] The size is an estimate from the model's name and 8-bit setting.

## A. The model (Ollama)

The engine has no model inside it. The one download we name is **Ollama**, from its own site, <https://ollama.com/download>
(Windows, macOS, Linux). It runs the model and listens only on your own computer.

1. Install Ollama from that page and start it.
2. Open a terminal and fetch the model the example settings use: `ollama pull qwen3.5:9b-q8_0`. It is a large download (several GB), once.
3. In the editor's assistant panel press **reload**, then **Test connection**. With no settings file of your own the assistant already uses
   Ollama on this PC with that model (the panel says "Using the example config").

If the test says it can't reach it, Ollama is not running: start it. If it says 404 or an error about the model, the name does not match
what `ollama list` shows: copy the name from that list into `model:` in your `assistant.yaml`.

## B. Speech (a Whisper server): optional

The microphone button only shows up when a speech server is set up. The engine does not include one. Any server that offers OpenAI's
`/v1/audio/transcriptions` works. The one we name is **speaches** (<https://github.com/speaches-ai/speaches>, MIT licence), which runs the
Whisper models and has that address. Follow **its own README** to start it (it is a Docker image); then add to your `assistant.yaml`:

```yaml
speech:
  - name: Whisper on this PC
    provider: openai
    model: <the Whisper model name your server shows, such as one of its Systran faster-whisper models>
    apiBase: http://localhost:<port the server prints>/v1
    language: en
```

Press **reload** and **Test connection**: it sends a second of silence and tells you whether the server took it. Then hold the microphone
button in the panel and speak. `python3 tools/agent/setup_speech.py` does the same job for a server whose address is in a note on your
machine (it never prints the address).

## What was actually tried

- [proven] The settings shapes above load, and the test reports a missing or refusing server in plain words (against a stand-in server).
- [proven] A speech server's `/audio/transcriptions` is called in the way a Whisper server expects (against a stand-in; the assistant's own
  `--audio` path).
- [theory] Not run while writing this: installing Ollama, pulling the model, starting speaches. The names and download page come from those
  projects' public pages. The memory estimate is a guess from the model size. Whoever sets this up first: tell us which step was unclear.
