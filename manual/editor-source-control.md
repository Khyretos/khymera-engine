# Keep your work safe: Source Control and history

Every project has a history, with or without Git. Open it with the branch icon on the left bar; the number on the
icon is how many files changed.

![Source Control with Git off: save a restore point, open the history, or turn Git on](media/editor/source-control.jpg)

## Without Git

Nothing is lost:

- Every save keeps the file's old version.
- A **restore point** keeps the whole project. Type what you did and press **Save a restore point**.
  **Open History** shows them all and puts any one back.
- When the editor closes with changes, it saves a restore point called "When the editor closed" for you.
- **Turn on Git** makes the project a Git repository with a first commit. Your history stays.

## With Git

- The branch you are on (switch it, or make a **New branch**).
- Your changes, with added lines in green and removed lines in red. Click one to open it.
- A message box and **Commit all**, and the list of past commits.
- The status bar shows the branch and how many lines changed; click it to open the panel.

## Code you did not save

If the editor closed while code was unsaved, the edits are kept aside, never written into your files. Next time, the
panel lists them under "Not saved when the editor closed": **Open** puts them back in the Code view so you can look
and save, **Discard** lets them go.

When you start a new project, **New project** has a **Use Git** switch.

Git is not run when you open a project, only once you open Source Control. No branch in the status bar? Open the panel once.

More detail for developers: [EDITOR.md](../EDITOR.md) "Source Control: history and Git (G151)".
