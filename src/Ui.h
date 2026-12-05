#pragma once
#include "Common.h"

// Colour palette used by the whole editor.
struct Theme {
    Color bg{30, 31, 34, 255};
    Color panel{39, 41, 46, 255};
    Color header{29, 30, 34, 255};
    Color border{16, 17, 19, 255};
    Color widget{57, 60, 67, 255};
    Color widgetHover{74, 78, 87, 255};
    Color widgetActive{54, 108, 190, 255};
    Color text{222, 224, 228, 255};
    Color textDim{140, 145, 154, 255};
    Color accent{255, 170, 40, 255};
    Color warn{255, 120, 60, 255};
};
inline const Theme kTheme{};

// Minimal immediate-mode UI. All text goes through the two user fonts:
//   regular -> everything
//   bold    -> emphasis only (panel titles, section headers, active/selected items)
class Ui {
public:
    static constexpr float kHeaderH = 30.f;

    Font regular{}, bold{};
    float size = 18.f;
    bool fontsOk = false;          // true when both user fonts were loaded
    std::string fontMessage;       // explanation when fontsOk == false

    // Loads exactly two .ttf files from `dir` (one has "bold" in its name).
    // Falls back to raylib's built-in font and fills fontMessage on failure.
    void LoadFonts(const std::string& dir);
    void UnloadFonts();

    void Begin();   // call once per frame before any widget
    void End();     // call once per frame after all widgets

    // True while a widget owns the mouse or keyboard (viewport must ignore input).
    bool Capturing() const { return activeId != 0 || textId != 0 || numId != 0; }

    // --- state (valid after Begin) ---
    Vector2 mouse{};
    bool pressed = false, down = false, released = false;
    Rectangle clip{0, 0, 1e7f, 1e7f};   // hover is limited to this rect (for scroll lists)

    bool Hover(Rectangle r) const {
        return CheckCollisionPointRec(mouse, r) && CheckCollisionPointRec(mouse, clip);
    }

    // --- drawing helpers ---
    float TextWidth(const std::string& s, bool useBold = false) const;
    void Text(const std::string& s, float x, float y, Color c, bool useBold = false) const;
    std::string Fit(const std::string& s, float maxW, bool useBold = false) const;
    void Panel(Rectangle r, const char* title);

    // --- widgets ---
    bool Button(Rectangle r, const std::string& label, bool toggled = false);
    bool Checkbox(Rectangle r, const char* id, bool& v);
    bool DragFloat(Rectangle r, const char* id, float& v, float speed, float lo, float hi);
    bool TextField(Rectangle r, const char* id, std::string& value);

private:
    bool ownsFonts = false;
    unsigned activeId = 0, textId = 0, numId = 0;
    float dragX = 0, dragV = 0;
    bool dragged = false;
    std::string numBuf;
};
