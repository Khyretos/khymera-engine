# Private backup of the repository

`khy-backup.sh` copies branches and tags into a bare repository on a second machine over SSH. It is private: owner-only
folder, reached only over SSH, with no remotes, mirrors or hooks, so nothing in it goes on to any other server. Keep it
outside every folder a web server or container serves.

First time (creates the repository):

```bash
KHY_BACKUP_SSH=user@host tools/backup/khy-backup.sh --init --check
```

Again, whenever there is new work: the same command without `--init` (without branch names: every local branch and
tag):

```bash
KHY_BACKUP_SSH=user@host tools/backup/khy-backup.sh
```

Add `--check` now and then: it clones the backup back into a temporary folder and runs `git fsck` over everything.
`KHY_BACKUP_KEY` names an SSH key when the alias doesn't; `KHY_BACKUP_PATH` changes where the repository lives
(default `kk-backups/khymera-engine.git` in the other machine's home folder).

To a disk plugged into this machine instead: leave `KHY_BACKUP_SSH` out and give `KHY_BACKUP_PATH` a full folder
path.

Nothing is ever forced: a branch that was rewritten since the last copy is stored under
`refs/rewritten/<time>/`, next to the copy from before.

Restore: `git clone user@host:kk-backups/khymera-engine.git`.
