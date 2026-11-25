# Series 2, lesson 2: a dungeon room seen from above, with nodes (as far as they go today)

**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and
its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),
and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

This is the node-editor twin of [Lesson 2](lesson-2-top-down.md), **with a big honest difference**: the editor has no nodes for the 2D tile
world (`twod`) or for words on the screen (`ui`) yet (gap G20). So this lesson builds the *same game idea* in 3D, **seen from above**: a room with
walls, a door and five coins; a hero you walk with **W A S D**; each coin counts when you touch it; and the door only opens when you have all five and press **E**.
Everything is nodes, no typed code. What the nodes can not do is listed at the end, so you know exactly where they stop.

You start from an empty **Blank** project. Time: about 90 minutes (it is a big graph). No terminal.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Node** | One box on the canvas that does one small thing. Its name says what. |
| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |
| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number, a place, a yes/no or a thing. |
| **Event** | A green node that starts a chain: *When the game starts*, *Every frame*. |
| **Step** | A blue node that does something: *Make a box*, *Play animation*. |
| **Value** | A grey node that only works something out: *Times*, *Place*, *Length of a place*. |
| **Place** | Three numbers together: across, up, along. *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (here the mannequin, under the name `man`) so later chains can use it. |

## Start

1. **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. In the box that opens, click the **Name** field and type `my_first_3d`.
3. Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. Click **Make and open**. The editor opens on your empty project. The Scene list on the left shows only a sun and a camera.

The editor opens on your empty project. You will not use the Code view in this lesson.

## Build the graph

5. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas. **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: drag a node near its label.

### The room

The first chain runs once. It makes the floor, four walls and a door (boxes), builds a list of five coin places and remembers it, makes a yellow ball at every place in the list (**For each**), then loads the mannequin, shows it at the near end of the room and remembers it.

6. **Add When the game starts** (section **When**).
7. **Add Make a box (the floor)** (section **Make**). Type: **Where** `0 -0.2 0`; **Size** `10 0.4 10`; **Colour** `0.8 0.74 0.6`.
8. **Add Make a box (the far wall)** (section **Make**). Type: **Where** `0 0.5 -5`; **Size** `10 1 0.4`; **Colour** `0.55 0.42 0.35`.
9. **Add Make a box (the near wall)** (section **Make**). Type: **Where** `0 0.5 5`; **Size** `10 1 0.4`; **Colour** `0.55 0.42 0.35`.
10. **Add Make a box (the left wall)** (section **Make**). Type: **Where** `-5 0.5 0`; **Size** `0.4 1 10`; **Colour** `0.55 0.42 0.35`.
11. **Add Make a box (the right wall)** (section **Make**). Type: **Where** `5 0.5 0`; **Size** `0.4 1 10`; **Colour** `0.55 0.42 0.35`.
12. **Add Make a box (the door)** (section **Make**). Type: **Where** `0 0.9 -2.6`; **Size** `2 1.8 0.4`; **Colour** `0.3 0.2 0.15`.
13. **Add A new empty list** (section **Lists**).
14. **Add Place (coin 1)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `1.8`.
15. **Add Add to a list (coin 1)** (section **Lists**).
16. **Add Place (coin 2)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `1.2`.
17. **Add Add to a list (coin 2)** (section **Lists**).
18. **Add Place (coin 3)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `0.6`.
19. **Add Add to a list (coin 3)** (section **Lists**).
20. **Add Place (coin 4)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `0`.
21. **Add Add to a list (coin 4)** (section **Lists**).
22. **Add Place (coin 5)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `-0.6`.
23. **Add Add to a list (coin 5)** (section **Lists**).
24. **Add Remember (the coin list)** (section **Remember**). Type: **Name** `coins`.
25. **Add Remembered (the coin list)** (section **Remember**). Type: **Name** `coins`.
26. **Add For each (every coin)** (section **Then**).
27. **Add Make a ball (a coin)** (section **Make**). Type: **Radius** `0.25`; **Colour** `1 0.8 0.1`; **Stays put** `yes`.
28. **Add Load a model** (section **Models**).
29. **Add Show a model** (section **Models**). Type: **Where** `0 0 2.5`.
30. **Add Remember (the hero)** (section **Remember**). Type: **Name** `man`.

Now the wires for **the room**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

31. Drag from the white pin of **When the game starts** to the white pin of **Make a box (the floor)**.
32. Drag from the white pin of **Make a box (the floor)** to the white pin of **Make a box (the far wall)**.
33. Drag from the white pin of **Make a box (the far wall)** to the white pin of **Make a box (the near wall)**.
34. Drag from the white pin of **Make a box (the near wall)** to the white pin of **Make a box (the left wall)**.
35. Drag from the white pin of **Make a box (the left wall)** to the white pin of **Make a box (the right wall)**.
36. Drag from the white pin of **Make a box (the right wall)** to the white pin of **Make a box (the door)**.
37. Drag from the **List** pin of **A new empty list** to the **List** pin of **Add to a list (coin 1)**.
38. Drag from the **Place** pin of **Place (coin 1)** to the **Item** pin of **Add to a list (coin 1)**.
39. Drag from the white pin of **Make a box (the door)** to the white pin of **Add to a list (coin 1)**.
40. Drag from the **List** pin of **Add to a list (coin 1)** to the **List** pin of **Add to a list (coin 2)**.
41. Drag from the **Place** pin of **Place (coin 2)** to the **Item** pin of **Add to a list (coin 2)**.
42. Drag from the white pin of **Add to a list (coin 1)** to the white pin of **Add to a list (coin 2)**.
43. Drag from the **List** pin of **Add to a list (coin 2)** to the **List** pin of **Add to a list (coin 3)**.
44. Drag from the **Place** pin of **Place (coin 3)** to the **Item** pin of **Add to a list (coin 3)**.
45. Drag from the white pin of **Add to a list (coin 2)** to the white pin of **Add to a list (coin 3)**.
46. Drag from the **List** pin of **Add to a list (coin 3)** to the **List** pin of **Add to a list (coin 4)**.
47. Drag from the **Place** pin of **Place (coin 4)** to the **Item** pin of **Add to a list (coin 4)**.
48. Drag from the white pin of **Add to a list (coin 3)** to the white pin of **Add to a list (coin 4)**.
49. Drag from the **List** pin of **Add to a list (coin 4)** to the **List** pin of **Add to a list (coin 5)**.
50. Drag from the **Place** pin of **Place (coin 5)** to the **Item** pin of **Add to a list (coin 5)**.
51. Drag from the white pin of **Add to a list (coin 4)** to the white pin of **Add to a list (coin 5)**.
52. Drag from the white pin of **Add to a list (coin 5)** to the white pin of **Remember (the coin list)**.
53. Drag from the **List** pin of **Add to a list (coin 5)** to the **Value** pin of **Remember (the coin list)**.
54. Drag from the **Value** pin of **Remembered (the coin list)** to the **List** pin of **For each (every coin)**.
55. Drag from the white pin of **Remember (the coin list)** to the white pin of **For each (every coin)**.
56. Drag from the white pin of **For each (every coin)** to the white pin of **Make a ball (a coin)**.
57. Drag from the **Item** pin of **For each (every coin)** to the **Where** pin of **Make a ball (a coin)**.
58. Drag from the white pin of **For each (every coin)** to the white pin of **Load a model**.
59. Drag from the white pin of **Load a model** to the white pin of **Show a model**.
60. Drag from the **Model** pin of **Load a model** to the **Model** pin of **Show a model**.
61. Drag from the white pin of **Show a model** to the white pin of **Remember (the hero)**.
62. Drag from the **Copy** pin of **Show a model** to the **Value** pin of **Remember (the hero)**.

### Walking

The every-frame chain: ask the keys which way you point, work out the next place the hero stands, move it there.

63. **Add Every frame** (section **When**).
64. **Add Remembered (the hero)** (section **Remember**). Type: **Name** `man`.
65. **Add Walk direction (W A S D)** (section **Keys**).
66. **Add Times (metres this frame)** (section **Values**). Type: **B** `3`.
67. **Add Times (the step to take)** (section **Values**).
68. **Add Where is the model (the hero)** (section **Models**).
69. **Add Add (the next place)** (section **Values**).
70. **Add Move a model (the hero)** (section **Models**).

Now the wires for **walking**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

71. Drag from the **Seconds** pin of **Every frame** to the **A** pin of **Times (metres this frame)**.
72. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **A** pin of **Times (the step to take)**.
73. Drag from the **Result** pin of **Times (metres this frame)** to the **B** pin of **Times (the step to take)**.
74. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Where is the model (the hero)**.
75. Drag from the **Where** pin of **Where is the model (the hero)** to the **A** pin of **Add (the next place)**.
76. Drag from the **Result** pin of **Times (the step to take)** to the **B** pin of **Add (the next place)**.
77. Drag from the white pin of **Every frame** to the white pin of **Move a model (the hero)**.
78. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Move a model (the hero)**.
79. Drag from the **Sum** pin of **Add (the next place)** to the **Where** pin of **Move a model (the hero)**.
80. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Facing** pin of **Move a model (the hero)**.

### Animation and the camera from above

Still every frame: play the walk or idle animation, and hold the camera 8 metres above the hero looking down at them. That is what makes it a top-down game.

81. **Add Length of a place** (section **Values**).
82. **Add Is more than** (section **Values**). Type: **B** `0.1`.
83. **Add If (walking?)** (section **Then**).
84. **Add Play animation (walking)** (section **Models**). Type: **Animation** `Walk_Loop`.
85. **Add Play animation (standing)** (section **Models**). Type: **Animation** `Idle_Loop`.
86. **Add Place (8 metres up)** (section **Values**). Type: **Across** `0`; **Up** `8`; **Along** `0.5`.
87. **Add Add (the camera place)** (section **Values**).
88. **Add Camera looks from** (section **Camera**).

Now the wires for **animation and the camera from above**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

89. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Place** pin of **Length of a place**.
90. Drag from the **Length** pin of **Length of a place** to the **A** pin of **Is more than**.
91. Drag from the white pin of **Move a model (the hero)** to the white pin of **If (walking?)**.
92. Drag from the **More?** pin of **Is more than** to the **Is it so?** pin of **If (walking?)**.
93. Drag from the white pin of **If (walking?)** to the white pin of **Play animation (walking)**.
94. Drag from the white pin of **If (walking?)** to the white pin of **Play animation (standing)**.
95. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Play animation (walking)**.
96. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Play animation (standing)**.
97. Drag from the **Where** pin of **Where is the model (the hero)** to the **A** pin of **Add (the camera place)**.
98. Drag from the **Place** pin of **Place (8 metres up)** to the **B** pin of **Add (the camera place)**.
99. Drag from the **Sum** pin of **Add (the camera place)** to the **From** pin of **Camera looks from**.
100. Drag from the **Where** pin of **Where is the model (the hero)** to the **At** pin of **Camera looks from**.
101. Drag from the white pin of **Play animation (walking)** to the white pin of **Camera looks from**.
102. Drag from the white pin of **Play animation (standing)** to the white pin of **Camera looks from**.

### Coins

Still every frame, **Do it again** five times, once per coin. For each coin: if the hero is closer than 0.8 metres and that coin has not been taken yet, mark it taken (a remembered `c1`, `c2`...) and add one to the coins so far (a remembered `got`).

103. **Add Do it again (once per coin)** (section **Then**). Type: **Times** `5`.
104. **Add Remembered (the coin list)** (section **Remember**). Type: **Name** `coins`.
105. **Add Item of a list (this coin)** (section **Lists**).
106. **Add How far (hero to this coin)** (section **Values**).
107. **Add Is less than (close to the coin)** (section **Values**). Type: **B** `0.8`.
108. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
109. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
110. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
111. **Add Both (close and not taken)** (section **Values**).
112. **Add If (pick it up?)** (section **Then**).
113. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
114. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
115. **Add Add (one more)** (section **Values**). Type: **B** `1`.
116. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

117. Drag from the white pin of **Camera looks from** to the white pin of **Do it again (once per coin)**.
118. Drag from the **Value** pin of **Remembered (the coin list)** to the **List** pin of **Item of a list (this coin)**.
119. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin)**.
120. Drag from the **Where** pin of **Where is the model (the hero)** to the **From** pin of **How far (hero to this coin)**.
121. Drag from the **Item** pin of **Item of a list (this coin)** to the **To** pin of **How far (hero to this coin)**.
122. Drag from the **Metres** pin of **How far (hero to this coin)** to the **A** pin of **Is less than (close to the coin)**.
123. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
124. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
125. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
126. Drag from the **Less?** pin of **Is less than (close to the coin)** to the **A** pin of **Both (close and not taken)**.
127. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (close and not taken)**.
128. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
129. Drag from the **Both?** pin of **Both (close and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
130. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
131. Drag from the white pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
132. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
133. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Remember (count it)**.
134. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The door

Last, once per frame: if **E** was just pressed, the hero is within 2 metres of the door and the coins so far are more than 4.5 (all five), make a big green ball above the door as the win signal.

135. **Add Key was just pressed** (section **Keys**). Type: **Key** `E`.
136. **Add Place (the door)** (section **Values**). Type: **Across** `0`; **Up** `0`; **Along** `-2.6`.
137. **Add How far (hero to the door)** (section **Values**).
138. **Add Is less than (at the door)** (section **Values**). Type: **B** `2`.
139. **Add Is more than (all five coins)** (section **Values**). Type: **B** `4.5`.
140. **Add Both (E at the door)** (section **Values**).
141. **Add Both (and all five coins)** (section **Values**).
142. **Add If (open the door?)** (section **Then**).
143. **Add Make a ball (the win signal)** (section **Make**). Type: **Where** `0 2.2 -2.6`; **Radius** `1`; **Colour** `0.2 0.9 0.3`.

Now the wires for **the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

144. Drag from the **Where** pin of **Where is the model (the hero)** to the **From** pin of **How far (hero to the door)**.
145. Drag from the **Place** pin of **Place (the door)** to the **To** pin of **How far (hero to the door)**.
146. Drag from the **Metres** pin of **How far (hero to the door)** to the **A** pin of **Is less than (at the door)**.
147. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Is more than (all five coins)**.
148. Drag from the **Pressed** pin of **Key was just pressed** to the **A** pin of **Both (E at the door)**.
149. Drag from the **Less?** pin of **Is less than (at the door)** to the **B** pin of **Both (E at the door)**.
150. Drag from the **Both?** pin of **Both (E at the door)** to the **A** pin of **Both (and all five coins)**.
151. Drag from the **More?** pin of **Is more than (all five coins)** to the **B** pin of **Both (and all five coins)**.
152. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (open the door?)**.
153. Drag from the **Both?** pin of **Both (and all five coins)** to the **Is it so?** pin of **If (open the door?)**.
154. Drag from the white pin of **If (open the door?)** to the white pin of **Make a ball (the win signal)**.

155. Press **Ctrl+S**. Name the graph `dungeon`: it is saved as `graphs/dungeon.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.
156. Press **Play** (**F5**). A cream floor with brown walls, a dark door at the far end, five yellow balls in a line and the mannequin at the near end, all seen from above. **W** walks the hero along the line of coins; **E** at the door with all five coins makes a green ball appear. **[theory]** for the clicks; the game itself is proven below.

## A real run, on a Blank project

`tools/lessons/check_node_lessons.py` runs this graph too: in a Blank project, headless, with **W** held and then **E**. It fails if the run reports an error. The headless key presses move the hero only a little each, so the pictures show the room and the hero on the line of coins, not the door opening; **the rules themselves (all five coins, E at the door, the door shut without them) are proven frame by frame by the test `NodeLesson.TheDungeonRulesWorkInTheLuaItBecomes`**, which plays the Lua the graph becomes. Looked at on 2026-11-25:

![frame 600: the room seen from above while the camera is still settling: cream floor, brown walls, five yellow balls in a line and the orange mannequin among them](lessons-media/lesson-n2-room-1.jpg)
*frame 600: the room seen from above while the camera is still settling: cream floor, brown walls, five yellow balls in a line and the orange mannequin among them*

![frame 1400: the camera has settled 8 metres above the hero: the dark door at the top, five yellow coins in a line, and the mannequin (head, shoulders and arms) standing among them; the brown walls frame the room](lessons-media/lesson-n2-room-2.jpg)
*frame 1400: the camera has settled 8 metres above the hero: the dark door at the top, five yellow coins in a line, and the mannequin (head, shoulders and arms) standing among them; the brown walls frame the room*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **Make a box** (step) | Make | Makes a solid box in the world; give it a place, a size and a colour (each between 0 and 1) | in: **flow in**, **Where**, **Size**, **Colour**, **Stays put**; out: **flow out**, **Box** |
| **A new empty list** (value) | Lists | An empty list to add things to | in: none; out: **List** |
| **Place** (value) | Values | A place: across, up, along | in: **Across**, **Up**, **Along**; out: **Place** |
| **Add to a list** (step) | Lists | Puts an item at the end of a list | in: **flow in**, **List**, **Item**; out: **flow out**, **List** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Remembered** (value) | Remember | What was remembered under this name (for this thing), or Else when nothing was | in: **Name**, **Else**; out: **Value** |
| **For each** (flow) | Then | Does the Each way once for every item of a list, with Item as that one, then goes on Done | in: **flow in**, **List**; out: **Each**, **Item**, **Done** |
| **Make a ball** (step) | Make | Makes a ball in the world; give it a place, a radius in metres and a colour | in: **flow in**, **Where**, **Radius**, **Colour**, **Stays put**; out: **flow out**, **Ball** |
| **Load a model** (step) | Models | Reads a model file (a path in the game or an asset name) so it can be shown; makes nothing appear yet | in: **flow in**, **File**; out: **flow out**, **Model** |
| **Show a model** (step) | Models | Puts one copy of a loaded model in the world at a place, turned by Turn degrees | in: **flow in**, **Model**, **Where**, **Turn**; out: **flow out**, **Copy** |
| **Every frame** (event) | When | Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took | in: none; out: **flow out**, **Seconds** |
| **Walk direction (W A S D)** (value) | Keys | Where the walking keys or the left stick point: a place with across (right is plus) and along (forward is minus), up is 0 | in: none; out: **Direction** |
| **Times** (value) | Values | A times B (a place times a number makes it longer) | in: **A**, **B**; out: **Result** |
| **Where is the model** (value) | Models | Where a shown model stands now | in: **Copy**; out: **Where** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
| **Move a model** (step) | Models | Puts a shown model at a place and turns it to face a direction (a zero direction keeps the way it faces) | in: **flow in**, **Copy**, **Where**, **Facing**; out: **flow out** |
| **Length of a place** (value) | Values | How long a place's arrow is (0 when it points nowhere) | in: **Place**; out: **Length** |
| **Is more than** (value) | Values | Yes if A is bigger than B | in: **A**, **B**; out: **More?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Play animation** (step) | Models | Plays an animation of the model by its short name (Idle_Loop, Walk_Loop); asking again for the one already playing does nothing | in: **flow in**, **Copy**, **Animation**, **Again and again**; out: **flow out** |
| **Camera looks from** (step) | Camera | Holds the camera at a place looking at another place until Camera back to the player | in: **flow in**, **From**, **At**; out: **flow out** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **How far** (value) | Values | How many metres from one place to another | in: **From**, **To**; out: **Metres** |
| **Is less than** (value) | Values | Yes if A is smaller than B | in: **A**, **B**; out: **Less?** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **Key was just pressed** (value) | Keys | Yes on the one frame a key goes down | in: **Key**; out: **Pressed** |

## The Lua your graph became

Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.

```lua
-- Made from the node graph "Dungeon": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  local n2 = node.makeBox(Vec(0, -0.2, 0), Vec(10, 0.4, 10), Vec(0.8, 0.74, 0.6), true) -- Make a box
  local n3 = node.makeBox(Vec(0, 0.5, -5), Vec(10, 1, 0.4), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n4 = node.makeBox(Vec(0, 0.5, 5), Vec(10, 1, 0.4), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n5 = node.makeBox(Vec(-5, 0.5, 0), Vec(0.4, 1, 10), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n6 = node.makeBox(Vec(5, 0.5, 0), Vec(0.4, 1, 10), Vec(0.55, 0.42, 0.35), true) -- Make a box
  local n7 = node.makeBox(Vec(0, 0.9, -2.6), Vec(2, 1.8, 0.4), Vec(0.3, 0.2, 0.15), true) -- Make a box
  local n10 = node.listAdd(node.newList(), Vec(0, 0.4, 1.8)) -- Add to a list
  local n12 = node.listAdd(n10, Vec(0, 0.4, 1.2)) -- Add to a list
  local n14 = node.listAdd(n12, Vec(0, 0.4, 0.6)) -- Add to a list
  local n16 = node.listAdd(n14, Vec(0, 0.4, 0)) -- Add to a list
  local n18 = node.listAdd(n16, Vec(0, 0.4, -0.6)) -- Add to a list
  remember(me, "coins", n18) -- Remember
  for _, it21 in ipairs(recall(me, "coins", 0) or {}) do -- For each
    local n22 = node.makeBall(it21, 0.25, Vec(1, 0.8, 0.1), true) -- Make a ball
  end
  local n23 = node.loadModel("assets/animations/UAL1_Standard.fbx") -- Load a model
  local n24 = node.showModel(n23, Vec(0, 0, 2.5), 0) -- Show a model
  remember(me, "man", n24) -- Remember
end
hook.Add("Think", "graph:Dungeon#26", function(dt) local e26 = { dt = dt } -- Every frame
  node.moveModel(recall(me, "man", 0), (node.modelPosition(recall(me, "man", 0)) + (node.walkDirection() * (e26.dt * 3))), node.walkDirection()) -- Move a model
  if (node.length(node.walkDirection()) > 0.1) then -- If
    node.playClip(recall(me, "man", 0), "Walk_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 8, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    for i42 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i42) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i42)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i42)), 1) -- Remember
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if ((node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) and (recall(me, "got", 0) > 4.5)) then -- If
      local n64 = node.makeBall(Vec(0, 2.2, -2.6), 1, Vec(0.2, 0.9, 0.3), false) -- Make a ball
    else
    end
  else
    node.playClip(recall(me, "man", 0), "Idle_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 8, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    for i42 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i42) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i42)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i42)), 1) -- Remember
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if ((node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) and (recall(me, "got", 0) > 4.5)) then -- If
      local n64 = node.makeBall(Vec(0, 2.2, -2.6), 1, Vec(0.2, 0.9, 0.3), false) -- Make a ball
    else
    end
  end
end)
start1()
```

How to read it:

- The first chain is `start1()`: `node.makeBox(...)` for the floor, the walls and the door; `node.listAdd(node.newList(), ...)` builds the coin list one place at a time; `remember(me, "coins", ...)` keeps it; the `for _, it21 in ipairs(...)` loop is **For each**.
- `hook.Add("Think", ...)` is **Every frame**. `node.cameraLook(modelPosition + Vec(0, 8, 0.5), modelPosition)` is **Camera looks from**: 8 metres up, half a metre back, looking at the hero.
- `for i42 = 1, 5 do ... end` is **Do it again**, and `i42` is the number of the coin. `("c" .. tostring(i42))` is **Join words**: the name `c1`, `c2`... under which each taken coin is remembered.
- `recall(me, "got", 0) > 4.5` is **Is more than** on the coins so far: more than 4.5 means all five. `node.keyPressed("E")` is **Key was just pressed**.
- You will see the same `if ... then ... else ... end` appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Camera looks from** and **Do it again**: **Alt+click** it (or right-click it).
2. The 6 nodes that used to hang on it (**Do it again**, its **If**, both **Remember** nodes and the door's **If** and **Make a ball**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: the room and the hero are there and **W** works, but no coin ever counts and the door never opens.
3. Drag a wire from **Camera looks from** to **Do it again** again. The bulbs go out.

**Mistake 2: words in a number box.**

1. Click the box next to **Times** on **Do it again** (labelled *once per coin*) and type `many` instead of `5`.
2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right ("1 error"), say:

   ```
   error G004: "many" is not a number (Times)
   ```

   In plain words: *Times wants a number, and `many` is words.* Click the problem to jump to the node.
3. Type `5` again. The red goes away.

**Mistake 3: a wire that does not fit.**

1. Drag from the **Both?** pin of **Both** (labelled *and all five coins*, a yes/no) to the **Radius** pin of **Make a ball** (labelled *the win signal*, a number).
2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a number slot.
   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.

## What you have

A Blank project with one graph, `graphs/dungeon.graph.json`, that plays the idea of Lesson 2 in 3D: a room, a door, five coins you touch, and a door that opens only with all five. **[theory]** for the clicks, proven for the graph.

## What is not there yet (so you are not surprised)

What Lesson 2 (typed) does that this one can not, and the gap each one is:

| Lesson 2 has | Here | Why |
|---|---|---|
| The Kenney 2D art, tile pictures, **Make dungeon** | a 3D room of boxes | no `twod` nodes (G20) |
| Words on the screen (coins 0/5, "Need 2 more coins", "Level won!") | a green ball | no node shows words in a project without the sandbox's world (G24: the `Say` and score nodes need it) |
| A coin disappears when taken | it stays; it is only counted once | no node removes or moves a ball (G26) |
| Walls stop the hero | the hero walks through them | a model moved by nodes has no body (G25) |
| Red beans that chase, sword, bow | not made | possible with lists of models and **For each**, but it would double this lesson; the pieces exist (**For each**, **Move a model**, **How far**) |
| The door locked with a hint | the door simply does nothing | no words; the same G24 |

Gap G26 is new: **Make a ball** gives back a ball, but no node can remove it, move it or change its colour, so a coin can not vanish. See [the gaps list](../lessons/EDITOR-GAPS.md).
