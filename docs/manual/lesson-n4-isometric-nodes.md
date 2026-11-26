# Series 2, lesson 4: the isometric game with nodes

**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-26 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the batch 56 editor, adding and typing at **57%**; two long wires needed 50%. The pictures came in by dropping them onto the window. The saved graph `graphs/iso.graph.json` matched this page (135 of 135 nodes, 182 of 182 wires), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play **D** and **W** walked the bean, the camera followed it and **J** shot; the pictures were looked at. **[theory]**: collecting coins and the door by hand, and the mistakes on purpose further down.
What is also proven, without the mouse, is the graph itself: a test builds it with the editor's own node library <!-- tests/test_node_lesson.cpp -->,
and a test script <!-- tools/lessons/check_node_lessons.py --> runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

**Needs build b49 or newer** (a graph can be named, and the search puts an exact name first).

This is the node-editor twin of [Lesson 3](lesson-3-isometric.md): the real isometric dungeon from the 2D panel, a green bean that **walks on the dungeon's flat grid and is stopped by the walls**
while it is **drawn on the diamond**, red beans placed where the dungeon puts them, five coins that vanish and are **counted**, a door that needs all five and **E**, a camera that follows,
a **sword** held in front of the bean and an **arrow** (J) that flies the way it faces, both pointing along the diamond, a camera that follows, and Kenney's credit on the screen. Everything is nodes, no typed code. The red beans only stand there (see the end).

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

1. **[proven]** **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. **[proven]** In the box that opens, click the **Name** field and type `my_iso_game`.
3. **[proven]** Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. **[proven]** Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera** (a **Sun** appears under **Lights** once there is something to light).

The editor opens on your empty project. You will not use the Code view in this lesson.

## Make the ground (clicking)

5. **Get Kenney's pictures** (build 48 or newer; once, if you did not do it for another lesson). In your web browser open [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file; do the same with [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain). You need: from *Scribble Dungeons* `tilesheet.png` (folder `Tilesheet`), `green_character.png` and `red_character.png` (folder `PNG/Default (64px)/Characters`), `weapon_sword.png` and `weapon_arrow.png` (folder `PNG/Default (64px)/Items`); from *Scribble Platformer* (folder `PNG/Default`) `tile_coin.png` (the coin) and `tile_door.png` (the door).
6. **Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to a folder, select its files (hold **Ctrl** and click each) and click **Open**; a small **Import** window lists them: click its **Import** button. Do this once for each folder. (Or drag the files from your file manager onto the editor window.) They land in your project's `assets/textures/` folder. Keep their names: the graph asks for them by name.
7. Only now press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the tab reads the list of pictures once, gap G78.)
8. In **Tile picture**, click the **Picture** box, pick `assets/textures/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.
9. Scroll to **Dungeon**. Click the round button **Isometric** beside **View**. Leave everything else as it is (**Seed** 1, **Enemies per room** 2, **Coins** 5, **Floor tile** 1, **Wall tile** 7). Click **Make dungeon**: a diamond of rooms appears.
10. Scroll the 2D tab back to the top and click **Save**. The ground is kept in `twod_project.json`: the nodes below ask it where the bean starts, where the coins and the red beans are and where the door is, so nothing about this dungeon is typed in the graph.

## Build the graph

11. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas.
12. **Name the graph.** In the **Inspector** on the right, click the box beside **Name** (it says `New graph`), press **Ctrl+A**, type `iso` and press **Enter**. The name shows above the facts, and Save will use it for the file. (The **Name** box shows while no single node is picked: click an empty spot of the canvas if it is gone.)
13. **Make room.** This graph is big. Click the three small buttons at the top right, **Side bar**, **Bottom panel** and **Inspector**, to hide them: the canvas gets the whole window (**[proven]** in batch 54; in batches 49 to 51 the **Project** and **Assistant** panels stayed, gap G88). The same buttons bring them back.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: remember where you put each one. If the nodes do not fit, move the canvas by dragging with the right mouse button (**[proven]** in lesson n2). For a wire too long to see both of its ends, roll the wheel out one step, drag the wire, and roll back (**[proven]** in lesson n2). Roll the mouse wheel to zoom, but keep the number above the canvas at **57%** or more while you type and wire: below that the nodes hide their pin names and value boxes, and nothing says so (**[proven]** at 50%, gap G95). Zoomed too far? Roll the wheel the other way and they come back. You can also click a node and type its values in the **Inspector** on the right (bring it back with its button at the top right if you hid it) (**[theory]**).

### The look

The first chain runs once, when the game starts: the background colour, four sprite sheets (`Smooth` is on: hand-drawn pictures look better blended) and the Kenney credit as a line of text at the bottom of the screen.

14. **Add When the game starts** (section **When**).
15. **Add 2D background colour** (section **2D**). Type: **Colour** `0.3 0.36 0.46`.
16. **Add Load a sprite sheet (the bean)** (section **2D**). Type: **Name** `hero`; **Picture file** `green_character.png`; **Smooth** `yes`.
17. **Add Load a sprite sheet (the coin)** (section **2D**). Type: **Name** `coin`; **Picture file** `tile_coin.png`; **Smooth** `yes`.
18. **Add Load a sprite sheet (the door)** (section **2D**). Type: **Name** `door`; **Picture file** `tile_door.png`; **Smooth** `yes`.
19. **Add Load a sprite sheet (the red bean)** (section **2D**). Type: **Name** `bean`; **Picture file** `red_character.png`; **Smooth** `yes`.
20. **Add Load a sprite sheet (the sword)** (section **2D**). Type: **Name** `sword`; **Picture file** `weapon_sword.png`; **Smooth** `yes`.
21. **Add Load a sprite sheet (the arrow)** (section **2D**). Type: **Name** `arrow`; **Picture file** `weapon_arrow.png`; **Smooth** `yes`.
22. **Add Show text on screen (the credit)** (section **Screen**). Type: **Name** `credit`; **Text** `Art: Kenney (kenney.nl), CC0`; **Top (pixels)** `680`.

Now the wires for **the look**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

23. Drag from the white pin of **When the game starts** to the white pin of **2D background colour**.
24. Drag from the white pin of **2D background colour** to the white pin of **Load a sprite sheet (the bean)**.
25. Drag from the white pin of **Load a sprite sheet (the bean)** to the white pin of **Load a sprite sheet (the coin)**.
26. Drag from the white pin of **Load a sprite sheet (the coin)** to the white pin of **Load a sprite sheet (the door)**.
27. Drag from the white pin of **Load a sprite sheet (the door)** to the white pin of **Load a sprite sheet (the red bean)**.
28. Drag from the white pin of **Load a sprite sheet (the red bean)** to the white pin of **Load a sprite sheet (the sword)**.
29. Drag from the white pin of **Load a sprite sheet (the sword)** to the white pin of **Load a sprite sheet (the arrow)**.
30. Drag from the white pin of **Load a sprite sheet (the arrow)** to the white pin of **Show text on screen (the credit)**.

### The hero, the door and the red beans

Still the start chain: **Make a 2D body** at the dungeon's start with **Gravity** 0 (a body that falls would fall off the map: from above nothing falls) and its picture at the screen place of the start. The door's picture is at the screen place of **Where the dungeon ends**. **For each** place in **Enemy places of a dungeon** a red bean's picture is made.

31. **Add Where the dungeon starts (the bean's start)** (section **2D**).
32. **Add Make a 2D body (the bean)** (section **2D**). Type: **Size** `0.7 0.7 0`; **Gravity** `0`.
33. **Add Remember (the bean's body)** (section **Remember**). Type: **Name** `hero`.
34. **Add Isometric screen place (where the bean starts, drawn)** (section **2D**). Type: **Lift** `18`.
35. **Add Show a sprite (the bean's picture)** (section **2D**). Type: **Size** `1.5 1.5 0`.
36. **Add Remember (the bean's picture)** (section **Remember**). Type: **Name** `heroSprite`.
37. **Add Show a sprite (the sword's picture)** (section **2D**). Type: **Size** `1.1 1.1 0`.
38. **Add Remember (the sword's picture)** (section **Remember**). Type: **Name** `sword`.
39. **Add Place (facing right at the start)** (section **Values**). Type: **Across** `1`; **Up** `0`; **Along** `0`.
40. **Add Remember (which way the bean faces)** (section **Remember**). Type: **Name** `facing`.
41. **Add Remember (no arrow in the air)** (section **Remember**). Type: **Name** `life`; **Value** `0`.
42. **Add Where the dungeon ends (the door's place)** (section **2D**).
43. **Add Isometric screen place (where the door is drawn)** (section **2D**). Type: **Lift** `18`.
44. **Add Show a sprite (the door's picture)** (section **2D**). Type: **Size** `1.6 1.6 0`.
45. **Add Enemy places of a dungeon (the red beans' places)** (section **2D**).
46. **Add For each (every red bean)** (section **Then**).
47. **Add Isometric screen place (where a red bean is drawn)** (section **2D**). Type: **Lift** `18`.
48. **Add Show a sprite (a red bean's picture)** (section **2D**). Type: **Size** `1.5 1.5 0`.

Now the wires for **the hero, the door and the red beans**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

49. Drag from the white pin of **Show text on screen (the credit)** to the white pin of **Make a 2D body (the bean)**.
50. Drag from the **Where** pin of **Where the dungeon starts (the bean's start)** to the **Where** pin of **Make a 2D body (the bean)**.
51. Drag from the white pin of **Make a 2D body (the bean)** to the white pin of **Remember (the bean's body)**.
52. Drag from the **Body** pin of **Make a 2D body (the bean)** to the **Value** pin of **Remember (the bean's body)**.
53. Drag from the **Where** pin of **Where the dungeon starts (the bean's start)** to the **Ground place** pin of **Isometric screen place (where the bean starts, drawn)**.
54. Drag from the white pin of **Remember (the bean's body)** to the white pin of **Show a sprite (the bean's picture)**.
55. Drag from the **Sheet** pin of **Load a sprite sheet (the bean)** to the **Sheet** pin of **Show a sprite (the bean's picture)**.
56. Drag from the **Screen place** pin of **Isometric screen place (where the bean starts, drawn)** to the **Where** pin of **Show a sprite (the bean's picture)**.
57. Drag from the white pin of **Show a sprite (the bean's picture)** to the white pin of **Remember (the bean's picture)**.
58. Drag from the **Sprite** pin of **Show a sprite (the bean's picture)** to the **Value** pin of **Remember (the bean's picture)**.
59. Drag from the white pin of **Remember (the bean's picture)** to the white pin of **Show a sprite (the sword's picture)**.
60. Drag from the **Sheet** pin of **Load a sprite sheet (the sword)** to the **Sheet** pin of **Show a sprite (the sword's picture)**.
61. Drag from the **Screen place** pin of **Isometric screen place (where the bean starts, drawn)** to the **Where** pin of **Show a sprite (the sword's picture)**.
62. Drag from the white pin of **Show a sprite (the sword's picture)** to the white pin of **Remember (the sword's picture)**.
63. Drag from the **Sprite** pin of **Show a sprite (the sword's picture)** to the **Value** pin of **Remember (the sword's picture)**.
64. Drag from the white pin of **Remember (the sword's picture)** to the white pin of **Remember (which way the bean faces)**.
65. Drag from the **Place** pin of **Place (facing right at the start)** to the **Value** pin of **Remember (which way the bean faces)**.
66. Drag from the white pin of **Remember (which way the bean faces)** to the white pin of **Remember (no arrow in the air)**.
67. Drag from the **Where** pin of **Where the dungeon ends (the door's place)** to the **Ground place** pin of **Isometric screen place (where the door is drawn)**.
68. Drag from the white pin of **Remember (no arrow in the air)** to the white pin of **Show a sprite (the door's picture)**.
69. Drag from the **Sheet** pin of **Load a sprite sheet (the door)** to the **Sheet** pin of **Show a sprite (the door's picture)**.
70. Drag from the **Screen place** pin of **Isometric screen place (where the door is drawn)** to the **Where** pin of **Show a sprite (the door's picture)**.
71. Drag from the **Places** pin of **Enemy places of a dungeon (the red beans' places)** to the **List** pin of **For each (every red bean)**.
72. Drag from the white pin of **Show a sprite (the door's picture)** to the white pin of **For each (every red bean)**.
73. Drag from the **Item** pin of **For each (every red bean)** to the **Ground place** pin of **Isometric screen place (where a red bean is drawn)**.
74. Drag from the white **Each** pin of **For each (every red bean)** to the white pin of **Show a sprite (a red bean's picture)**.
75. Drag from the **Sheet** pin of **Load a sprite sheet (the red bean)** to the **Sheet** pin of **Show a sprite (a red bean's picture)**.
76. Drag from the **Screen place** pin of **Isometric screen place (where a red bean is drawn)** to the **Where** pin of **Show a sprite (a red bean's picture)**.

### The coins

Still the start chain: **Coin places of a dungeon** are remembered; **For each** one a coin picture is made at its screen place, and its number is kept in a list.

77. **Add Coin places of a dungeon (the coins' places)** (section **2D**).
78. **Add Remember (the coin places)** (section **Remember**). Type: **Name** `places`.
79. **Add A new empty list (the coin pictures)** (section **Lists**).
80. **Add Remember (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
81. **Add Remembered (the coin places)** (section **Remember**). Type: **Name** `places`.
82. **Add For each (every coin place)** (section **Then**).
83. **Add Isometric screen place (where a coin is drawn)** (section **2D**). Type: **Lift** `18`.
84. **Add Show a sprite (a coin picture)** (section **2D**). Type: **Size** `0.9 0.9 0`.
85. **Add Remembered (the coin pictures)** (section **Remember**). Type: **Name** `coinPictures`.
86. **Add Add to a list (keep the picture)** (section **Lists**).

Now the wires for **the coins**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

87. Drag from the white **Done** pin of **For each (every red bean)** to the white pin of **Remember (the coin places)**.
88. Drag from the **Places** pin of **Coin places of a dungeon (the coins' places)** to the **Value** pin of **Remember (the coin places)**.
89. Drag from the white pin of **Remember (the coin places)** to the white pin of **Remember (the coin pictures)**.
90. Drag from the **List** pin of **A new empty list (the coin pictures)** to the **Value** pin of **Remember (the coin pictures)**.
91. Drag from the **Value** pin of **Remembered (the coin places)** to the **List** pin of **For each (every coin place)**.
92. Drag from the white pin of **Remember (the coin pictures)** to the white pin of **For each (every coin place)**.
93. Drag from the **Item** pin of **For each (every coin place)** to the **Ground place** pin of **Isometric screen place (where a coin is drawn)**.
94. Drag from the white **Each** pin of **For each (every coin place)** to the white pin of **Show a sprite (a coin picture)**.
95. Drag from the **Sheet** pin of **Load a sprite sheet (the coin)** to the **Sheet** pin of **Show a sprite (a coin picture)**.
96. Drag from the **Screen place** pin of **Isometric screen place (where a coin is drawn)** to the **Where** pin of **Show a sprite (a coin picture)**.
97. Drag from the **Value** pin of **Remembered (the coin pictures)** to the **List** pin of **Add to a list (keep the picture)**.
98. Drag from the **Sprite** pin of **Show a sprite (a coin picture)** to the **Item** pin of **Add to a list (keep the picture)**.
99. Drag from the white pin of **Show a sprite (a coin picture)** to the white pin of **Add to a list (keep the picture)**.

### Walking on the grid, walls stop the bean

The every-frame chain begins. The arrows the **move** controls point (A D W S, the arrows or the stick) times 4 give the body's speed across and up, and **Move a body** sets it. The engine does the rest: the walls of the dungeon's grid stop the body and let it slide along them.

100. **Add Every frame** (section **When**).
101. **Add Remembered (the bean's body)** (section **Remember**). Type: **Name** `hero`.
102. **Add Stick or arrows of an action** (section **Keys**). Type: **Action** `move`.
103. **Add Across of a place (the arrows: across)** (section **Values**).
104. **Add Up of a place (the arrows: up)** (section **Values**).
105. **Add Times (metres a second across)** (section **Values**). Type: **B** `4`.
106. **Add Times (metres a second up)** (section **Values**). Type: **B** `4`.
107. **Add Move a body (the bean)** (section **2D**).

Now the wires for **walking on the grid, walls stop the bean**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

108. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Across of a place (the arrows: across)**.
109. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Up of a place (the arrows: up)**.
110. Drag from the **Across** pin of **Across of a place (the arrows: across)** to the **A** pin of **Times (metres a second across)**.
111. Drag from the **Up** pin of **Up of a place (the arrows: up)** to the **A** pin of **Times (metres a second up)**.
112. Drag from the white pin of **Every frame** to the white pin of **Move a body (the bean)**.
113. Drag from the **Value** pin of **Remembered (the bean's body)** to the **Body** pin of **Move a body (the bean)**.
114. Drag from the **Result** pin of **Times (metres a second across)** to the **Across** pin of **Move a body (the bean)**.
115. Drag from the **Result** pin of **Times (metres a second up)** to the **Up** pin of **Move a body (the bean)**.

### The picture, the camera and the coin line

Still every frame: **Where is the body** says where the bean is on the grid; **Isometric screen place** says where that is drawn; the bean's picture is put there, leaned a little with the way it walks (**Turn a sprite**, in degrees), the camera looks there, and the line `Coins: n` is shown.

116. **Add Where is the body (the bean's place on the grid)** (section **2D**).
117. **Add Isometric screen place (where the bean is drawn)** (section **2D**). Type: **Lift** `18`.
118. **Add Remembered (the bean's picture)** (section **Remember**). Type: **Name** `heroSprite`.
119. **Add Move a sprite (the bean's picture)** (section **2D**).
120. **Add Times (lean with the walk)** (section **Values**). Type: **B** `-12`.
121. **Add Turn a sprite (the bean's picture)** (section **2D**).
122. **Add 2D camera looks at** (section **2D**). Type: **Height** `10`.
123. **Add Remembered (coins so far)** (section **Remember**). Type: **Name** `got`; **Else** `0`.
124. **Add Join words (the coin line)** (section **Values**). Type: **A** `Coins: `.
125. **Add Show text on screen (coins so far)** (section **Screen**). Type: **Name** `coins`.

Now the wires for **the picture, the camera and the coin line**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

126. Drag from the **Value** pin of **Remembered (the bean's body)** to the **Body** pin of **Where is the body (the bean's place on the grid)**.
127. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **Ground place** pin of **Isometric screen place (where the bean is drawn)**.
128. Drag from the white pin of **Move a body (the bean)** to the white pin of **Move a sprite (the bean's picture)**.
129. Drag from the **Value** pin of **Remembered (the bean's picture)** to the **Sprite** pin of **Move a sprite (the bean's picture)**.
130. Drag from the **Screen place** pin of **Isometric screen place (where the bean is drawn)** to the **Where** pin of **Move a sprite (the bean's picture)**.
131. Drag from the **Across** pin of **Across of a place (the arrows: across)** to the **A** pin of **Times (lean with the walk)**.
132. Drag from the white pin of **Move a sprite (the bean's picture)** to the white pin of **Turn a sprite (the bean's picture)**.
133. Drag from the **Value** pin of **Remembered (the bean's picture)** to the **Sprite** pin of **Turn a sprite (the bean's picture)**.
134. Drag from the **Result** pin of **Times (lean with the walk)** to the **Degrees** pin of **Turn a sprite (the bean's picture)**.
135. Drag from the **Screen place** pin of **Isometric screen place (where the bean is drawn)** to the **At** pin of **2D camera looks at**.
136. Drag from the **Value** pin of **Remembered (coins so far)** to the **B** pin of **Join words (the coin line)**.
137. Drag from the white pin of **2D camera looks at** to the white pin of **Show text on screen (coins so far)**.
138. Drag from the **Words** pin of **Join words (the coin line)** to the **Text** pin of **Show text on screen (coins so far)**.

### The sword and the arrow

Still every frame. First **which way the bean faces** is remembered whenever the arrows point anywhere. The **sword** is put 0.6 in front of the bean (at the screen place of that grid place) and turned with **Isometric angle of a direction**: that node says how a direction on the grid looks on the diamond, in degrees (0 right, 90 up); Kenney's sword points up, so 90 is taken away. **J** shoots an arrow when none is in the air: its place and direction are remembered, its picture is made (the sheet's name is typed: it was loaded when the game started) and its life is set to 1 second. While the arrow lives it flies 12 metres a second along its direction on the grid, is drawn at the screen place, turned the same way as the sword, ages, ends when the cell it is in is a wall (**Tile of a map** says so) and has its picture taken away when its time is up.

139. **Add Length of a place (how far the arrows point)** (section **Values**).
140. **Add Is more than (pointing anywhere)** (section **Values**). Type: **B** `0.1`.
141. **Add If (pointing?)** (section **Then**).
142. **Add Remember (face the way it walks)** (section **Remember**). Type: **Name** `facing`.
143. **Add Remembered (which way the bean faces)** (section **Remember**). Type: **Name** `facing`.
144. **Add Times (0.6 ahead)** (section **Values**). Type: **B** `0.6`.
145. **Add Add (the sword's place on the grid)** (section **Values**).
146. **Add Isometric screen place (where the sword is drawn)** (section **2D**). Type: **Lift** `18`.
147. **Add Remembered (the sword's picture)** (section **Remember**). Type: **Name** `sword`.
148. **Add Move a sprite (the sword's picture)** (section **2D**).
149. **Add Isometric angle of a direction (the way the sword points)** (section **2D**).
150. **Add Take away (the picture points up)** (section **Values**). Type: **B** `90`.
151. **Add Turn a sprite (the sword's picture)** (section **2D**).
152. **Add Key was just pressed** (section **Keys**). Type: **Key** `J`.
153. **Add Remembered (the arrow's life)** (section **Remember**). Type: **Name** `life`; **Else** `0`.
154. **Add Is less than (no arrow in the air)** (section **Values**). Type: **B** `0.01`.
155. **Add Both (J and no arrow)** (section **Values**).
156. **Add If (shoot?)** (section **Then**).
157. **Add Remember (the arrow starts at the bean)** (section **Remember**). Type: **Name** `arrowPlace`.
158. **Add Remember (the arrow goes the way the bean faces)** (section **Remember**). Type: **Name** `arrowDir`.
159. **Add Remember (the arrow lives for a second)** (section **Remember**). Type: **Name** `life`; **Value** `1`.
160. **Add Show a sprite (the arrow's picture)** (section **2D**). Type: **Sheet** `arrow`; **Size** `1.1 1.1 0`.
161. **Add Remember (the arrow's picture)** (section **Remember**). Type: **Name** `arrowSprite`.
162. **Add Remembered (the arrow's life (flying))** (section **Remember**). Type: **Name** `life`; **Else** `0`.
163. **Add Is more than (an arrow in the air)** (section **Values**). Type: **B** `0`.
164. **Add If (flying?)** (section **Then**).
165. **Add Remembered (the arrow's direction)** (section **Remember**). Type: **Name** `arrowDir`.
166. **Add Remembered (the arrow's place)** (section **Remember**). Type: **Name** `arrowPlace`.
167. **Add Times (12 metres a second)** (section **Values**). Type: **B** `12`.
168. **Add Times (the arrow's step)** (section **Values**).
169. **Add Add (the arrow's next place)** (section **Values**).
170. **Add Remember (the arrow's next place)** (section **Remember**). Type: **Name** `arrowPlace`.
171. **Add Take away (the arrow's life, less this frame)** (section **Values**).
172. **Add Remember (age the arrow)** (section **Remember**). Type: **Name** `life`.
173. **Add Across of a place (the arrow's column)** (section **Values**).
174. **Add Up of a place (the arrow's row)** (section **Values**).
175. **Add Map of a dungeon (the dungeon's map)** (section **2D**).
176. **Add Wall tile of a dungeon (the dungeon's wall tile)** (section **2D**).
177. **Add Tile of a map (the tile the arrow is in)** (section **2D**).
178. **Add Is the same (a wall?)** (section **Values**).
179. **Add If (hit a wall?)** (section **Then**).
180. **Add Remember (a wall ends the arrow)** (section **Remember**). Type: **Name** `life`; **Value** `0`.
181. **Add Isometric screen place (where the arrow is drawn)** (section **2D**). Type: **Lift** `18`.
182. **Add Remembered (the arrow's picture)** (section **Remember**). Type: **Name** `arrowSprite`.
183. **Add Move a sprite (the arrow's picture)** (section **2D**).
184. **Add Isometric angle of a direction (the way the arrow points)** (section **2D**).
185. **Add Take away (the arrow's picture points up)** (section **Values**). Type: **B** `90`.
186. **Add Turn a sprite (the arrow's picture)** (section **2D**).
187. **Add Remembered (the arrow's life after the step)** (section **Remember**). Type: **Name** `life`; **Else** `0`.
188. **Add Is less than (the arrow's time is up)** (section **Values**). Type: **B** `0.01`.
189. **Add If (time up?)** (section **Then**).
190. **Add Remove a 2D thing (the arrow's picture)** (section **2D**).

Now the wires for **the sword and the arrow**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

191. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Place** pin of **Length of a place (how far the arrows point)**.
192. Drag from the **Length** pin of **Length of a place (how far the arrows point)** to the **A** pin of **Is more than (pointing anywhere)**.
193. Drag from the **More?** pin of **Is more than (pointing anywhere)** to the **Is it so?** pin of **If (pointing?)**.
194. Drag from the white pin of **Turn a sprite (the bean's picture)** to the white pin of **If (pointing?)**.
195. Drag from the white **Yes** pin of **If (pointing?)** to the white pin of **Remember (face the way it walks)**.
196. Drag from the **Direction** pin of **Stick or arrows of an action** to the **Value** pin of **Remember (face the way it walks)**.
197. Drag from the **Value** pin of **Remembered (which way the bean faces)** to the **A** pin of **Times (0.6 ahead)**.
198. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **A** pin of **Add (the sword's place on the grid)**.
199. Drag from the **Result** pin of **Times (0.6 ahead)** to the **B** pin of **Add (the sword's place on the grid)**.
200. Drag from the **Sum** pin of **Add (the sword's place on the grid)** to the **Ground place** pin of **Isometric screen place (where the sword is drawn)**.
201. Drag from the **Value** pin of **Remembered (the sword's picture)** to the **Sprite** pin of **Move a sprite (the sword's picture)**.
202. Drag from the **Screen place** pin of **Isometric screen place (where the sword is drawn)** to the **Where** pin of **Move a sprite (the sword's picture)**.
203. Drag from the white pin of **Remember (face the way it walks)** to the white pin of **Move a sprite (the sword's picture)**.
204. Drag from the white **No** pin of **If (pointing?)** to the white pin of **Move a sprite (the sword's picture)**.
205. Drag from the **Value** pin of **Remembered (which way the bean faces)** to the **Ground direction** pin of **Isometric angle of a direction (the way the sword points)**.
206. Drag from the **Degrees** pin of **Isometric angle of a direction (the way the sword points)** to the **A** pin of **Take away (the picture points up)**.
207. Drag from the white pin of **Move a sprite (the sword's picture)** to the white pin of **Turn a sprite (the sword's picture)**.
208. Drag from the **Value** pin of **Remembered (the sword's picture)** to the **Sprite** pin of **Turn a sprite (the sword's picture)**.
209. Drag from the **Left** pin of **Take away (the picture points up)** to the **Degrees** pin of **Turn a sprite (the sword's picture)**.
210. Drag from the **Value** pin of **Remembered (the arrow's life)** to the **A** pin of **Is less than (no arrow in the air)**.
211. Drag from the **Pressed** pin of **Key was just pressed** to the **A** pin of **Both (J and no arrow)**.
212. Drag from the **Less?** pin of **Is less than (no arrow in the air)** to the **B** pin of **Both (J and no arrow)**.
213. Drag from the **Both?** pin of **Both (J and no arrow)** to the **Is it so?** pin of **If (shoot?)**.
214. Drag from the white pin of **Turn a sprite (the sword's picture)** to the white pin of **If (shoot?)**.
215. Drag from the white **Yes** pin of **If (shoot?)** to the white pin of **Remember (the arrow starts at the bean)**.
216. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **Value** pin of **Remember (the arrow starts at the bean)**.
217. Drag from the white pin of **Remember (the arrow starts at the bean)** to the white pin of **Remember (the arrow goes the way the bean faces)**.
218. Drag from the **Value** pin of **Remembered (which way the bean faces)** to the **Value** pin of **Remember (the arrow goes the way the bean faces)**.
219. Drag from the white pin of **Remember (the arrow goes the way the bean faces)** to the white pin of **Remember (the arrow lives for a second)**.
220. Drag from the white pin of **Remember (the arrow lives for a second)** to the white pin of **Show a sprite (the arrow's picture)**.
221. Drag from the **Screen place** pin of **Isometric screen place (where the bean is drawn)** to the **Where** pin of **Show a sprite (the arrow's picture)**.
222. Drag from the white pin of **Show a sprite (the arrow's picture)** to the white pin of **Remember (the arrow's picture)**.
223. Drag from the **Sprite** pin of **Show a sprite (the arrow's picture)** to the **Value** pin of **Remember (the arrow's picture)**.
224. Drag from the **Value** pin of **Remembered (the arrow's life (flying))** to the **A** pin of **Is more than (an arrow in the air)**.
225. Drag from the **More?** pin of **Is more than (an arrow in the air)** to the **Is it so?** pin of **If (flying?)**.
226. Drag from the white pin of **Remember (the arrow's picture)** to the white pin of **If (flying?)**.
227. Drag from the white **No** pin of **If (shoot?)** to the white pin of **If (flying?)**.
228. Drag from the **Seconds** pin of **Every frame** to the **A** pin of **Times (12 metres a second)**.
229. Drag from the **Value** pin of **Remembered (the arrow's direction)** to the **A** pin of **Times (the arrow's step)**.
230. Drag from the **Result** pin of **Times (12 metres a second)** to the **B** pin of **Times (the arrow's step)**.
231. Drag from the **Value** pin of **Remembered (the arrow's place)** to the **A** pin of **Add (the arrow's next place)**.
232. Drag from the **Result** pin of **Times (the arrow's step)** to the **B** pin of **Add (the arrow's next place)**.
233. Drag from the white **Yes** pin of **If (flying?)** to the white pin of **Remember (the arrow's next place)**.
234. Drag from the **Sum** pin of **Add (the arrow's next place)** to the **Value** pin of **Remember (the arrow's next place)**.
235. Drag from the **Value** pin of **Remembered (the arrow's life (flying))** to the **A** pin of **Take away (the arrow's life, less this frame)**.
236. Drag from the **Seconds** pin of **Every frame** to the **B** pin of **Take away (the arrow's life, less this frame)**.
237. Drag from the white pin of **Remember (the arrow's next place)** to the white pin of **Remember (age the arrow)**.
238. Drag from the **Left** pin of **Take away (the arrow's life, less this frame)** to the **Value** pin of **Remember (age the arrow)**.
239. Drag from the **Sum** pin of **Add (the arrow's next place)** to the **Place** pin of **Across of a place (the arrow's column)**.
240. Drag from the **Sum** pin of **Add (the arrow's next place)** to the **Place** pin of **Up of a place (the arrow's row)**.
241. Drag from the **Map** pin of **Map of a dungeon (the dungeon's map)** to the **Tile map** pin of **Tile of a map (the tile the arrow is in)**.
242. Drag from the **Across** pin of **Across of a place (the arrow's column)** to the **Column** pin of **Tile of a map (the tile the arrow is in)**.
243. Drag from the **Up** pin of **Up of a place (the arrow's row)** to the **Row** pin of **Tile of a map (the tile the arrow is in)**.
244. Drag from the **Tile** pin of **Tile of a map (the tile the arrow is in)** to the **A** pin of **Is the same (a wall?)**.
245. Drag from the **Wall tile** pin of **Wall tile of a dungeon (the dungeon's wall tile)** to the **B** pin of **Is the same (a wall?)**.
246. Drag from the **Same?** pin of **Is the same (a wall?)** to the **Is it so?** pin of **If (hit a wall?)**.
247. Drag from the white pin of **Remember (age the arrow)** to the white pin of **If (hit a wall?)**.
248. Drag from the white **Yes** pin of **If (hit a wall?)** to the white pin of **Remember (a wall ends the arrow)**.
249. Drag from the **Sum** pin of **Add (the arrow's next place)** to the **Ground place** pin of **Isometric screen place (where the arrow is drawn)**.
250. Drag from the white pin of **Remember (a wall ends the arrow)** to the white pin of **Move a sprite (the arrow's picture)**.
251. Drag from the white **No** pin of **If (hit a wall?)** to the white pin of **Move a sprite (the arrow's picture)**.
252. Drag from the **Value** pin of **Remembered (the arrow's picture)** to the **Sprite** pin of **Move a sprite (the arrow's picture)**.
253. Drag from the **Screen place** pin of **Isometric screen place (where the arrow is drawn)** to the **Where** pin of **Move a sprite (the arrow's picture)**.
254. Drag from the **Value** pin of **Remembered (the arrow's direction)** to the **Ground direction** pin of **Isometric angle of a direction (the way the arrow points)**.
255. Drag from the **Degrees** pin of **Isometric angle of a direction (the way the arrow points)** to the **A** pin of **Take away (the arrow's picture points up)**.
256. Drag from the white pin of **Move a sprite (the arrow's picture)** to the white pin of **Turn a sprite (the arrow's picture)**.
257. Drag from the **Value** pin of **Remembered (the arrow's picture)** to the **Sprite** pin of **Turn a sprite (the arrow's picture)**.
258. Drag from the **Left** pin of **Take away (the arrow's picture points up)** to the **Degrees** pin of **Turn a sprite (the arrow's picture)**.
259. Drag from the **Value** pin of **Remembered (the arrow's life after the step)** to the **A** pin of **Is less than (the arrow's time is up)**.
260. Drag from the **Less?** pin of **Is less than (the arrow's time is up)** to the **Is it so?** pin of **If (time up?)**.
261. Drag from the white pin of **Turn a sprite (the arrow's picture)** to the white pin of **If (time up?)**.
262. Drag from the white **Yes** pin of **If (time up?)** to the white pin of **Remove a 2D thing (the arrow's picture)**.
263. Drag from the **Value** pin of **Remembered (the arrow's picture)** to the **Sprite or body** pin of **Remove a 2D thing (the arrow's picture)**.
264. Drag from the white pin of **Remove a 2D thing (the arrow's picture)** to the white pin of **2D camera looks at**.
265. Drag from the white **No** pin of **If (time up?)** to the white pin of **2D camera looks at**.
266. Drag from the white **No** pin of **If (flying?)** to the white pin of **2D camera looks at**.

### Touching

Still every frame, **Do it again** once per coin (how many coins there are is **How many in a list**): if the bean is closer than 0.8 metres to the coin's place on the grid and the coin is not taken yet, mark it taken, take its picture away and add one to the coins so far.

267. **Add How many in a list (how many coins)** (section **Lists**).
268. **Add Remembered (the coin places, copy 2)** (section **Remember**). Type: **Name** `places`.
269. **Add Do it again (once per coin)** (section **Then**).
270. **Add Remembered (the coin places, copy 3)** (section **Remember**). Type: **Name** `places`.
271. **Add Item of a list (this coin's place)** (section **Lists**).
272. **Add How far (bean to this coin)** (section **Values**).
273. **Add Is less than (close to the coin)** (section **Values**). Type: **B** `0.8`.
274. **Add Join words (this coin's name)** (section **Values**). Type: **A** `c`.
275. **Add Remembered (is it taken?)** (section **Remember**). Type: **Else** `0`.
276. **Add Is the same (not taken yet)** (section **Values**). Type: **B** `0`.
277. **Add Both (close and not taken)** (section **Values**).
278. **Add If (pick it up?)** (section **Then**).
279. **Add Remember (mark it taken)** (section **Remember**). Type: **Value** `1`.
280. **Add Remembered (the coin pictures, copy 2)** (section **Remember**). Type: **Name** `coinPictures`.
281. **Add Item of a list (this coin's picture)** (section **Lists**).
282. **Add Remove a 2D thing (the coin picture)** (section **2D**).
283. **Add Add (one more)** (section **Values**). Type: **B** `1`.
284. **Add Remember (count it)** (section **Remember**). Type: **Name** `got`.

Now the wires for **touching**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

285. Drag from the **Value** pin of **Remembered (the coin places, copy 2)** to the **List** pin of **How many in a list (how many coins)**.
286. Drag from the **Count** pin of **How many in a list (how many coins)** to the **Times** pin of **Do it again (once per coin)**.
287. Drag from the white pin of **Show text on screen (coins so far)** to the white pin of **Do it again (once per coin)**.
288. Drag from the **Value** pin of **Remembered (the coin places, copy 3)** to the **List** pin of **Item of a list (this coin's place)**.
289. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's place)**.
290. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **From** pin of **How far (bean to this coin)**.
291. Drag from the **Item** pin of **Item of a list (this coin's place)** to the **To** pin of **How far (bean to this coin)**.
292. Drag from the **Metres** pin of **How far (bean to this coin)** to the **A** pin of **Is less than (close to the coin)**.
293. Drag from the **Count** pin of **Do it again (once per coin)** to the **B** pin of **Join words (this coin's name)**.
294. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remembered (is it taken?)**.
295. Drag from the **Value** pin of **Remembered (is it taken?)** to the **A** pin of **Is the same (not taken yet)**.
296. Drag from the **Less?** pin of **Is less than (close to the coin)** to the **A** pin of **Both (close and not taken)**.
297. Drag from the **Same?** pin of **Is the same (not taken yet)** to the **B** pin of **Both (close and not taken)**.
298. Drag from the white **Each** pin of **Do it again (once per coin)** to the white pin of **If (pick it up?)**.
299. Drag from the **Both?** pin of **Both (close and not taken)** to the **Is it so?** pin of **If (pick it up?)**.
300. Drag from the **Words** pin of **Join words (this coin's name)** to the **Name** pin of **Remember (mark it taken)**.
301. Drag from the white **Yes** pin of **If (pick it up?)** to the white pin of **Remember (mark it taken)**.
302. Drag from the **Value** pin of **Remembered (the coin pictures, copy 2)** to the **List** pin of **Item of a list (this coin's picture)**.
303. Drag from the **Count** pin of **Do it again (once per coin)** to the **Number** pin of **Item of a list (this coin's picture)**.
304. Drag from the **Item** pin of **Item of a list (this coin's picture)** to the **Sprite or body** pin of **Remove a 2D thing (the coin picture)**.
305. Drag from the white pin of **Remember (mark it taken)** to the white pin of **Remove a 2D thing (the coin picture)**.
306. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Add (one more)**.
307. Drag from the white pin of **Remove a 2D thing (the coin picture)** to the white pin of **Remember (count it)**.
308. Drag from the **Sum** pin of **Add (one more)** to the **Value** pin of **Remember (count it)**.

### The door

Last: if **E** was just pressed and the bean is within 2 metres of the door on the grid, check the coins: more than 4.5 shows `Level won!`, fewer shows `The door is locked: collect all 5 coins first!`.

309. **Add Key was just pressed (copy 2)** (section **Keys**). Type: **Key** `E`.
310. **Add Where the dungeon ends (the door on the grid)** (section **2D**).
311. **Add How far (bean to the door)** (section **Values**).
312. **Add Is less than (at the door)** (section **Values**). Type: **B** `2`.
313. **Add Is more than (all five coins)** (section **Values**). Type: **B** `4.5`.
314. **Add Both (E at the door)** (section **Values**).
315. **Add If (knock on the door?)** (section **Then**).
316. **Add If (all five coins?)** (section **Then**).
317. **Add Show text on screen (won)** (section **Screen**). Type: **Name** `status`; **Text** `Level won!`; **Top (pixels)** `60`.
318. **Add Show text on screen (locked)** (section **Screen**). Type: **Name** `status`; **Text** `The door is locked: collect all 5 coins first!`; **Top (pixels)** `60`.

Now the wires for **the door**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

319. Drag from the **Where** pin of **Where is the body (the bean's place on the grid)** to the **From** pin of **How far (bean to the door)**.
320. Drag from the **Where** pin of **Where the dungeon ends (the door on the grid)** to the **To** pin of **How far (bean to the door)**.
321. Drag from the **Metres** pin of **How far (bean to the door)** to the **A** pin of **Is less than (at the door)**.
322. Drag from the **Value** pin of **Remembered (coins so far)** to the **A** pin of **Is more than (all five coins)**.
323. Drag from the **Pressed** pin of **Key was just pressed (copy 2)** to the **A** pin of **Both (E at the door)**.
324. Drag from the **Less?** pin of **Is less than (at the door)** to the **B** pin of **Both (E at the door)**.
325. Drag from the white **Done** pin of **Do it again (once per coin)** to the white pin of **If (knock on the door?)**.
326. Drag from the **Both?** pin of **Both (E at the door)** to the **Is it so?** pin of **If (knock on the door?)**.
327. Drag from the white **Yes** pin of **If (knock on the door?)** to the white pin of **If (all five coins?)**.
328. Drag from the **More?** pin of **Is more than (all five coins)** to the **Is it so?** pin of **If (all five coins?)**.
329. Drag from the white **Yes** pin of **If (all five coins?)** to the white pin of **Show text on screen (won)**.
330. Drag from the white **No** pin of **If (all five coins?)** to the white pin of **Show text on screen (locked)**.

331. Press **Ctrl+S**. The graph is saved as `graphs/iso.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)).
332. Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The diamond dungeon appears on a slate-blue background, the green bean in the first room, red beans in the other rooms, `Coins: 0` at the top left and Kenney's credit at the bottom left. **A D W S** (or the arrows) walk the bean along the grid, so it moves diagonally on the screen, and the walls stop it; each coin vanishes when touched and the line counts up; **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five. **[theory]** for the clicks; the game itself is proven below.

## What it looked like (the click-through)

![The finished graph after Ctrl+S, in the batch 56 editor](lessons-media/lesson-n4-b56-graph.jpg)
*The finished graph after Ctrl+S, in the batch 56 editor*

![Play: the bean in the first room of the diamond, Coins: 0, Kenney's credit](lessons-media/lesson-n4-b56-play-start.jpg)
*Play: the bean in the first room of the diamond, Coins: 0, Kenney's credit*

![After D and W: the camera followed the bean to the corridor; two red beans in the next room](lessons-media/lesson-n4-b56-play-walked.jpg)
*After D and W: the camera followed the bean to the corridor; two red beans in the next room*

## A real run, on a Blank project

A test script <!-- tools/lessons/check_node_lessons.py --> makes the isometric dungeon with the same editor code that **Make dungeon** uses, works out a walk over it (a path search over the dungeon's floor cells: the five coins, nearest first, then the door), plays it as an input tape (each step is 15 game frames, so a busy computer changes nothing), presses **E** at the door and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:

![frame 40: the first room of the isometric dungeon on a slate-blue background, the green bean in it with a sword held ahead of it pointing along the room, a red bean at the edge; `Coins: 0` top left, Kenney's credit bottom left](lessons-media/lesson-n4-iso-1.jpg)
*frame 40: the first room of the isometric dungeon on a slate-blue background, the green bean in it with a sword held ahead of it pointing along the room, a red bean at the edge; `Coins: 0` top left, Kenney's credit bottom left*

![after the first coin: the bean has turned and its sword points the other way along the diamond; two red beans stand in the room ahead](lessons-media/lesson-n4-iso-2.jpg)
*after the first coin: the bean has turned and its sword points the other way along the diamond; two red beans stand in the room ahead*

![J pressed: an arrow flies away from the bean along the diagonal of the diamond, turned to point the way it goes, over the cream floor of a corridor](lessons-media/lesson-n4-iso-3.jpg)
*J pressed: an arrow flies away from the bean along the diagonal of the diamond, turned to point the way it goes, over the cream floor of a corridor*

![after the third coin: the camera has followed the bean through the dungeon's corridors; a coin disc is still on the floor and red beans stand around; the sword points the way it walks. The white `Coins: 3` is hard to read over the cream floor (gap G79)](lessons-media/lesson-n4-iso-4.jpg)
*after the third coin: the camera has followed the bean through the dungeon's corridors; a coin disc is still on the floor and red beans stand around; the sword points the way it walks. The white `Coins: 3` is hard to read over the cream floor (gap G79)*

![after E at the door: `Coins: 5` and `Level won!` top left; the door stands in its diamond room with red beans in the room](lessons-media/lesson-n4-iso-5.jpg)
*after E at the door: `Coins: 5` and `Level won!` top left; the door stands in its diamond room with red beans in the room*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **2D background colour** (step) | 2D | Fills the screen with a colour first (for a 2D game with no 3D world); each part is between 0 and 1 | in: **flow in**, **Colour**; out: **flow out** |
| **Load a sprite sheet** (step) | 2D | Names a picture cut into columns and rows of cells, so cells can be drawn as sprites | in: **flow in**, **Name**, **Picture file**, **Columns**, **Rows**, **Smooth**; out: **flow out**, **Sheet** |
| **Show text on screen** (step) | Screen | Shows a line of text in the screen's corner with a dark edge, so it reads on any floor; the same Name changes the same line (a score); Colour is red, green, blue between 0 and 1 | in: **flow in**, **Name**, **Text**, **Left (pixels)**, **Top (pixels)**, **Colour**; out: **flow out** |
| **Where the dungeon starts** (value) | 2D | The start place of a dungeon made in the 2D panel (across, up) | in: **Dungeon**; out: **Where** |
| **Make a 2D body** (step) | 2D | A box that falls, slides along the tiles and never goes through walls; a body that is not solid only senses touching (coins, doors) | in: **flow in**, **Where**, **Size**, **Solid**, **Stays put**, **Gravity**; out: **flow out**, **Body** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Isometric screen place** (value) | 2D | Where a ground place (column, row) is drawn in an isometric view: across = column + row, up = (row - column) / 2 - Lift; give the result to Show a sprite or Move a sprite | in: **Ground place**, **Lift**; out: **Screen place** |
| **Show a sprite** (step) | 2D | Draws one cell of a sheet at a place (across, up) with a size, and gives back the sprite to change later | in: **flow in**, **Sheet**, **Cell**, **Where**, **Size**, **Follows body**; out: **flow out**, **Sprite** |
| **Place** (value) | Values | A place: across, up, along | in: **Across**, **Up**, **Along**; out: **Place** |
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
| **Length of a place** (value) | Values | How long a place's arrow is (0 when it points nowhere) | in: **Place**; out: **Length** |
| **Is more than** (value) | Values | Yes if A is bigger than B | in: **A**, **B**; out: **More?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
| **Isometric angle of a direction** (value) | 2D | The angle, in degrees, a ground direction (column, row) has on the isometric diamond: 0 points right across the screen, 90 up; give it to Turn a sprite so an arrow or weapon points the way it moves | in: **Ground direction**; out: **Degrees** |
| **Take away** (value) | Values | A take away B, or the way from one place to another | in: **A**, **B**; out: **Left** |
| **Key was just pressed** (value) | Keys | Yes on the one frame a key goes down | in: **Key**; out: **Pressed** |
| **Is less than** (value) | Values | Yes if A is smaller than B | in: **A**, **B**; out: **Less?** |
| **Both** (value) | Values | Yes if A and B are both yes | in: **A**, **B**; out: **Both?** |
| **Map of a dungeon** (value) | 2D | The tile map of a dungeon made in the 2D panel: give it to Tile of a map | in: **Dungeon**; out: **Map** |
| **Wall tile of a dungeon** (value) | 2D | The tile number the dungeon uses for its walls (what Tile of a map says where there is a wall) | in: **Dungeon**; out: **Wall tile** |
| **Tile of a map** (value) | 2D | Which tile is at this column and row of a map (0 is empty); the first column and row are 0 | in: **Tile map**, **Column**, **Row**; out: **Tile** |
| **Is the same** (value) | Values | Yes if A and B are the same | in: **A**, **B**; out: **Same?** |
| **Remove a 2D thing** (step) | 2D | Takes a sprite or a body away | in: **flow in**, **Sprite or body**; out: **flow out** |
| **2D camera looks at** (step) | 2D | Points the 2D view at a place (across, up), showing this many units from top to bottom | in: **flow in**, **At**, **Height**; out: **flow out** |
| **Join words** (value) | Values | Puts B's words after A's: "Score: " and 3 make "Score: 3" | in: **A**, **B**; out: **Words** |
| **How many in a list** (value) | Lists | How many items a list has | in: **List**; out: **Count** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Item of a list** (value) | Lists | The item at this place in the list (the first is 1) | in: **List**, **Number**; out: **Item** |
| **How far** (value) | Values | How many metres from one place to another | in: **From**, **To**; out: **Metres** |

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
  local n3 = node.twodAtlas("hero", "green_character.png", 1, 1, true) -- Load a sprite sheet
  local n4 = node.twodAtlas("coin", "tile_coin.png", 1, 1, true) -- Load a sprite sheet
  local n5 = node.twodAtlas("door", "tile_door.png", 1, 1, true) -- Load a sprite sheet
  local n6 = node.twodAtlas("bean", "red_character.png", 1, 1, true) -- Load a sprite sheet
  local n7 = node.twodAtlas("sword", "weapon_sword.png", 1, 1, true) -- Load a sprite sheet
  local n8 = node.twodAtlas("arrow", "weapon_arrow.png", 1, 1, true) -- Load a sprite sheet
  node.hudText("credit", "Art: Kenney (kenney.nl), CC0", 20, 680, Vec(1, 1, 1)) -- Show text on screen
  local n11 = node.twodBody(node.dungeonStart("dungeon"), Vec(0.7, 0.7, 0), true, false, 0) -- Make a 2D body
  remember(me, "hero", n11) -- Remember
  local n14 = node.twodSprite(n3, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  remember(me, "heroSprite", n14) -- Remember
  local n16 = node.twodSprite(n7, 0, node.isoScreen(node.dungeonStart("dungeon"), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
  remember(me, "sword", n16) -- Remember
  remember(me, "facing", Vec(1, 0, 0)) -- Remember
  remember(me, "life", 0) -- Remember
  local n23 = node.twodSprite(n5, 0, node.isoScreen(node.dungeonExit("dungeon"), 18), Vec(1.6, 1.6, 0), nil) -- Show a sprite
  for _, it25 in ipairs(node.dungeonEnemies("dungeon") or {}) do -- For each
    local n27 = node.twodSprite(n6, 0, node.isoScreen(it25, 18), Vec(1.5, 1.5, 0), nil) -- Show a sprite
  end
  remember(me, "places", node.dungeonCoins("dungeon")) -- Remember
  remember(me, "coinPictures", node.newList()) -- Remember
  for _, it33 in ipairs(recall(me, "places", 0) or {}) do -- For each
    local n35 = node.twodSprite(n4, 0, node.isoScreen(it33, 18), Vec(0.9, 0.9, 0), nil) -- Show a sprite
    local n37 = node.listAdd(recall(me, "coinPictures", 0), n35) -- Add to a list
  end
end
hook.Add("Think", "graph:Iso#38", function(dt) local e38 = { dt = dt } -- Every frame
  node.twodMove(recall(me, "hero", 0), (node.partX(node.stick("move")) * 4), (node.partY(node.stick("move")) * 4)) -- Move a body
  node.twodSpriteAt(recall(me, "heroSprite", 0), node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18)) -- Move a sprite
  node.twodSpriteTurn(recall(me, "heroSprite", 0), (node.partX(node.stick("move")) * -12)) -- Turn a sprite
  if (node.length(node.stick("move")) > 0.1) then -- If
    remember(me, "facing", node.stick("move")) -- Remember
    node.twodSpriteAt(recall(me, "sword", 0), node.isoScreen((node.twodBodyPosition(recall(me, "hero", 0)) + (recall(me, "facing", 0) * 0.6)), 18)) -- Move a sprite
    node.twodSpriteTurn(recall(me, "sword", 0), (node.isoAngle(recall(me, "facing", 0)) - 90)) -- Turn a sprite
    if (node.keyPressed("J") and (recall(me, "life", 0) < 0.01)) then -- If
      remember(me, "arrowPlace", node.twodBodyPosition(recall(me, "hero", 0))) -- Remember
      remember(me, "arrowDir", recall(me, "facing", 0)) -- Remember
      remember(me, "life", 1) -- Remember
      local n73 = node.twodSprite("arrow", 0, node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
      remember(me, "arrowSprite", n73) -- Remember
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    else
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    end
  else
    node.twodSpriteAt(recall(me, "sword", 0), node.isoScreen((node.twodBodyPosition(recall(me, "hero", 0)) + (recall(me, "facing", 0) * 0.6)), 18)) -- Move a sprite
    node.twodSpriteTurn(recall(me, "sword", 0), (node.isoAngle(recall(me, "facing", 0)) - 90)) -- Turn a sprite
    if (node.keyPressed("J") and (recall(me, "life", 0) < 0.01)) then -- If
      remember(me, "arrowPlace", node.twodBodyPosition(recall(me, "hero", 0))) -- Remember
      remember(me, "arrowDir", recall(me, "facing", 0)) -- Remember
      remember(me, "life", 1) -- Remember
      local n73 = node.twodSprite("arrow", 0, node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), Vec(1.1, 1.1, 0), nil) -- Show a sprite
      remember(me, "arrowSprite", n73) -- Remember
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    else
      if (recall(me, "life", 0) > 0) then -- If
        remember(me, "arrowPlace", (recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))) -- Remember
        remember(me, "life", (recall(me, "life", 0) - e38.dt)) -- Remember
        if (node.twodTile(node.dungeonMap("dungeon"), node.partX((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12)))), node.partY((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))))) == node.dungeonWallTile("dungeon")) then -- If
          remember(me, "life", 0) -- Remember
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        else
          node.twodSpriteAt(recall(me, "arrowSprite", 0), node.isoScreen((recall(me, "arrowPlace", 0) + (recall(me, "arrowDir", 0) * (e38.dt * 12))), 18)) -- Move a sprite
          node.twodSpriteTurn(recall(me, "arrowSprite", 0), (node.isoAngle(recall(me, "arrowDir", 0)) - 90)) -- Turn a sprite
          if (recall(me, "life", 0) < 0.01) then -- If
            node.twodRemove(recall(me, "arrowSprite", 0)) -- Remove a 2D thing
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          else
            node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
            node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
            for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
              if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
                remember(me, ("c" .. tostring(i110)), 1) -- Remember
                node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
                remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
              else
              end
            end
            if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
              if (recall(me, "got", 0) > 4.5) then -- If
                node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              else
                node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
              end
            else
            end
          end
        end
      else
        node.twodCamera(node.isoScreen(node.twodBodyPosition(recall(me, "hero", 0)), 18), 10) -- 2D camera looks at
        node.hudText("coins", ("Coins: " .. tostring(recall(me, "got", 0))), 20, 20, Vec(1, 1, 1)) -- Show text on screen
        for i110 = 1, math.min(1000, math.floor(node.listCount(recall(me, "places", 0)))) do -- Do it again
          if (((node.listGet(recall(me, "places", 0), i110) - node.twodBodyPosition(recall(me, "hero", 0))):length() < 0.8) and (recall(me, ("c" .. tostring(i110)), 0) == 0)) then -- If
            remember(me, ("c" .. tostring(i110)), 1) -- Remember
            node.twodRemove(node.listGet(recall(me, "coinPictures", 0), i110)) -- Remove a 2D thing
            remember(me, "got", (recall(me, "got", 0) + 1)) -- Remember
          else
          end
        end
        if (node.keyPressed("E") and ((node.dungeonExit("dungeon") - node.twodBodyPosition(recall(me, "hero", 0))):length() < 2)) then -- If
          if (recall(me, "got", 0) > 4.5) then -- If
            node.hudText("status", "Level won!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          else
            node.hudText("status", "The door is locked: collect all 5 coins first!", 20, 60, Vec(1, 1, 1)) -- Show text on screen
          end
        else
        end
      end
    end
  end
end)
start1()
```

How to read it:

- `node.dungeonStart("dungeon")`, `node.dungeonCoins("dungeon")`, `node.dungeonEnemies("dungeon")` and `node.dungeonExit("dungeon")` are the four **dungeon** nodes: places, and lists of places for **For each**.
- `node.twodBody(pos, size, true, false, 0)` is **Make a 2D body**: the last number is its **Gravity**, 0. `node.twodMove(body, across, up)` is **Move a body**.
- `node.isoAngle(direction)` is **Isometric angle of a direction**; the sword and the arrow are turned to that angle minus 90. `node.listGet`, `remember`/`recall` keep the arrow's place, direction and life between frames.
- `node.isoScreen(place, 18)` is **Isometric screen place**; `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodSpriteTurn(sprite, degrees)` is **Turn a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at**.
- `(node.listGet(...) - node.twodBodyPosition(hero)):length() < 0.8` is **How far** and **Is less than** on the flat grid: all the touching is done on the grid, only the pictures use the diamond.
- The same `if ... else ... end` can appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**After every saved change here, open the project again (build 60 and older).** The editor keeps the game running while you work. This graph writes text on the screen, and saving a change while the game runs breaks that game: **Play** shows only the level, and **Problems** shows errors (gap G97). So after you save, close the editor, open your project again, then press **Play**. The saved graph is fine. **[theory]** for this lesson: seen in Lesson 3 of this series, which writes text the same way. Build 61 fixes this, so there you do not need to reopen: **[proven]** on 2026-11-26 with a small graph that writes text, saved twice while the game ran.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Move a body**: **Alt+click** it (or right-click it).
2. The 33 nodes that used to hang on it (the whole every-frame chain: the move, the picture, the camera, the coin line, the coins and the door) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Save with **Ctrl+S** (the game runs the graph as it is saved), on build 60 and older close the editor and open your project again, then press **Play**: the dungeon, the bean and the coins are there, but the bean does not move, nothing counts and **E** does nothing.
3. Drag a wire from **Every frame** to **Move a body** again. The bulbs go out. Save with **Ctrl+S** again.

**Mistake 2: words in a number box.**

1. Click the box next to **B** on the **Times** node labelled *metres a second across* and type `fast` instead of `4`.
2. Press **Enter**. The box does not take it: a red line under the box says **Not a number: A number (3, 0.5, -2).** and the graph stays as it was.

   In plain words: *B wants a number, and `fast` is words.*
3. Press **Esc** to close the box. The old number is still there.

   A graph file changed by hand could still hold such a value; then the list under the canvas says (as the test checked):

   ```
   error G004: "fast" is not a number (B)
   ```

**Mistake 3: a wire that does not fit.**

1. Drag from the **Less?** pin of **Is less than (close to the coin)** (a yes/no) to the **Left (pixels)** pin of **Show text on screen (won)** (a number).
2. The wire does not stay, and the line at the bottom of the window says **Those two pins don't fit together**. (While you drag, a pin that cannot take it fades **[theory]**.) The editor does not let a yes/no into a number slot.
   (The test checked it too: the connection is refused.) Nothing needs fixing.

## What you have

A Blank project with the isometric dungeon from the 2D panel and one graph, `graphs/iso.graph.json`: a bean that walks on the grid, is stopped by the walls and is drawn on the diamond, red beans where the dungeon puts them, five coins that vanish and count, a door that needs all five and E, a following camera and the credit on screen. **[theory]** for the clicks, proven for the graph.

## What is not there yet (so you are not surprised)

What Lesson 3 (typed) does that this one can not (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):

| Lesson 3 has | Here | Why |
|---|---|---|
| Red beans that chase, a bow in hand, a spear, arrows that hit red beans | a sword for show and one arrow at a time; the red beans only stand | the pieces exist (**For each**, **How far**, **Move a body**, lists of arrows) but it would double this lesson |
| Red beans hit you | not made | no health, as in Lesson 3 |
