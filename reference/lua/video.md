# video

Films what the window shows

Records what the window shows, with the game's sound, to an AV1 WebM file: a trailer or a cutscene (Application::startVideoRecording).

## video.record(file, opts?) -> boolean

Starts recording to a video file.

A relative file goes in the game's folder. With KHY_FIXED_DT every frame is one picture, so a slow computer still
makes a smooth film. Gives nil and the reason when it can't record (no recording in this build, one already
going, no renderer).

- `file` (string): Where to write the .webm
- `opts` (table, optional): How to record
- returns `None` (boolean): true, or nil and the reason

## video.recording() -> number

How many seconds have been recorded.

Gives nil when nothing is recording.

- returns `None` (number): Seconds recorded so far, or nil

## video.stop() -> boolean

Ends the recording and writes the file.

The encoding that is left takes a moment. Gives nil and the reason when nothing was recording or the file could not
be written.

- returns `None` (boolean): true, or nil and the reason
