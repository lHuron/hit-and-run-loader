#ifndef MOCK_VIDEO_MML_MOBILEMODLOADER_H
#define MOCK_VIDEO_MML_MOBILEMODLOADER_H

#include <map>
#include <string>
#include <vector>

namespace MockVideo
{
    struct LoaderState
    {
        LoaderState() : enabled( false ), revision( 0 ) {}

        bool enabled;
        unsigned long long revision;
        std::map< std::string, std::vector< unsigned char > > files;
    };

    inline LoaderState& State()
    {
        static LoaderState state;
        return state;
    }
}

namespace MobileModLoader
{
    inline bool IsHackRequestedByEnabledMod( const std::string& hack )
    {
        (void)hack;
        return MockVideo::State().enabled;
    }

    inline bool ReadModFileBytes( const std::string& gamePath,
                                  std::vector< unsigned char >& out )
    {
        out.clear();
        std::map< std::string, std::vector< unsigned char > >::const_iterator it =
            MockVideo::State().files.find( gamePath );
        if( it == MockVideo::State().files.end() )
        {
            return false;
        }
        out = it->second;
        return !out.empty();
    }

    inline unsigned long long GetModContentRevision()
    {
        return MockVideo::State().revision;
    }
}

#endif
