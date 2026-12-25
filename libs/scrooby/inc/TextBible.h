//===========================================================================
// Copyright (C) 2003 Radical Entertainment Ltd.  All rights reserved.
//
// Component:   Scrooby Text Bible Public Interface
//
// Authors:     Tony Chu
//
//===========================================================================

// Recompilation protection flag.
#ifndef SCROOBY_TEXTBIBLE_H
#define SCROOBY_TEXTBIBLE_H

#include <strings/unicodeString.h>

namespace Scrooby
{

//===========================================================================
// Interface Definitions
//===========================================================================

typedef UnicodeChar* (*TextOverrideProc)( const char* key );

// Optional engine hook used by mod integrations to override localized
// strings (for example CustomText/<language>.ini). The returned buffer must
// remain valid while the engine copies it; NULL falls back to the text bible.
void SetTextOverrideProc( TextOverrideProc proc );
UnicodeChar* GetTextOverride( const char* key );

class TextBible
{
public:
    virtual UnicodeChar* GetWChar( unsigned int hash ) = 0;
    virtual UnicodeChar* GetWChar( const char* key ) = 0;

};

} // End namespace

#endif // End conditional inclusion
