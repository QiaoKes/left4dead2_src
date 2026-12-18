// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#include <gtest/gtest.h>
#include <array>
#include <vector>
#include "vgui_surfacelib/win32font.h"
#include "vgui/ISurface.h"
#include "tier1/strtools.h"

TEST(VGui, AntialiasedPlayerNameUsesUnicodeGlyph)
{
    wchar_t name[32]{};
    V_UTF8ToUnicode("Tag mig h\xc3\xa5nden", name, sizeof(name));
    ASSERT_STREQ(name, L"Tag mig h\u00e5nden");

    CWin32Font font;
    ASSERT_TRUE(font.Create("Arial", 32, 400, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS));
    HDC dc = CreateCompatibleDC(nullptr);
    ASSERT_NE(dc, nullptr);
    font.SetAsActiveFont(dc);
    MAT2 identity = {{0,1},{0,0},{0,0},{0,1}};
    for (wchar_t ch : {name[0], name[9], L'\u00e9'})
    {
        GLYPHMETRICS gm{};
        DWORD size = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &identity);
        ASSERT_NE(size, GDI_ERROR);
        ASSERT_GT(size, 0u);
        std::vector<unsigned char> mask(size);
        ASSERT_EQ(GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, size, mask.data(), &identity), size);
        std::array<unsigned char, 64*64*4> pixels{};
        font.GetCharRGBA(ch, 64, 64, pixels.data());
        unsigned mismatches = 0;
        const int top = font.GetAscent() - gm.gmptGlyphOrigin.y;
        const unsigned stride = (gm.gmBlackBoxX + 3u) & ~3u;
        ASSERT_GE(top, 0);
        ASSERT_LE(top + gm.gmBlackBoxY, 64u);
        ASSERT_LE(gm.gmBlackBoxX, 64u);
        for (unsigned y=0; y<gm.gmBlackBoxY; ++y)
            for (unsigned x=0; x<gm.gmBlackBoxX; ++x)
                mismatches += pixels[((top+y)*64+x)*4+3] != mask[y*stride+x]*255/64;
        EXPECT_EQ(mismatches, 0u) << "Unicode code point " << unsigned(ch);
    }
    DeleteDC(dc);
}

#include "vgui/font_policy.h"
#include "vgui_surfacelib/fontamalgam.h"

TEST(VGui, SchemeFontReplacementPreservesIconsAndUnknownHudFaces)
{
    for (auto name : {"Tahoma", "STUBBLE BOLD", "Trade Gothic Bold", "Helvetica"})
        EXPECT_TRUE(font_policy::Replace(name));
    for (auto name : {"ButtonsSC", "HalfLife2", "Marlett", "ModHudSymbols", "Tahoma Icons"})
        EXPECT_FALSE(font_policy::Replace(name));
    EXPECT_EQ(font_policy::Height(60,87,-1,true),52);
    EXPECT_EQ(font_policy::Height(42,87,-1,true),37);
    EXPECT_EQ(font_policy::Height(10,100,-1,false),10);
    EXPECT_EQ(font_policy::Height(10,100,-1,true),12);
    EXPECT_EQ(font_policy::Height(10,80,0,true),8);
    EXPECT_EQ(font_policy::Height(10,80,20,true),20);
    EXPECT_EQ(font_policy::Outline(-1,60),-1);
    EXPECT_EQ(font_policy::Outline(2,18),1);
    EXPECT_EQ(font_policy::Outline(2,45),2);
    EXPECT_EQ(font_policy::Outline(1,45),1);
}

TEST(VGui, OversizedGlyphFallsBackIndividually)
{
    CWin32Font base, preferred;
    ASSERT_TRUE(base.Create("Tahoma", 32, 400, 0, 0, 0));
    ASSERT_TRUE(preferred.Create("Arial", 200, 400, 50, 0, CWin32Font::UserFace));
    CFontAmalgam fonts;
    fonts.AddFont(&base,0,65535);
    fonts.Prefer(&preferred);
    for (int i=0;i<2;++i)
    {
        EXPECT_EQ(fonts.GetFontForChar(L'W'), &base);
        EXPECT_EQ(fonts.GetFontForChar(L'i'), &preferred);
        EXPECT_EQ(fonts.GetFontForChar(0xffff), &base);
    }
}

TEST(VGui, LocalWideFontMenuAndFlyout)
{
    const auto path = _wgetenv(L"L4D2_TEST_LOLITA_TTF");
    if (!path) GTEST_SKIP() << "Optional local Lolita font fixture";
    ASSERT_GT(AddFontResourceExW(path,FR_PRIVATE,nullptr),0);
    struct Registration {
        const wchar_t *path;
        ~Registration(){ RemoveFontResourceExW(path,FR_PRIVATE,nullptr); }
    } registration{path};
    for (int size : {37,45,52,60,90})
    {
        CWin32Font font;
        ASSERT_TRUE(font.Create("Lolita",size,400,0,0,CWin32Font::UserFace | vgui::ISurface::FONTFLAG_ANTIALIAS));
        HDC dc=CreateCompatibleDC(nullptr);
        font.SetAsActiveFont(dc);
        TEXTMETRICW metrics{};
        EXPECT_TRUE(GetTextMetricsW(dc,&metrics));
        DeleteDC(dc);
        if(size>=45) EXPECT_GT(metrics.tmMaxCharWidth,250);
        for (wchar_t ch : {L'\u5b8c',L'\u6210',L'\u6218',L'\u5f79',L'\u9009',L'\u9879'})
        {
            ASSERT_TRUE(font.ContainsGlyph(ch));
            int a,b,c;
            font.GetCharABCWidths(ch,a,b,c);
            ASSERT_GT(b,0);
            ASSERT_LE(b,256);
            std::vector<unsigned char> pixels(b*font.GetHeight()*4);
            font.GetCharRGBA(ch,b,font.GetHeight(),pixels.data());
            EXPECT_NE(std::count(pixels.begin(),pixels.end(),0),pixels.size());
        }
    }
}
