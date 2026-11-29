# Blurred Editor

> **Note:** Blurred Editor is currently in **alpha**. While core features and automated tests are in place, please report any compositor-specific quirks or edge cases via GitHub Issues.

Frosted superellipse multi-tab text and code editor for the **Blurred Desktop Suite** on Wayfire/Wayland.

## Features
- **Multi-Tab Editing & Unsaved Tracking:** Open multiple files with live modified indicators (`•`), keyboard shortcuts (`Ctrl+N`, `Ctrl+O`, `Ctrl+S`, `Ctrl+Shift+S`, `Ctrl+W`), and `Ln / Col` status bar.
- **Cairo Line Number Gutter & Syntax Highlighting:** Synced line numbers with active line accent highlight and regex-based syntax coloring for C/C++, Python, Shell, JSON, INI, Markdown, and CSS.
- **Find & Replace (`Ctrl+F` / `Ctrl+H`):** Slide-down search and replace bar inside the sculpted concave header layout.

## Build & Install
```bash
make
sudo make install
```
