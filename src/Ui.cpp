#include "Ui.h"

namespace {
unsigned HashId(const char* s, Rectangle r) {
    unsigned h = 2166136261u;
    for (; *s; ++s) { h ^= (unsigned char)*s; h *= 16777619u; }
    h ^= (unsigned)(int)r.x * 73856093u;
    h ^= (unsigned)(int)r.y * 19349663u;
    return h ? h : 1u;
}

std::string FmtTrim(float v) {
    char b[64];
    snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    if (s == "-0") s = "0";
    return s;
}
}  // namespace

// ---------------------------------------------------------------- fonts ----
void Ui::LoadFonts(const std::string& dir) {
    UnloadFonts();
    regular = bold = GetFontDefault();
    fontsOk = false;

    std::vector<std::string> ttf;
    std::error_code ec;
    if (fs::is_directory(dir, ec)) {
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file(ec)) continue;
            if (ToLower(e.path().extension().string()) == ".ttf") ttf.push_back(e.path().string());
        }
    }
    std::sort(ttf.begin(), ttf.end());

    if (ttf.size() != 2) {
        fontMessage = "Fonts: '" + dir + "' must contain exactly 2 .ttf files (regular + bold), found " +
                      std::to_string(ttf.size()) + ". Using built-in font.";
        return;
    }

    int boldIdx = -1, boldCount = 0;
    for (int i = 0; i < 2; ++i) {
        if (ToLower(fs::path(ttf[i]).stem().string()).find("bold") != std::string::npos) {
            boldIdx = i;
            ++boldCount;
        }
    }
    if (boldCount != 1) {
        fontMessage = "Fonts: exactly one of the two .ttf files must have 'bold' in its file name. Using built-in font.";
        return;
    }

    // Basic Latin + Latin-1 supplement.
    std::vector<int> cps;
    for (int c = 32; c <= 255; ++c) cps.push_back(c);

    const unsigned defTex = GetFontDefault().texture.id;
    Font r = LoadFontEx(ttf[1 - boldIdx].c_str(), (int)size, cps.data(), (int)cps.size());
    Font b = LoadFontEx(ttf[boldIdx].c_str(), (int)size, cps.data(), (int)cps.size());
    bool rOk = r.texture.id != defTex && r.glyphCount > 0;
    bool bOk = b.texture.id != defTex && b.glyphCount > 0;
    if (!rOk || !bOk) {
        if (rOk) UnloadFont(r);
        if (bOk) UnloadFont(b);
        fontMessage = "Fonts: failed to load one of the .ttf files in '" + dir + "'. Using built-in font.";
        return;
    }
    SetTextureFilter(r.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(b.texture, TEXTURE_FILTER_BILINEAR);
    regular = r;
    bold = b;
    ownsFonts = true;
    fontsOk = true;
    fontMessage.clear();
}

void Ui::UnloadFonts() {
    if (ownsFonts) {
        UnloadFont(regular);
        UnloadFont(bold);
    }
    ownsFonts = false;
    regular = bold = Font{};
}

// ---------------------------------------------------------------- frame ----
void Ui::Begin() {
    mouse = GetMousePosition();
    pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    down = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    clip = Rectangle{0, 0, 1e7f, 1e7f};
}

void Ui::End() {
    if (released || !down) activeId = 0;
}

// -------------------------------------------------------------- drawing ----
float Ui::TextWidth(const std::string& s, bool useBold) const {
    return MeasureTextEx(useBold ? bold : regular, s.c_str(), size, 1.0f).x;
}

void Ui::Text(const std::string& s, float x, float y, Color c, bool useBold) const {
    DrawTextEx(useBold ? bold : regular, s.c_str(), Vector2{std::floor(x), std::floor(y)}, size, 1.0f, c);
}

std::string Ui::Fit(const std::string& s, float maxW, bool useBold) const {
    if (TextWidth(s, useBold) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && TextWidth(t + "..", useBold) > maxW) PopUtf8(t);
    return t + "..";
}

void Ui::Panel(Rectangle r, const char* title) {
    DrawRectangleRec(r, kTheme.panel);
    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)kHeaderH, kTheme.header);
    Text(title, r.x + 12, r.y + (kHeaderH - size) * 0.5f, kTheme.text, true);
    DrawRectangleLinesEx(r, 1, kTheme.border);
}

// -------------------------------------------------------------- widgets ----
bool Ui::Button(Rectangle r, const std::string& label, bool toggled) {
    unsigned id = HashId(label.c_str(), r);
    bool hover = Hover(r) && (activeId == 0 || activeId == id);
    bool clicked = false;
    if (hover && pressed && activeId == 0) activeId = id;
    if (activeId == id && released && hover) clicked = true;

    Color c = kTheme.widget;
    if (toggled) c = kTheme.widgetActive;
    else if (activeId == id && hover) c = kTheme.widgetActive;
    else if (hover) c = kTheme.widgetHover;
    DrawRectangleRounded(r, 0.2f, 6, c);

    std::string t = Fit(label, r.width - 8, toggled);
    float tw = TextWidth(t, toggled);
    Text(t, r.x + (r.width - tw) * 0.5f, r.y + (r.height - size) * 0.5f, kTheme.text, toggled);
    return clicked;
}

bool Ui::Checkbox(Rectangle r, const char* idLabel, bool& v) {
    unsigned id = HashId(idLabel, r);
    bool hover = Hover(r) && activeId == 0;
    bool changed = false;
    if (hover && pressed) { v = !v; changed = true; activeId = id; }
    DrawRectangleRounded(r, 0.25f, 4, hover ? kTheme.widgetHover : kTheme.widget);
    if (v) DrawRectangleRounded(Rectangle{r.x + 4, r.y + 4, r.width - 8, r.height - 8}, 0.25f, 4, kTheme.accent);
    return changed;
}

bool Ui::DragFloat(Rectangle r, const char* idLabel, float& v, float speed, float lo, float hi) {
    unsigned id = HashId(idLabel, r);
    bool changed = false;

    // --- typed entry mode (click without dragging) ---
    if (numId == id) {
        int c;
        while ((c = GetCharPressed()) > 0) {
            if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E')
                if (numBuf.size() < 16) numBuf.push_back((char)c);
        }
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) { if (!numBuf.empty()) numBuf.pop_back(); }
        bool commit = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || (pressed && !Hover(r));
        bool cancel = IsKeyPressed(KEY_ESCAPE);
        if (commit) {
            float nv = Clamp((float)atof(numBuf.c_str()), lo, hi);
            if (nv != v) { v = nv; changed = true; }
            numId = 0;
        } else if (cancel) {
            numId = 0;
        }
        DrawRectangleRounded(r, 0.2f, 6, kTheme.header);
        DrawRectangleRoundedLinesEx(r, 0.2f, 6, 1.0f, kTheme.accent);
        std::string t = numBuf;
        if (numId == id && ((int)(GetTime() * 2.0) % 2 == 0)) t += "|";
        Text(t, r.x + 8, r.y + (r.height - size) * 0.5f, kTheme.text);
        return changed;
    }

    bool hover = Hover(r) && (activeId == 0 || activeId == id);
    if (hover && pressed && activeId == 0) {
        activeId = id;
        dragX = mouse.x;
        dragV = v;
        dragged = false;
    }
    if (activeId == id) {
        if (down) {
            float dx = mouse.x - dragX;
            if (std::fabs(dx) > 3.f) dragged = true;
            if (dragged) {
                float sp = speed * (ShiftDown() ? 0.1f : 1.0f);
                float nv = Clamp(dragV + dx * sp, lo, hi);
                if (nv != v) { v = nv; changed = true; }
            }
        }
        if (released && !dragged) {
            numId = id;
            numBuf = FmtTrim(v);
        }
    }

    Color c = (activeId == id) ? kTheme.widgetActive : (hover ? kTheme.widgetHover : kTheme.widget);
    DrawRectangleRounded(r, 0.2f, 6, c);
    char b[48];
    float shown = (std::fabs(v) < 0.0005f) ? 0.f : v;   // avoid "-0.000"
    snprintf(b, sizeof b, speed >= 1.0f ? "%.0f" : "%.3f", shown);
    std::string t = b;
    float tw = TextWidth(t);
    Text(t, r.x + (r.width - tw) * 0.5f + 3, r.y + (r.height - size) * 0.5f, kTheme.text);
    return changed;
}

bool Ui::TextField(Rectangle r, const char* idLabel, std::string& value) {
    unsigned id = HashId(idLabel, r);
    bool changed = false;
    bool hover = Hover(r);
    if (pressed) {
        if (hover && activeId == 0) textId = id;
        else if (textId == id) textId = 0;
    }
    bool editing = (textId == id);
    if (editing) {
        int c;
        while ((c = GetCharPressed()) > 0) {
            if (c >= 32 && c <= 255 && c != '|' && value.size() < 60) {
                int n = 0;
                const char* u = CodepointToUTF8(c, &n);
                value.append(u, (size_t)n);
                changed = true;
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) { PopUtf8(value); changed = true; }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_ESCAPE)) textId = 0;
    }
    editing = (textId == id);

    DrawRectangleRounded(r, 0.2f, 6, editing ? kTheme.header : (hover ? kTheme.widgetHover : kTheme.widget));
    if (editing) DrawRectangleRoundedLinesEx(r, 0.2f, 6, 1.0f, kTheme.accent);
    std::string t = Fit(value, r.width - 20);
    if (editing && ((int)(GetTime() * 2.0) % 2 == 0)) t += "|";
    Text(t, r.x + 8, r.y + (r.height - size) * 0.5f, kTheme.text);
    return changed;
}
