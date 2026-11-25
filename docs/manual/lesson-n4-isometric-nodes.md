# Series 2, lesson 4: the isometric game with nodes (as far as they go today)

**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and
its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),
and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

This is the node-editor twin of [Lesson 3](lesson-3-isometric.md), cut down to what the nodes can do today: a green bean that **walks on the dungeon's flat grid**
while it is **drawn on the diamond**, five coins that vanish and are **counted**, a door that needs all five and **E**, a camera that follows, and Kenney's credit on the screen.
Everything is nodes, no typed code. **What is missing is said at the end:** the walls do not stop the bean, there are no red beans or weapons, and the dungeon's numbers are typed.

**The sums.** There is no node for `twod.isoScreen` yet, so the lesson does the sum with ordinary nodes. A place on the flat grid `(x, y)` is drawn at: across = `x + y`, up = `(y - x) / 2 - 18`.
The 18 is half the dungeon's height (36 tiles, the dungeon this lesson makes); for another height, use half of it. (The sums were read from `twod.isoScreen` itself: `(1, 0)` is drawn at `(1, -18.5)`, `(0, 1)` at `(1, -17.5)`, `(26, 3)` at `(29, -29.5)`.)

The ground is the isometric dungeon from the 2D panel, as in Lesson 3. You start from an empty **Blank** project. Time: about 2 hours (it is the biggest graph yet). No terminal.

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

1. **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. In the box that opens, click the **Name** field and type `my_iso_game`.
3. Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. Click **Make and open**. The editor opens on your empty project. The Scene list on the left shows only a sun and a camera.

The editor opens on your empty project. You will not use the Code view in this lesson.

## Make the ground (clicking)

5. **Put Kenney's pictures in your project.** Click the **Assets** view (the cube icon on the left edge), then **Import** and choose, from Kenney's *Scribble Dungeons*, `tilesheet.png` (the tile sheet), `green_character.png` (the bean) and `License.txt`, and from *Scribble Platformer* `tile_coin.png` and `tile_door.png`. They land in your project's `assets/kenney/` folder. **[theory]**: the import window is the computer's own file window, which the test driver can not click yet.
6. Press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom.
7. In **Tile picture**, click the **Picture** box, pick `kenney/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.
8. Scroll to **Dungeon**. Set **View** to **Isometric**. Click the brown plank tile and **Wall = picked tile**, click the plain cream tile and **Floor = picked tile**. Leave **Seed** at 1. Click **Make dungeon**: a diamond of rooms appears.
9. Click **Save**. The ground is kept in `twod_project.json`. The first room is on the grid from `(23, 1)` to `(29, 6)`; the bean will start in it at `(26.5, 3.5)`.

## Build the graph

10. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas. **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: drag a node near its label.

### The look

The first chain runs once, when the game starts: the background colour, three sprite sheets and the Kenney credit as a line of text at the bottom of the screen.

11. **Add When the game starts** (section **When**).
12. **Add 2D background colour** (section **2D**). Type: **Colour** `0.3 0.36 0.46`.
13. **Add Load a sprite sheet (the bean)** (section **2D**). Type: **Name** `hero`; **Picture file** `assets/kenney/green_character.png`.
14. **Add Load a sprite sheet (the coin)** (section **2D**). Type: **Name** `coin`; **Picture file** `assets/kenney/tile_coin.png`.
15. **Add Load a sprite sheet (the door)** (section **2D**). Type: **Name** `door`; **Picture file** `assets/kenney/tile_door.png`.
16. **Add Show text on screen (the credit)** (section **Screen**). Type: **Name** `credit`; **Text** `Art: Kenney (kenney.nl), CC0`; **Top (pixels)** `680`.

Now the wires for **the look**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

17. Drag from the white pin of **When the game starts** to the white pin of **2D background colour**.
18. Drag from the white pin of **2D background colour** to the white pin of **Load a sprite sheet (the bean)**.
19. Drag from the white pin of **Load a sprite sheet (the bean)** to the white pin of **Load a sprite sheet (the coin)**.
20. Drag from the white pin of **Load a sprite sheet (the coin)** to the white pin of **Load a sprite sheet (the door)**.
21. Drag from the white pin of **Load a sprite sheet (the door)** to the white pin of **Show text on screen (the credit)**.

### The hero and the door

Still the start chain: the bean's place **on the grid** is remembered as `pos`, its picture is made (a picture does not follow a place by itself; the every-frame chain moves it) and remembered, and the door's picture is made where the sums put the door `(28.5, 4.5)`: `(33, -30)`.

22. **Add Place (where the hero starts on the grid)** (section **Values**). Type: **Across** `26.5`; **Up** `3.5`; **Along** `0`.
23. **Add Remember (the hero's place on the grid)** (section **Remember**). Type: **Name** `pos`.
24. **Add Show a sprite (the hero's picture)** (section **2D**). Type: **Where** `33 -30 0`; **Size** `1.5 1.5 0`.
25. **Add Remember (the hero's picture)** (section **Remember**). Type: **Name** `heroSprite`.
26. **Add Show a sprite (the door's picture)** (section **2D**). Type: **Where** `33 -30 0`; **Size** `1.6 1.6 0`.

Now the wires for **the hero and the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

27. Drag from the white pin of **Show text on screen (the credit)** to the white pin of **Remember (the hero's place on the grid)**.
28. Drag from the **Place** pin of **Place (where the hero starts on the grid)** to the **Value** pin of **Remember (the hero's place on the grid)**.
29. Drag from the white pin of **Remember (the hero's place on the grid)** to the white pin of **Show a sprite (the hero's picture)**.
30. Drag from the **Sheet** pin of **Load a sprite sheet (the bean)** to the **Sheet** pin of **Show a sprite (the hero's picture)**.
31. Drag from the white pin of **Show a sprite (the hero's picture)** to the white pin of **Remember (the hero's picture)**.
32. Drag from the **Sprite** pin of **Show a sprite (the hero's picture)** to the **Value** pin of **Remember (the hero's picture)**.
33. Drag from the white pin of **Remember (the hero's picture)** to the white pin of **Show a sprite (the door's picture)**.
34. Drag from the **Sheet** pin of **Load a sprite sheet (the door)** to the **Sheet** pin of **Show a sprite (the door's picture)**.

### The coins

Still the start chain: a list of five coin places on the grid. **For each** coin place, the sums turn it into where it is drawn and a coin picture is made there; each picture's number is kept in a list.

35. **Add A new empty list (the coin places)** (section **Lists**).
36. **Add Place (coin 1)** (section **Values**). Type: **Across** `23.5`; **Up** `3.5`; **Along** `0`.
37. **Add Add to a list (coin 1)** (section **Lists**).
38. **Add Place (coin 2)** (section **Values**). Type: **Across** `24.5`; **Up** `3.5`; **Along** `0`.
39. **Add Add to a list (coin 2)** (section **Lists**).
40. **Add Place (coin 3)** (section **Values**). Type: **Across** `25.5`; **Up** `3.5`; **Along** `0`.
41. **Add Add to a list (coin 3)** (section **Lists**).
42. **Add Place (coin 4)** (section **Values**). Type: **Across** `27.5`; **Up** `3.5`; **Along** `0`.
43. **Add Add to a list (coin 4)** (section **Lists**).
44. **Add Place (coin 5)** (section **Values**). Type: **Across** `28.5`; **Up** `3.5`; **Along** `0`.
45. **Add Add to a list (coin 5)** (section **Lists**).
46. **Add Remember (the coin places)** (section **Remember**). Type: **Name** `places`.
47. **Add A new empty list (the coin pictures)** (section **Lists**).
48. **Add Remember (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
49. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
50. **Add For each (every coin place)** (section **Then**).
51. **Add Across of a place (coin: across)** (section **Values**).
52. **Add Up of a place (coin: up)** (section **Values**).
53. **Add Add (coin: x + y)** (section **Values**).
54. **Add Take away (coin: y - x)** (section **Values**).
55. **Add Times (coin: half of it)** (section **Values**). Type: **B** `0.5`.
56. **Add Take away (coin: 18 lower)** (section **Values**). Type: **B** `18`.
57. **Add Place (coin: where it is drawn)** (section **Values**). Type: **Along** `0`.
58. **Add Show a sprite (a coin picture)** (section **2D**). Type: **Size** `0.9 0.9 0`.
59. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
60. **Add Add to a list (keep the picture)** (section **Lists**).

Now the wires for **the coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

61. Drag from the **List** pin of **A new empty list (the coin places)** to the **List** pin of **Add to a list (coin 1)**.
62. Drag from the **Place** pin of **Place (coin 1)** to the **Item** pin of **Add to a list (coin 1)**.
63. Drag from the white pin of **Show a sprite (the door's picture)** to the white pin of **Add to a list (coin 1)**.
64. Drag from the **List** pin of **Add to a list (coin 1)** to the **List** pin of **Add to a list (coin 2)**.
65. Drag from the **Place** pin of **Place (coin 2)** to the **Item** pin of **Add to a list (coin 2)**.
66. Drag from the white pin of **Add to a list (coin 1)** to the white pin of **Add to a list (coin 2)**.
67. Drag from the **List** pin of **Add to a list (coin 2)** to the **List** pin of **Add to a list (coin 3)**.
68. Drag from the **Place** pin of **Place (coin 3)** to the **Item** pin of **Add to a list (coin 3)**.
69. Drag from the white pin of **Add to a list (coin 2)** to the white pin of **Add to a list (coin 3)**.
70. Drag from the **List** pin of **Add to a list (coin 3)** to the **List** pin of **Add to a list (coin 4)**.
71. Drag from the **Place** pin of **Place (coin 4)** to the **Item** pin of **Add to a list (coin 4)**.
72. Drag from the white pin of **Add to a list (coin 3)** to the white pin of **Add to a list (coin 4)**.
73. Drag from the **List** pin of **Add to a list (coin 4)** to the **List** pin of **Add to a list (coin 5)**.
74. Drag from the **Place** pin of **Place (coin 5)** to the **Item** pin of **Add to a list (coin 5)**.
75. Drag from the white pin of **Add to a list (coin 4)** to the white pin of **Add to a list (coin 5)**.
76. Drag from the white pin of **Add to a list (coin 5)** to the white pin of **Remember (the coin places)**.
77. Drag from the **List** pin of **Add to a list (coin 5)** to the **Value** pin of **Remember (the coin places)**.
78. Drag from the white pin of **Remember (the coin places)** to the white pin of **Remember (the coin pictures)**.
79. Drag from the **List** pin of **A new empty list (the coin pictures)** to the **Value** pin of **Remember (the coin pictures)**.
80. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **For each (every coin place)**.
81. Drag from the white pin of **Remember (the coin pictures)** to the white pin of **For each (every coin place)**.
82. Drag from the **Item** pin of **For each (every coin place)** to the **Place** pin of **Across of a place (coin: across)**.
83. Drag from the **Item** pin of **For each (every coin place)** to the **Place** pin of **Up of a place (coin: up)**.
84. Drag from the **Across** pin of **Across of a place (coin: across)** to the **A** pin of **Add (coin: x + y)**.
85. Drag from the **Up** pin of **Up of a place (coin: up)** to the **B** pin of **Add (coin: x + y)**.
86. Drag from the **Up** pin of **Up of a place (coin: up)** to the **A** pin of **Take away (coin: y - x)**.
87. Drag from the **Across** pin of **Across of a place (coin: across)** to the **B** pin of **Take away (coin: y - x)**.
88. Drag from the **Left** pin of **Take away (coin: y - x)** to the **A** pin of **Times (coin: half of it)**.
89. Drag from the **Result** pin of **Times (coin: half of it)** to the **A** pin of **Take away (coin: 18 lower)**.
90. Drag from the **Sum** pin of **Add (coin: x + y)** to the **Across** pin of **Place (coin: where it is drawn)**.
91. Drag from the **Left** pin of **Take away (coin: 18 lower)** to the **Up** pin of **Place (coin: where it is drawn)**.
92. Drag from the white pin of **For each (every coin place)** to the white pin of **Show a sprite (a coin picture)**.
93. Drag from the **Sheet** pin of **Load a sprite sheet (the coin)** to the **Sheet** pin of **Show a sprite (a coin picture)**.
94. Drag from the **Place** pin of **Place (coin: where it is drawn)** to the **Where** pin of **Show a sprite (a coin picture)**.
95. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Add to a list (keep the picture)**.
96. Drag from the **Sprite** pin of **Show a sprite (a coin picture)** to the **Item** pin of **Add to a list (keep the picture)**.
97. Drag from the white pin of **Show a sprite (a coin picture)** to the white pin of **Add to a list (keep the picture)**.

### Walking on the grid

The every-frame chain begins. The bean's step is the arrows the **move** controls point (A D W S, the arrows or the stick) times 4 metres a second times the time of the last frame; added to the remembered place, it is the next place, remembered again.

98. **Add Every frame** (section **When**).
99. **Add Stick or arrows of an action** (section **Keys**). Type: **Action** `move`.
100. **Add Times (metres this frame)** (section **Values**). Type: **B** `4`.
101. **Add Times (the step to take)** (section **Values**).
102. **Add Remembered (the hero's place on the grid)** (section **Remember**). Type: **Name** `pos`.
103. **Add Add (the next place)** (section **Values**).
104. **Add Remember (the next place)** (section **Remember**). Type: **Name** `pos`.

Now the wires for **walking on the grid**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

105. Drag from the **Seconds** pin of **Every frame** to the **A** pin of **Times (metres this frame)**.
106. Drag from the **Direction** pin of **Stick or arrows of an action** to the **A** pin of **Times (the step to take)**.
107. Drag from the **Result** pin of **Times (metres this frame)** to the **B** pin of **Times (the step to take)**.
108. Drag from the **Value** pin of **Remembered (the hero's place on the grid)** to the **A** pin of **Add (the next place)**.
109. Drag from the **Result** pin of **Times (the step to take)** to the **B** pin of **Add (the next place)**.
110. Drag from the white pin of **Every frame** to the white pin of **Remember (the next place)**.
111. Drag from the **Sum** pin of **Add (the next place)** to the **Value** pin of **Remember (the next place)**.

### The picture, the camera and the coin line

Still every frame: the sums turn the bean's new place into where it is drawn; its picture is put there, the camera looks there, and the line `Coins: n` is shown.

112. **Add Remembered (the hero's place after the step)** (section **Remember**). Type: **Name** `pos`.
113. **Add Across of a place (hero: across)** (section **Values**).
114. **Add Up of a place (hero: up)** (section **Values**).
115. **Add Add (hero: x + y)** (section **Values**).
116. **Add Take away (hero: y - x)** (section **Values**).
117. **Add Times (hero: half of it)** (section **Values**). Type: **B** `0.5`.
118. **Add Take away (hero: 18 lower)** (section **Values**). Type: **B** `18`.
119. **Add Place (hero: where it is drawn)** (section **Values**). Type: **Along** `0`.
120. **Add Remembered (the hero's picture)** (section **Remember**). Type: **Name** `heroSprite`.
121. **Add Move a sprite (the hero's picture)** (section **2D**).
122. **Add 2D camera looks at** (section **2D**). Type: **Height** `10`.
123. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
124. **Add Join words (the coin line)** (section **Values**). Type: **A** `Coins: `.
125. **Add Show text on screen (coins so far)** (section **Screen**). Type: **Name** `coins`.

Now the wires for **the picture, the camera and the coin line**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

126. Drag from the **Value** pin of **Remembered (the hero's place after the step)** to the **Place** pin of **Across of a place (hero: across)**.
127. Drag from the **Value** pin of **Remembered (the hero's place after the step)** to the **Place** pin of **Up of a place (hero: up)**.
128. Drag from the **Across** pin of **Across of a place (hero: across)** to the **A** pin of **Add (hero: x + y)**.
129. Drag from the **Up** pin of **Up of a place (hero: up)** to the **B** pin of **Add (hero: x + y)**.
130. Drag from the **Up** pin of **Up of a place (hero: up)** to the **A** pin of **Take away (hero: y - x)**.
131. Drag from the **Across** pin of **Across of a place (hero: across)** to the **B** pin of **Take away (hero: y - x)**.
132. Drag from the **Left** pin of **Take away (hero: y - x)** to the **A** pin of **Times (hero: half of it)**.
133. Drag from the **Result** pin of **Times (hero: half of it)** to the **A** pin of **Take away (hero: 18 lower)**.
134. Drag from the **Sum** pin of **Add (hero: x + y)** to the **Across** pin of **Place (hero: where it is drawn)**.
135. Drag from the **Left** pin of **Take away (hero: 18 lower)** to the **Up** pin of **Place (hero: where it is drawn)**.
136. Drag from the white pin of **Remember (the next place)** to the white pin of **Move a sprite (the hero's picture)**.
137. Drag from the **Value** pin of **Remembered (the hero's picture)** to the **Sprite** pin of **Move a sprite (the hero's picture)**.
138. Drag from the **Place** pin of **Place (hero: where it is drawn)** to the **Where** pin of **Move a sprite (the hero's picture)**.
139. Drag from the white pin of **Move a sprite (the hero's picture)** to the white pin of **2D camera looks at**.
140. Drag from the **Place** pin of **Place (hero: where it is drawn)** to the **At** pin of **2D camera looks at**.
141. Drag from the **Value** pin of **Remembered (coins so far)** to the **B** pin of **Join words (the coin line)**.
142. Drag from the white pin of **2D camera looks at** to the white pin of **Show text on screen (coins so far)**.
143. Drag from the **Words** pin of **Join words (the coin line)** to the **Text** pin of **Show text on screen (coins so far)**.

### Touching

Still every frame, **Do it again** five times, once per coin: if the bean is closer than 0.8 metres to the coin's place on the grid and the coin is not taken yet, mark it taken, take its picture away and add one to the coins so far.

144. **Add Do it again (once per coin)** (section **Then**). Type: **Times** `5`.
145. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
146. **Add Item of a list (this coin's place)** (section **Lists**).
147. **Add How far (hero to this coin)** (section **Values**).
148. **Add Is less than (close to the coin)** (section **Values**). Type: **B** `0.8`.
149. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
150. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
151. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
152. **Add Both (close and not taken)** (section **Values**).
153. **Add If (pick it up?)** (section **Then**).
154. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
155. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
156. **Add Item of a list (this coin's picture)** (section **Lists**).
157. **Add Remove a 2D thing (the coin picture)** (section **2D**).
158. **Add Add (one more)** (section **Values**). Type: **B** `1`.
159. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **touching**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

160. Drag from the white pin of **Show text on screen (coins so far)** to the white pin of **Do it again (once per coin)**.
161. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **Item of a list (this coin's place)**.
162. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's place)**.
163. Drag from the **Value** pin of **Remembered (the hero's place after the step)** to the **From** pin of **How far (hero to this coin)**.
164. Drag from the **Item** pin of **Item of a list (this coin's place)** to the **To** pin of **How far (hero to this coin)**.
165. Drag from the **Metres** pin of **How far (hero to this coin)** to the **A** pin of **Is less than (close to the coin)**.
166. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
167. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
168. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
169. Drag from the **Less?** pin of **Is less than (close to the coin)** to the **A** pin of **Both (close and not taken)**.
170. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (close and not taken)**.
171. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
172. Drag from the **Both?** pin of **Both (close and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
173. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
174. Drag from the white pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
175. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Item of a list (this coin's picture)**.
176. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's picture)**.
177. Drag from the **Item** pin of **Item of a list (this coin's picture)** to the **Sprite or body** pin of **Remove a 2D thing (the coin picture)**.
178. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Remove a 2D thing (the coin picture)**.
179. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
180. Drag from the white pin of **Remove a 2D thing (the coin picture)** to the white pin of **Remember (count it)**.
181. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The door

Last: if **E** was just pressed and the bean is within 2 metres of the door on the grid, check the coins: more than 4.5 shows `Level won!`, fewer shows `The door is locked: collect all 5 coins first!`.

182. **Add Key was just pressed** (section **Keys**). Type: **Key** `E`.
183. **Add Place (the door on the grid)** (section **Values**). Type: **Across** `28.5`; **Up** `4.5`; **Along** `0`.
184. **Add How far (hero to the door)** (section **Values**).
185. **Add Is less than (at the door)** (section **Values**). Type: **B** `2`.
186. **Add Is more than (all five coins)** (section **Values**). Type: **B** `4.5`.
187. **Add Both (E at the door)** (section **Values**).
188. **Add If (knock on the door?)** (section **Then**).
189. **Add If (all five coins?)** (section **Then**).
190. **Add Show text on screen (won)** (section **Screen**). Type: **Name** `status`; **Text** `Level won!`; **Top (pixels)** `60`.
191. **Add Show text on screen (locked)** (section **Screen**). Type: **Name** `status`; **Text** `The door is locked: collect all 5 coins first!`; **Top (pixels)** `60`.

Now the wires for **the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

192. Drag from the **Value** pin of **Remembered (the hero's place after the step)** to the **From** pin of **How far (hero to the door)**.
193. Drag from the **Place** pin of **Place (the door on the grid)** to the **To** pin of **How far (hero to the door)**.
194. Drag from the **Metres** pin of **How far (hero to the door)** to the **A** pin of **Is less than (at the door)**.
195. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Is more than (all five coins)**.
196. Drag from the **Pressed** pin of **Key was just pressed** to the **A** pin of **Both (E at the door)**.
197. Drag from the **Less?** pin of **Is less than (at the door)** to the **B** pin of **Both (E at the door)**.
198. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (knock on the door?)**.
199. Drag from the **Both?** pin of **Both (E at the door)** to the **Is it so?** pin of **If (knock on the door?)**.
200. Drag from the white pin of **If (knock on the door?)** to the white pin of **If (all five coins?)**.
201. Drag from the **More?** pin of **Is more than (all five coins)** to the **Is it so?** pin of **If (all five coins?)**.
202. Drag from the white pin of **If (all five coins?)** to the white pin of **Show text on screen (won)**.
203. Drag from the white pin of **If (all five coins?)** to the white pin of **Show text on screen (locked)**.

204. Press **Ctrl+S**. Name the graph `iso`: it is saved as `graphs/iso.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.
205. Press **Play** (**F5**). The diamond room appears on a slate-blue background with five coins in a row, the green bean in the middle, the door at the right and `Coins: 0` at the top left. **A** and **D** (and **W** and **S**) walk the bean along the grid, so it moves diagonally on the screen; each coin vanishes when touched and the line counts up; **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five. The bean walks through walls (see the end). **[theory]** for the clicks; the game itself is proven below.

## A real run, on a Blank project

`tools/lessons/check_node_lessons.py` makes the isometric dungeon with the same editor code that **Make dungeon** uses, puts the graph in a Blank project, runs the game headless with an input tape (**A** from frame 30 to 78, **D** from 80 to 160, **E** at frame 170) and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:

![frame 25: a diamond-shaped room on a slate-blue background: five coin discs in a row, the green bean in the middle, the door on the right; `Coins: 0` top left, Kenney's credit bottom left](lessons-media/lesson-n4-iso-1.jpg)
*frame 25: a diamond-shaped room on a slate-blue background: five coin discs in a row, the green bean in the middle, the door on the right; `Coins: 0` top left, Kenney's credit bottom left*

![frame 70 (A held since frame 30): the camera has followed the bean to the left side of the room; `Coins: 3`, two coin discs still on the right near the door](lessons-media/lesson-n4-iso-2.jpg)
*frame 70 (A held since frame 30): the camera has followed the bean to the left side of the room; `Coins: 3`, two coin discs still on the right near the door*

![frame 210 (E pressed at frame 170): the bean stands at the door; `Coins: 5` and `Level won!` top left](lessons-media/lesson-n4-iso-3.jpg)
*frame 210 (E pressed at frame 170): the bean stands at the door; `Coins: 5` and `Level won!` top left*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **2D background colour** (step) | 2D | Fills the screen with a colour first (for a 2D game with no 3D world); each part is between 0 and 1 | in: **flow in**, **Colour**; out: **flow out** |
| **Load a sprite sheet** (step) | 2D | Names a picture cut into columns and rows of cells, so cells can be drawn as sprites | in: **flow in**, **Name**, **Picture file**, **Columns**, **Rows**; out: **flow out**, **Sheet** |
| **Show text on screen** (step) | Screen | Shows a line of text in the screen's corner; the same Name changes the same line (a score) | in: **flow in**, **Name**, **Text**, **Left (pixels)**, **Top (pixels)**; out: **flow out** |
| **Place** (value) | Values | A place: across, up, along | in: **Across**, **Up**, **Along**; out: **Place** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Show a sprite** (step) | 2D | Draws one cell of a sheet at a place (across, up) with a size, and gives back the sprite to change later | in: **flow in**, **Sheet**, **Cell**, **Where**, **Size**; out: **flow out**, **Sprite** |
| **A new empty list** (value) | Lists | An empty list to add things to | in: none; out: **List** |
| **Add to a list** (step) | Lists | Puts an item at the end of a list | in: **flow in**, **List**, **Item**; out: **flow out**, **List** |
| **Remembered** (value) | Remember | What was remembered under this name (for this thing), or Else when nothing was | in: **Name**, **Else**; out: **Value** |
| **For each** (flow) | Then | Does the Each way once for every item of a list, with Item as that one, then goes on Done | in: **flow in**, **List**; out: **Each**, **Item**, **Done** |
| **Across of a place** (value) | Values | The across number of a place | in: **Place**; out: **Across** |
| **Up of a place** (value) | Values | The up number of a place | in: **Place**; out: **Up** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
| **Take away** (value) | Values | A take away B, or the way from one place to another | in: **A**, **B**; out: **Left** |
| **Times** (value) | Values | A times B (a place times a number makes it longer) | in: **A**, **B**; out: **Result** |
| **Every frame** (event) | When | Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took | in: none; out: **flow out**, **Seconds** |
| **Stick or arrows of an action** (value) | Keys | Where a stick or the arrow keys of an action point: across (right is plus) and up (up is plus) | in: **Action**; out: **Direction** |
| **Move a sprite** (step) | 2D | Puts a sprite at a place (across, up) | in: **flow in**, **Sprite**, **Where**; out: **flow out** |
| **2D camera looks at** (step) | 2D | Points the 2D view at a place (across, up), showing this many units from top to bottom | in: **flow in**, **At**, **Height**; out: **flow out** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **How far** (value) | Values | How many metres from one place to another | in: **From**, **To**; out: **Metres** |
| **Is less than** (value) | Values | Yes if A is smaller than B | in: **A**, **B**; out: **Less?** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Remove a 2D thing** (step) | 2D | Takes a sprite or a body away | in: **flow in**, **Sprite or body**; out: **flow out** |
| **Key was just pressed** (value) | Keys | Yes on the one frame a key goes down | in: **Key**; out: **Pressed** |
| **Is more than** (value) | Values | Yes if A is bigger than B | in: **A**, **B**; out: **More?** |

## The Lua your graph became

Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.

```lua
-- Made from the node graph "Iso": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  node.twodBackground(Vec(0.3, 0.36, 0.46)) -- 2D background colour
  local n3 = node.twodAtlas("hero", "assets/kenney/green_character.png", 1, 1) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "assets/kenney/tile_coin.png", 1, 1) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "assets/kenney/tile_door.png", 1, 1) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680) -- Show text on screen
  remember(me, "pos", Vec(26.5, 3.5, 0)) -- Remember
  local n9 = node.twodSprite(n3, 0, Vec(33, -30, 0), Vec(1.5, 1.5, 0)) -- Show a sprite
  remember(me, "heroSprite", n9) -- Remember
  local n11 = node.twodSprite(n5, 0, Vec(33, -30, 0), Vec(1.6, 1.6, 0)) -- Show a sprite
  local n14 = node.listAdd(node.newList(), Vec(23.5, 3.5, 0)) -- Add to a list
  local n16 = node.listAdd(n14, Vec(24.5, 3.5, 0)) -- Add to a list
  local n18 = node.listAdd(n16, Vec(25.5, 3.5, 0)) -- Add to a list
  local n20 = node.listAdd(n18, Vec(27.5, 3.5, 0)) -- Add to a list
  local n22 = node.listAdd(n20, Vec(28.5, 3.5, 0)) -- Add to a list
  remember(me, "places", n22) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it27 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n35 = node.twodSprite(n4, 0, Vec((node.partX(it27) + node.partY(it27)), (((node.partY(it27) - node.partX(it27)) * 0.5) - 18), 0), Vec(0.9, 0.9, 0)) -- Show a sprite
    local n37 = node.listAdd(recall(me, "coinPictures", 0), n35) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#38", function(dt) local e38 = { dt = dt } -- Every frame
  remember(me, "pos", (recall(me, "pos", 0) + (node.stick("move") * (e38.dt * 4)))) -- Remember
  node.twodSpriteAt(recall(me, "heroSprite", 0), Vec((node.partX(recall(me, "pos", 0)) + node.partY(recall(me, "pos", 0))), (((node.partY(recall(me, "pos", 0)) - node.partX(recall(me, "pos", 0))) * 0.5) - 18), 0)) -- Move a sprite
  node.twodCamera(Vec((node.partX(recall(me, "pos", 0)) + node.partY(recall(me, "pos", 0))), (((node.partY(recall(me, "pos", 0)) - node.partX(recall(me, "pos", 0))) * 0.5) - 18), 0), 10) -- 2D camera looks at
  node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
  for i59 = 1, math.min(1000, math.floor(5)) do -- Do it again
    if (((node.listGet(recall(me, "places", 0), i59) - recall(me, "pos", 0)):length() < 0.8) and (recall(me, ("c" .. tostring(i59)), 0) == 0)) then -- If
      remember(me, ("c" .. tostring(i59)), 1) -- Remember
      node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i59)) -- Remove a 2D thing
      remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
    else
    end
  end
  if (node.keyPressed("E") and ((Vec(28.5, 4.5, 0) - recall(me, "pos", 0)):length() < 2)) then -- If
    if (recall(me, "got", 0) > 4.5) then -- If
      node.hudText("status", "Level won!", 20, 60) -- Show text on screen
    else
      node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60) -- Show text on screen
    end
  else
  end
end)
start1()
```

How to read it:

- The sums are `node.partX(...)` and `node.partY(...)` (**Across of a place**, **Up of a place**), then `(y - x) * 0.5 - 18` and `x + y` put together by **Place**: you can see them in the Lua twice, once for the coins and once for the bean.
- `remember(me, "pos", ...)` keeps the bean's place on the grid between frames; `node.stick("move")` is **Stick or arrows of an action**.
- `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at**.
- `(node.listGet(...) - pos):length() < 0.8` is **How far** and **Is less than** on the flat grid: all the touching is done on the grid, only the pictures use the diamond.
- The same `if ... else ... end` appears twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Remember (the next place)**: **Alt+click** it (or right-click it).
2. The 13 nodes that used to hang on it (the whole every-frame chain: the step, the picture, the camera, the coin line, the coins and the door) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: the room, the bean and the coins are there, but the bean does not move, nothing counts and **E** does nothing.
3. Drag a wire from **Every frame** to **Remember (the next place)** again. The bulbs go out.

**Mistake 2: words in a number box.**

1. Click the box next to **Times** on **Do it again** (labelled *once per coin*) and type `many` instead of `5`.
2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right ("1 error"), say:

   ```
   error G004: "many" is not a number (Times)
   ```

   In plain words: *Times wants a number, and `many` is words.* Click the problem to jump to the node.
3. Type `5` again. The red goes away.

**Mistake 3: a wire that does not fit.**

1. Drag from the **Less?** pin of **Is less than (close to the coin)** (a yes/no) to the **Left (pixels)** pin of **Show text on screen (won)** (a number).
2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a number slot.
   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.

## What you have

A Blank project with the isometric ground from the 2D panel and one graph, `graphs/iso.graph.json`: a bean that walks on the grid and is drawn on the diamond, five coins that vanish and count, a door that needs all five and E, a following camera and the credit on screen. **[theory]** for the clicks, proven for the graph.

## What is not there yet (so you are not surprised)

What Lesson 3 (typed) does that this one can not, and the gap each one is (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):

| Lesson 3 has | Here | Why |
|---|---|---|
| Walls stop the bean | the bean walks through them | the bean is a place, not a body: **Make a 2D body** always falls (G31), and no node asks whether a tile is a wall (G34) |
| `twod.isoScreen` | the sums, with `18` typed | no node for it (G35); the 18 depends on the dungeon's height |
| The dungeon's start, coins and exit come from `twod.dungeon` | typed places | no node gives the dungeon (G30) |
| Red beans that chase, sword, bow, spear | not made | pieces exist (**For each**, **How far**), but it would double this lesson |
| Pictures turned to point the way they walk | not turned | no node turns a sprite (G36) |
