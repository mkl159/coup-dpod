# Case

The ready-to-print files (STL and multicolour 3MF) are on **[Printables](https://www.printables.com/)**. Here is the source, `pod.scad`, for OpenSCAD.

Les fichiers prêts à imprimer sont sur **[Printables](https://www.printables.com/)**. Ici, tu as la source OpenSCAD.

```bash
openscad --backend=manifold -D 'piece="base_j_unie"' -o base.stl pod.scad
```

| `piece` | Part |
|---|---|
| `base_j_unie` | Base in one colour |
| `base_j`, `base_j_blanc`, `base_j_orange` | Base in three colours, to load together |
| `couvercle_j` | Lid |
| `logo_lettres`, `logo_anneau` | Logo, to load with the lid |
| `etrier_j` | Bridge that holds the upper magnet |
| `essai_j` | Test ring for the O-rings |

The file also contains the parts of an earlier version with a TPU shell. The names above, ending in `_j`, are the current ones.
