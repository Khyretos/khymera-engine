# Series 2, lesson 3: a small 2D side game with nodes

**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the build 50 editor. The pictures came in by dragging them onto the window (the **Import** button's own file window is **[theory]**; the download from kenney.nl was not tested). The saved graph `graphs/side.graph.json` matched this page (77 of 77 nodes, 103 of 103 wires, no wrong values), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play the bean walked right, picked up three coins (**Coins: 3**), jumped and walked back. Done again on 2026-11-26 in the batch 59 download (77 of 77 nodes, 103 of 103 wires), then the three mistakes: mistakes 2 and 3 **[proven]** as written; mistake 1 showed the hints, and showed that the running game breaks after the save (gap G97). **[theory]**: the red bean sending you home, and a pin fading while you drag.
What is also proven, without the mouse, is the graph itself: a test builds it with the editor's own node library <!-- tests/test_node_lesson.cpp -->,
and a test script <!-- tools/lessons/check_node_lessons.py --> runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

**Needs build b49 or newer** (a graph can be named, and the search puts an exact name first).

This is the node-editor twin of [Lesson 4](lesson-4-side-scroller.md), cut down to what the 2D nodes can do today: a green bean that **runs** and **jumps**,
five coins that vanish and are **counted**, a red bean that sends you back to the start if you touch it, a camera that **follows** the bean, and Kenney's
credit on the screen. Everything is nodes, no typed code.

The ground is made by clicking in the 2D panel (the same **Make dungeon** as Lesson 4, in **Side-scroller** view). A node for tile maps is coming from the
node builders and will replace the typed positions in this lesson; until then the bean's start, the coins and the red bean are typed places.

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
2. **[proven]** In the box that opens, click the **Name** field and type `my_side_game`.
3. **[proven]** Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. **[proven]** Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera** (a **Sun** appears under **Lights** once there is something to light).

The editor opens on your empty project. You will not use the Code view in this lesson.

## Make the ground (clicking)

5. **Get Kenney's pictures** (build 48 or newer; once, if you did not do it for another lesson). In your web browser open [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file; do the same with [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain). You need: from *Scribble Dungeons* (folder `Tilesheet`) `tilesheet.png` (the tile sheet); from *Scribble Platformer* (folder `PNG/Default`) `character_roundGreen.png` (the bean), `character_roundRed.png` (the red bean) and `tile_coin.png` (the coin).
6. **Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to a folder, select its files (hold **Ctrl** and click each) and click **Open**; a small **Import** window lists them: click its **Import** button. Do this once for each folder. (Or drag the files from your file manager onto the editor window.) They land in your project's `assets/textures/` folder. Keep their names: the graph asks for them by name.
7. Only now press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the tab reads the list of pictures once, gap G78.)
8. In **Tile picture**, click the **Picture** box, pick `assets/textures/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.
9. Scroll to **Dungeon**. Click the round button **Side-scroller** beside **View**. Leave everything else as it is (**Seed** 1, **Floor tile** 1, **Wall tile** 7). Click **Make dungeon**: a row of chambers made of brown plank walls appears, with gravity on.
10. Scroll the 2D tab back to the top and click **Save**. The ground is kept in `twod_project.json`. The first chamber has a flat floor at height 2 and the bean will start at 3.5 across.

## Build the graph

11. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas.
12. **Name the graph.** In the **Inspector** on the right, click the box beside **Name** (it says `New graph`), press **Ctrl+A**, type `side` and press **Enter**. The name shows above the facts, and Save will use it for the file. (The **Name** box shows while no single node is picked: click an empty spot of the canvas if it is gone.)
13. **Make room.** This graph is big. Click the three small buttons at the top right, **Side bar**, **Bottom panel** and **Inspector**, to hide them: the canvas gets the whole window (**[proven]** in batch 54; in batches 49 to 51 the **Project** and **Assistant** panels stayed, gap G88). The same buttons bring them back.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: remember where you put each one. If the nodes do not fit, move the canvas by dragging with the right mouse button (**[proven]** in lesson n2). For a wire too long to see both of its ends, roll the wheel out one step, drag the wire, and roll back (**[proven]** in lesson n2). Roll the mouse wheel to zoom, but keep the number above the canvas at **57%** or more while you type and wire: below that the nodes hide their pin names and value boxes, and nothing says so (**[proven]** at 50%, gap G95). Zoomed too far? Roll the wheel the other way and they come back. You can also click a node and type its values in the **Inspector** on the right (bring it back with its button at the top right if you hid it) (**[theory]**).

### The look

The first chain runs once, when the game starts: the background colour, three sprite sheets (each picture is a sheet of one cell: 1 column, 1 row) and the Kenney credit as a line of text at the bottom of the screen.

14. **Add When the game starts** (section **When**).
15. **Add 2D background colour** (section **2D**). Type: **Colour** `0.3 0.36 0.46`.
16. **Add Load a sprite sheet (the bean)** (section **2D**). Type: **Name** `hero`; **Picture file** `character_roundGreen.png`.
17. **Add Load a sprite sheet (the coin)** (section **2D**). Type: **Name** `coin`; **Picture file** `tile_coin.png`.
18. **Add Load a sprite sheet (the red bean)** (section **2D**). Type: **Name** `bean`; **Picture file** `character_roundRed.png`.
19. **Add Show text on screen (the credit)** (section **Screen**). Type: **Name** `credit`; **Text** `Art: Kenney (kenney.nl), CC0`; **Top (pixels)** `680`.

Now the wires for **the look**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

20. Drag from the white pin of **When the game starts** to the white pin of **2D background colour**.
21. Drag from the white pin of **2D background colour** to the white pin of **Load a sprite sheet (the bean)**.
22. Drag from the white pin of **Load a sprite sheet (the bean)** to the white pin of **Load a sprite sheet (the coin)**.
23. Drag from the white pin of **Load a sprite sheet (the coin)** to the white pin of **Load a sprite sheet (the red bean)**.
24. Drag from the white pin of **Load a sprite sheet (the red bean)** to the white pin of **Show text on screen (the credit)**.

### The hero and the red bean

Still the start chain: a 2D body for the bean (a box that falls and slides along the walls), remembered under the name `hero`; its picture, remembered as `heroSprite`; the same for the red bean, but as a body that is *not solid*: it only senses touching.

25. **Add Make a 2D body (the hero)** (section **2D**). Type: **Where** `3.5 2.5 0`; **Size** `0.7 1 0`.
26. **Add Remember (the hero body)** (section **Remember**). Type: **Name** `hero`.
27. **Add Place (where the hero starts)** (section **Values**). Type: **Across** `3.5`; **Up** `2.5`; **Along** `0`.
28. **Add Show a sprite (the hero's picture)** (section **2D**). Type: **Size** `1.1 1.1 0`.
29. **Add Remember (the hero's picture)** (section **Remember**). Type: **Name** `heroSprite`.
30. **Add Make a 2D body (the red bean)** (section **2D**). Type: **Where** `13 2.5 0`; **Size** `0.7 1 0`; **Solid** `no`.
31. **Add Remember (the red bean body)** (section **Remember**). Type: **Name** `bean`.
32. **Add Place (where the red bean stands)** (section **Values**). Type: **Across** `13`; **Up** `2.5`; **Along** `0`.
33. **Add Show a sprite (the red bean's picture)** (section **2D**). Type: **Size** `1.1 1.1 0`.

Now the wires for **the hero and the red bean**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

34. Drag from the white pin of **Show text on screen (the credit)** to the white pin of **Make a 2D body (the hero)**.
35. Drag from the white pin of **Make a 2D body (the hero)** to the white pin of **Remember (the hero body)**.
36. Drag from the **Body** pin of **Make a 2D body (the hero)** to the **Value** pin of **Remember (the hero body)**.
37. Drag from the white pin of **Remember (the hero body)** to the white pin of **Show a sprite (the hero's picture)**.
38. Drag from the **Sheet** pin of **Load a sprite sheet (the bean)** to the **Sheet** pin of **Show a sprite (the hero's picture)**.
39. Drag from the **Place** pin of **Place (where the hero starts)** to the **Where** pin of **Show a sprite (the hero's picture)**.
40. Drag from the white pin of **Show a sprite (the hero's picture)** to the white pin of **Remember (the hero's picture)**.
41. Drag from the **Sprite** pin of **Show a sprite (the hero's picture)** to the **Value** pin of **Remember (the hero's picture)**.
42. Drag from the white pin of **Remember (the hero's picture)** to the white pin of **Make a 2D body (the red bean)**.
43. Drag from the white pin of **Make a 2D body (the red bean)** to the white pin of **Remember (the red bean body)**.
44. Drag from the **Body** pin of **Make a 2D body (the red bean)** to the **Value** pin of **Remember (the red bean body)**.
45. Drag from the white pin of **Remember (the red bean body)** to the white pin of **Show a sprite (the red bean's picture)**.
46. Drag from the **Sheet** pin of **Load a sprite sheet (the red bean)** to the **Sheet** pin of **Show a sprite (the red bean's picture)**.
47. Drag from the **Place** pin of **Place (where the red bean stands)** to the **Where** pin of **Show a sprite (the red bean's picture)**.

### The coins

Still the start chain: a list of five coin places, and two empty lists for the coins' bodies and pictures. **For each** coin place: make a body that is not solid, make its picture, and keep both numbers in their lists.

48. **Add A new empty list (the coin places)** (section **Lists**).
49. **Add Place (coin 1)** (section **Values**). Type: **Across** `5.5`; **Up** `2.5`; **Along** `0`.
50. **Add Add to a list (coin 1)** (section **Lists**).
51. **Add Place (coin 2)** (section **Values**). Type: **Across** `7`; **Up** `2.5`; **Along** `0`.
52. **Add Add to a list (coin 2)** (section **Lists**).
53. **Add Place (coin 3)** (section **Values**). Type: **Across** `8.5`; **Up** `2.5`; **Along** `0`.
54. **Add Add to a list (coin 3)** (section **Lists**).
55. **Add Place (coin 4)** (section **Values**). Type: **Across** `10`; **Up** `2.5`; **Along** `0`.
56. **Add Add to a list (coin 4)** (section **Lists**).
57. **Add Place (coin 5)** (section **Values**). Type: **Across** `11.5`; **Up** `2.5`; **Along** `0`.
58. **Add Add to a list (coin 5)** (section **Lists**).
59. **Add Remember (the coin places)** (section **Remember**). Type: **Name** `places`.
60. **Add A new empty list (the coin bodies)** (section **Lists**).
61. **Add Remember (the coin bodies)** (section **Remember**). Type: **Name** `coinBodies`.
62. **Add A new empty list (the coin pictures)** (section **Lists**).
63. **Add Remember (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
64. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
65. **Add For each (every coin place)** (section **Then**).
66. **Add Make a 2D body (a coin body)** (section **2D**). Type: **Size** `0.5 0.5 0`; **Solid** `no`.
67. **Add Remembered (the coin bodies)** (section **Remember**). Type: **Name** `coinBodies`.
68. **Add Add to a list (keep the body)** (section **Lists**).
69. **Add Show a sprite (a coin picture)** (section **2D**). Type: **Size** `0.6 0.6 0`.
70. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
71. **Add Add to a list (keep the picture)** (section **Lists**).

Now the wires for **the coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

72. Drag from the **List** pin of **A new empty list (the coin places)** to the **List** pin of **Add to a list (coin 1)**.
73. Drag from the **Place** pin of **Place (coin 1)** to the **Item** pin of **Add to a list (coin 1)**.
74. Drag from the white pin of **Show a sprite (the red bean's picture)** to the white pin of **Add to a list (coin 1)**.
75. Drag from the **List** pin of **Add to a list (coin 1)** to the **List** pin of **Add to a list (coin 2)**.
76. Drag from the **Place** pin of **Place (coin 2)** to the **Item** pin of **Add to a list (coin 2)**.
77. Drag from the white pin of **Add to a list (coin 1)** to the white pin of **Add to a list (coin 2)**.
78. Drag from the **List** pin of **Add to a list (coin 2)** to the **List** pin of **Add to a list (coin 3)**.
79. Drag from the **Place** pin of **Place (coin 3)** to the **Item** pin of **Add to a list (coin 3)**.
80. Drag from the white pin of **Add to a list (coin 2)** to the white pin of **Add to a list (coin 3)**.
81. Drag from the **List** pin of **Add to a list (coin 3)** to the **List** pin of **Add to a list (coin 4)**.
82. Drag from the **Place** pin of **Place (coin 4)** to the **Item** pin of **Add to a list (coin 4)**.
83. Drag from the white pin of **Add to a list (coin 3)** to the white pin of **Add to a list (coin 4)**.
84. Drag from the **List** pin of **Add to a list (coin 4)** to the **List** pin of **Add to a list (coin 5)**.
85. Drag from the **Place** pin of **Place (coin 5)** to the **Item** pin of **Add to a list (coin 5)**.
86. Drag from the white pin of **Add to a list (coin 4)** to the white pin of **Add to a list (coin 5)**.
87. Drag from the white pin of **Add to a list (coin 5)** to the white pin of **Remember (the coin places)**.
88. Drag from the **List** pin of **Add to a list (coin 5)** to the **Value** pin of **Remember (the coin places)**.
89. Drag from the white pin of **Remember (the coin places)** to the white pin of **Remember (the coin bodies)**.
90. Drag from the **List** pin of **A new empty list (the coin bodies)** to the **Value** pin of **Remember (the coin bodies)**.
91. Drag from the white pin of **Remember (the coin bodies)** to the white pin of **Remember (the coin pictures)**.
92. Drag from the **List** pin of **A new empty list (the coin pictures)** to the **Value** pin of **Remember (the coin pictures)**.
93. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **For each (every coin place)**.
94. Drag from the white pin of **Remember (the coin pictures)** to the white pin of **For each (every coin place)**.
95. Drag from the white **Each** pin of **For each (every coin place)** to the white pin of **Make a 2D body (a coin body)**.
96. Drag from the **Item** pin of **For each (every coin place)** to the **Where** pin of **Make a 2D body (a coin body)**.
97. Drag from the **Value** pin of **Remembered (the coin bodies)** to the **List** pin of **Add to a list (keep the body)**.
98. Drag from the **Body** pin of **Make a 2D body (a coin body)** to the **Item** pin of **Add to a list (keep the body)**.
99. Drag from the white pin of **Make a 2D body (a coin body)** to the white pin of **Add to a list (keep the body)**.
100. Drag from the **Sheet** pin of **Load a sprite sheet (the coin)** to the **Sheet** pin of **Show a sprite (a coin picture)**.
101. Drag from the **Item** pin of **For each (every coin place)** to the **Where** pin of **Show a sprite (a coin picture)**.
102. Drag from the white pin of **Add to a list (keep the body)** to the white pin of **Show a sprite (a coin picture)**.
103. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Add to a list (keep the picture)**.
104. Drag from the **Sprite** pin of **Show a sprite (a coin picture)** to the **Item** pin of **Add to a list (keep the picture)**.
105. Drag from the white pin of **Show a sprite (a coin picture)** to the white pin of **Add to a list (keep the picture)**.

### Running and jumping

The every-frame chain begins. **Run with a body** gives the bean the sideways speed the **move** controls ask for (A and D, the arrows or the stick), times 5. If **jump** (the space bar) was just pressed, **Jump with a body** throws the bean up, but only when it stands on the ground.

106. **Add Every frame** (section **When**).
107. **Add Remembered (the hero body)** (section **Remember**). Type: **Name** `hero`.
108. **Add Stick or arrows of an action** (section **Keys**). Type: **Action** `move`.
109. **Add Across of a place** (section **Values**).
110. **Add Times (metres a second)** (section **Values**). Type: **B** `5`.
111. **Add Run with a body** (section **2D**).
112. **Add Action was just pressed** (section **Keys**). Type: **Action** `jump`.
113. **Add If (jump pressed?)** (section **Then**).
114. **Add Jump with a body** (section **2D**). Type: **Speed** `9`.

Now the wires for **running and jumping**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

115. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Across of a place**.
116. Drag from the **Across** pin of **Across of a place** to the **A** pin of **Times (metres a second)**.
117. Drag from the white pin of **Every frame** to the white pin of **Run with a body**.
118. Drag from the **Value** pin of **Remembered (the hero body)** to the **Body** pin of **Run with a body**.
119. Drag from the **Result** pin of **Times (metres a second)** to the **Across** pin of **Run with a body**.
120. Drag from the white pin of **Run with a body** to the white pin of **If (jump pressed?)**.
121. Drag from the **Pressed** pin of **Action was just pressed** to the **Is it so?** pin of **If (jump pressed?)**.
122. Drag from the white **Yes** pin of **If (jump pressed?)** to the white pin of **Jump with a body**.
123. Drag from the **Value** pin of **Remembered (the hero body)** to the **Body** pin of **Jump with a body**.

### The picture, the camera and the coin line

Still every frame: the bean's picture is put where its body is (a picture does not follow a body by itself), the camera looks at the bean, and the line `Coins: n` is shown.

124. **Add Where is the body (the hero)** (section **2D**).
125. **Add Remembered (the hero's picture)** (section **Remember**). Type: **Name** `heroSprite`.
126. **Add Move a sprite (the hero's picture)** (section **2D**).
127. **Add 2D camera looks at** (section **2D**). Type: **Height** `10`.
128. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
129. **Add Join words (the coin line)** (section **Values**). Type: **A** `Coins: `.
130. **Add Show text on screen (coins so far)** (section **Screen**). Type: **Name** `coins`.

Now the wires for **the picture, the camera and the coin line**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

131. Drag from the **Value** pin of **Remembered (the hero body)** to the **Body** pin of **Where is the body (the hero)**.
132. Drag from the white **No** pin of **If (jump pressed?)** to the white pin of **Move a sprite (the hero's picture)**.
133. Drag from the white pin of **Jump with a body** to the white pin of **Move a sprite (the hero's picture)**.
134. Drag from the **Value** pin of **Remembered (the hero's picture)** to the **Sprite** pin of **Move a sprite (the hero's picture)**.
135. Drag from the **Where** pin of **Where is the body (the hero)** to the **Where** pin of **Move a sprite (the hero's picture)**.
136. Drag from the white pin of **Move a sprite (the hero's picture)** to the white pin of **2D camera looks at**.
137. Drag from the **Where** pin of **Where is the body (the hero)** to the **At** pin of **2D camera looks at**.
138. Drag from the **Value** pin of **Remembered (coins so far)** to the **B** pin of **Join words (the coin line)**.
139. Drag from the white pin of **2D camera looks at** to the white pin of **Show text on screen (coins so far)**.
140. Drag from the **Words** pin of **Join words (the coin line)** to the **Text** pin of **Show text on screen (coins so far)**.

### Touching

Still every frame, **Do it again** five times, once per coin. If the bean touches the coin and the coin is not taken yet: mark it taken, park the coin's body far away, take its picture away, add one to the coins so far.

141. **Add Do it again (once per coin)** (section **Then**). Type: **Times** `5`.
142. **Add Remembered (the coin bodies, copy 2)** (section **Remember**). Type: **Name** `coinBodies`.
143. **Add Item of a list (this coin's body)** (section **Lists**).
144. **Add Two bodies touch (hero and this coin)** (section **2D**).
145. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
146. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
147. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
148. **Add Both (touching and not taken)** (section **Values**).
149. **Add If (pick it up?)** (section **Then**).
150. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
151. **Add Remembered (the coin pictures, copy 2)** (section **Remember**). Type: **Name** `coinPictures`.
152. **Add Item of a list (this coin's picture)** (section **Lists**).
153. **Add Place (far away)** (section **Values**). Type: **Across** `-100`; **Up** `-100`; **Along** `0`.
154. **Add Put a body at (park the coin body)** (section **2D**).
155. **Add Remove a 2D thing (the coin picture)** (section **2D**).
156. **Add Add (one more)** (section **Values**). Type: **B** `1`.
157. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **touching**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

158. Drag from the white pin of **Show text on screen (coins so far)** to the white pin of **Do it again (once per coin)**.
159. Drag from the **Value** pin of **Remembered (the coin bodies, copy 2)** to the **List** pin of **Item of a list (this coin's body)**.
160. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's body)**.
161. Drag from the **Value** pin of **Remembered (the hero body)** to the **First body** pin of **Two bodies touch (hero and this coin)**.
162. Drag from the **Item** pin of **Item of a list (this coin's body)** to the **Second body** pin of **Two bodies touch (hero and this coin)**.
163. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
164. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
165. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
166. Drag from the **Touching** pin of **Two bodies touch (hero and this coin)** to the **A** pin of **Both (touching and not taken)**.
167. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (touching and not taken)**.
168. Drag from the white **Each** pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
169. Drag from the **Both?** pin of **Both (touching and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
170. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
171. Drag from the white **Yes** pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
172. Drag from the **Value** pin of **Remembered (the coin pictures, copy 2)** to the **List** pin of **Item of a list (this coin's picture)**.
173. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's picture)**.
174. Drag from the **Item** pin of **Item of a list (this coin's body)** to the **Body** pin of **Put a body at (park the coin body)**.
175. Drag from the **Place** pin of **Place (far away)** to the **Where** pin of **Put a body at (park the coin body)**.
176. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Put a body at (park the coin body)**.
177. Drag from the **Item** pin of **Item of a list (this coin's picture)** to the **Sprite or body** pin of **Remove a 2D thing (the coin picture)**.
178. Drag from the white pin of **Put a body at (park the coin body)** to the white pin of **Remove a 2D thing (the coin picture)**.
179. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
180. Drag from the white pin of **Remove a 2D thing (the coin picture)** to the white pin of **Remember (count it)**.
181. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The red bean

Last: if the bean touches the red bean, **Put a body at** sends it back to the start.

182. **Add Remembered (the red bean body)** (section **Remember**). Type: **Name** `bean`.
183. **Add Two bodies touch (hero and red bean)** (section **2D**).
184. **Add If (touching the red bean?)** (section **Then**).
185. **Add Place (back to the start)** (section **Values**). Type: **Across** `3.5`; **Up** `2.5`; **Along** `0`.
186. **Add Put a body at (the hero)** (section **2D**).

Now the wires for **the red bean**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

187. Drag from the **Value** pin of **Remembered (the hero body)** to the **First body** pin of **Two bodies touch (hero and red bean)**.
188. Drag from the **Value** pin of **Remembered (the red bean body)** to the **Second body** pin of **Two bodies touch (hero and red bean)**.
189. Drag from the white **Done** pin of **Do it again (once per coin)** to the white pin of **If (touching the red bean?)**.
190. Drag from the **Touching** pin of **Two bodies touch (hero and red bean)** to the **Is it so?** pin of **If (touching the red bean?)**.
191. Drag from the white **Yes** pin of **If (touching the red bean?)** to the white pin of **Put a body at (the hero)**.
192. Drag from the **Value** pin of **Remembered (the hero body)** to the **Body** pin of **Put a body at (the hero)**.
193. Drag from the **Place** pin of **Place (back to the start)** to the **Where** pin of **Put a body at (the hero)**.

194. Press **Ctrl+S**. The graph is saved as `graphs/side.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)).
195. Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The chamber of plank walls appears on a slate-blue background, the green bean stands on the floor, the red bean waits at the far end, the coins lie in a row, `Coins: 0` is at the top left and Kenney's credit low on the left. **A** and **D** (or the arrows) run, **Space** jumps; each coin vanishes when touched and the line counts up; touching the red bean sends the bean back to the start. 

## What it looked like (the click-through)

![Make dungeon, Side-scroller view: chambers of plank walls in the game view](lessons-media/lesson-n3-b50-ground.jpg)
*Make dungeon, Side-scroller view: chambers of plank walls in the game view*

![The finished graph after Ctrl+S: No problems; the status line at the bottom names graphs/side.graph.json](lessons-media/lesson-n3-b50-graph.jpg)
*The finished graph after Ctrl+S: No problems; the status line at the bottom names graphs/side.graph.json*

![Play: the green bean on the floor, five coins in a row, the red bean at the far end, Coins: 0](lessons-media/lesson-n3-b50-play-start.jpg)
*Play: the green bean on the floor, five coins in a row, the red bean at the far end, Coins: 0*

![After D: the camera followed the bean, three coins gone, Coins: 3; the white words have a dark edge](lessons-media/lesson-n3-b50-play-coins.jpg)
*After D: the camera followed the bean, three coins gone, Coins: 3; the white words have a dark edge*

![Space: the bean in the air above the floor](lessons-media/lesson-n3-b50-play-jump.jpg)
*Space: the bean in the air above the floor*

![After A: the bean walked back to the left; the red bean further off](lessons-media/lesson-n3-b50-play-back.jpg)
*After A: the bean walked back to the left; the red bean further off*

## A real run, on a Blank project

A test script <!-- tools/lessons/check_node_lessons.py --> makes the ground with the same editor code that **Make dungeon** uses (a test writes the `twod_project.json`) <!-- TwoDFixtures -->, puts the graph in a Blank project, runs the game headless with an input tape (**D** held from frame 30 to 128, **Space** at frame 135) and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:

![frame 40: a floor of brown plank blocks on a slate-blue background; the green bean at the left, five coin discs in a row and the red bean at the far right; `Coins: 0` top left, Kenney's credit bottom left](lessons-media/lesson-n3-side-1.jpg)
*frame 40: a floor of brown plank blocks on a slate-blue background; the green bean at the left, five coin discs in a row and the red bean at the far right; `Coins: 0` top left, Kenney's credit bottom left*

![frame 100 (D held since frame 30): the camera has followed the bean along the floor; `Coins: 3`, two coin discs still ahead, the red bean beyond them](lessons-media/lesson-n3-side-2.jpg)
*frame 100 (D held since frame 30): the camera has followed the bean along the floor; `Coins: 3`, two coin discs still ahead, the red bean beyond them*

![frame 150: `Coins: 5`; the bean is in the air, jumping (Space at frame 135) beside the red bean, which it has not touched](lessons-media/lesson-n3-side-3.jpg)
*frame 150: `Coins: 5`; the bean is in the air, jumping (Space at frame 135) beside the red bean, which it has not touched*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **2D background colour** (step) | 2D | Fills the screen with a colour first (for a 2D game with no 3D world); each part is between 0 and 1 | in: **flow in**, **Colour**; out: **flow out** |
| **Load a sprite sheet** (step) | 2D | Names a picture cut into columns and rows of cells, so cells can be drawn as sprites | in: **flow in**, **Name**, **Picture file**, **Columns**, **Rows**, **Smooth**; out: **flow out**, **Sheet** |
| **Show text on screen** (step) | Screen | Shows a line of text in the screen's corner with a dark edge, so it reads on any floor; the same Name changes the same line (a score); Colour is red, green, blue between 0 and 1 | in: **flow in**, **Name**, **Text**, **Left (pixels)**, **Top (pixels)**, **Colour**; out: **flow out** |
| **Make a 2D body** (step) | 2D | A box that falls, slides along the tiles and never goes through walls; a body that is not solid only senses touching (coins, doors) | in: **flow in**, **Where**, **Size**, **Solid**, **Stays put**, **Gravity**; out: **flow out**, **Body** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Place** (value) | Values | A place: across, up, along | in: **Across**, **Up**, **Along**; out: **Place** |
| **Show a sprite** (step) | 2D | Draws one cell of a sheet at a place (across, up) with a size, and gives back the sprite to change later | in: **flow in**, **Sheet**, **Cell**, **Where**, **Size**, **Follows body**; out: **flow out**, **Sprite** |
| **A new empty list** (value) | Lists | An empty list to add things to | in: none; out: **List** |
| **Add to a list** (step) | Lists | Puts an item at the end of a list | in: **flow in**, **List**, **Item**; out: **flow out**, **List** |
| **Remembered** (value) | Remember | What was remembered under this name (for this thing), or Else when nothing was | in: **Name**, **Else**; out: **Value** |
| **For each** (flow) | Then | Does the Each way once for every item of a list, with Item as that one, then goes on Done | in: **flow in**, **List**; out: **Each**, **Item**, **Done** |
| **Every frame** (event) | When | Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took | in: none; out: **flow out**, **Seconds** |
| **Stick or arrows of an action** (value) | Keys | Where a stick or the arrow keys of an action point: across (right is plus) and up (up is plus) | in: **Action**; out: **Direction** |
| **Across of a place** (value) | Values | The across number of a place | in: **Place**; out: **Across** |
| **Times** (value) | Values | A times B (a place times a number makes it longer) | in: **A**, **B**; out: **Result** |
| **Run with a body** (step) | 2D | Sets how fast a body goes across, in units a second (negative is left); falling and jumping are left alone | in: **flow in**, **Body**, **Across**; out: **flow out** |
| **Action was just pressed** (value) | Keys | Yes on the one frame an action goes down | in: **Action**; out: **Pressed** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Jump with a body** (step) | 2D | Throws a body upwards when it stands on the ground; does nothing in the air | in: **flow in**, **Body**, **Speed**; out: **flow out** |
| **Where is the body** (value) | 2D | Where a body stands now (across, up) | in: **Body**; out: **Where** |
| **Move a sprite** (step) | 2D | Puts a sprite at a place (across, up) | in: **flow in**, **Sprite**, **Where**; out: **flow out** |
| **2D camera looks at** (step) | 2D | Points the 2D view at a place (across, up), showing this many units from top to bottom | in: **flow in**, **At**, **Height**; out: **flow out** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **Two bodies touch** (value) | 2D | Yes when a body that is not solid (a coin) overlaps another body this step | in: **First body**, **Second body**; out: **Touching** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **Put a body at** (step) | 2D | Puts a body at a place (across, up) | in: **flow in**, **Body**, **Where**; out: **flow out** |
| **Remove a 2D thing** (step) | 2D | Takes a sprite or a body away | in: **flow in**, **Sprite or body**; out: **flow out** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |

## The Lua your graph became

Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.

```lua
-- Made from the node graph "Side": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "character_roundGreen.png", 1, 1, false) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "tile_coin.png", 1, 1, false) -- Load a sprite sheet
  local n5 = node.twodAtlas("bean", "character_roundRed.png", 1, 1, false) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680, Vec(1, 1, 1)) -- Show text on screen
  local n7 = node.twodBody(Vec(3.5, 2.5, 0), Vec(0.7, 1, 0), true, false, 1) -- Make a 2D body
  remember(me, "hero", n7) -- Remember
  local n10 = node.twodSprite(n3, 0, Vec(3.5, 2.5, 0), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n10) -- Remember
  local n12 = node.twodBody(Vec(13, 2.5, 0), Vec(0.7, 1, 0), false, false, 1) -- Make a 2D body
  remember(me, "bean", n12) -- Remember
  local n15 = node.twodSprite(n5, 0, Vec(13, 2.5, 0), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  local n18 = node.listAdd(node.newList(), Vec(5.5, 2.5, 0)) -- Add to a list
  local n20 = node.listAdd(n18, Vec(7, 2.5, 0)) -- Add to a list
  local n22 = node.listAdd(n20, Vec(8.5, 2.5, 0)) -- Add to a list
  local n24 = node.listAdd(n22, Vec(10, 2.5, 0)) -- Add to a list
  local n26 = node.listAdd(n24, Vec(11.5, 2.5, 0)) -- Add to a list
  remember(me, "places", n26) -- Remember
  remember(me, "coinBodies", node.newList()) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it33 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n34 = node.twodBody(it33, Vec(0.5, 0.5, 0), false, false, 1) -- Make a 2D body
    local n36 = node.listAdd(recall(me, "coinBodies", 0), n34) -- Add to a list
    local n37 = node.twodSprite(n4, 0, it33, Vec(0.6, 0.6, 0), nil) -- Show a sprite
    local n39 = node.listAdd(recall(me, "coinPictures", 0), n37) -- Add to a list
  end
end
hook.Add("Think", "graph:Side#40", function(dt) local e40 = { dt = dt } -- Every frame
  node.twodRun(recall(me, "hero", 0), (node.partX(node.stick("move")) * 5)) -- Run with a body
  if node.actionPressed("jump") then -- If
    node.twodJump(recall(me, "hero", 0), 9) -- Jump with a body
    node.twodSpriteAt(recall(me, "heroSprite", 0), node.twodBodyPosition(recall(me, "hero", 0))) -- Move a sprite
    node.twodCamera(node.twodBodyPosition(recall(me, "hero", 0)), 10) -- 2D camera looks at
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
    for i56 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (node.twodTouching(recall(me, "hero", 0), node.listGet(recall(me, "coinBodies", 0), i56)) and (recall(me, ("c" .. tostring(i56)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i56)), 1) -- Remember
        node.twodMoveBody(node.listGet(recall(me, "coinBodies", 0), i56), Vec(-100, -100, 0)) -- Put a body at
        node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i56)) -- Remove a 2D thing
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if node.twodTouching(recall(me, "hero", 0), recall(me, "bean", 0)) then -- If
      node.twodMoveBody(recall(me, "hero", 0), Vec(3.5, 2.5, 0)) -- Put a body at
    else
    end
  else
    node.twodSpriteAt(recall(me, "heroSprite", 0), node.twodBodyPosition(recall(me, "hero", 0))) -- Move a sprite
    node.twodCamera(node.twodBodyPosition(recall(me, "hero", 0)), 10) -- 2D camera looks at
    node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
    for i56 = 1, math.min(1000, math.floor(5)) do -- Do it again
      if (node.twodTouching(recall(me, "hero", 0), node.listGet(recall(me, "coinBodies", 0), i56)) and (recall(me, ("c" .. tostring(i56)), 0) == 0)) then -- If
        remember(me, ("c" .. tostring(i56)), 1) -- Remember
        node.twodMoveBody(node.listGet(recall(me, "coinBodies", 0), i56), Vec(-100, -100, 0)) -- Put a body at
        node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i56)) -- Remove a 2D thing
        remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
      else
      end
    end
    if node.twodTouching(recall(me, "hero", 0), recall(me, "bean", 0)) then -- If
      node.twodMoveBody(recall(me, "hero", 0), Vec(3.5, 2.5, 0)) -- Put a body at
    else
    end
  end
end)
start1()
```

How to read it:

- `node.twodAtlas(...)` is **Load a sprite sheet**, `node.twodBody(pos, size, solid)` is **Make a 2D body**, `node.twodSprite(...)` is **Show a sprite**; they give back numbers that the graph remembers.
- `node.twodRun(body, speed)` is **Run with a body**: it only sets the sideways speed and leaves falling alone. `node.twodJump(body, 9)` is **Jump with a body**: it does nothing in the air.
- `node.actionPressed("jump")` is **Action was just pressed**; `node.stick("move")` is **Stick or arrows of an action**: `move` and `jump` are controls every game already has.
- `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at** (10 is how many units fit top to bottom).
- `node.twodTouching(a, b)` is **Two bodies touch**: yes when the bean overlaps a body that is not solid, such as a coin.
- `node.twodMoveBody(hero, Vec(3.5, 2.5, 0))` is **Put a body at**. A taken coin's body is put at `-100, -100` instead of being removed, because removing a body is not possible yet (gap G19).
- The same `if ... else ... end` appears twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**After every saved change here, open the project again (build 60 and older).** The editor keeps the game running while you work. This graph writes text on the screen, and saving a change while the game runs breaks that game: **Play** shows only the level, and **Problems** shows errors (gap G97). So after you save, close the editor, open your project again, then press **Play**. The saved graph is fine. **[proven]** here: seen in the batch 59 download; a fresh start with the wire off was checked without a mouse. Build 61 fixes this, so there you do not need to reopen: **[proven]** on 2026-11-26 with a small graph that writes text, saved twice while the game ran.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Run with a body**: **Alt+click** it (or right-click it).
2. The 14 nodes that used to hang on it (all of the every-frame chain: the jump, the picture, the camera, the coin line, the coins and the red bean) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Save with **Ctrl+S** (the game runs the graph as it is saved), on build 60 and older close the editor and open your project again, then press **Play**: the chamber, the bean and the coins are there, but **A**, **D** and **Space** do nothing, nothing counts and the red bean does nothing.
3. Drag a wire from **Every frame** to **Run with a body** again. The bulbs go out. Save with **Ctrl+S** again.

**Mistake 2: words in a number box.**

1. Click the box next to **Speed** on **Jump with a body** and type `high` instead of `9`.
2. Press **Enter**. The box does not take it: a red line under the box says **Not a number: A number (3, 0.5, -2).** and the graph stays as it was.

   In plain words: *Speed wants a number, and `high` is words.*
3. Press **Esc** to close the box. The old number is still there.

   A graph file changed by hand could still hold such a value; then the list under the canvas says (as the test checked):

   ```
   error G004: "high" is not a number (Speed)
   ```

**Mistake 3: a wire that does not fit.**

1. Drag from the **Touching** pin of **Two bodies touch (hero and this coin)** (a yes/no) to the **Across** pin of **Run with a body** (a number).
2. The wire does not stay, and the line at the bottom of the window says **Those two pins don't fit together**. (While you drag, a pin that cannot take it fades **[theory]**.) The editor does not let a yes/no into a number slot.
   (The test checked it too: the connection is refused.) Nothing needs fixing.

## What you have

A Blank project with the ground from the 2D panel and one graph, `graphs/side.graph.json`: a bean that runs and jumps with the Kenney art, five coins that vanish and count, a red bean that sends you home, a following camera and the credit on screen. Built by mouse on build 50.

## What is not there yet (so you are not surprised)

What Lesson 4 (typed) does that this one can not, and the gap each one is (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):

| Lesson 4 has | Here | Why |
|---|---|---|
| The dungeon's start, coins and enemies come from `twod.dungeon` | typed places | no node gives the dungeon (G30); the tile map node that is coming is the first step |
| Platforms and a floor from tiles | the ground comes from the 2D panel | **Make a 2D body** always falls: no `stays put` choice, so a floor can not be made from bodies (G31) |
| Smooth, un-jagged pictures | the pictures are drawn with the plain filter | **Load a sprite sheet** has no `smooth` choice (G32) |
| Sword, bow, spear; jump on the red bean to beat it; red beans that chase | not made | pieces exist (**For each**, **Run with a body**, **Speed of a body**), but it would double this lesson |
| A body goes away when beaten | the body is parked far away | `twod.remove` can not take a body away, and a body and a sprite can share one number (G19) |
| A picture that follows its body | **Move a sprite** every frame | **Show a sprite** has no `follow this body` choice (G33) |
