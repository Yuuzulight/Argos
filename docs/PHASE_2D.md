# Phase 2D review notes

The Manager opens at 920 by 680 logical pixels. Choose a theme, scale, tint and layout to preview them, then use Apply or Revert. Changing the layout on Apply arranges active widgets down the left edge (Coding), down the right edge (Minimal Gaming) or along the top (Linux Rice Bar). Win+Alt+E toggles edit guides. Undo layout uses session history, which resets when the set of widgets changes. Restore default skin uses the coordinates from each loaded skin and leaves skin files untouched.

Gaming entries are executable names. Apply replaces settings.ini beside state.ini, or inside a custom skins directory. The game check reads enabled entries every two seconds. Full-screen detection remains independent. Remove has a separate single-entry Undo.

Use Enter or Space on Calendar, Media or System. Escape returns focus. Page Up, Page Down and the wheel scroll clipped content. Calendar arrows move one day or one week. The media controls send standard Windows transport keys. No media session provider is connected, so title, art and seek position are unavailable in the running Manager. The System drawer samples CPU, RAM and current-volume usage. GPU stays unavailable.

## Bundle interchange

Use binary streams for .argos files. Version 1 starts with six ASCII bytes ARGOS1 and a little-endian unsigned 32-bit entry count. Each entry has two byte strings, path followed by data, each preceded by its little-endian unsigned 32-bit length. No trailing data is allowed.

Include theme.ini with a [Theme] section containing Name and Version=1, plus one to 64 skins at skins/<folder>/skin.ini. Folder names use ASCII letters, digits, internal spaces, hyphens and underscores. The payload cap is 8 MiB. Each INI has the engine limits of 1 MiB and 16 KiB per line, with a bundle limit of 512 sections per file.

Use readPack and audit to display requested permissions. Only Action=OpenCalendar, OpenMedia and OpenSystem are recognized. importPack checks the actual bytes against the supplied permissions before replacing the in-memory bundle. No disk extraction, command execution or automatic activation occurs. The stream API has no Manager file picker.
