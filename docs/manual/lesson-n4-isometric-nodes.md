# Series 2, lesson 4: the isometric game with nodes

**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and
its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),
and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

This is the node-editor twin of [Lesson 3](lesson-3-isometric.md): the real isometric dungeon from the 2D panel, a green bean that **walks on the dungeon's flat grid and is stopped by the walls**
while it is **drawn on the diamond**, red beans placed where the dungeon puts them, five coins that vanish and are **counted**, a door that needs all five and **E**, a camera that follows,
and Kenney's credit on the screen. Everything is nodes, no typed code. There are no weapons and the red beans do not move (see the end).

**How the two grids fit.** The dungeon has a flat grid, where the walls are and where the bean's body lives, and the diamond picture drawn from it. A body walks on the flat grid; the node
**Isometric screen place** turns a place on the grid into where it is *drawn* (across = column + row, up = (row - column) / 2 - Lift; the Lift of 18 is half the dungeon's height, 36 tiles here).
So every picture is put at the screen place of its grid place, and everything that *touches* things (walls, coins, the door) is done on the grid.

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
4. Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows only what every game has: **Camera**, **Mood**, and under **Lights** the **Sun** and **Light 1**. (Seen in a real run on 2026-11-25: [theory] for the exact words of the rest of the steps.)

The editor opens on your empty project. You will not use the Code view in this lesson.

## Make the ground (clicking)

5. **Put Kenney's pictures in your project.** Click the **Assets** view (the cube icon on the left edge), then **Import** and choose, from Kenney's *Scribble Dungeons*, `tilesheet.png` (the tile sheet), `green_character.png` (the bean), `red_character.png` (the red bean) and `License.txt`, and from *Scribble Platformer* `tile_coin.png` and `tile_door.png`. They land in your project's `assets/kenney/` folder. **[theory]**: the import window is the computer's own file window, which the test driver can not click yet.
6. Press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom.
7. In **Tile picture**, click the **Picture** box, pick `kenney/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.
8. Scroll to **Dungeon**. Set **View** to **Isometric**, **Enemies per room** to 2 and **Coins** to 5. Click the brown plank tile and **Wall = picked tile**, click the plain cream tile and **Floor = picked tile**. Leave **Seed** at 1. Click **Make dungeon**: a diamond of rooms appears.
9. Click **Save**. The ground is kept in `twod_project.json`: the nodes below ask it where the bean starts, where the coins and the red beans are and where the door is, so nothing about this dungeon is typed in the graph.

## Build the graph

10. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas. **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: drag a node near its label.

### The look

The first chain runs once, when the game starts: the background colour, four sprite sheets (`Smooth` is on: hand-drawn pictures look better blended) and the Kenney credit as a line of text at the bottom of the screen.

11. **Add When the game starts** (section **When**).
12. **Add 2D background colour** (section **2D**). Type: **Colour** `0.3 0.36 0.46`.
13. **Add Load a sprite sheet (the bean)** (section **2D**). Type: **Name** `hero`; **Picture file** `assets/kenney/green_character.png`; **Smooth** `yes`.
14. **Add Load a sprite sheet (the coin)** (section **2D**). Type: **Name** `coin`; **Picture file** `assets/kenney/tile_coin.png`; **Smooth** `yes`.
15. **Add Load a sprite sheet (the door)** (section **2D**). Type: **Name** `door`; **Picture file** `assets/kenney/tile_door.png`; **Smooth** `yes`.
16. **Add Load a sprite sheet (the red bean)** (section **2D**). Type: **Name** `bean`; **Picture file** `assets/kenney/red_character.png`; **Smooth** `yes`.
17. **Add Show text on screen (the credit)** (section **Screen**). Type: **Name** `credit`; **Text** `Art: Kenney (kenney.nl), CC0`; **Top (pixels)** `680`.

Now the wires for **the look**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

18. Drag from the white pin of **When the game starts** to the white pin of **2D background colour**.
19. Drag from the white pin of **2D background colour** to the white pin of **Load a sprite sheet (the bean)**.
20. Drag from the white pin of **Load a sprite sheet (the bean)** to the white pin of **Load a sprite sheet (the coin)**.
21. Drag from the white pin of **Load a sprite sheet (the coin)** to the white pin of **Load a sprite sheet (the door)**.
22. Drag from the white pin of **Load a sprite sheet (the door)** to the white pin of **Load a sprite sheet (the red bean)**.
23. Drag from the white pin of **Load a sprite sheet (the red bean)** to the white pin of **Show text on screen (the credit)**.

### The hero, the door and the red beans

Still the start chain: **Make a 2D body** at the dungeon's start with **Gravity** 0 (a body that falls would fall off the map: from above nothing falls) and its picture at the screen place of the start. The door's picture is at the screen place of **Where the dungeon ends**. **For each** place in **Enemy places of a dungeon** a red bean's picture is made.

24. **Add Where the dungeon starts (the bean's start)** (section **2D**).
25. **Add Make a 2D body (the bean)** (section **2D**). Type: **Size** `0.7 0.7 0`; **Gravity** `0`.
26. **Add Remember (the bean's body)** (section **Remember**). Type: **Name** `hero`.
27. **Add Isometric screen place (where the bean starts, drawn)** (section **2D**). Type: **Lift** `18`.
28. **Add Show a sprite (the bean's picture)** (section **2D**). Type: **Size** `1.5 1.5 0`.
29. **Add Remember (the bean's picture)** (section **Remember**). Type: **Name** `heroSprite`.
30. **Add Where the dungeon ends (the door's place)** (section **2D**).
31. **Add Isometric screen place (where the door is drawn)** (section **2D**). Type: **Lift** `18`.
32. **Add Show a sprite (the door's picture)** (section **2D**). Type: **Size** `1.6 1.6 0`.
33. **Add Enemy places of a dungeon (the red beans' places)** (section **2D**).
34. **Add For each (every red bean)** (section **Then**).
35. **Add Isometric screen place (where a red bean is drawn)** (section **2D**). Type: **Lift** `18`.
36. **Add Show a sprite (a red bean's picture)** (section **2D**). Type: **Size** `1.5 1.5 0`.

Now the wires for **the hero, the door and the red beans**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

37. Drag from the white pin of **Show text on screen (the credit)** to the white pin of **Make a 2D body (the bean)**.
38. Drag from the **Where** pin of **Where the dungeon starts (the bean's start)** to the **Where** pin of **Make a 2D body (the bean)**.
39. Drag from the white pin of **Make a 2D body (the bean)** to the white pin of **Remember (the bean's body)**.
40. Drag from the **Body** pin of **Make a 2D body (the bean)** to the **Value** pin of **Remember (the bean's body)**.
41. Drag from the **Where** pin of **Where the dungeon starts (the bean's start)** to the **Ground place** pin of **Isometric screen place (where the bean starts, drawn)**.
42. Drag from the white pin of **Remember (the bean's body)** to the white pin of **Show a sprite (the bean's picture)**.
43. Drag from the **Sheet** pin of **Load a sprite sheet (the bean)** to the **Sheet** pin of **Show a sprite (the bean's picture)**.
44. Drag from the **Screen place** pin of **Isometric screen place (where the bean starts, drawn)** to the **Where** pin of **Show a sprite (the bean's picture)**.
45. Drag from the white pin of **Show a sprite (the bean's picture)** to the white pin of **Remember (the bean's picture)**.
46. Drag from the **Sprite** pin of **Show a sprite (the bean's picture)** to the **Value** pin of **Remember (the bean's picture)**.
47. Drag from the **Where** pin of **Where the dungeon ends (the door's place)** to the **Ground place** pin of **Isometric screen place (where the door is drawn)**.
48. Drag from the white pin of **Remember (the bean's picture)** to the white pin of **Show a sprite (the door's picture)**.
49. Drag from the **Sheet** pin of **Load a sprite sheet (the door)** to the **Sheet** pin of **Show a sprite (the door's picture)**.
50. Drag from the **Screen place** pin of **Isometric screen place (where the door is drawn)** to the **Where** pin of **Show a sprite (the door's picture)**.
51. Drag from the **Places** pin of **Enemy places of a dungeon (the red beans' places)** to the **List** pin of **For each (every red bean)**.
52. Drag from the white pin of **Show a sprite (the door's picture)** to the white pin of **For each (every red bean)**.
53. Drag from the **Item** pin of **For each (every red bean)** to the **Ground place** pin of **Isometric screen place (where a red bean is drawn)**.
54. Drag from the white pin of **For each (every red bean)** to the white pin of **Show a sprite (a red bean's picture)**.
55. Drag from the **Sheet** pin of **Load a sprite sheet (the red bean)** to the **Sheet** pin of **Show a sprite (a red bean's picture)**.
56. Drag from the **Screen place** pin of **Isometric screen place (where a red bean is drawn)** to the **Where** pin of **Show a sprite (a red bean's picture)**.

### The coins

Still the start chain: **Coin places of a dungeon** are remembered; **For each** one a coin picture is made at its screen place, and its number is kept in a list.

57. **Add Coin places of a dungeon (the coins' places)** (section **2D**).
58. **Add Remember (the coin places)** (section **Remember**). Type: **Name** `places`.
59. **Add A new empty list (the coin pictures)** (section **Lists**).
60. **Add Remember (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
61. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
62. **Add For each (every coin place)** (section **Then**).
63. **Add Isometric screen place (where a coin is drawn)** (section **2D**). Type: **Lift** `18`.
64. **Add Show a sprite (a coin picture)** (section **2D**). Type: **Size** `0.9 0.9 0`.
65. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
66. **Add Add to a list (keep the picture)** (section **Lists**).

Now the wires for **the coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

67. Drag from the white pin of **For each (every red bean)** to the white pin of **Remember (the coin places)**.
68. Drag from the **Places** pin of **Coin places of a dungeon (the coins' places)** to the **Value** pin of **Remember (the coin places)**.
69. Drag from the white pin of **Remember (the coin places)** to the white pin of **Remember (the coin pictures)**.
70. Drag from the **List** pin of **A new empty list (the coin pictures)** to the **Value** pin of **Remember (the coin pictures)**.
71. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **For each (every coin place)**.
72. Drag from the white pin of **Remember (the coin pictures)** to the white pin of **For each (every coin place)**.
73. Drag from the **Item** pin of **For each (every coin place)** to the **Ground place** pin of **Isometric screen place (where a coin is drawn)**.
74. Drag from the white pin of **For each (every coin place)** to the white pin of **Show a sprite (a coin picture)**.
75. Drag from the **Sheet** pin of **Load a sprite sheet (the coin)** to the **Sheet** pin of **Show a sprite (a coin picture)**.
76. Drag from the **Screen place** pin of **Isometric screen place (where a coin is drawn)** to the **Where** pin of **Show a sprite (a coin picture)**.
77. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Add to a list (keep the picture)**.
78. Drag from the **Sprite** pin of **Show a sprite (a coin picture)** to the **Item** pin of **Add to a list (keep the picture)**.
79. Drag from the white pin of **Show a sprite (a coin picture)** to the white pin of **Add to a list (keep the picture)**.

### Walking on the grid, walls stop the bean

The every-frame chain begins. The arrows the **move** controls point (A D W S, the arrows or the stick) times 4 give the body's speed across and up, and **Move a body** sets it. The engine does the rest: the walls of the dungeon's grid stop the body and let it slide along them.

80. **Add Every frame** (section **When**).
81. **Add Remembered (the bean's body)** (section **Remember**). Type: **Name** `hero`.
82. **Add Stick or arrows of an action** (section **Keys**). Type: **Action** `move`.
83. **Add Across of a place (the arrows: across)** (section **Values**).
84. **Add Up of a place (the arrows: up)** (section **Values**).
85. **Add Times (metres a second across)** (section **Values**). Type: **B** `4`.
86. **Add Times (metres a second up)** (section **Values**). Type: **B** `4`.
87. **Add Move a body (the bean)** (section **2D**).

Now the wires for **walking on the grid, walls stop the bean**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

88. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Across of a place (the arrows: across)**.
89. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Up of a place (the arrows: up)**.
90. Drag from the **Across** pin of **Across of a place (the arrows: across)** to the **A** pin of **Times (metres a second across)**.
91. Drag from the **Up** pin of **Up of a place (the arrows: up)** to the **A** pin of **Times (metres a second up)**.
92. Drag from the white pin of **Every frame** to the white pin of **Move a body (the bean)**.
93. Drag from the **Value** pin of **Remembered (the bean's body)** to the **Body** pin of **Move a body (the bean)**.
94. Drag from the **Result** pin of **Times (metres a second across)** to the **Across** pin of **Move a body (the bean)**.
95. Drag from the **Result** pin of **Times (metres a second up)** to the **Up** pin of **Move a body (the bean)**.

### The picture, the camera and the coin line

Still every frame: **Where is the body** says where the bean is on the grid; **Isometric screen place** says where that is drawn; the bean's picture is put there, leaned a little with the way it walks (**Turn a sprite**, in degrees), the camera looks there, and the line `Coins: n` is shown.

96. **Add Where is the body (the bean's place on the grid)** (section **2D**).
97. **Add Isometric screen place (where the bean is drawn)** (section **2D**). Type: **Lift** `18`.
98. **Add Remembered (the bean's picture)** (section **Remember**). Type: **Name** `heroSprite`.
99. **Add Move a sprite (the bean's picture)** (section **2D**).
100. **Add Times (lean with the walk)** (section **Values**). Type: **B** `-12`.
101. **Add Turn a sprite (the bean's picture)** (section **2D**).
102. **Add 2D camera looks at** (section **2D**). Type: **Height** `10`.
103. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
104. **Add Join words (the coin line)** (section **Values**). Type: **A** `Coins: `.
105. **Add Show text on screen (coins so far)** (section **Screen**). Type: **Name** `coins`.

Now the wires for **the picture, the camera and the coin line**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

106. Drag from the **Value** pin of **Remembered (the bean's body)** to the **Body** pin of **Where is the body (the bean's place on the grid)**.
107. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **Ground place** pin of **Isometric screen place (where the bean is drawn)**.
108. Drag from the white pin of **Move a body (the bean)** to the white pin of **Move a sprite (the bean's picture)**.
109. Drag from the **Value** pin of **Remembered (the bean's picture)** to the **Sprite** pin of **Move a sprite (the bean's picture)**.
110. Drag from the **Screen place** pin of **Isometric screen place (where the bean is drawn)** to the **Where** pin of **Move a sprite (the bean's picture)**.
111. Drag from the **Across** pin of **Across of a place (the arrows: across)** to the **A** pin of **Times (lean with the walk)**.
112. Drag from the white pin of **Move a sprite (the bean's picture)** to the white pin of **Turn a sprite (the bean's picture)**.
113. Drag from the **Value** pin of **Remembered (the bean's picture)** to the **Sprite** pin of **Turn a sprite (the bean's picture)**.
114. Drag from the **Result** pin of **Times (lean with the walk)** to the **Degrees** pin of **Turn a sprite (the bean's picture)**.
115. Drag from the white pin of **Turn a sprite (the bean's picture)** to the white pin of **2D camera looks at**.
116. Drag from the **Screen place** pin of **Isometric screen place (where the bean is drawn)** to the **At** pin of **2D camera looks at**.
117. Drag from the **Value** pin of **Remembered (coins so far)** to the **B** pin of **Join words (the coin line)**.
118. Drag from the white pin of **2D camera looks at** to the white pin of **Show text on screen (coins so far)**.
119. Drag from the **Words** pin of **Join words (the coin line)** to the **Text** pin of **Show text on screen (coins so far)**.

### Touching

Still every frame, **Do it again** once per coin (how many coins there are is **How many in a list**): if the bean is closer than 0.8 metres to the coin's place on the grid and the coin is not taken yet, mark it taken, take its picture away and add one to the coins so far.

120. **Add How many in a list (how many coins)** (section **Lists**).
121. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
122. **Add Do it again (once per coin)** (section **Then**).
123. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
124. **Add Item of a list (this coin's place)** (section **Lists**).
125. **Add How far (bean to this coin)** (section **Values**).
126. **Add Is less than (close to the coin)** (section **Values**). Type: **B** `0.8`.
127. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
128. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
129. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
130. **Add Both (close and not taken)** (section **Values**).
131. **Add If (pick it up?)** (section **Then**).
132. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
133. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
134. **Add Item of a list (this coin's picture)** (section **Lists**).
135. **Add Remove a 2D thing (the coin picture)** (section **2D**).
136. **Add Add (one more)** (section **Values**). Type: **B** `1`.
137. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **touching**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

138. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **How many in a list (how many coins)**.
139. Drag from the **Count** pin of **How many in a list (how many coins)** to the **Times** pin of **Do it again (once per coin)**.
140. Drag from the white pin of **Show text on screen (coins so far)** to the white pin of **Do it again (once per coin)**.
141. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **Item of a list (this coin's place)**.
142. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's place)**.
143. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **From** pin of **How far (bean to this coin)**.
144. Drag from the **Item** pin of **Item of a list (this coin's place)** to the **To** pin of **How far (bean to this coin)**.
145. Drag from the **Metres** pin of **How far (bean to this coin)** to the **A** pin of **Is less than (close to the coin)**.
146. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
147. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
148. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
149. Drag from the **Less?** pin of **Is less than (close to the coin)** to the **A** pin of **Both (close and not taken)**.
150. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (close and not taken)**.
151. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
152. Drag from the **Both?** pin of **Both (close and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
153. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
154. Drag from the white pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
155. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Item of a list (this coin's picture)**.
156. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's picture)**.
157. Drag from the **Item** pin of **Item of a list (this coin's picture)** to the **Sprite or body** pin of **Remove a 2D thing (the coin picture)**.
158. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Remove a 2D thing (the coin picture)**.
159. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
160. Drag from the white pin of **Remove a 2D thing (the coin picture)** to the white pin of **Remember (count it)**.
161. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The door

Last: if **E** was just pressed and the bean is within 2 metres of the door on the grid, check the coins: more than 4.5 shows `Level won!`, fewer shows `The door is locked: collect all 5 coins first!`.

162. **Add Key was just pressed** (section **Keys**). Type: **Key** `E`.
163. **Add Where the dungeon ends (the door on the grid)** (section **2D**).
164. **Add How far (bean to the door)** (section **Values**).
165. **Add Is less than (at the door)** (section **Values**). Type: **B** `2`.
166. **Add Is more than (all five coins)** (section **Values**). Type: **B** `4.5`.
167. **Add Both (E at the door)** (section **Values**).
168. **Add If (knock on the door?)** (section **Then**).
169. **Add If (all five coins?)** (section **Then**).
170. **Add Show text on screen (won)** (section **Screen**). Type: **Name** `status`; **Text** `Level won!`; **Top (pixels)** `60`.
171. **Add Show text on screen (locked)** (section **Screen**). Type: **Name** `status`; **Text** `The door is locked: collect all 5 coins first!`; **Top (pixels)** `60`.

Now the wires for **the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

172. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **From** pin of **How far (bean to the door)**.
173. Drag from the **Where** pin of **Where the dungeon ends (the door on the grid)** to the **To** pin of **How far (bean to the door)**.
174. Drag from the **Metres** pin of **How far (bean to the door)** to the **A** pin of **Is less than (at the door)**.
175. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Is more than (all five coins)**.
176. Drag from the **Pressed** pin of **Key was just pressed** to the **A** pin of **Both (E at the door)**.
177. Drag from the **Less?** pin of **Is less than (at the door)** to the **B** pin of **Both (E at the door)**.
178. Drag from the white pin of **Do it again (once per coin)** to the white pin of **If (knock on the door?)**.
179. Drag from the **Both?** pin of **Both (E at the door)** to the **Is it so?** pin of **If (knock on the door?)**.
180. Drag from the white pin of **If (knock on the door?)** to the white pin of **If (all five coins?)**.
181. Drag from the **More?** pin of **Is more than (all five coins)** to the **Is it so?** pin of **If (all five coins?)**.
182. Drag from the white pin of **If (all five coins?)** to the white pin of **Show text on screen (won)**.
183. Drag from the white pin of **If (all five coins?)** to the white pin of **Show text on screen (locked)**.

184. Press **Ctrl+S**. Name the graph `iso`: it is saved as `graphs/iso.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.
185. Press **Play** (**F5**). The diamond dungeon appears on a slate-blue background, the green bean in the first room, red beans in the other rooms, `Coins: 0` at the top left and Kenney's credit at the bottom left. **A D W S** (or the arrows) walk the bean along the grid, so it moves diagonally on the screen, and the walls stop it; each coin vanishes when touched and the line counts up; **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five. **[theory]** for the clicks; the game itself is proven below.

## A real run, on a Blank project

`tools/lessons/check_node_lessons.py` makes the isometric dungeon with the same editor code that **Make dungeon** uses, works out a walk over it (a path search over the dungeon's floor cells: the five coins, nearest first, then the door), plays it as an input tape (each step is 15 game frames, so a busy computer changes nothing), presses **E** at the door and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:

![frame 40: the first room of the isometric dungeon on a slate-blue background, the green bean in it, a red bean at the edge; `Coins: 0` top left, Kenney's credit bottom left](lessons-media/lesson-n4-iso-1.jpg)
*frame 40: the first room of the isometric dungeon on a slate-blue background, the green bean in it, a red bean at the edge; `Coins: 0` top left, Kenney's credit bottom left*

![after the first coin: the bean walks along a corridor with two red beans standing in a room ahead; the coin line now counts](lessons-media/lesson-n4-iso-2.jpg)
*after the first coin: the bean walks along a corridor with two red beans standing in a room ahead; the coin line now counts*

![after the third coin: the camera has followed the bean through the dungeon's corridors to a room with a coin disc still on the floor and red beans around; the bean never crosses a wall](lessons-media/lesson-n4-iso-3.jpg)
*after the third coin: the camera has followed the bean through the dungeon's corridors to a room with a coin disc still on the floor and red beans around; the bean never crosses a wall*

![after E at the door: `Coins: 5` and `Level won!` top left; the door stands in its diamond room with red beans in the room](lessons-media/lesson-n4-iso-4.jpg)
*after E at the door: `Coins: 5` and `Level won!` top left; the door stands in its diamond room with red beans in the room*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **2D background colour** (step) | 2D | Fills the screen with a colour first (for a 2D game with no 3D world); each part is between 0 and 1 | in: **flow in**, **Colour**; out: **flow out** |
| **Load a sprite sheet** (step) | 2D | Names a picture cut into columns and rows of cells, so cells can be drawn as sprites | in: **flow in**, **Name**, **Picture file**, **Columns**, **Rows**, **Smooth**; out: **flow out**, **Sheet** |
| **Show text on screen** (step) | Screen | Shows a line of text in the screen's corner; the same Name changes the same line (a score) | in: **flow in**, **Name**, **Text**, **Left (pixels)**, **Top (pixels)**; out: **flow out** |
| **Where the dungeon starts** (value) | 2D | The start place of a dungeon made in the 2D panel (across, up) | in: **Dungeon**; out: **Where** |
| **Make a 2D body** (step) | 2D | A box that falls, slides along the tiles and never goes through walls; a body that is not solid only senses touching (coins, doors) | in: **flow in**, **Where**, **Size**, **Solid**, **Stays put**, **Gravity**; out: **flow out**, **Body** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Isometric screen place** (value) | 2D | Where a ground place (column, row) is drawn in an isometric view: across = column + row, up = (row - column) / 2 - Lift; give the result to Show a sprite or Move a sprite | in: **Ground place**, **Lift**; out: **Screen place** |
| **Show a sprite** (step) | 2D | Draws one cell of a sheet at a place (across, up) with a size, and gives back the sprite to change later | in: **flow in**, **Sheet**, **Cell**, **Where**, **Size**, **Follows body**; out: **flow out**, **Sprite** |
| **Where the dungeon ends** (value) | 2D | The exit place of a dungeon made in the 2D panel (across, up) | in: **Dungeon**; out: **Where** |
| **Enemy places of a dungeon** (value) | 2D | A list of the places where a dungeon made in the 2D panel has enemies (use For each) | in: **Dungeon**; out: **Places** |
| **For each** (flow) | Then | Does the Each way once for every item of a list, with Item as that one, then goes on Done | in: **flow in**, **List**; out: **Each**, **Item**, **Done** |
| **Coin places of a dungeon** (value) | 2D | A list of the places where a dungeon made in the 2D panel has coins (use For each) | in: **Dungeon**; out: **Places** |
| **A new empty list** (value) | Lists | An empty list to add things to | in: none; out: **List** |
| **Remembered** (value) | Remember | What was remembered under this name (for this thing), or Else when nothing was | in: **Name**, **Else**; out: **Value** |
| **Add to a list** (step) | Lists | Puts an item at the end of a list | in: **flow in**, **List**, **Item**; out: **flow out**, **List** |
| **Every frame** (event) | When | Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took | in: none; out: **flow out**, **Seconds** |
| **Stick or arrows of an action** (value) | Keys | Where a stick or the arrow keys of an action point: across (right is plus) and up (up is plus) | in: **Action**; out: **Direction** |
| **Across of a place** (value) | Values | The across number of a place | in: **Place**; out: **Across** |
| **Up of a place** (value) | Values | The up number of a place | in: **Place**; out: **Up** |
| **Times** (value) | Values | A times B (a place times a number makes it longer) | in: **A**, **B**; out: **Result** |
| **Move a body** (step) | 2D | Sets how fast a body goes both ways: across and up (a top-down or isometric hero: give it Gravity 0 when you make it) | in: **flow in**, **Body**, **Across**, **Up**; out: **flow out** |
| **Where is the body** (value) | 2D | Where a body stands now (across, up) | in: **Body**; out: **Where** |
| **Move a sprite** (step) | 2D | Puts a sprite at a place (across, up) | in: **flow in**, **Sprite**, **Where**; out: **flow out** |
| **Turn a sprite** (step) | 2D | Turns a sprite to this many degrees (0 is upright; a sword swung, a coin spun, a body fallen over) | in: **flow in**, **Sprite**, **Degrees**; out: **flow out** |
| **2D camera looks at** (step) | 2D | Points the 2D view at a place (across, up), showing this many units from top to bottom | in: **flow in**, **At**, **Height**; out: **flow out** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **How many in a list** (value) | Lists | How many items a list has | in: **List**; out: **Count** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **How far** (value) | Values | How many metres from one place to another | in: **From**, **To**; out: **Metres** |
| **Is less than** (value) | Values | Yes if A is smaller than B | in: **A**, **B**; out: **Less?** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Remove a 2D thing** (step) | 2D | Takes a sprite or a body away | in: **flow in**, **Sprite or body**; out: **flow out** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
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
  local n3 = node.twodAtlas("hero", "assets/kenney/green_character.png", 1, 1, true) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "assets/kenney/tile_coin.png", 1, 1, true) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "assets/kenney/tile_door.png", 1, 1, true) -- Load a sprite sheet
  local n6 = node.twodAtlas("bean", "assets/kenney/red_character.png", 1, 1, true) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680) -- Show text on screen
  local n9 = node.twodBody(node.dungeonStart("dungeon"), Vec(0.7, 0.7, 0), true, false, 0) -- Make a 2D body
  remember(me, "hero", n9) -- Remember
  local n12 = node.twodSprite(n3, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n12) -- Remember
  local n16 = node.twodSprite(n5, 0, node.isoScreen(node.dungeonExit("dungeon"), 18), Vec(1.6, 1.6, 0), nil) -- Show a sprite
  for _, it18 in ipairs(node.dungeonEnemies("dungeon") or {}) do -- For each
    local n20 = node.twodSprite(n6, 0, node.isoScreen(it18, 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  end
  remember(me, "places", node.dungeonCoins("dungeon")) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it26 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n28 = node.twodSprite(n4, 0, node.isoScreen(it26, 18), Vec(0.9, 0.9, 0), nil) -- Show a sprite
    local n30 = node.listAdd(recall(me, "coinPictures", 0), n28) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#31", function(dt) local e31 = { dt = dt } -- Every frame
  node.twodMove(recall(me, "hero", 0), (node.partX(node.stick("move")) * 4), (node.partY(node.stick("move")) * 4)) -- Move a body
  node.twodSpriteAt(recall(me, "heroSprite", 0), node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18)) -- Move a sprite
  node.twodSpriteTurn(recall(me, "heroSprite", 0), (node.partX(node.stick("move")) * -12)) -- Turn a sprite
  node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
  node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20) -- Show text on screen
  for i51 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
    if (((node.listGet(recall(me, "places", 0), i51) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i51)), 0) == 0)) then -- If
      remember(me, ("c" .. tostring(i51)), 1) -- Remember
      node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i51)) -- Remove a 2D thing
      remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
    else
    end
  end
  if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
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

- `node.dungeonStart("dungeon")`, `node.dungeonCoins("dungeon")`, `node.dungeonEnemies("dungeon")` and `node.dungeonExit("dungeon")` are the four **dungeon** nodes: places, and lists of places for **For each**.
- `node.twodBody(pos, size, true, false, 0)` is **Make a 2D body**: the last number is its **Gravity**, 0. `node.twodMove(body, across, up)` is **Move a body**.
- `node.isoScreen(place, 18)` is **Isometric screen place**; `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodSpriteTurn(sprite, degrees)` is **Turn a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at**.
- `(node.listGet(...) - node.twodBodyPosition(hero)):length() < 0.8` is **How far** and **Is less than** on the flat grid: all the touching is done on the grid, only the pictures use the diamond.
- The same `if ... else ... end` can appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Move a body**: **Alt+click** it (or right-click it).
2. The 14 nodes that used to hang on it (the whole every-frame chain: the move, the picture, the camera, the coin line, the coins and the door) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: the dungeon, the bean and the coins are there, but the bean does not move, nothing counts and **E** does nothing.
3. Drag a wire from **Every frame** to **Move a body** again. The bulbs go out.

**Mistake 2: words in a number box.**

1. Click the box next to **B** on the **Times** node labelled *metres a second across* and type `fast` instead of `4`.
2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right ("1 error"), say:

   ```
   error G004: "fast" is not a number (B)
   ```

   In plain words: *B wants a number, and `fast` is words.* Click the problem to jump to the node.
3. Type `4` again. The red goes away.

**Mistake 3: a wire that does not fit.**

1. Drag from the **Less?** pin of **Is less than (close to the coin)** (a yes/no) to the **Left (pixels)** pin of **Show text on screen (won)** (a number).
2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a number slot.
   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.

## What you have

A Blank project with the isometric dungeon from the 2D panel and one graph, `graphs/iso.graph.json`: a bean that walks on the grid, is stopped by the walls and is drawn on the diamond, red beans where the dungeon puts them, five coins that vanish and count, a door that needs all five and E, a following camera and the credit on screen. **[theory]** for the clicks, proven for the graph.

## What is not there yet (so you are not surprised)

What Lesson 3 (typed) does that this one can not (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):

| Lesson 3 has | Here | Why |
|---|---|---|
| Red beans that chase, sword, bow, spear | the red beans are only drawn | the pieces exist (**For each**, **How far**, **Move a body**), but it would double this lesson |
| Pictures that turn to point the way they walk or shoot | the bean leans a little | **Turn a sprite** turns by degrees; working out the angle of a direction on the diamond needs a node for it (G38) |
| Red beans hit you | not made | no health, as in Lesson 3 |
