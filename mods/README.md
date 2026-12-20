# Your mods

Each folder in here is one mod. The launchers make the game read these folders
directly, so you can edit files and see the result without copying anything.

```
./play.sh example        (Linux)
play.bat example         (Windows)
```

You can also choose a mod in the game's **Mods** menu.

## Start a new mod

1. Copy `example/` to a new folder, e.g. `mods/mymod/`. Use a short name with
   no spaces or dots.
2. Change the name shown in the Mods menu by editing `description.txt`.
3. Run `./play.sh mymod`.

## What goes in a mod folder

A mod folder is laid out like `game/baseq3/`. Any file you put in it replaces
the game's file with the same path, and new files are added:

| Path in the mod             | What it is                                    |
|-----------------------------|-----------------------------------------------|
| `description.txt`           | name shown in the Mods menu                   |
| `autoexec.cfg`              | console commands run when the mod loads       |
| `maps/*.bsp`                | maps (made with a level editor like NetRadiant or TrenchBroom) |
| `textures/`, `models/`, `sound/`, `gfx/` | replacement or new art and sounds |
| `scripts/*.shader`          | shader (material) definitions                 |
| `vm/*.qvm`                  | compiled game code, for mods that change gameplay rules |

To see the game's original files, open `game/baseq3/pak0.pk3` with any zip
program (a `.pk3` is a renamed `.zip`).

## Sharing a mod

Zip the *contents* of the mod folder, rename it to something like
`zz-mymod.pk3`, and put it in a folder called `mymod/` in anyone's Quake 3
install. Never include files from `pak0.pk3` in a mod you share.

## Mods that change game code

`minimods/` holds mini mods that change the game's code (new weapons,
different rules). The code is in `src/ioq3/code/` and gets compiled with
`./src/build.sh`. See [minimods/README.md](minimods/README.md).

## Notes

- `example/` is a starter mod with no code: it only changes gravity and speed in
  `autoexec.cfg`.
- Settings the game saves while a mod is running go to `home/<modname>/`, not here.
- The launchers turn off `sv_pure` so loose (un-zipped) files load. Online
  servers you join may still require `.pk3` files.
