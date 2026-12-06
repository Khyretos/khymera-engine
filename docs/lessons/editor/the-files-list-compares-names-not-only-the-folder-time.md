---
id: editor/the-files-list-compares-names-not-only-the-folder-time
title: "The Files list sees a new file by its name, not only by the folder's time"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [editor, files, windows, tests]
what: "On Windows n77, EditorShell.FilesListShowsNewFilesWithoutRefresh failed: a Ghost.lua made by another program never showed in the Files list."
why: "FolderList::look() only compared each shown folder's last write time; on Windows the folder's time did not move (and cannot be set) in that test, as can happen in one clock tick anywhere."
how: "look() also lists the folder's names (once a second, only shown folders) and reads it again when they differ from the kept rows. The test adds a file and puts the folder time back."
purpose: "Watching a folder for changes: never trust its time alone; compare what it holds."
---
The editor looks once a second, and only at the folders it shows, so listing their names costs nothing noticeable. Test: EditorShell.FilesListShowsNewFilesWithoutRefresh (zed.lua made with the folder time put back).
