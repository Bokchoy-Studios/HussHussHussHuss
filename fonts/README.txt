FONTS FOLDER
============
Put exactly TWO .ttf files in this folder - no more, no less:

  1. the normal / regular font   e.g.  MyFont-Regular.ttf
  2. the bold font               e.g.  MyFont-Bold.ttf

Rules (checked at startup):
  * Exactly one of the two files must have "bold" in its file name (any case).
    The other file is used as the normal font.
  * The regular font is used for all text. The bold font is used only for
    emphasis: panel titles, section headers, the selected object and
    active toolbar buttons.
  * If the folder does not contain exactly two valid .ttf files, the editor
    still starts, falls back to raylib's built-in font and shows a warning
    in the status bar / viewport.

Only .ttf files are counted; this README and other files are ignored.
