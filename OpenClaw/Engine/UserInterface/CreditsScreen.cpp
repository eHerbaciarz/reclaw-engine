#include "CreditsScreen.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "GameFont.h"
#include "Lang.h"
#include "../GameApp/BaseGameApp.h"
#include "../Graphics2D/Image.h"

namespace
{
    const int kWidth = 600;
    // The picture sits where the generated credits picture does (MENU.xml);
    // the title starts lower, under the CLAW logo, like on the other pages.
    const int kTopPad = 35;
    const int kLabelPercent = 40;   // "OPENCLAW", "RECLAW"... against the menu buttons' size
    const int kNamePercent = 55;    // the names
    const int kFirstLabel = kTopPad + 58;     // baseline of the first label
    const int kLabelToName = 17;    // baseline to baseline
    const int kNameToName = 16;     // second line of names
    const int kNameToLabel = 19;

    // Same texts as scripts/make_credits_image.py (no digits in the letters,
    // so the year of the original game is left out here).
    struct Block { const char* label; std::vector<const char*> names; };
    const Block kBlocksPl[] = {
        { "GRA ORYGINALNA", { "CLAW · MONOLITH PRODUCTIONS" } },
        { "OPENCLAW", { "PETR JAŠÍČEK · PAVEL LÖBL" } },
        { "POMOC PRZY OPENCLAW", { "RICORODRIGES · DENIS PAPEC · BAKASURA", "GREG V · PIOTR KRZEMINSKI" } },
        { "CLAW WEB", { "ARTHUR BOSS" } },
        { "CLAWSWITCH", { "DJMUTED" } },
        { "RECLAW", { "HERBACIARZ" } },
    };
    const Block kBlocksEn[] = {
        { "ORIGINAL GAME", { "CLAW · MONOLITH PRODUCTIONS" } },
        { "OPENCLAW", { "PETR JAŠÍČEK · PAVEL LÖBL" } },
        { "OPENCLAW CONTRIBUTORS", { "RICORODRIGES · DENIS PAPEC · BAKASURA", "GREG V · PIOTR KRZEMINSKI" } },
        { "CLAW WEB", { "ARTHUR BOSS" } },
        { "CLAWSWITCH", { "DJMUTED" } },
        { "RECLAW", { "HERBACIARZ" } },
    };
}

namespace CreditsScreen
{
    std::shared_ptr<Image> Build()
    {
        // (menus with small letters - Spanish, Portuguese, Russian - lack
        // some of the letters this screen needs: the ordinary screen then)
        // (Font: ReClaw has them all)
        const bool reclaw = MenuFont::IsReclaw();
        if (!reclaw && (!GameFont::Available() || GameFont::MixedCase() || Lang::Mismatch())) return nullptr;
        // Font: ReClaw - made at the size it is drawn at, like the menus in it
        const double k = reclaw ? std::max(0.5, std::min(2.5, g_pApp->GetWindowSize().y / 480.0)) : 1.0;
        auto K = [k](double v) { return (int)std::lround(v * k); };
        typedef GameFont::Pixels Pixels;
        const bool english = std::string(Lang::Code()) != "pl";
        std::vector<Block> kBlocks(english ? std::begin(kBlocksEn) : std::begin(kBlocksPl),
                                   english ? std::end(kBlocksEn) : std::end(kBlocksPl));

        int height = kFirstLabel;
        for (const Block& b : kBlocks)
            height += kLabelToName + kNameToName * ((int)b.names.size() - 1) + kNameToLabel;
        Pixels canvas;
        canvas.w = K(kWidth);
        canvas.h = K(height + 8);
        canvas.px.assign((size_t)canvas.w * canvas.h, 0);

        // Letters' baseline inside a GameFont picture.
        const int baseline = GameFont::ExtraTop() + 27;
        auto line = [&](const char* text, int percent, int y) {
            Pixels p;
            if (reclaw)
            {
                int size = 30 * percent / 100;
                const std::string t = MenuFont::Prettify(text, false);
                if (!MenuFont::RenderPixels(t, 0, size, k, p)) return;
                if (p.w > K(kWidth - 10))
                {
                    size = std::max(8, size * K(kWidth - 10) / p.w);
                    if (!MenuFont::RenderPixels(t, 0, size, k, p)) return;
                }
                // (the middle of the letters is above the baseline)
                GameFont::Paste(canvas, p, (canvas.w - p.w) / 2, K(y - 12 * percent / 100) - p.h / 2);
                return;
            }
            if (!GameFont::RenderPixels(text, GameFont::Look::Normal, -1, p)) return;
            if (p.w * percent / 100 > kWidth - 10) percent = (kWidth - 10) * 100 / p.w;
            Pixels small = GameFont::Scale(p, percent);
            int x = (kWidth - small.w) / 2;
            GameFont::Paste(canvas, MenuFont::IsShaded() ? GameFont::WithShadow(small, 2, 2, 200) : small, x, y - baseline * percent / 100);
        };

        // Title, full size, underlined like the original page titles.
        Pixels title;
        if (reclaw)
        {
            if (MenuFont::RenderPixels(Lang::Tr("ReClaw – Twórcy", "ReClaw – Credits"), 0, 38, k, title))
                GameFont::Paste(canvas, title, (canvas.w - title.w) / 2, std::max(0, K(kTopPad + 17) - title.h / 2));
        }
        else if (GameFont::RenderPixels(Lang::Tr("RECLAW – TWÓRCY", "RECLAW – CREDITS"), GameFont::Look::Normal, -2, title))
            GameFont::Paste(canvas, MenuFont::IsShaded() ? GameFont::WithShadow(title, 3, 3, 170) : title, (kWidth - title.w) / 2, kTopPad - GameFont::ExtraTop());

        int y = kFirstLabel;
        for (const Block& b : kBlocks)
        {
            line(b.label, kLabelPercent, y);
            y += kLabelToName;
            for (size_t i = 0; i < b.names.size(); ++i)
            {
                if (i) y += kNameToName;
                line(b.names[i], kNamePercent, y);
            }
            y += kNameToLabel;
        }
        std::shared_ptr<Image> image = GameFont::ToImage(canvas);
        if (image) image->SetLogicalSize(kWidth, (int)std::lround(canvas.h / k));
        return image;
    }
}
