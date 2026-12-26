# graph

Node graph tracing

The hooks compiled node graphs call so the editor can show what ran. Internal use.

## graph.ran(id)

Called by compiled node graphs: this node just ran.

Lets the editor light up the nodes that ran (CompileOptions::trace). Not for hand-written scripts.

- `id` (integer): The node id in the graph

## graph.saw(id, pin, value) -> value

Called by compiled node graphs: what went along a wire; gives it back unchanged.

Only records anything for the graph open in the editor (CompileOptions::watch), at most 24 characters of the value. Not for hand-written scripts.

- `id` (integer): The node id
- `pin` (string): The pin name
- `value` (any): The value on the wire
- returns `value` (any): value, unchanged
