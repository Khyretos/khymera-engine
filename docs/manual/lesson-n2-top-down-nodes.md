# Series 2, lesson 2: a dungeon room seen from above, with nodes (as far as they go today)

**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-26 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the batch 54 editor, adding and typing at **57%** and moving the canvas with a right drag. The saved graph `graphs/dungeon.graph.json` matched this page (71 of 71 nodes, 93 of 93 wires, no wrong values; one wire was long enough that the test rolled out to 50% to drag it), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play **W** collected the five coins and **E** at the door showed **Level won!**. **[theory]**: the mistakes on purpose further down, and typing in the **Inspector** instead.
What is also proven, without the mouse, is the graph itself: a test builds it with the editor's own node library <!-- tests/test_node_lesson.cpp -->,
and a test script <!-- tools/lessons/check_node_lessons.py --> runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

**Needs build b49 or newer** (a graph can be named, and the search puts an exact name first).

This is the node-editor twin of [Lesson 2](lesson-2-top-down.md), **with an honest difference**: the editor now has 2D sprite and body nodes, but no node
for the dungeon itself (`twod.dungeon`: its rooms, coins and enemies) and its 2D bodies always fall, so a top-down game can not be wired in 2D yet (gap G20).
So this lesson builds the *same game idea* in 3D, **seen from above**: a room with walls, a door and five coins; a hero you walk with **W A S D** (the walls stop it);
each coin disappears when you touch it and a line in the corner counts them; and the door only opens when you have all five and press **E**.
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
| **Place** | Three numbers together: across, up, along (a 2D game uses the first two). *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (the hero, a list of coins) so later chains can use it. |

## Start

1. **[proven]** **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. **[proven]** In the box that opens, click the **Name** field and type `my_first_3d`.
3. **[proven]** Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. **[proven]** Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera** (a **Sun** appears under **Lights** once there is something to light).

The editor opens on your empty project. You will not use the Code view in this lesson.

## Build the graph

5. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas.
6. **Name the graph.** In the **Inspector** on the right, click the box beside **Name** (it says `New graph`), press **Ctrl+A**, type `dungeon` and press **Enter**. The name shows above the facts, and Save will use it for the file. (The **Name** box shows while no single node is picked: click an empty spot of the canvas if it is gone.)
7. **Make room.** This graph is big. Click the three small buttons at the top right, **Side bar**, **Bottom panel** and **Inspector**, to hide them: the canvas gets the whole window (**[proven]** in batch 54; in batches 49 to 51 the **Project** and **Assistant** panels stayed, gap G88). The same buttons bring them back.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: remember where you put each one. If the nodes do not fit, move the canvas by dragging with the right mouse button (**[proven]** in lesson n2). For a wire too long to see both of its ends, roll the wheel out one step, drag the wire, and roll back (**[proven]** in lesson n2). Roll the mouse wheel to zoom, but keep the number above the canvas at **57%** or more while you type and wire: below that the nodes hide their pin names and value boxes, and nothing says so (**[proven]** at 50%, gap G95). Zoomed too far? Roll the wheel the other way and they come back. You can also click a node and type its values in the **Inspector** on the right (bring it back with its button at the top right if you hid it) (**[theory]**).

### The room

The first chain runs once. It makes the floor, four walls and a door (boxes), builds a list of five coin places and remembers it, makes an empty list for the coin balls and remembers that too, makes a yellow ball at every coin place (**For each**) and keeps each ball in the balls list, then loads the mannequin, shows it at the near end of the room and remembers it.

8. **Add When the game starts** (section **When**).
9. **Add Make a box (the floor)** (section **Make**). Type: **Where** `0 -0.2 0`; **Size** `10 0.4 10`; **Colour** `0.8 0.74 0.6`.
10. **Add Make a box (the far wall)** (section **Make**). Type: **Where** `0 0.5 -5`; **Size** `10 1 0.4`; **Colour** `0.55 0.42 0.35`.
11. **Add Make a box (the near wall)** (section **Make**). Type: **Where** `0 0.5 5`; **Size** `10 1 0.4`; **Colour** `0.55 0.42 0.35`.
12. **Add Make a box (the left wall)** (section **Make**). Type: **Where** `-5 0.5 0`; **Size** `0.4 1 10`; **Colour** `0.55 0.42 0.35`.
13. **Add Make a box (the right wall)** (section **Make**). Type: **Where** `5 0.5 0`; **Size** `0.4 1 10`; **Colour** `0.55 0.42 0.35`.
14. **Add Make a box (the door)** (section **Make**). Type: **Where** `0 0.9 -2.6`; **Size** `2 1.8 0.4`; **Colour** `0.3 0.2 0.15`.
15. **Add A new empty list** (section **Lists**).
16. **Add Place (coin 1)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `1.8`.
17. **Add Add to a list (coin 1)** (section **Lists**).
18. **Add Place (coin 2)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `1.2`.
19. **Add Add to a list (coin 2)** (section **Lists**).
20. **Add Place (coin 3)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `0.6`.
21. **Add Add to a list (coin 3)** (section **Lists**).
22. **Add Place (coin 4)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `0`.
23. **Add Add to a list (coin 4)** (section **Lists**).
24. **Add Place (coin 5)** (section **Values**). Type: **Across** `0`; **Up** `0.4`; **Along** `-0.6`.
25. **Add Add to a list (coin 5)** (section **Lists**).
26. **Add Remember (the coin list)** (section **Remember**). Type: **Name** `coins`.
27. **Add Remembered (the coin list)** (section **Remember**). Type: **Name** `coins`.
28. **Add A new empty list (the coin balls)** (section **Lists**).
29. **Add Remember (the coin balls)** (section **Remember**). Type: **Name** `balls`.
30. **Add Remembered (the coin balls)** (section **Remember**). Type: **Name** `balls`.
31. **Add For each (every coin)** (section **Then**).
32. **Add Make a ball (a coin)** (section **Make**). Type: **Radius** `0.25`; **Colour** `1 0.8 0.1`; **Stays put** `yes`.
33. **Add Add to a list (keep the ball)** (section **Lists**).
34. **Add Load a model** (section **Models**).
35. **Add Show a model** (section **Models**). Type: **Where** `0 0 2.5`.
36. **Add Remember (the hero)** (section **Remember**). Type: **Name** `man`.

Now the wires for **the room**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

37. Drag from the white pin of **When the game starts** to the white pin of **Make a box (the floor)**.
38. Drag from the white pin of **Make a box (the floor)** to the white pin of **Make a box (the far wall)**.
39. Drag from the white pin of **Make a box (the far wall)** to the white pin of **Make a box (the near wall)**.
40. Drag from the white pin of **Make a box (the near wall)** to the white pin of **Make a box (the left wall)**.
41. Drag from the white pin of **Make a box (the left wall)** to the white pin of **Make a box (the right wall)**.
42. Drag from the white pin of **Make a box (the right wall)** to the white pin of **Make a box (the door)**.
43. Drag from the **List** pin of **A new empty list** to the **List** pin of **Add to a list (coin 1)**.
44. Drag from the **Place** pin of **Place (coin 1)** to the **Item** pin of **Add to a list (coin 1)**.
45. Drag from the white pin of **Make a box (the door)** to the white pin of **Add to a list (coin 1)**.
46. Drag from the **List** pin of **Add to a list (coin 1)** to the **List** pin of **Add to a list (coin 2)**.
47. Drag from the **Place** pin of **Place (coin 2)** to the **Item** pin of **Add to a list (coin 2)**.
48. Drag from the white pin of **Add to a list (coin 1)** to the white pin of **Add to a list (coin 2)**.
49. Drag from the **List** pin of **Add to a list (coin 2)** to the **List** pin of **Add to a list (coin 3)**.
50. Drag from the **Place** pin of **Place (coin 3)** to the **Item** pin of **Add to a list (coin 3)**.
51. Drag from the white pin of **Add to a list (coin 2)** to the white pin of **Add to a list (coin 3)**.
52. Drag from the **List** pin of **Add to a list (coin 3)** to the **List** pin of **Add to a list (coin 4)**.
53. Drag from the **Place** pin of **Place (coin 4)** to the **Item** pin of **Add to a list (coin 4)**.
54. Drag from the white pin of **Add to a list (coin 3)** to the white pin of **Add to a list (coin 4)**.
55. Drag from the **List** pin of **Add to a list (coin 4)** to the **List** pin of **Add to a list (coin 5)**.
56. Drag from the **Place** pin of **Place (coin 5)** to the **Item** pin of **Add to a list (coin 5)**.
57. Drag from the white pin of **Add to a list (coin 4)** to the white pin of **Add to a list (coin 5)**.
58. Drag from the white pin of **Add to a list (coin 5)** to the white pin of **Remember (the coin list)**.
59. Drag from the **List** pin of **Add to a list (coin 5)** to the **Value** pin of **Remember (the coin list)**.
60. Drag from the white pin of **Remember (the coin list)** to the white pin of **Remember (the coin balls)**.
61. Drag from the **List** pin of **A new empty list (the coin balls)** to the **Value** pin of **Remember (the coin balls)**.
62. Drag from the **Value** pin of **Remembered (the coin list)** to the **List** pin of **For each (every coin)**.
63. Drag from the white pin of **Remember (the coin balls)** to the white pin of **For each (every coin)**.
64. Drag from the white **Each** pin of **For each (every coin)** to the white pin of **Make a ball (a coin)**.
65. Drag from the **Item** pin of **For each (every coin)** to the **Where** pin of **Make a ball (a coin)**.
66. Drag from the **Value** pin of **Remembered (the coin balls)** to the **List** pin of **Add to a list (keep the ball)**.
67. Drag from the **Ball** pin of **Make a ball (a coin)** to the **Item** pin of **Add to a list (keep the ball)**.
68. Drag from the white pin of **Make a ball (a coin)** to the white pin of **Add to a list (keep the ball)**.
69. Drag from the white **Done** pin of **For each (every coin)** to the white pin of **Load a model**.
70. Drag from the white pin of **Load a model** to the white pin of **Show a model**.
71. Drag from the **Model** pin of **Load a model** to the **Model** pin of **Show a model**.
72. Drag from the white pin of **Show a model** to the white pin of **Remember (the hero)**.
73. Drag from the **Copy** pin of **Show a model** to the **Value** pin of **Remember (the hero)**.

### Walking

The every-frame chain: **Walk a model on the ground** walks the hero the way the keys point, on the floor, and the walls stop it.

74. **Add Every frame** (section **When**).
75. **Add Remembered (the hero)** (section **Remember**). Type: **Name** `man`.
76. **Add Walk direction (W A S D)** (section **Keys**).
77. **Add Walk a model on the ground (the hero)** (section **Models**). Type: **Speed** `3`.
78. **Add Where is the model (the hero)** (section **Models**).

Now the wires for **walking**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

79. Drag from the white pin of **Every frame** to the white pin of **Walk a model on the ground (the hero)**.
80. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Walk a model on the ground (the hero)**.
81. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Direction** pin of **Walk a model on the ground (the hero)**.
82. Drag from the **Seconds** pin of **Every frame** to the **Seconds** pin of **Walk a model on the ground (the hero)**.
83. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Where is the model (the hero)**.

### Animation and the camera from above

Still every frame: play the walk or idle animation, hold the camera 8 metres above the hero looking down at them (that is what makes it a top-down game), and show the line `Coins: 0` in the corner of the screen, which changes as you pick them up.

84. **Add Length of a place** (section **Values**).
85. **Add Is more than** (section **Values**). Type: **B** `0.1`.
86. **Add If (walking?)** (section **Then**).
87. **Add Play animation (walking)** (section **Models**). Type: **Animation** `Walk_Loop`.
88. **Add Play animation (standing)** (section **Models**). Type: **Animation** `Idle_Loop`.
89. **Add Place (8 metres up)** (section **Values**). Type: **Across** `0`; **Up** `8`; **Along** `0.5`.
90. **Add Add (the camera place)** (section **Values**).
91. **Add Camera looks from** (section **Camera**).
92. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
93. **Add Join words (the coin line)** (section **Values**). Type: **A** `Coins: `.
94. **Add Show text on screen (coins so far)** (section **Screen**). Type: **Name** `coins`.

Now the wires for **animation and the camera from above**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

95. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Place** pin of **Length of a place**.
96. Drag from the **Length** pin of **Length of a place** to the **A** pin of **Is more than**.
97. Drag from the white pin of **Walk a model on the ground (the hero)** to the white pin of **If (walking?)**.
98. Drag from the **More?** pin of **Is more than** to the **Is it so?** pin of **If (walking?)**.
99. Drag from the white **Yes** pin of **If (walking?)** to the white pin of **Play animation (walking)**.
100. Drag from the white **No** pin of **If (walking?)** to the white pin of **Play animation (standing)**.
101. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Play animation (walking)**.
102. Drag from the **Value** pin of **Remembered (the hero)** to the **Copy** pin of **Play animation (standing)**.
103. Drag from the **Where** pin of **Where is the model (the hero)** to the **A** pin of **Add (the camera place)**.
104. Drag from the **Place** pin of **Place (8 metres up)** to the **B** pin of **Add (the camera place)**.
105. Drag from the **Sum** pin of **Add (the camera place)** to the **From** pin of **Camera looks from**.
106. Drag from the **Where** pin of **Where is the model (the hero)** to the **At** pin of **Camera looks from**.
107. Drag from the white pin of **Play animation (walking)** to the white pin of **Camera looks from**.
108. Drag from the white pin of **Play animation (standing)** to the white pin of **Camera looks from**.
109. Drag from the **Value** pin of **Remembered (coins so far)** to the **B** pin of **Join words (the coin line)**.
110. Drag from the white pin of **Camera looks from** to the white pin of **Show text on screen (coins so far)**.
111. Drag from the **Words** pin of **Join words (the coin line)** to the **Text** pin of **Show text on screen (coins so far)**.

### Coins

Still every frame, **Do it again** five times, once per coin. For each coin: if the hero is closer than 0.8 metres and that coin has not been taken yet, mark it taken (a remembered `c1`, `c2`...), take its ball away so it vanishes, and add one to the coins so far (a remembered `got`).

112. **Add Do it again (once per coin)** (section **Then**). Type: **Times** `5`.
113. **Add Remembered (the coin list, copy 2)** (section **Remember**). Type: **Name** `coins`.
114. **Add Item of a list (this coin)** (section **Lists**).
115. **Add How far (hero to this coin)** (section **Values**).
116. **Add Is less than (close to the coin)** (section **Values**). Type: **B** `0.8`.
117. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
118. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
119. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
120. **Add Both (close and not taken)** (section **Values**).
121. **Add If (pick it up?)** (section **Then**).
122. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
123. **Add Remembered (the coin balls, copy 2)** (section **Remember**). Type: **Name** `balls`.
124. **Add Item of a list (this coin's ball)** (section **Lists**).
125. **Add Remove a box or ball (take the coin away)** (section **Make**).
126. **Add Add (one more)** (section **Values**). Type: **B** `1`.
127. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

128. Drag from the white pin of **Show text on screen (coins so far)** to the white pin of **Do it again (once per coin)**.
129. Drag from the **Value** pin of **Remembered (the coin list, copy 2)** to the **List** pin of **Item of a list (this coin)**.
130. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin)**.
131. Drag from the **Where** pin of **Where is the model (the hero)** to the **From** pin of **How far (hero to this coin)**.
132. Drag from the **Item** pin of **Item of a list (this coin)** to the **To** pin of **How far (hero to this coin)**.
133. Drag from the **Metres** pin of **How far (hero to this coin)** to the **A** pin of **Is less than (close to the coin)**.
134. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
135. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
136. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
137. Drag from the **Less?** pin of **Is less than (close to the coin)** to the **A** pin of **Both (close and not taken)**.
138. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (close and not taken)**.
139. Drag from the white **Each** pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
140. Drag from the **Both?** pin of **Both (close and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
141. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
142. Drag from the white **Yes** pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
143. Drag from the **Value** pin of **Remembered (the coin balls, copy 2)** to the **List** pin of **Item of a list (this coin's ball)**.
144. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's ball)**.
145. Drag from the **Item** pin of **Item of a list (this coin's ball)** to the **Box or ball** pin of **Remove a box or ball (take the coin away)**.
146. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Remove a box or ball (take the coin away)**.
147. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
148. Drag from the white pin of **Remove a box or ball (take the coin away)** to the white pin of **Remember (count it)**.
149. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The door

Last, once per frame: if **E** was just pressed and the hero is within 2 metres of the door, check the coins: more than 4.5 (all five) shows `Level won!`; fewer shows `The door is locked: collect all 5 coins first!`. Both go to the same line of text, called `status`.

150. **Add Key was just pressed** (section **Keys**). Type: **Key** `E`.
151. **Add Place (the door)** (section **Values**). Type: **Across** `0`; **Up** `0`; **Along** `-2.6`.
152. **Add How far (hero to the door)** (section **Values**).
153. **Add Is less than (at the door)** (section **Values**). Type: **B** `2`.
154. **Add Is more than (all five coins)** (section **Values**). Type: **B** `4.5`.
155. **Add Both (E at the door)** (section **Values**).
156. **Add If (knock on the door?)** (section **Then**).
157. **Add If (all five coins?)** (section **Then**).
158. **Add Show text on screen (won)** (section **Screen**). Type: **Name** `status`; **Text** `Level won!`; **Top (pixels)** `60`.
159. **Add Show text on screen (locked)** (section **Screen**). Type: **Name** `status`; **Text** `The door is locked: collect all 5 coins first!`; **Top (pixels)** `60`.

Now the wires for **the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

160. Drag from the **Where** pin of **Where is the model (the hero)** to the **From** pin of **How far (hero to the door)**.
161. Drag from the **Place** pin of **Place (the door)** to the **To** pin of **How far (hero to the door)**.
162. Drag from the **Metres** pin of **How far (hero to the door)** to the **A** pin of **Is less than (at the door)**.
163. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Is more than (all five coins)**.
164. Drag from the **Pressed** pin of **Key was just pressed** to the **A** pin of **Both (E at the door)**.
165. Drag from the **Less?** pin of **Is less than (at the door)** to the **B** pin of **Both (E at the door)**.
166. Drag from the white **Done** pin of **Do it again (once per coin)** to the white pin of **If (knock on the door?)**.
167. Drag from the **Both?** pin of **Both (E at the door)** to the **Is it so?** pin of **If (knock on the door?)**.
168. Drag from the white **Yes** pin of **If (knock on the door?)** to the white pin of **If (all five coins?)**.
169. Drag from the **More?** pin of **Is more than (all five coins)** to the **Is it so?** pin of **If (all five coins?)**.
170. Drag from the white **Yes** pin of **If (all five coins?)** to the white pin of **Show text on screen (won)**.
171. Drag from the white **No** pin of **If (all five coins?)** to the white pin of **Show text on screen (locked)**.

172. Press **Ctrl+S**. The graph is saved as `graphs/dungeon.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)).
173. Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). A cream floor with brown walls, a dark door at the far end, five yellow balls in a line and the mannequin at the near end, all seen from above, and `Coins: 0` in the top left corner. **W** walks the hero along the line of coins: each ball vanishes as you touch it and the line counts up. **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five.

## What it looked like (the click-through)

![The finished graph at 57% after Ctrl+S: No problems; the status line at the bottom names graphs/dungeon.graph.json](lessons-media/lesson-n2-b54-graph.jpg)
*The finished graph at 57% after Ctrl+S: No problems; the status line at the bottom names graphs/dungeon.graph.json*

![Play: Coins: 0, five coins in a line ahead of the mannequin](lessons-media/lesson-n2-b54-play-start.jpg)
*Play: Coins: 0, five coins in a line ahead of the mannequin*

![After W: the coins gone, Coins: 5, the mannequin at the door](lessons-media/lesson-n2-b54-play-coins.jpg)
*After W: the coins gone, Coins: 5, the mannequin at the door*

![After E at the door: Level won!](lessons-media/lesson-n2-b54-play-won.jpg)
*After E at the door: Level won!*

## A real run, on a Blank project

A test script <!-- tools/lessons/check_node_lessons.py --> runs this graph too: in a Blank project, headless, with **W** held and then **E**. It fails if the run reports an error. The tape holds **W** for 1.5 s and presses **E** at frame 150, so the pictures show the whole game: the coins gone, the line `Coins: 5` and `Level won!`. **The rules themselves also (all five coins, E at the door, the door shut without them) are proven frame by frame by a second test <!-- NodeLesson.TheDungeonRulesWorkInTheLuaItBecomes -->** (coins vanish and count, `Level won!`, `The door is locked`), which plays the Lua the graph becomes. Looked at on 2026-11-25:

![frame 90 (W held since frame 30): the hero has walked along the line of coins towards the dark door; `Coins: 5` in the top left and all five coin balls gone](lessons-media/lesson-n2-room-1.jpg)
*frame 90 (W held since frame 30): the hero has walked along the line of coins towards the dark door; `Coins: 5` in the top left and all five coin balls gone*

![frame 330 (E pressed at frame 150): the hero stands at the door, and the top left says `Coins: 5` and `Level won!`](lessons-media/lesson-n2-room-2.jpg)
*frame 330 (E pressed at frame 150): the hero stands at the door, and the top left says `Coins: 5` and `Level won!`*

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
| **Walk a model on the ground** (step) | Models | A character controller made of rays: the model stands on the floor, is stopped by walls, slides along them and climbs steps up to half a metre; give it a direction (Walk direction), a speed in metres a second and Seconds | in: **flow in**, **Copy**, **Direction**, **Speed**, **Seconds**; out: **flow out** |
| **Where is the model** (value) | Models | Where a shown model stands now | in: **Copy**; out: **Where** |
| **Length of a place** (value) | Values | How long a place's arrow is (0 when it points nowhere) | in: **Place**; out: **Length** |
| **Is more than** (value) | Values | Yes if A is bigger than B | in: **A**, **B**; out: **More?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Play animation** (step) | Models | Plays an animation of the model by its short name (Idle_Loop, Walk_Loop); asking again for the one already playing does nothing | in: **flow in**, **Copy**, **Animation**, **Again and again**; out: **flow out** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
| **Camera looks from** (step) | Camera | Holds the camera at a place looking at another place until Camera back to the player | in: **flow in**, **From**, **At**; out: **flow out** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **Show text on screen** (step) | Screen | Shows a line of text in the screen's corner with a dark edge, so it reads on any floor; the same Name changes the same line (a score); Colour is red, green, blue between 0 and 1 | in: **flow in**, **Name**, **Text**, **Left (pixels)**, **Top (pixels)**, **Colour**; out: **flow out** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **How far** (value) | Values | How many metres from one place to another | in: **From**, **To**; out: **Metres** |
| **Is less than** (value) | Values | Yes if A is smaller than B | in: **A**, **B**; out: **Less?** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **Remove a box or ball** (step) | Make | Takes a box or ball you made out of the world | in: **flow in**, **Box or ball**; out: **flow out** |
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
  remember(me, "balls", node.newList()) -- Remember
  for _, it24 in ipairs(recall(me, "coins", 0) or {}) do -- For each
    local n25 = node.makeBall(it24, 0.25, Vec(1, 0.8, 0.1), true) -- Make a ball
    local n26 = node.listAdd(recall(me, "balls", 0), n25) -- Add to a list
  end
  local n27 = node.loadModel("assets/animations/UAL1_Standard.fbx") -- Load a model
  local n28 = node.showModel(n27, Vec(0, 0, 2.5), 0) -- Show a model
  remember(me, "man", n28) -- Remember
end
hook.Add("Think", "graph:Dungeon#30", function(dt) local e30 = { dt = dt } -- Every frame
  node.walkModel(recall(me, "man", 0), node.walkDirection(), 3, e30.dt) -- Walk a model on the ground
  if (node.length(node.walkDirection()) > 0.1) then -- If
    node.playClip(recall(me, "man", 0), "Walk_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 8, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
    for i46 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i46) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i46)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i46)), 1) -- Remember
        node.removeBody(node.listGet(recall(me, "balls", 0), i46)) -- Remove a box or ball
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if (node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) then -- If
      if (recall(me, "got", 0) > 4.5) then -- If
        node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
      else
        node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
      end
    else
    end
  else
    node.playClip(recall(me, "man", 0), "Idle_Loop", true) -- Play animation
    node.cameraLook((node.modelPosition(recall(me, "man", 0)) + Vec(0, 8, 0.5)), node.modelPosition(recall(me, "man", 0))) -- Camera looks from
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
    for i46 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (((node.listGet(recall(me, "coins", 0), i46) - node.modelPosition(recall(me, "man", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i46)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i46)), 1) -- Remember
        node.removeBody(node.listGet(recall(me, "balls", 0), i46)) -- Remove a box or ball
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if (node.keyPressed("E") and ((Vec(0, 0, -2.6) - node.modelPosition(recall(me, "man", 0))):length() < 2)) then -- If
      if (recall(me, "got", 0) > 4.5) then -- If
        node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
      else
        node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
      end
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
- `node.walkModel(...)` is **Walk a model on the ground**; `node.removeBody(...)` is **Remove a box or ball** (it takes the coin's ball away); `node.hudText("coins", ...)` is **Show text on screen**: the same name changes the same line.
- `recall(me, "got", 0) > 4.5` is **Is more than** on the coins so far: more than 4.5 means all five. `node.keyPressed("E")` is **Key was just pressed**.
- You will see the same `if ... then ... else ... end` appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**After every saved change here, open the project again (build 60 and older).** The editor keeps the game running while you work. This graph writes text on the screen, and saving a change while the game runs breaks that game: **Play** shows only the level, and **Problems** shows errors (gap G97). So after you save, close the editor, open your project again, then press **Play**. The saved graph is fine. **[theory]** for this lesson: seen in Lesson 3 of this series, which writes text the same way. Build 61 fixes this, so there you do not need to reopen: **[proven]** on 2026-11-26 with a small graph that writes text, saved twice while the game ran.

**Mistake 1: a missing wire.**

1. Take off the wire between **Show text on screen (coins so far)** and **Do it again**: **Alt+click** it (or right-click it).
2. The 9 nodes that used to hang on it (**Do it again**, the coin **If**, **Remove a box or ball**, both **Remember** nodes, the door's two **If** nodes and both **Show text on screen** nodes) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Save with **Ctrl+S** (the game runs the graph as it is saved), on build 60 and older close the editor and open your project again, then press **Play**: the room and the hero are there and **W** works, but no coin ever vanishes and the door never answers.
3. Drag a wire from **Show text on screen (coins so far)** to **Do it again** again. The bulbs go out. Save with **Ctrl+S** again.

**Mistake 2: words in a number box.**

1. Click the box next to **Times** on **Do it again** (labelled *once per coin*) and type `many` instead of `5`.
2. Press **Enter**. The box does not take it: a red line under the box says **Not a number: A number (3, 0.5, -2).** and the graph stays as it was.

   In plain words: *Times wants a number, and `many` is words.*
3. Press **Esc** to close the box. The old number is still there.

   A graph file changed by hand could still hold such a value; then the list under the canvas says (as the test checked):

   ```
   error G004: "many" is not a number (Times)
   ```

**Mistake 3: a wire that does not fit.**

1. Drag from the **Both?** pin of **Both** (labelled *and all five coins*, a yes/no) to the **Radius** pin of **Make a ball** (labelled *the win signal*, a number).
2. The wire does not stay, and the line at the bottom of the window says **Those two pins don't fit together**. (While you drag, a pin that cannot take it fades **[theory]**.) The editor does not let a yes/no into a number slot.
   (The test checked it too: the connection is refused.) Nothing needs fixing.

## What you have

A Blank project with one graph, `graphs/dungeon.graph.json`, that plays the idea of Lesson 2 in 3D: a room with walls that stop you, five coins that vanish when touched and are counted on screen, and a door that opens only with all five. **[proven]** by a mouse run in batch 54.

## What is not there yet (so you are not surprised)

What Lesson 2 (typed) does that this one can not, and the gap each one is:

| Lesson 2 has | Here | Why |
|---|---|---|
| The Kenney 2D art, tile pictures, **Make dungeon** | a 3D room of boxes | there are 2D nodes now (**Load a sprite sheet**, **Show a sprite**, **Make a 2D body**, **2D camera looks at**), but none gives the dungeon's rooms, coins and enemies, and a 2D body always falls, so it can not walk top-down (G20) |
| Red beans that chase, sword, bow | not made | possible with lists of models and **For each** (the pieces exist: **For each**, **Walk a model on the ground**, **How far**), but it would double this lesson |
| Words with the number of coins missing ("Need 2 more coins") | only `Coins: n` and the locked/won line | it would take another **If** with **Take away** and **Join words**; left out to keep the graph readable |

Gaps G25 and G26 from the first version of this lesson are solved by nodes bundle 2, and G24 by bundle 3 (see [the gaps list](../lessons/EDITOR-GAPS.md)).
