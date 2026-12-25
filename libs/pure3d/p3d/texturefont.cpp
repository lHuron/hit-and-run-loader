//=============================================================================
// Copyright (c) 2002 Radical Games Ltd.  All rights reserved.
//=============================================================================


#include <p3d/texturefont.hpp>
#include <p3d/utility.hpp>
#include <p3d/chunkfile.hpp>
#include <p3d/file.hpp>
#include <constants/chunkids.hpp>
#include <p3d/shader.hpp>
#include <p3d/texture.hpp>
#include <p3d/unicode.hpp>
#include <p3d/matrixstack.hpp>

#include <string.h>
#include <vector>
static const unsigned TEXTURE_FONT_VERSION = 0;

const unsigned int BACKGROUND_GLYPH_INDEX = 0;

namespace
{
    // The original PS2/PC font atlases have no Portuguese tilde/uppercase
    // cedilla glyphs and a limited punctuation set. These ratios place the
    // available accent glyphs over the base letters for every bundled font.
    static const float TILDE_SHIFT_UPPER = 0.49f;
    static const float TILDE_SHIFT_LOWER = 0.34f;
    static const float GRAVE_SHIFT_UPPER = 0.15f;
    static const float CEDILLA_BOTTOM_CROP = 0.21f;
    static const float CIRCUMFLEX_SHIFT_UPPER = 0.14f;
    static const float CIRCUMFLEX_BAND_MIN = 0.64f;
    static const float CIRCUMFLEX_BAND_MAX = 0.90f;
}

//**************************************************************
// Class tTextureGlyph
//**************************************************************
tTextureGlyph::tTextureGlyph() :
    tFontGlyph(),
    textureNum(0),
    bottomLeft(0.0f,0.0f),
    topRight(1.0f,1.0f)
{
}

tTextureGlyph::~tTextureGlyph()
{
}

//**************************************************************
// Class tTextureFont
//**************************************************************
tTextureFont::tTextureFont():
    fontSize(0.0f),
    fontWidth(0.0f),
    fontHeight(0.0f),
    fontBaseLine(0.0f),
    lineSpacing(0.0f),
    colour(255,255,255,255),
    shader(NULL),
    numTextures(0),
    textures(NULL),
    missingGlyph(0), // for srr2 we define char 1 as rectangle, (note char 0 is space)
    numGlyphs(0),
    glyphs(NULL),
    mGlyphCodes(NULL)
{  
}

tTextureFont::~tTextureFont()
{
    tRefCounted::Release(shader);
    for(unsigned int i = 0; i < numTextures; i++)
    {
        tRefCounted::Release(textures[i]);
    }
    delete[] textures;
    delete[] glyphs;
    delete[] mGlyphCodes;
}

float 
tTextureFont::GetTextHeight(const P3D_UNICODE* text) const
{
    if (!text)
    {
        return 0.0f;
    }

    float height = fontHeight;
    float lineHeight = fontHeight + lineSpacing;

    unsigned int currChar = 0;
    while(text[currChar])
    {
        if (text[currChar]==(P3D_UNICODE)'\n')
        {
            height += lineHeight;
        }
        currChar++;
    }
    return height;
}

float 
tTextureFont::GetTextWidth(const P3D_UNICODE* text) const
{
    if (!text)
    {
        return 0.0f;
    }

    float maxWidth = 0.0f;
    float width = 0.0f;
    unsigned int currChar = 0;

    while(text[currChar])
    {
        width = GetLineWidth(&text[currChar]);
        if (width>maxWidth)
        {
            maxWidth = width;
        }
        
        while ((text[currChar]) && (text[currChar]!=(P3D_UNICODE)'\n'))
        {
            currChar++;
        }
        if( text[currChar] == (P3D_UNICODE)'\n' )
        {
            currChar++;
        }
    }
    return maxWidth;
}


void 
tTextureFont::SetShader(tShader* s)
{ 
    tRefCounted::Assign(shader,s); 
}


bool
tTextureFont::SetMissingLetter(P3D_UNICODE code)
{
    int newMissingGlyph = FindGlyph(code);
    if (newMissingGlyph >= 0)
    {
        missingGlyph = newMissingGlyph;
        return true;
    }
    return false;
}

float 
tTextureFont::GetLineWidth(const P3D_UNICODE* text) const
{
    if ((!text)||(!text[0])||(text[0]==(P3D_UNICODE)'\n'))
    {
        return 0.0f;
    }

    float width = 0.0f;
    unsigned int currChar = 0;

    while ((text[currChar]) && (text[currChar] != (P3D_UNICODE)'\n'))
    {
        ResolvedGlyph resolved;
        ResolveGlyph(text[currChar], resolved);
        width += resolved.advance;
        currChar++;
    }

    return width;
}

void 
tTextureFont::DisplayLine(const P3D_UNICODE* text, int formatting) const
{
    if ((!text)||(!text[0])||(text[0]==(P3D_UNICODE)'\n'))
    {
        return;
    }

    p3d::stack->Push();
    p3d::stack->Translate((formatting & CENTRE_X) ? -GetLineWidth(text) / 2.0f : 0.0f, fontBaseLine-fontHeight, 0.0f);

    // Flatten replacement sequences and composites into layout glyphs once
    // so the spacing/background pass matches the rendered advances.
    std::vector< unsigned int > layoutGlyphs;
    {
        unsigned int currChar = 0;
        while ((text[currChar]) && (text[currChar] != (P3D_UNICODE)'\n'))
        {
            ResolvedGlyph resolved;
            ResolveGlyph(text[currChar], resolved);
            for (unsigned int i = 0; i < resolved.layoutCount; i++)
            {
                layoutGlyphs.push_back(resolved.layoutGlyphs[i]);
            }
            currChar++;
        }
    }

    // Render all the letters from each texture at the same time
    for (unsigned int currTex = 0; currTex < numTextures; currTex++)
    {
        int vertCount = 0;
        unsigned int currChar = 0;
        while ((text[currChar]) && (text[currChar] != (P3D_UNICODE)'\n'))
        {
            ResolvedGlyph resolved;
            ResolveGlyph(text[currChar], resolved);
            for (unsigned int partIndex = 0; partIndex < resolved.partCount; partIndex++)
            {
                const unsigned int glyphIndex = resolved.parts[partIndex].glyphIndex;
                if (glyphs[glyphIndex].GetTextureNum() == currTex)
                {
                    vertCount += 6;
                }
            }
            currChar++;
        }

        if (vertCount > 0)
        {
            currChar = 0;
            float x = 0.0f;
            shader->SetTexture(PDDI_SP_BASETEX, textures[currTex]);
            pddiPrimStream* stream = p3d::pddi->BeginPrims(shader->GetShader(), PDDI_PRIM_TRIANGLES, PDDI_V_CT, vertCount);
            while ((text[currChar]) && (text[currChar] != (P3D_UNICODE)'\n'))
            {
                ResolvedGlyph resolved;
                ResolveGlyph(text[currChar], resolved);
                for (unsigned int partIndex = 0; partIndex < resolved.partCount; partIndex++)
                {
                    const ResolvedGlyph::DrawPart& part = resolved.parts[partIndex];
                    if (glyphs[part.glyphIndex].GetTextureNum() == currTex)
                    {
                        DrawGlyph(stream, part.glyphIndex, x + part.xOffset, part.yOffset, part.vMin, part.vMax);
                    }
                }
                x += resolved.advance;
                currChar++;
            }
            p3d::pddi->EndPrims(stream);
        }
    }

    // Render all the spaces between letters
    shader->SetTexture(PDDI_SP_BASETEX, textures[0]);
    pddiPrimStream* stream = p3d::pddi->BeginPrims(
        shader->GetShader(), PDDI_PRIM_TRIANGLES, PDDI_V_CT,
        static_cast< int >(layoutGlyphs.size()) * 6 + 6);
    float x = 0.0f;
    float width = 0.0f;
    for (std::size_t i = 0; i < layoutGlyphs.size(); i++)
    {
        const unsigned int glyphIndex = layoutGlyphs[i];
        width += glyphs[glyphIndex].GetLeftBearing();
        DrawBlank(stream, x, width);
        x += glyphs[glyphIndex].GetWidth() + width;
        width = glyphs[glyphIndex].GetRightBearing();
    }
    DrawBlank(stream, x, width);
    p3d::pddi->EndPrims(stream);

    p3d::stack->Pop();
}

void
tTextureFont::AppendDirectGlyph(unsigned int glyphIndex, ResolvedGlyph& resolved) const
{
    if (glyphIndex >= numGlyphs)
    {
        return;
    }

    if (resolved.partCount < 4)
    {
        ResolvedGlyph::DrawPart& part = resolved.parts[resolved.partCount++];
        part.glyphIndex = glyphIndex;
        part.xOffset = glyphs[glyphIndex].GetLeftBearing();
        part.yOffset = 0.0f;
        part.vMin = 0.0f;
        part.vMax = 1.0f;
    }
    if (resolved.layoutCount < 4)
    {
        resolved.layoutGlyphs[resolved.layoutCount++] = glyphIndex;
    }
    resolved.advance += glyphs[glyphIndex].GetAdvance();
}

void
tTextureFont::ResolveGlyph(P3D_UNICODE code, ResolvedGlyph& resolved) const
{
    resolved.partCount = 0;
    resolved.layoutCount = 0;
    resolved.advance = 0.0f;

    if (numGlyphs == 0)
    {
        return;
    }

    // Use the font's own glyph whenever it exists.
    int directGlyph = FindGlyph(code);
    if (directGlyph >= 0)
    {
        AppendDirectGlyph(static_cast< unsigned int >(directGlyph), resolved);
        return;
    }

    // Layout-only/zero width characters must not turn into missing boxes.
    if (code == 0xFEFF || code == 0x200B || code == 0x200C || code == 0x200D)
    {
        return;
    }

    // Portuguese/French/Italian letters missing from the original atlases:
    // compose the base letter with an existing accent glyph.
    switch (code)
    {
        case 0x00C3: // Ã
        case 0x00E3: // ã
        case 0x00D5: // Õ
        case 0x00F5: // õ
        {
            P3D_UNICODE baseCode = (P3D_UNICODE)'a';
            bool upper = false;
            if (code == 0x00C3) { baseCode = (P3D_UNICODE)'A'; upper = true; }
            else if (code == 0x00D5) { baseCode = (P3D_UNICODE)'O'; upper = true; }
            else if (code == 0x00E3) { baseCode = (P3D_UNICODE)'a'; }
            else { baseCode = (P3D_UNICODE)'o'; }

            int base = FindGlyph(baseCode);
            int accent = FindGlyph((P3D_UNICODE)'~');
            if (base >= 0)
            {
                if (accent >= 0)
                {
                    ResolvedGlyph::DrawPart& basePart = resolved.parts[resolved.partCount++];
                    basePart.glyphIndex = static_cast< unsigned int >(base);
                    basePart.xOffset = glyphs[base].GetLeftBearing();
                    basePart.yOffset = 0.0f;
                    basePart.vMin = 0.0f;
                    basePart.vMax = 1.0f;

                    ResolvedGlyph::DrawPart& accentPart = resolved.parts[resolved.partCount++];
                    accentPart.glyphIndex = static_cast< unsigned int >(accent);
                    accentPart.xOffset = glyphs[base].GetLeftBearing() +
                        (glyphs[base].GetWidth() - glyphs[accent].GetWidth()) * 0.5f;
                    accentPart.yOffset = fontHeight * (upper ? TILDE_SHIFT_UPPER : TILDE_SHIFT_LOWER);
                    accentPart.vMin = 0.0f;
                    accentPart.vMax = 1.0f;

                    resolved.layoutGlyphs[resolved.layoutCount++] = static_cast< unsigned int >(base);
                    resolved.advance = glyphs[base].GetAdvance();
                    return;
                }
                AppendDirectGlyph(static_cast< unsigned int >(base), resolved);
                return;
            }
            break;
        }
        case 0x00C2: // Â
        case 0x00D4: // Ô = base letter + circumflex cropped from lowercase â/ô
        {
            const bool upperA = (code == 0x00C2);
            int base = FindGlyph(upperA ? (P3D_UNICODE)'A' : (P3D_UNICODE)'O');
            int accent = FindGlyph(upperA ? (P3D_UNICODE)0x00E2 : (P3D_UNICODE)0x00F4);
            if (base >= 0)
            {
                if (accent >= 0)
                {
                    ResolvedGlyph::DrawPart& basePart = resolved.parts[resolved.partCount++];
                    basePart.glyphIndex = static_cast< unsigned int >(base);
                    basePart.xOffset = glyphs[base].GetLeftBearing();
                    basePart.yOffset = 0.0f;
                    basePart.vMin = 0.0f;
                    basePart.vMax = 1.0f;

                    ResolvedGlyph::DrawPart& accentPart = resolved.parts[resolved.partCount++];
                    accentPart.glyphIndex = static_cast< unsigned int >(accent);
                    accentPart.xOffset = glyphs[base].GetLeftBearing() +
                        (glyphs[base].GetWidth() - glyphs[accent].GetWidth()) * 0.5f;
                    accentPart.yOffset = fontHeight * CIRCUMFLEX_SHIFT_UPPER;
                    accentPart.vMin = CIRCUMFLEX_BAND_MIN;
                    accentPart.vMax = CIRCUMFLEX_BAND_MAX;

                    resolved.layoutGlyphs[resolved.layoutCount++] = static_cast< unsigned int >(base);
                    resolved.advance = glyphs[base].GetAdvance();
                    return;
                }
                AppendDirectGlyph(static_cast< unsigned int >(base), resolved);
                return;
            }
            break;
        }
        case 0x00C7: // Ç = C + cedilla from lowercase ç
        {
            int base = FindGlyph((P3D_UNICODE)'C');
            int cedilla = FindGlyph((P3D_UNICODE)0x00E7);
            if (base >= 0)
            {
                if (cedilla >= 0)
                {
                    ResolvedGlyph::DrawPart& basePart = resolved.parts[resolved.partCount++];
                    basePart.glyphIndex = static_cast< unsigned int >(base);
                    basePart.xOffset = glyphs[base].GetLeftBearing();
                    basePart.yOffset = 0.0f;
                    basePart.vMin = 0.0f;
                    basePart.vMax = 1.0f;

                    ResolvedGlyph::DrawPart& accentPart = resolved.parts[resolved.partCount++];
                    accentPart.glyphIndex = static_cast< unsigned int >(cedilla);
                    accentPart.xOffset = glyphs[base].GetLeftBearing() +
                        (glyphs[base].GetWidth() - glyphs[cedilla].GetWidth()) * 0.5f;
                    accentPart.yOffset = 0.0f;
                    accentPart.vMin = 0.0f;
                    accentPart.vMax = CEDILLA_BOTTOM_CROP;

                    resolved.layoutGlyphs[resolved.layoutCount++] = static_cast< unsigned int >(base);
                    resolved.advance = glyphs[base].GetAdvance();
                    return;
                }
                AppendDirectGlyph(static_cast< unsigned int >(base), resolved);
                return;
            }
            break;
        }
        case 0x00C8: // È
        case 0x00CC: // Ì
        case 0x00D2: // Ò
        case 0x00D9: // Ù
        case 0x00EC: // ì
        case 0x00F2: // ò
        case 0x00F9: // ù
        {
            P3D_UNICODE baseCode = (P3D_UNICODE)'E';
            bool upper = true;
            switch (code)
            {
                case 0x00C8: baseCode = (P3D_UNICODE)'E'; break;
                case 0x00CC: baseCode = (P3D_UNICODE)'I'; break;
                case 0x00D2: baseCode = (P3D_UNICODE)'O'; break;
                case 0x00D9: baseCode = (P3D_UNICODE)'U'; break;
                case 0x00EC: baseCode = (P3D_UNICODE)'i'; upper = false; break;
                case 0x00F2: baseCode = (P3D_UNICODE)'o'; upper = false; break;
                default:     baseCode = (P3D_UNICODE)'u'; upper = false; break;
            }

            int base = FindGlyph(baseCode);
            int grave = FindGlyph((P3D_UNICODE)'`');
            if (base >= 0)
            {
                if (grave >= 0)
                {
                    ResolvedGlyph::DrawPart& basePart = resolved.parts[resolved.partCount++];
                    basePart.glyphIndex = static_cast< unsigned int >(base);
                    basePart.xOffset = glyphs[base].GetLeftBearing();
                    basePart.yOffset = 0.0f;
                    basePart.vMin = 0.0f;
                    basePart.vMax = 1.0f;

                    ResolvedGlyph::DrawPart& accentPart = resolved.parts[resolved.partCount++];
                    accentPart.glyphIndex = static_cast< unsigned int >(grave);
                    accentPart.xOffset = glyphs[base].GetLeftBearing() +
                        (glyphs[base].GetWidth() - glyphs[grave].GetWidth()) * 0.5f;
                    accentPart.yOffset = upper ? (fontHeight * GRAVE_SHIFT_UPPER) : 0.0f;
                    accentPart.vMin = 0.0f;
                    accentPart.vMax = 1.0f;

                    resolved.layoutGlyphs[resolved.layoutCount++] = static_cast< unsigned int >(base);
                    resolved.advance = glyphs[base].GetAdvance();
                    return;
                }
                AppendDirectGlyph(static_cast< unsigned int >(base), resolved);
                return;
            }
            break;
        }
        case 0x2026: // horizontal ellipsis -> ...
        {
            int dot = FindGlyph((P3D_UNICODE)'.');
            if (dot >= 0 && resolved.partCount + 3 <= 4 && resolved.layoutCount + 3 <= 4)
            {
                const float advance = glyphs[dot].GetAdvance();
                for (int i = 0; i < 3; i++)
                {
                    ResolvedGlyph::DrawPart& part = resolved.parts[resolved.partCount++];
                    part.glyphIndex = static_cast< unsigned int >(dot);
                    part.xOffset = glyphs[dot].GetLeftBearing() + static_cast< float >(i) * advance;
                    part.yOffset = 0.0f;
                    part.vMin = 0.0f;
                    part.vMax = 1.0f;
                    resolved.layoutGlyphs[resolved.layoutCount++] = static_cast< unsigned int >(dot);
                }
                resolved.advance = advance * 3.0f;
                return;
            }
            break;
        }
        default:
            break;
    }

    // Punctuation and spacing characters missing from the atlases.
    P3D_UNICODE substitute = 0;
    switch (code)
    {
        case 0x0009: // tab
        case 0x00A0: // no-break space
        case 0x2007:
        case 0x2009:
        case 0x202F:
            substitute = (P3D_UNICODE)' ';
            break;
        case 0x00AD:
        case 0x2010:
        case 0x2011:
        case 0x2012:
        case 0x2013:
        case 0x2014:
        case 0x2212:
            substitute = (P3D_UNICODE)'-';
            break;
        case 0x2018:
        case 0x2019:
        case 0x201A:
        case 0x201B:
        case 0x2032:
            substitute = (P3D_UNICODE)'\'';
            break;
        case 0x201C:
        case 0x201D:
        case 0x201E:
        case 0x201F:
        case 0x2033:
        case 0x00AB:
        case 0x00BB:
            substitute = (P3D_UNICODE)'"';
            break;
        case 0x2022:
        case 0x00B7:
            substitute = (P3D_UNICODE)'*';
            break;
        case 0x00AA:
            substitute = (P3D_UNICODE)'a';
            break;
        default:
            break;
    }
    if (substitute != 0)
    {
        int replacement = FindGlyph(substitute);
        if (replacement >= 0)
        {
            AppendDirectGlyph(static_cast< unsigned int >(replacement), resolved);
            return;
        }
    }

    // Last-resort unaccented fallback for remaining Latin-1 letters so mods
    // never show a missing-glyph box when the base letter exists.
    P3D_UNICODE baseLetter = 0;
    switch (code)
    {
        case 0x00CB: case 0x00EB: baseLetter = (P3D_UNICODE)'e'; break;
        case 0x00CE: case 0x00CF: baseLetter = (P3D_UNICODE)'I'; break;
        case 0x00D0: baseLetter = (P3D_UNICODE)'D'; break;
        case 0x00D8: baseLetter = (P3D_UNICODE)'O'; break;
        case 0x00DD: baseLetter = (P3D_UNICODE)'Y'; break;
        case 0x00DE: baseLetter = (P3D_UNICODE)'T'; break;
        case 0x00C5: case 0x00E5: baseLetter = (P3D_UNICODE)'a'; break;
        case 0x00C6: case 0x00E6: baseLetter = (P3D_UNICODE)'a'; break;
        case 0x00F0: baseLetter = (P3D_UNICODE)'d'; break;
        case 0x00F8: baseLetter = (P3D_UNICODE)'o'; break;
        case 0x00FD: case 0x00FF: baseLetter = (P3D_UNICODE)'y'; break;
        case 0x00FE: baseLetter = (P3D_UNICODE)'t'; break;
        default: break;
    }
    if (baseLetter != 0)
    {
        int replacement = FindGlyph(baseLetter);
        if (replacement >= 0)
        {
            AppendDirectGlyph(static_cast< unsigned int >(replacement), resolved);
            return;
        }
    }

    // Final fallback: the font's missing-glyph marker.
    if (missingGlyph < numGlyphs)
    {
        AppendDirectGlyph(missingGlyph, resolved);
    }
}

int 
tTextureFont::FindGlyph(P3D_UNICODE code) const
{
    int startPos = 0;
    int endPos = numGlyphs-1;
    int currPos = (endPos-startPos)/2;
    
    if (mGlyphCodes[startPos] == code)  return startPos;
    if (mGlyphCodes[endPos]   == code)  return endPos;

    while (((endPos - startPos) > 1)      &&
           (mGlyphCodes[startPos] < code) &&
           (mGlyphCodes[endPos]   > code))
    {
        if (mGlyphCodes[currPos] == code)
        {
            return currPos;
        }
        else
        {
            if (mGlyphCodes[currPos] < code)  startPos = currPos;
            else                              endPos   = currPos;

            currPos = startPos + ((endPos - startPos) / 2);
        }
    }

    if (mGlyphCodes[currPos] == code)  return currPos;

    return -1;
}

void 
tTextureFont::DrawGlyph(pddiPrimStream* buffer, unsigned int glyphIndex, float x, float y, float vMin, float vMax) const
{
    float w = glyphs[glyphIndex].GetWidth();

    float u0 = glyphs[glyphIndex].GetBottomLeft().u;
    float u1 = glyphs[glyphIndex].GetTopRight().u;
    float v0 = glyphs[glyphIndex].GetBottomLeft().v;
    float v1 = glyphs[glyphIndex].GetTopRight().v;
    float cellV0 = v0 + (v1 - v0) * vMin;
    float cellV1 = v0 + (v1 - v0) * vMax;
    float cellY0 = y + fontHeight * vMin;
    float cellY1 = y + fontHeight * vMax;

    tColour c=colour;

    // 0
    buffer->Colour(c);
    buffer->UV(u0, cellV0);
    buffer->Coord(x, cellY0, 0.0f);

    // 1
    buffer->Colour(c);
    buffer->UV(u0, cellV1);
    buffer->Coord(x, cellY1, 0.0f);

    // 2
    buffer->Colour(c);
    buffer->UV(u1, cellV1);
    buffer->Coord(x + w, cellY1, 0.0f);

    // 0
    buffer->Colour(c);
    buffer->UV(u0, cellV0);
    buffer->Coord(x, cellY0, 0.0f);

    // 2
    buffer->Colour(c);
    buffer->UV(u1, cellV1);
    buffer->Coord(x + w, cellY1, 0.0f);
    
    // 3
    buffer->Colour(c);
    buffer->UV(u1, cellV0);
    buffer->Coord(x + w, cellY0, 0.0f);
}

void 
tTextureFont::DrawBlank(pddiPrimStream* buffer, float x, float width) const 
{
    float h = fontHeight;
    float w = width;

    float u0 = glyphs[BACKGROUND_GLYPH_INDEX].GetBottomLeft().u;
    float u1 = glyphs[BACKGROUND_GLYPH_INDEX].GetTopRight().u;
    float v0 = glyphs[BACKGROUND_GLYPH_INDEX].GetBottomLeft().v;
    float v1 = glyphs[BACKGROUND_GLYPH_INDEX].GetTopRight().v;

    tColour c=colour;

    // 0
    buffer->Colour(c);
    buffer->UV(u0, v0);
    buffer->Coord(x,0.0f,0.0f);

    // 1
    buffer->Colour(c);
    buffer->UV(u0, v1);
    buffer->Coord(x,h,0.0f);

    // 2
    buffer->Colour(c);
    buffer->UV(u1, v1);
    buffer->Coord(x + w,h,0.0f);

    // 0
    buffer->Colour(c);
    buffer->UV(u0, v0);
    buffer->Coord(x,0.0f,0.0f);

    // 2
    buffer->Colour(c);
    buffer->UV(u1, v1);
    buffer->Coord(x + w,h,0.0f);
    
    // 3
    buffer->Colour(c);
    buffer->UV(u1, v0);
    buffer->Coord(x + w,0.0f,0.0f);
}

//**************************************************************
// Class tTextureGlyph
//**************************************************************
tTextureFontLoader::tTextureFontLoader() : tSimpleChunkHandler(Pure3D::Font::TEXTURE_FONT)
{
}

tEntity* 
tTextureFontLoader::LoadObject(tChunkFile* f, tEntityStore* store)
{
    unsigned int version = f->GetLong();
    P3DASSERT((unsigned)version == TEXTURE_FONT_VERSION);

    char buf[256];

    tTextureFont* font = new tTextureFont;

    f->GetPString(buf);
    font->SetName(buf);

    f->GetPString(buf);
    tShader* shader = p3d::find<tShader>(store, buf);
    if (!shader)
    {
        shader = new tShader;
        shader->SetInt(PDDI_SP_ISLIT,0);
        shader->SetInt(PDDI_SP_BLENDMODE,PDDI_BLEND_ALPHA);
        shader->SetInt(PDDI_SP_FILTER,PDDI_FILTER_BILINEAR);
        shader->SetInt(PDDI_SP_ALPHATEST, 0);
    }
    font->SetShader(shader);

    font->fontSize = f->GetFloat();
    font->fontWidth = f->GetFloat();
    font->fontHeight = f->GetFloat();
    font->fontBaseLine = f->GetFloat();

    font->numTextures = (unsigned int)f->GetLong();
    P3DASSERT(font->numTextures);
    font->textures = new tTexture*[font->numTextures];
    memset(font->textures,0,sizeof(tTexture*)*font->numTextures);

    tTextureLoader* loader = dynamic_cast<tTextureLoader*>(p3d::loadManager->GetP3DHandler()->GetHandler(Pure3D::Texture::TEXTURE));
    loader->AddRef();

    unsigned int currTex = 0;
    while(f->ChunksRemaining())
    {
        switch(f->BeginChunk())
        {
            case Pure3D::Texture::TEXTURE:
            {
                P3DASSERT(currTex<font->numTextures);
                tTexture* texture = loader->LoadTexture(f);
                tRefCounted::Assign(font->textures[currTex],texture);
                currTex++;
                break;
            }
            case Pure3D::Font::TEXTURE_GLYPH_LIST:
            {
                P3DASSERT(!font->glyphs);
                if (font->glyphs)
                {
                    delete[] font->glyphs;
                    delete[] font->mGlyphCodes;
                }
                font->numGlyphs = f->GetLong();
                P3DASSERT(font->numGlyphs>0);
                font->glyphs = new tTextureGlyph[font->numGlyphs];
                font->mGlyphCodes = new unsigned short[font->numGlyphs];

                for(unsigned int i = 0; i < font->numGlyphs; i++)
                {
                    font->glyphs[i].textureNum = f->GetLong();
                    font->glyphs[i].bottomLeft.u = f->GetFloat();
                    font->glyphs[i].bottomLeft.v = f->GetFloat();
                    font->glyphs[i].topRight.u = f->GetFloat();
                    font->glyphs[i].topRight.v = f->GetFloat();
                    font->glyphs[i].leftBearing = f->GetFloat();
                    font->glyphs[i].rightBearing = f->GetFloat();
                    font->glyphs[i].width = f->GetFloat();
                    font->glyphs[i].advance = f->GetFloat();
                    font->glyphs[i].code = (unsigned int)f->GetLong();
                    font->mGlyphCodes[i] = font->glyphs[i].code;
                }
                break;
            }
            default:
                break;
        }
        f->EndChunk();
    }
    loader->Release();

    font->SetMissingLetter(0x7f7f); // special character rendered as rectangle by the font for srr2 xbox tcr
    return font;
}

