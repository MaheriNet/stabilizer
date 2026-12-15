# Content loaded on QNX

These text files are copied into the QNX file system (`/data/stabilizer/`) by
`scripts/qnx-gui.sh` and loaded at runtime from the QNX command line:

| File | Loaded by | Shown as |
|---|---|---|
| `title.txt` | `stabilizer title` | the title bar (credentials) |
| `tradesecret.txt` | `stabilizer notice` | notice page 1 |
| `disclaimer.txt` | `stabilizer notice` | notice page 2 |

Notice format: `# ` title, `## ` subtitle, then up to 12 body lines (max 58 characters).
A line prefix sets the colour: `!` yellow, `+` light gold, `*` gold, `~` grey; none = white.
If a file is missing, `stabilizer-demo` falls back to its built-in text.
