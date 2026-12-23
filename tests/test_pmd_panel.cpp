// ROM-free: Explorers of Sky's second-screen panel over the wide world (generic_scene.h, pmd.h). Where it
// goes at several shapes of screen, and the two signals that make it step aside: the game's window
// list (synthetic windows) and a window's body in the picture (synthetic pictures). And the naming
// keyboard: a mode of its own, played on the touch screen, whose function is in the table.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
#include "../frontend/merged.h"
#include "../frontend/generic_scene.h"
#include "../frontend/pmd.h"

int main(int argc, char** argv)
{
    // ---- the naming keyboard: its own mode, the touch screen large for as long as it is up ----
    assert(PmdFuncs::LargeScreen(PmdFuncs::Keyboard) == 1);
    assert(std::string(PmdFuncs::Name(PmdFuncs::Keyboard)) == "keyboard");
    assert(PmdFuncs::LargeScreen(PmdFuncs::Quiz) == 0); // (the personality test's questions: unchanged)
    if (argc > 1)
    {
        // Every function the modes are told apart by is in the table (tools/pmd/C2SE.txt).
        std::ifstream f(argv[1]);
        std::stringstream all;
        all << f.rdbuf();
        for (const std::string& n : PmdFuncs::Names()) assert(all.str().find(" " + n + "\n") != std::string::npos);
        assert(all.str().find("02036cd4 a main - GetKeyboardStatus\n") != std::string::npos);
    }

    // ---- where the panel goes: the view's top right corner, inside the view, for each shape ----
    struct Shape { int w, h; bool besideScreen; } shapes[] = {
        { 1600, 720, true },   // 20:9, the owner's phone: wholly in the margin
        { 2400, 1080, true },  // 20:9 at another size
        { 1280, 720, false },  // 16:9: over the screen's right edge
        { 1920, 1200, false }, // 16:10
        { 1280, 800, false },  // 16:10
    };
    for (const Shape& s : shapes)
    {
        const MergedView v = MergedMakeView(s.w, s.h);
        for (float size : { 0.3f, 0.6f, 1.0f })
        {
            float x0, y0, x1, y1;
            GenericComposer::PanelRect(v.width, size, x0, y0, x1, y1);
            assert(x1 <= 128 + v.width / 2 && x0 < x1 && y0 >= 0 && y1 <= 192); // in the view
            assert(x1 - x0 <= 256 * 0.5f + 0.01f);                           // at most half the screen
            if (size == 0.6f) assert((x0 >= 256) == s.besideScreen);         // at 20:9 it never reaches the screen
        }
    }
    {
        // SECOND SCREEN SIZE out of range is held to 30-100%.
        float a0, a1, b0, b1, c0, c1, d0, d1;
        GenericComposer::PanelRect(340, 0.1f, a0, b0, a1, b1);
        GenericComposer::PanelRect(340, 0.3f, c0, d0, c1, d1);
        assert(a0 == c0 && b1 == d1);
    }

    // ---- the window list: a window on the played screen's engine, 8 pixels larger, reaching it ----
    float x0, y0, x1, y1;
    GenericComposer::PanelRect(MergedMakeView(1280, 720).width, 0.6f, x0, y0, x1, y1); // 16:9
    const int engine = 0;
    PmdFuncs::Window menu = { 0, 16, 16, 64, 112 };      // the dungeon menu, left
    PmdFuncs::Window stairs = { 0, 88, 32, 240, 120 };   // the Stairs information window, reaching right
    PmdFuncs::Window help = { 1, 16, 16, 240, 176 };     // the top screen's help: the other engine
    PmdFuncs::Window shortOf = { 0, 120, 40, (int)x0 - 9, 80 }; // 9 pixels short of it: not over
    PmdFuncs::Window touch = { 0, 120, 40, (int)x0 - 7, 80 }; // within 8: over
    PmdFuncs::Window w1[] = { menu, help };
    assert(!PmdFuncs::Covers(w1, 2, engine, x0, y0, x1, y1));
    PmdFuncs::Window w2[] = { menu, stairs };
    assert(PmdFuncs::Covers(w2, 2, engine, x0, y0, x1, y1));
    assert(!PmdFuncs::Covers(&shortOf, 1, engine, x0, y0, x1, y1));
    assert(PmdFuncs::Covers(&touch, 1, engine, x0, y0, x1, y1));
    assert(!PmdFuncs::Covers(w2, 0, engine, x0, y0, x1, y1));
    {
        // At 20:9 the game's windows (which end 16 pixels in from the edge, at 240) never reach it.
        float a0, b0, a1, b1;
        GenericComposer::PanelRect(MergedMakeView(1600, 720).width, 0.6f, a0, b0, a1, b1);
        PmdFuncs::Window widest = { 0, 0, 0, 240, 192 };
        assert(!PmdFuncs::Covers(&widest, 1, engine, a0, b0, a1, b1));
    }

    // ---- the picture: a window's dark grey body under the panel; not the floor, not text ----
    std::vector<uint32_t> fb(256 * 192);
    auto paint = [&](uint32_t c) { for (uint32_t& p : fb) p = c; };
    auto box = [&](int bx0, int by0, int bx1, int by1, uint32_t body, uint32_t frame) {
        for (int y = by0; y < by1; y++)
            for (int x = bx0; x < bx1; x++)
                fb[y * 256 + x] = (y < by0 + 2 || y >= by1 - 2 || x < bx0 + 2 || x >= bx1 - 2) ? frame : body;
    };
    paint(0x8C6A3C); // a sandy floor
    assert(!PmdFuncs::WindowPixels(fb.data(), x0, y0, x1, y1));
    box(88, 32, 240, 120, 0x222222, 0x50F050); // the Stairs window
    assert(PmdFuncs::WindowPixels(fb.data(), x0, y0, x1, y1));
    paint(0x8C6A3C);
    box(16, 16, 64, 112, 0x222222, 0x50F050);  // the menu, far from it
    assert(!PmdFuncs::WindowPixels(fb.data(), x0, y0, x1, y1));
    paint(0x8C6A3C);
    for (int y = 4; y < 12; y++)                // the HUD line: white text on the floor, no body
        for (int x = 0; x < 256; x += 3) fb[y * 256 + x] = 0xF8F8F8;
    assert(!PmdFuncs::WindowPixels(fb.data(), x0, y0, x1, y1));
    paint(0x2A2A3A);                            // a dark blue-grey cave floor: not neutral
    assert(!PmdFuncs::WindowPixels(fb.data(), x0, y0, x1, y1));
    assert(!PmdFuncs::WindowPixels(nullptr, x0, y0, x1, y1));

    // ---- a cover that comes and goes every frame does not make the panel blink ----
    // (The panel fades out under a window and comes back only once none has been over it for kPanelHold
    // frames: a signal flipping every frame keeps it out, and its alpha never climbs in between.)
    {
        std::vector<uint32_t> topFb(256 * 192, 0x8C6A3C), botFb(256 * 192, 0x101010);
        for (int y = 40; y < 150; y++)
            for (int x = 30; x < 226; x++) botFb[y * 256 + x] = 0xE0E0E0; // the keyboard: something to show
        ScreenImage screens[2] = { { topFb.data(), nullptr }, { botFb.data(), nullptr } };
        const float vw = MergedMakeView(1600, 720).width;
        GenericComposer gc;
        auto step = [&](bool covered) {
            gc.panelCovered = covered;
            gc.Build(0, vw, screens, true, true);
            return gc.PanelAlpha();
        };
        int a = 0;
        for (int i = 0; i < 40; i++) a = step(false);
        assert(a == 255);
        int prev = a, rises = 0;
        for (int i = 0; i < 120; i++)
        {
            a = step(i % 2 == 1); // (ends covered)
            rises += a > prev;
            prev = a;
        }
        assert(rises == 0 && a == 0); // out, and stays out
        // Clear again: still out for kPanelHold frames, then in, without a step back.
        for (int i = 0; i < GenericComposer::kPanelHold - 1; i++) assert(step(false) == 0);
        prev = 0;
        int falls = 0;
        for (int i = 0; i < 30; i++)
        {
            a = step(false);
            falls += a < prev;
            prev = a;
        }
        assert(falls == 0 && a == 255);
        // The world beside the screen stays across these frames: the main screen never slides.
        assert(gc.Slide() == 0);
    }

    // ---- the panel's cover from the game's window list in RAM: the large screen's engine's windows ----
    {
        std::vector<uint8_t> ram(0x400000, 0);
        const uint32_t mask = (uint32_t)ram.size() - 1;
        auto window = [&](int slot, int engineOf, int tx, int ty, int tw, int th) {
            uint8_t* w = ram.data() + ((PmdFuncs::kWindowList + slot * PmdFuncs::kWindowSize) & mask);
            const uint32_t update = 0x02001000;
            memcpy(w, &update, 4);
            w[4] = (uint8_t)tx; w[5] = (uint8_t)ty; w[6] = (uint8_t)tw; w[7] = (uint8_t)th; w[8] = (uint8_t)engineOf;
            w[0xB6] = 1;
        };
        window(0, 1, 11, 4, 19, 11); // a window on engine B, reaching the panel's place (x 88-240, y 32-120)
        std::vector<uint32_t> floor(256 * 192, 0x8C6A3C);
        assert(PmdFuncs::PanelCovered(ram.data(), mask, 1, floor.data(), x0, y0, x1, y1));  // under the panel
        assert(!PmdFuncs::PanelCovered(ram.data(), mask, 0, floor.data(), x0, y0, x1, y1)); // on the other screen
        // The personality test: the screen with the windows is large; with none, the one shown unless blank.
        assert(PmdFuncs::LargeNow(PmdFuncs::Quiz, ram.data(), mask, 0, floor.data(), floor.data(), false) == 1);
        window(1, 0, 2, 2, 10, 4); // and one on the top screen (engine A on top): the top screen wins
        assert(PmdFuncs::LargeNow(PmdFuncs::Quiz, ram.data(), mask, 0, floor.data(), floor.data(), false) == 0);
        assert(PmdFuncs::LargeNow(PmdFuncs::Dungeon, ram.data(), mask, 0, nullptr, nullptr, false) == 1);
        std::vector<uint8_t> none(0x400000, 0);
        std::vector<uint32_t> black(256 * 192, 0);
        std::vector<uint32_t> lines(floor);
        for (int x = 0; x < 256; x++) lines[100 * 256 + x] = 0xF8F8F8; // (an opening line of text: not blank)
        assert(PmdFuncs::LargeNow(PmdFuncs::Quiz, none.data(), mask, 0, black.data(), lines.data(), false) == 1); // (top blank)
        assert(PmdFuncs::LargeNow(PmdFuncs::Quiz, none.data(), mask, 0, lines.data(), black.data(), true) == 0);  // (bottom blank)
    }

    // ---- a new large screen from the mode only after LargeHold::kFrames frames in a row ----
    {
        PmdFuncs::LargeHold hold;
        bool shown = true; // the bottom screen
        // The top screen asked for 5 frames, then the bottom again: never shown.
        for (int i = 0; i < 5; i++) assert(hold.Apply(0, false, shown) == true);
        assert(hold.Apply(1, true, shown) == true);
        // Asked for kFrames frames in a row: shown on the last of them.
        for (int i = 1; i < PmdFuncs::LargeHold::kFrames; i++) assert(hold.Apply(0, false, shown) == true);
        assert(hold.Apply(0, false, shown) == false);
        // No mode: the activity's choice at once.
        assert(hold.Apply(-1, false, true) == false);
    }

    puts("pmd panel passed");
}
