# Ced - Recursive Docking tilled Editor (Eventually, maybe?!)

`ced` is a C11 text editor inspired by recursively docking tilling strategies.
It uses [sokol](https://github.com/floooh/sokol) for windowing and its "accelerated graphics". Computer goes brrrrrr.

Main thing was experimenting with tilling and in particular SDF based drawing.

## Build

```sh
make
make run
make run FONT=/path/to/font.ttf
```

Without a font argument a system sans serif font is used.

## Controls

| Input | Action |
| --- | --- |
| Drag a tab | Dock it into another panel or onto a panel edge |
| Drag empty tab bar space | Move the whole panel to a panel edge, or merge its tabs into a panel by dropping on its center |
| Drag the gap between panes | Resize |
| Tab close button, or middle click a tab | Close the tab |
| Mouse wheel, or drag the scrollbar near the right edge | Scroll panel content taller than the panel |
| Right click, or double click a tab bar | Zoom into that node |
| `Z` | Zoom into the child under the mouse |
| `Escape` | Zoom out one level |
| `Home` | Zoom out to the root |

---

![showcase](./static/showcase.gif)