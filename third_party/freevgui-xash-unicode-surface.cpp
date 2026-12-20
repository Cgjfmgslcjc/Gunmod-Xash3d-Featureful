// SPDX-License-Identifier: BSD-3-Clause
// Copyright (C) 2024-2026 Alibek Omarov

#include "vgui_internal.h"
#include "font.h"
#include "support.h"

using namespace vgui;

Dar<XashSurface::FontCache *> XashSurface::fontCacheDar;
int XashSurface::fontGeneration = 0;

static bool Q_isspace( int ch ) // locale independent
{
	return ch == ' ' || ( ch >= '\t' && ch <= '\r' );
}

XashSurface::XashSurface( Panel *embeddedPanel ) :
	SurfaceBase( embeddedPanel ),
	currentFont( nullptr ), currentFontCache( nullptr ),
	sawCaret( false ), colorIndex( DEFAULT_COLOR ), paintStackPos( 0 )
{
	// don't forget alpha is inverted in VGUI... 255 means fully transparent
	for( int i = 0; i < 4; i++ )
		drawColor[i] = textColor[i] = 255;

	textPos[0] = textPos[1] = 0;
	translate[0] = translate[1] = 0;

	// DrawInit/DrawShutdown cleans up textures
	for( int i = 0; i < fontCacheDar.getCount(); i++ )
		delete fontCacheDar[i];

	fontCacheDar.removeAll();
	fontGeneration++;
}

XashSurface::~XashSurface()
{
	g_engine->DrawShutdown();
}

void XashSurface::setTitle( const char * )
{
	// no-op in the game engine context
}

bool XashSurface::setFullscreenMode( int, int, int )
{
	// no-op in the game engine context
	return false;
}

void XashSurface::setWindowedMode()
{
	// no-op in the game engine context
}

void XashSurface::setAsTopMost( bool )
{
	// no-op in the game engine context
}

void XashSurface::createPopup( Panel * )
{
	// no-op in the game engine context
}

bool XashSurface::hasFocus()
{
	// no-op in the game engine context
	return true;
}

bool XashSurface::isWithin( int, int )
{
	// the surface covers the whole virtual screen
	return true;
}

int XashSurface::createNewTextureID()
{
	return g_engine->GenerateTexture();
}

void XashSurface::GetMousePos( int &x, int &y )
{
	g_engine->GetCursorPos( &x, &y );
}

void XashSurface::invalidate( Panel * )
{
}

void XashSurface::enableMouseCapture( bool )
{
	// the engine delivers all input to us regardless, so there is nothing to capture
}

void XashSurface::setCursor( Cursor *newCursor )
{
	cursor = newCursor;

	// bitmap cursors report DC_USER, which the engine platform layer hides just like DC_NONE
	if( cursor )
		g_engine->CursorSelect( (VGUI_DefaultCursor)cursor->getDefaultCursor());
}

void XashSurface::swapBuffers()
{
	// no-op in the game engine context
}

void XashSurface::applyChanges()
{
}

void XashSurface::drawSetColor( int r, int g, int b, int a )
{
	drawColor[0] = r;
	drawColor[1] = g;
	drawColor[2] = b;
	drawColor[3] = a;
}

void XashSurface::drawSetTextColor( int r, int g, int b, int a )
{
	textColor[0] = r;
	textColor[1] = g;
	textColor[2] = b;
	textColor[3] = a;
}

void XashSurface::drawSetTextPos( int x, int y )
{
	textPos[0] = x;
	textPos[1] = y;
}

void XashSurface::drawFilledRect( int x0, int y0, int x1, int y1 )
{
	if( drawColor[3] >= 255 ) // fully transparent
		return;

	vpoint_t topLeft, bottomRight, clippedTopLeft, clippedBottomRight;

	topLeft.point[0] = x0 + translate[0];
	topLeft.point[1] = y0 + translate[1];
	bottomRight.point[0] = x1 + translate[0];
	bottomRight.point[1] = y1 + translate[1];
	topLeft.coord[0] = topLeft.coord[1] = 0.0f;
	bottomRight.coord[0] = bottomRight.coord[1] = 0.0f;

	if( !g_scissor.clip( topLeft, bottomRight, clippedTopLeft, clippedBottomRight ))
		return;

	g_engine->SetupDrawingRect( drawColor );
	g_engine->EnableTexture( false );
	g_engine->DrawQuad( &clippedTopLeft, &clippedBottomRight );
	g_engine->EnableTexture( true ); // the flag is engine global, restore it
}

void XashSurface::drawOutlinedRect( int x0, int y0, int x1, int y1 )
{
	if( drawColor[3] >= 255 )
		return;

	drawFilledRect( x0, y0, x1, y0 + 1 );
	drawFilledRect( x0, y1 - 1, x1, y1 );

	// inset vertically so the corners aren't drawn twice
	drawFilledRect( x0, y0 + 1, x0 + 1, y1 - 1 );
	drawFilledRect( x1 - 1, y0 + 1, x1, y1 - 1 );
}

void XashSurface::drawTexturedRect( int x0, int y0, int x1, int y1 )
{
	vpoint_t topLeft, bottomRight, clippedTopLeft, clippedBottomRight;

	topLeft.point[0] = x0 + translate[0];
	topLeft.point[1] = y0 + translate[1];
	bottomRight.point[0] = x1 + translate[0];
	bottomRight.point[1] = y1 + translate[1];
	topLeft.coord[0] = topLeft.coord[1] = 0.0f;
	bottomRight.coord[0] = bottomRight.coord[1] = 1.0f;

	if( !g_scissor.clip( topLeft, bottomRight, clippedTopLeft, clippedBottomRight ))
		return;

	// the draw colour, not the text colour
	g_engine->SetupDrawingImage( drawColor );
	g_engine->DrawQuad( &clippedTopLeft, &clippedBottomRight );
}

void XashSurface::drawSetTextureRGBA( int id, const char *rgba, int wide, int tall )
{
	g_engine->UploadTexture( id, rgba, wide, tall );
}

void XashSurface::drawSetTexture( int id )
{
	g_engine->BindTexture( id );
}

void XashSurface::uploadFontPage( FontCache *cache, int index, const unsigned char *pixels )
{
	if( !cache->texture[index] )
		cache->texture[index] = g_engine->GenerateTexture();

	g_engine->UploadTexture( cache->texture[index], (const char *)pixels, FONT_PAGE_SIZE, FONT_PAGE_SIZE );
}

XashSurface::GlyphCache *XashSurface::cacheGlyph( FontCache *cache, Font *font, int codepoint, bool upload )
{
	auto found = cache->glyphs.find( codepoint );
	if( found != cache->glyphs.end() )
		return &found->second;

	int a, b, c;
	font->getCharABCwide( codepoint, a, b, c );
	if( Q_isspace( codepoint ) || b <= 0 || b > FONT_PAGE_SIZE )
		return nullptr;

	const int tall = font->getTall();
	const int pageBytes = FONT_PAGE_SIZE * FONT_PAGE_SIZE * 4;
	if( cache->pageCount == 0 )
	{
		cache->pixels[0].assign( pageBytes, 0 );
		cache->pageCount = 1;
	}

	if( cache->cursorX + b > FONT_PAGE_SIZE )
	{
		cache->cursorX = 0;
		cache->cursorY += cache->rowTall + 1;
		cache->rowTall = 0;
	}

	if( cache->cursorY + tall > FONT_PAGE_SIZE )
	{
		if( cache->pageCount >= MAX_FONT_PAGES )
			return nullptr;
		cache->cursorX = cache->cursorY = cache->rowTall = 0;
		cache->pixels[cache->pageCount].assign( pageBytes, 0 );
		cache->pageCount++;
	}

	const int page = cache->pageCount - 1;
	const int x = cache->cursorX;
	const int y = cache->cursorY;
	font->getCharRGBA( codepoint, x, y, FONT_PAGE_SIZE, FONT_PAGE_SIZE,
		cache->pixels[page].data() );

	GlyphCache glyph;
	glyph.page = (unsigned char)page;
	glyph.coord[0] = (float)x / FONT_PAGE_SIZE;
	glyph.coord[1] = (float)y / FONT_PAGE_SIZE;
	glyph.coord[2] = (float)( x + b ) / FONT_PAGE_SIZE;
	glyph.coord[3] = (float)( y + tall ) / FONT_PAGE_SIZE;
	auto inserted = cache->glyphs.emplace( codepoint, glyph );
	cache->cursorX += b + 1;
	if( tall > cache->rowTall )
		cache->rowTall = tall;

	if( upload )
		uploadFontPage( cache, page, cache->pixels[page].data() );
	return &inserted.first->second;
}

XashSurface::FontCache *XashSurface::buildFontCache( Font *font )
{
	FontCache *cache = new FontCache;
	cache->id = font->getId();
	cache->generation = fontGeneration;

	// Keep the common single-byte glyphs ready; Unicode glyphs are cached on demand.
	for( int ch = 32; ch < 256; ch++ )
		cacheGlyph( cache, font, ch, false );

	// Upload each populated atlas page once, rather than re-uploading a full
	// 512x512 texture for every ASCII glyph during font creation.
	for( int page = 0; page < cache->pageCount; page++ )
		uploadFontPage( cache, page, cache->pixels[page].data() );

	fontCacheDar.addElement( cache );
	return cache;
}

void XashSurface::drawSetTextFont( Font *font )
{
	currentFont = font;
	currentFontCache = nullptr;

	// a null font is a valid latch, subsequent text draws then do nothing
	if( !font )
		return;

	int id = font->getId();

	for( int i = 0; i < fontCacheDar.getCount(); i++ )
	{
		if( fontCacheDar[i]->id == id )
			currentFontCache = fontCacheDar[i]; // scan on, the last match wins
	}

	// an entry from a previous surface carries texture ids that no longer exist. In practice
	// this never fires, the constructor already cleared the cache
	if( currentFontCache && currentFontCache->generation != fontGeneration )
		currentFontCache = nullptr;

	if( !currentFontCache )
		currentFontCache = buildFontCache( font );
}

void XashSurface::drawPrintText( const char *text, int textLen )
{
	if( !text || textLen <= 0 )
		return;

	if( !currentFont || !currentFontCache )
		return;

	if( textColor[3] >= 255 )
		return;

	// FIXME: remove this, a remnant of original Xash3D feature with colorcodes in VGUI
	// horribly breaks mods
	if( textLen == 1 )
	{
		if( text[0] == '^' )
		{
			sawCaret = true;
			return;
		}

		if( sawCaret && text[0] >= '0' && text[0] <= '9' )
		{
			colorIndex = text[0] - '0';
			sawCaret = false;
			return;
		}

		sawCaret = false;
	}

	int color[4];

	if( colorIndex == DEFAULT_COLOR )
	{
		memcpy( color, textColor, sizeof( color ));
	}
	else
	{
		for( int i = 0; i < 3; i++ )
			color[i] = g_engine->GetColor( bound( 0, colorIndex, DEFAULT_COLOR ), i );

		color[3] = textColor[3]; // alpha always comes from the latched text colour
	}

	int x = textPos[0] + translate[0];
	int y = textPos[1] + translate[1];
	int tall = currentFont->getTall();
	int advance = 0;

	for( int i = 0; i < textLen; i++ )
	{
		int ch = g_engine->ProcessUtfChar( (unsigned char)text[i] );

		if( !ch ) // incomplete multi-byte sequence
			continue;

		int a, b, c;
		currentFont->getCharABCwide( ch, a, b, c );
		advance += a;

		if( !Q_isspace( ch ))
		{
			GlyphCache *glyph = cacheGlyph( currentFontCache, currentFont, ch );
			if( glyph )
			{
				vpoint_t topLeft, bottomRight, clippedTopLeft, clippedBottomRight;
				topLeft.point[0] = x + advance;
				topLeft.point[1] = y;
				bottomRight.point[0] = topLeft.point[0] + b;
				bottomRight.point[1] = y + tall;
				topLeft.coord[0] = glyph->coord[0];
				topLeft.coord[1] = glyph->coord[1];
				bottomRight.coord[0] = glyph->coord[2];
				bottomRight.coord[1] = glyph->coord[3];

				if( g_scissor.clip( topLeft, bottomRight, clippedTopLeft, clippedBottomRight ))
				{
					g_engine->BindTexture( currentFontCache->texture[glyph->page] );
					g_engine->SetupDrawingImage( color );
					g_engine->DrawQuad( &clippedTopLeft, &clippedBottomRight );
				}
			}
		}

		advance += b + c;
	}

	// so that consecutive calls continue where this one stopped
	textPos[0] += advance;
}

void XashSurface::makeCurrent( const PaintState *ps )
{
	translate[0] = ps->translate[0];
	translate[1] = ps->translate[1];

	g_scissor.setRect( ps->clip[0], ps->clip[1], ps->clip[2], ps->clip[3] );

	// set the offset so the game can draw relative to panel coordinates,
	// goldsrc here install projection matrix
	g_engine->SetPaintOffset( translate[0], translate[1] );
}

void XashSurface::pushMakeCurrent( Panel *panel, bool useInsets )
{
	if( paintStackPos >= MAX_PAINT_STACK )
	{
		vgui_dprintf( "vgui: paint state stack overflow, broken panel tree?\n" );
		return;
	}

	int inset[4] = { 0, 0, 0, 0 };
	int abs[4], clip[4];

	if( useInsets )
		panel->getInset( inset[0], inset[1], inset[2], inset[3] );

	panel->getAbsExtents( abs[0], abs[1], abs[2], abs[3] );
	panel->getClipRect( clip[0], clip[1], clip[2], clip[3] );

	PaintState *ps = &paintStack[paintStackPos++];

	ps->panel = panel;

	// every coordinate the panel draws at is relative to its inner upper-left corner...
	ps->translate[0] = abs[0] + inset[0];
	ps->translate[1] = abs[1] + inset[1];

	// ...but the clip stays the panel's full clip rect: borders deliberately draw into the inset ring
	memcpy( ps->clip, clip, sizeof( ps->clip ));

	makeCurrent( ps );
}

void XashSurface::popMakeCurrent( Panel *panel )
{
	if( paintStackPos <= 0 )
	{
		vgui_dprintf( "vgui: paint state stack underflow, broken panel tree?\n" );
		return;
	}

	if( paintStack[paintStackPos - 1].panel != panel )
	{
		vgui_dprintf( "vgui: paint state stack popped out of order, broken panel tree?\n" );
		return;
	}

	paintStackPos--;

	if( paintStackPos > 0 )
	{
		makeCurrent( &paintStack[paintStackPos - 1] );
	}
	else
	{
		// nothing draws outside a push/pop pair, but don't leave the last panel's state behind
		int abs[4];

		getPanel()->getAbsExtents( abs[0], abs[1], abs[2], abs[3] );

		translate[0] = translate[1] = 0;
		g_scissor.setRect( abs[0], abs[1], abs[2], abs[3] );
		g_engine->SetPaintOffset( 0, 0 );
	}
}
