# Change what things look like and are made of: the Material Editor

The Material Editor shows every material in your game with every value you can change. Open it with **View > Panels >
Materials**, or right-click a model in the scene and pick **Edit materials**.

![The Material Editor on a model's material: the list on the left, the preview ball and every value on the right](media/editor/materials-model.png)

## Change how a model looks

1. Click the model in the scene, then **Edit materials** (right-click). Its materials are at the top of the list.
2. Click one. Change **Base colour**, **Metallic**, **Roughness** or **Emission** and every copy of the model changes
   at once. The ball shows the material by itself.
3. A **map** is a picture: type its path, drop one from **Assets > Textures**, or pick one from the list.
4. Press **Save**. The change goes in `model_materials.json` in your game's folder. The model file stays as it was, so
   **Use the file's** always brings the original back.

The little arrow at the end of a row puts that one value back to the model file's.

## Change what something is made of

Under **Made of (library)** are the materials things are made of: steel, brick, wood, glass and more. Pick one to
change how heavy it is, how strong, how it breaks, dents and stops bullets, and what a hit sounds like. A change is
for **everything** made of it. Want only some things different? Press **Duplicate**, change the copy, and pick it
under a model's **Physics > Made of**.

**Save** keeps it in `materials.json` in your game's folder.

## Look at a shader

The **Shaders** tab lists the shaders: the small programs the graphics card runs to draw. Pick one to see what it
takes (its parameters), what each is for, and its text. **Open in Code** opens it in the Code view.

![The Shaders tab: a shader's parameters by set and binding, and its source](media/editor/materials-shaders.png)

## Keys

| Key | What it does |
|---|---|
| Ctrl+S | Save the materials (while the panel has the keys) |
| Ctrl+Z, Ctrl+Y | Undo, redo |
