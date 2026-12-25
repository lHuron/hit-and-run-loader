#ifndef MOCK_VIDEO_P3D_UTILITY_HPP
#define MOCK_VIDEO_P3D_UTILITY_HPP

#include <p3d/texture.hpp>

#include <map>
#include <string>

class tEntityStore
{
public:
    tEntityStore() : m_DestroyedCallback( NULL )
    {
    }

    ~tEntityStore()
    {
        RemoveAll();
    }

    void InstallDestroyedCallback( tTextureDestroyedCallback callback )
    {
        m_DestroyedCallback = callback;
        tSetTextureDestroyedCallback( callback );
    }

    bool TestCollision( tTexture* texture )
    {
        return texture != NULL &&
               m_Entries.find( texture->GetName() ) != m_Entries.end();
    }

    void Store( tTexture* texture )
    {
        if( texture == NULL || TestCollision( texture ) )
        {
            return;
        }
        m_Entries[ texture->GetName() ] = texture;
        texture->AddRef();
    }

    bool Remove( const std::string& name )
    {
        std::map< std::string, tTexture* >::iterator it =
            m_Entries.find( name );
        if( it == m_Entries.end() )
        {
            return false;
        }
        tTexture* texture = it->second;
        m_Entries.erase( it );
        texture->Release();
        return true;
    }

    void RemoveAll()
    {
        while( !m_Entries.empty() )
        {
            std::map< std::string, tTexture* >::iterator it =
                m_Entries.begin();
            tTexture* texture = it->second;
            m_Entries.erase( it );
            texture->Release();
        }
    }

    tTexture* Find( const std::string& name ) const
    {
        std::map< std::string, tTexture* >::const_iterator it =
            m_Entries.find( name );
        return it != m_Entries.end() ? it->second : NULL;
    }

    std::size_t Count() const
    {
        return m_Entries.size();
    }

private:
    std::map< std::string, tTexture* > m_Entries;
    tTextureDestroyedCallback m_DestroyedCallback;
};

typedef tEntityStore MockInventoryStore;

namespace p3d
{
    extern MockInventoryStore* inventory;
}

#endif
