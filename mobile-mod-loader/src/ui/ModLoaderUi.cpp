#include "ModLoaderUi.h"
#include "CompatibilityViewModel.h"
#include "HackListModel.h"
#include "ModListModel.h"
#include "PointerController.h"
#include "TextLayout.h"
#include "UiModel.h"
#include "UiRenderer.h"

#include "Log.h"
#include "Localization.h"
#include "compat/HackRegistry.h"
#include "compat/JointCompatibilityController.h"
#include "hacks/HackSettings.h"
#include "settings/ModConfiguration.h"
#include "util/PathUtils.h"
#include "vfs/ModContentRegistry.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            const Color kBackground = { 16, 19, 26, 255 };
            const Color kSidebar = { 19, 23, 31, 255 };
            const Color kPanel = { 22, 26, 35, 255 };
            const Color kCard = { 30, 36, 48, 255 };
            const Color kCardBorder = { 43, 51, 66, 255 };
            const Color kAccent = { 255, 210, 74, 255 };
            const Color kText = { 245, 245, 245, 255 };
            const Color kSecondary = { 154, 160, 172, 255 };
            const Color kMuted = { 110, 118, 132, 255 };
            const Color kOk = { 111, 207, 151, 255 };
            const Color kError = { 255, 107, 107, 255 };
            const Color kWarning = { 255, 179, 71, 255 };
            const Color kUndetermined = { 167, 139, 250, 255 };
            const Color kReplacement = { 95, 179, 255, 255 };
            const Color kMergeable = { 78, 205, 196, 255 };
            const Color kBlack = { 12, 14, 18, 255 };
            const Color kSwitchOff = { 70, 78, 92, 255 };
            const Color kKnob = { 245, 245, 245, 255 };
            const Color kGear = { 210, 216, 226, 255 };
            const Color kGearDisabled = { 96, 102, 114, 255 };
            const Color kDim = { 0, 0, 0, 170 };

            enum class VfsStatusTone
            {
                Secondary,
                Accent,
                Error
            };

            struct VfsStatusState
            {
                VfsStatusState()
                    : spanish( "VFS: ACTUALIZANDO..." ),
                      tone( VfsStatusTone::Accent )
                {
                }

                std::string spanish;
                std::string detail;
                VfsStatusTone tone;
            };

            std::string VfsStatusText( const VfsStatusState& status )
            {
                return std::string(
                           Localization::FromSpanish( status.spanish.c_str() ) ) +
                       status.detail;
            }

            Color VfsStatusColor( VfsStatusTone tone )
            {
                switch( tone )
                {
                case VfsStatusTone::Accent: return kAccent;
                case VfsStatusTone::Error:  return kError;
                case VfsStatusTone::Secondary:
                default:                    return kSecondary;
                }
            }

            // One editable line of the per-mod settings panel.
            struct SettingRowData
            {
                SettingRowData()
                    : editable( false ),
                      minimumValue( 0.0f ),
                      maximumValue( 0.0f ),
                      integerOnly( false ),
                      editing( false ),
                      editReplaceAll( false )
                {
                }

                std::string name;
                std::string title;
                std::string type; // lowercase launcher widget type
                std::string value;
                std::vector< std::string > options;
                // Persisted value for each choice index. Empty for per-mod
                // settings (which store the index itself, as before).
                std::vector< std::string > optionValues;
                bool editable;
                float minimumValue;
                float maximumValue;
                bool integerOnly;
                bool editing;
                std::string editText;
                bool editReplaceAll;
            };

            std::string Truncate( const Renderer& renderer, const std::string& text,
                                  float maxWidth, float pixelScale,
                                  FontWeight weight = FontWeight::Regular )
            {
                if( maxWidth <= 0.0f ||
                    renderer.MeasureText( text, pixelScale, weight ) <= maxWidth )
                {
                    return text;
                }
                std::string result( text );
                const std::string ellipsis( "..." );
                const float ellipsisWidth =
                    renderer.MeasureText( ellipsis, pixelScale, weight );
                while( !result.empty() &&
                       renderer.MeasureText( result, pixelScale, weight ) +
                               ellipsisWidth >
                           maxWidth )
                {
                    result.erase( result.size() - 1 );
                    while( !result.empty() &&
                           ( static_cast< unsigned char >(
                                 result[ result.size() - 1 ] ) &
                             0xC0 ) == 0x80 )
                    {
                        result.erase( result.size() - 1 );
                    }
                }
                return result + ellipsis;
            }

            void DrawCenteredText( Renderer& renderer, const std::string& text,
                                   const Rect& area, float pixelScale, Color color,
                                   FontWeight weight = FontWeight::Regular )
            {
                const float width =
                    renderer.MeasureText( text, pixelScale, weight );
                const float x = area.x + ( area.width - width ) * 0.5f;
                const float y = area.y +
                                ( area.height -
                                  renderer.TextHeight( pixelScale ) ) *
                                    0.5f;
                renderer.DrawText( text, x, y, pixelScale, color, NULL, weight );
            }

            // Rounded card: border color as a slightly larger rounded rect,
            // then the fill inside it.
            void DrawCardBox( Renderer& renderer, const Rect& rect, float radius,
                              Color fill, Color border, float thickness )
            {
                renderer.FillRoundedRect( rect, radius, border );
                Rect inner = { rect.x + thickness, rect.y + thickness,
                               rect.width - thickness * 2.0f,
                               rect.height - thickness * 2.0f };
                renderer.FillRoundedRect( inner, std::max( 0.0f, radius - thickness ),
                                          fill );
            }

            Color WithAlpha( Color color, float alpha )
            {
                color.a = static_cast< unsigned char >(
                    std::max( 0.0f, std::min( 1.0f, alpha ) ) * 255.0f );
                return color;
            }

            const char* SectionTitle( Section section )
            {
                switch( section )
                {
                case Section::Mods:     return Localization::FromSpanish( "Mods" );
                case Section::Hacks:    return Localization::FromSpanish( "Hacks" );
                case Section::Settings: return Localization::FromSpanish( "Ajustes" );
                case Section::About:    return Localization::FromSpanish( "Acerca de" );
                default:                return "";
                }
            }

            const char* SectionSubtitle( Section section )
            {
                switch( section )
                {
                case Section::Mods:     return Localization::FromSpanish( "Gestiona tus modificaciones" );
                case Section::Hacks:    return Localization::FromSpanish( "Funciones del launcher disponibles" );
                case Section::Settings: return Localization::FromSpanish( "Personaliza el Mod Loader" );
                case Section::About:    return Localization::FromSpanish( "Mobile Mod Loader" );
                default:                return "";
                }
            }

            void DrawSidebar( Renderer& renderer, const Model& model )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;
                const Rect& sidebar = layout.sidebar;
                const float transition = model.GetSidebarTransition();
                const int activeSection = static_cast< int >( model.GetSection() );

                renderer.FillRect( sidebar, kSidebar );
                renderer.FillRect(
                    Rect{ sidebar.Right() - 1.0f, 0.0f, 1.0f, sidebar.height },
                    kCardBorder );

                renderer.PushClip( sidebar );

                // Brand / version (fades out in compact mode).
                const float brandAlpha = std::max( 0.0f, 1.0f - transition * 2.2f );
                if( brandAlpha > 0.01f )
                {
                    const float titleScale = 2.3f * s;
                    renderer.DrawText(
                        Truncate( renderer, Localization::FromSpanish( "Loader" ),
                                  sidebar.width - 32.0f * s, titleScale,
                                  FontWeight::Bold ),
                        20.0f * s, 22.0f * s, titleScale,
                        WithAlpha( kText, brandAlpha ), &sidebar,
                        FontWeight::Bold );
                    renderer.DrawText(
                        std::string( "V" ) + GetVersion(), 20.0f * s,
                        22.0f * s + renderer.TextHeight( titleScale ) + 4.0f * s,
                        1.3f * s, WithAlpha( kSecondary, brandAlpha ),
                        &sidebar, FontWeight::Medium );
                }

                const char* labels[ 4 ] = { Localization::FromSpanish( "Mods" ), Localization::FromSpanish( "Hacks" ), Localization::FromSpanish( "Ajustes" ), Localization::FromSpanish( "Acerca de" ) };
                for( int i = 0; i < 4; ++i )
                {
                    const Rect item = layout.sectionItems[ i ];
                    const bool active = i == activeSection;
                    const Color itemFill = active ? kCard : kSidebar;
                    if( active )
                    {
                        Rect highlight = { item.x, item.y + 4.0f * s,
                                           item.width, item.height - 8.0f * s };
                        renderer.FillRoundedRect( highlight, 12.0f * s, itemFill );
                        renderer.FillRoundedRect(
                            Rect{ item.x - 4.0f * s, item.y + 12.0f * s,
                                  4.0f * s, item.height - 24.0f * s },
                            2.0f * s, kAccent );
                    }

                    const Color iconColor = active ? kAccent : kSecondary;
                    const Rect icon = layout.sectionIcons[ i ];
                    switch( i )
                    {
                    case 0:
                        renderer.DrawIconGrid( icon, iconColor );
                        break;
                    case 1:
                        renderer.DrawIconBolt( icon, iconColor );
                        break;
                    case 2:
                        renderer.DrawGear( icon, iconColor, itemFill );
                        break;
                    default:
                        renderer.DrawIconInfo( icon, iconColor, itemFill );
                        break;
                    }

                    const float labelAlpha =
                        std::max( 0.0f, 1.0f - transition * 1.6f );
                    if( labelAlpha > 0.01f )
                    {
                        const Rect label = layout.sectionLabels[ i ];
                        const std::string shown = Truncate(
                            renderer, labels[ i ], label.width, 1.5f * s,
                            FontWeight::Medium );
                        const float textY =
                            label.y + ( label.height -
                                        renderer.TextHeight( 1.5f * s ) ) *
                                           0.5f;
                        renderer.DrawText(
                            shown, label.x, textY, 1.5f * s,
                            WithAlpha( active ? kText : kSecondary, labelAlpha ),
                            &label, FontWeight::Medium );
                    }
                }
                renderer.PopClip();
            }

            void DrawHeader( Renderer& renderer, const Model& model )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;

                const std::string title = SectionTitle( model.GetSection() );
                const std::string subtitle =
                    SectionSubtitle( model.GetSection() );
                renderer.DrawText(
                    Truncate( renderer, title, layout.title.width, 2.6f * s,
                              FontWeight::Bold ),
                    layout.title.x, layout.title.y, 2.6f * s, kText,
                    &layout.title, FontWeight::Bold );
                renderer.DrawText(
                    Truncate( renderer, subtitle, layout.subtitle.width,
                              1.35f * s, FontWeight::Regular ),
                    layout.subtitle.x, layout.subtitle.y, 1.35f * s,
                    kSecondary, &layout.subtitle, FontWeight::Regular );

                const Rect play = layout.playButton;
                renderer.FillRoundedRect( play, 12.0f * s, kAccent );
                const Rect iconArea = { play.x + 18.0f * s, play.y + 10.0f * s,
                                        28.0f * s, play.height - 20.0f * s };
                renderer.DrawPlayIcon( iconArea, kBlack );
                Rect textArea = { iconArea.Right() + 6.0f * s, play.y,
                                  play.Right() - iconArea.Right() - 16.0f * s,
                                  play.height };
                DrawCenteredText( renderer, Localization::FromSpanish( "INICIAR JUEGO" ), textArea, 1.45f * s,
                                  kBlack, FontWeight::Bold );
            }

            std::string DisplaySettingValue( const SettingRowData& row )
            {
                if( row.type == "multiplechoice" )
                {
                    const int index = std::atoi( row.value.c_str() );
                    if( index >= 0 &&
                        static_cast< std::size_t >( index ) < row.options.size() )
                    {
                        return row.options[ static_cast< std::size_t >( index ) ];
                    }
                }
                return row.value;
            }

            bool IsSettingOn( const std::string& value )
            {
                const std::string lower = PathUtils::ToLowerAscii( value );
                return !lower.empty() && lower != "0" && lower != "false";
            }

            std::string TrimSpaces( const std::string& text )
            {
                std::size_t start = 0;
                while( start < text.size() &&
                       ( text[ start ] == ' ' || text[ start ] == '\t' ||
                         text[ start ] == '\r' || text[ start ] == '\n' ) )
                {
                    ++start;
                }
                std::size_t end = text.size();
                while( end > start &&
                       ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                         text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
                {
                    --end;
                }
                return text.substr( start, end - start );
            }

            void BuildSettingRows( const ModInfo& info,
                                   std::vector< SettingRowData >& rows )
            {
                rows.clear();
                ModConfiguration& configuration = ModConfiguration::GetInstance();
                for( std::size_t i = 0; i < info.metadata.settings.size(); ++i )
                {
                    const ModSettingDefinition& definition =
                        info.metadata.settings[ i ];
                    SettingRowData row;
                    row.name = definition.name;
                    row.title = definition.title.empty() ? definition.name
                                                         : definition.title;
                    row.type = PathUtils::ToLowerAscii( definition.type );
                    row.options = definition.options;
                    if( !configuration.GetValue( info.fileName, definition.name,
                                                 row.value ) )
                    {
                        if( !definition.ResolveDefault( row.value ) )
                        {
                            row.value.clear();
                        }
                    }
                    row.editable = definition.IsEditable();
                    if( row.type == "number" )
                    {
                        row.minimumValue = definition.hasMinimum
                            ? definition.minimumValue : -1000000.0f;
                        row.maximumValue = definition.hasMaximum
                            ? definition.maximumValue : 1000000.0f;
                        if( row.minimumValue > row.maximumValue )
                        {
                            std::swap( row.minimumValue, row.maximumValue );
                        }
                        row.integerOnly = definition.integerOnly;
                        float parsed = 0.0f;
                        if( HackSettings::ParseFloat(
                                TrimSpaces( row.value ), row.minimumValue,
                                row.maximumValue, parsed ) )
                        {
                            row.value = HackSettings::FormatFloat( parsed );
                        }
                    }
                    rows.push_back( row );
                }
                if( rows.empty() )
                {
                    SettingRowData row;
                    row.title = Localization::FromSpanish( "ESTE MOD NO TIENE AJUSTES DISPONIBLES." );
                    row.type = "label";
                    row.editable = false;
                    rows.push_back( row );
                }
            }

            bool AdvanceSettingRow( SettingRowData& row )
            {
                if( !row.editable )
                {
                    return false;
                }
                if( row.type == "tickbox" )
                {
                    row.value = IsSettingOn( row.value ) ? "false" : "true";
                    return true;
                }
                if( row.type == "multiplechoice" && !row.options.empty() )
                {
                    int index = std::atoi( row.value.c_str() );
                    index = index < 0 ? 0
                                      : ( index + 1 ) %
                                          static_cast< int >( row.options.size() );
                    char buffer[ 16 ];
                    std::snprintf( buffer, sizeof( buffer ), "%d", index );
                    row.value = buffer;
                    return true;
                }
                return false;
            }

            std::string StoredSettingValue( const SettingRowData& row )
            {
                if( row.type == "multiplechoice" &&
                    !row.optionValues.empty() )
                {
                    const int index = std::atoi( row.value.c_str() );
                    if( index >= 0 &&
                        static_cast< std::size_t >( index ) <
                            row.optionValues.size() )
                    {
                        return row.optionValues[
                            static_cast< std::size_t >( index ) ];
                    }
                }
                return row.value;
            }

            void ActivateSettingRow( const std::string& modFileName,
                                     SettingRowData& row )
            {
                if( !AdvanceSettingRow( row ) )
                {
                    return;
                }
                ModConfiguration& configuration = ModConfiguration::GetInstance();
                if( configuration.SetValue( modFileName, row.name, row.value ) )
                {
                    configuration.Save();
                }
            }

            void BuildHackOptionRows( const ModManager& mods, const HackRow& hack,
                                      std::vector< SettingRowData >& rows )
            {
                rows.clear();
                const std::vector< HackOptionDefinition > definitions =
                    GetHackOptionDefinitions( hack.id );
                for( std::size_t i = 0; i < definitions.size(); ++i )
                {
                    const HackOptionDefinition& definition = definitions[ i ];
                    SettingRowData row;
                    row.name = definition.key;
                    row.title = definition.title.empty() ? definition.key
                                                         : definition.title;
                    row.editable = true;
                    std::string raw;
                    const bool stored = mods.GetBuiltinHackOption(
                        hack.id, definition.key, raw );
                    if( definition.type == HackOptionType::Toggle )
                    {
                        row.type = "tickbox";
                        const bool on = IsSettingOn(
                            stored ? raw : definition.defaultValue );
                        row.value = on ? "true" : "false";
                    }
                    else if( definition.type == HackOptionType::Number )
                    {
                        row.type = "number";
                        row.minimumValue = definition.minimumValue;
                        row.maximumValue = definition.maximumValue;
                        const std::string rawCurrent =
                            stored && !raw.empty() ? raw
                                                   : definition.defaultValue;
                        float parsed = 0.0f;
                        if( HackSettings::ParseFloat(
                                TrimSpaces( rawCurrent ), row.minimumValue,
                                row.maximumValue, parsed ) )
                        {
                            row.value = HackSettings::FormatFloat( parsed );
                        }
                        else
                        {
                            float fallback = 0.0f;
                            if( HackSettings::ParseFloat(
                                    TrimSpaces( definition.defaultValue ),
                                    row.minimumValue, row.maximumValue,
                                    fallback ) )
                            {
                                row.value = HackSettings::FormatFloat( fallback );
                            }
                            else
                            {
                                row.value = definition.defaultValue;
                            }
                        }
                    }
                    else
                    {
                        row.type = "multiplechoice";
                        row.options = definition.optionLabels;
                        row.optionValues = definition.optionValues;
                        const std::string current =
                            stored && !raw.empty() ? raw
                                                   : definition.defaultValue;
                        const std::string lowerCurrent =
                            PathUtils::ToLowerAscii( current );
                        std::size_t index = row.optionValues.size();
                        for( std::size_t v = 0;
                             v < row.optionValues.size(); ++v )
                        {
                            if( PathUtils::ToLowerAscii(
                                    row.optionValues[ v ] ) ==
                                lowerCurrent )
                            {
                                index = v;
                                break;
                            }
                        }
                        if( index >= row.optionValues.size() )
                        {
                            // Preserve a custom value written directly in
                            // ModLoader.ini instead of silently replacing it.
                            row.options.push_back( current );
                            row.optionValues.push_back( current );
                            index = row.optionValues.size() - 1;
                        }
                        char buffer[ 16 ];
                        std::snprintf( buffer, sizeof( buffer ), "%d",
                                       static_cast< int >( index ) );
                        row.value = buffer;
                    }
                    rows.push_back( row );
                }
                if( rows.empty() )
                {
                    SettingRowData row;
                    row.title = Localization::FromSpanish( "ESTE HACK NO TIENE OPCIONES DISPONIBLES." );
                    row.type = "label";
                    row.editable = false;
                    rows.push_back( row );
                }
            }

            void ActivateHackOptionRow( ModManager& mods,
                                        const std::string& hackId,
                                        SettingRowData& row )
            {
                const std::string previous = row.value;
                if( !AdvanceSettingRow( row ) )
                {
                    return;
                }
                const std::string stored = StoredSettingValue( row );
                if( !mods.SetBuiltinHackOption( hackId, row.name, stored ) )
                {
                    row.value = previous;
                    Log::Error(
                        "[MobileModLoader] Could not save hack option '%s.%s'",
                        hackId.c_str(), row.name.c_str() );
                }
            }

            Color CompatibilityToneColor( CompatibilityTone tone )
            {
                switch( tone )
                {
                case CompatibilityTone::Error:        return kError;
                case CompatibilityTone::Warning:      return kWarning;
                case CompatibilityTone::Undetermined: return kUndetermined;
                case CompatibilityTone::Coexisting:   return kOk;
                case CompatibilityTone::Replacement:  return kReplacement;
                case CompatibilityTone::Mergeable:    return kMergeable;
                case CompatibilityTone::Info:         return kGear;
                case CompatibilityTone::Neutral:
                default:                              return kMuted;
                }
            }

            void DrawModCard( Renderer& renderer, const Model& model,
                              const ModInfo& info, const Rect& itemRect )
            {
                const float s = model.GetLayout().scale;
                Rect card = { itemRect.x + 2.0f * s, itemRect.y,
                              itemRect.width - 4.0f * s, itemRect.height };
                DrawCardBox( renderer, card, 12.0f * s, kCard, kCardBorder,
                             1.2f * s );

                const float pad = 14.0f * s;
                const float titleScale = 1.9f * s;
                const float metaScale = 1.35f * s;
                const float bodyScale = 1.35f * s;
                const float controlReserve =
                    ( model.IsModDependencyButtonVisible() ? 236.0f : 180.0f ) * s;
                const float textX = card.x + pad;
                const float textWidth =
                    card.width - pad * 2.0f - controlReserve;

                const std::string title =
                    info.valid ? ( info.metadata.name.empty()
                                       ? info.fileName
                                       : info.metadata.name )
                               : info.fileName;
                float y = card.y + 10.0f * s;
                renderer.DrawText(
                    Truncate( renderer, title, textWidth, titleScale,
                              FontWeight::SemiBold ),
                    textX, y, titleScale, kText, &card, FontWeight::SemiBold );
                y += renderer.TextHeight( titleScale ) + 4.0f * s;

                std::string meta;
                Color metaColor = kSecondary;
                if( info.valid )
                {
                    if( !info.metadata.author.empty() )
                    {
                        meta = Localization::FromSpanish( "POR " ) +
                               TruncateByCharacters( info.metadata.author,
                                                     kMaxCardTextCharacters );
                    }
                    if( !info.metadata.version.empty() )
                    {
                        if( !meta.empty() )
                        {
                            meta += "  ";
                        }
                        meta += "V" + info.metadata.version;
                    }
                    if( !meta.empty() )
                    {
                        meta += "  ·  ";
                    }
                    meta += info.enabled ? Localization::FromSpanish( "HABILITADO" ) : Localization::FromSpanish( "DESHABILITADO" );
                    metaColor = info.enabled ? kOk : kSecondary;
                }
                else
                {
                    meta = info.fileName + Localization::FromSpanish( "  ·  ERROR" );
                    metaColor = kError;
                }
                const std::string metaShown =
                    Truncate( renderer, meta, textWidth, metaScale,
                              FontWeight::Medium );
                renderer.DrawText( metaShown, textX, y, metaScale, metaColor,
                                   &card, FontWeight::Medium );
                y += renderer.TextHeight( metaScale ) + 3.0f * s;

                const std::string body = info.valid
                    ? ( info.metadata.description.empty()
                            ? Localization::FromSpanish( "SIN DESCRIPCION." )
                            : TruncateByCharacters( info.metadata.description,
                                                    kMaxCardTextCharacters ) )
                    : info.error;
                std::vector< std::string > lines = WrapText(
                    body, textWidth, 2,
                    [ &renderer, bodyScale ]( const std::string& text ) {
                        return renderer.MeasureText( text, bodyScale );
                    } );
                for( std::size_t i = 0; i < 2 && i < lines.size(); ++i )
                {
                    const Color color = info.valid ? kMuted : kError;
                    renderer.DrawText(
                        Truncate( renderer, lines[ i ], textWidth,
                                      bodyScale, FontWeight::Regular ),
                        textX, y, bodyScale, color, &card,
                        FontWeight::Regular );
                    y += renderer.TextHeight( bodyScale ) + 1.0f * s;
                }
            }

            void DrawModCardAt( Renderer& renderer, const Model& model,
                                const ModInfo& info, const Rect& itemRect,
                                unsigned int index, bool settingsAvailable,
                                const CompatibilityViewModel& compat,
                                bool hasReport )
            {
                DrawModCard( renderer, model, info, itemRect );
                const float s = model.GetLayout().scale;

                if( model.IsModDependencyButtonVisible() )
                {
                    const Rect diagnosticHit =
                        model.GetItemDiagnosticRect( index );
                    const CompatibilityModStatus status =
                        hasReport ? compat.GetModStatus( info.fileName )
                                  : CompatibilityModStatus();
                    const Color diagTone = status.known
                        ? CompatibilityToneColor( status.tone ) : kMuted;
                    DrawCardBox( renderer, diagnosticHit, 10.0f * s, kCard,
                                 status.known ? diagTone : kCardBorder,
                                 1.2f * s );
                    const char* diagSymbol = status.known
                        ? CompatibilityViewModel::ToneSymbol( status.tone )
                        : "i";
                    DrawCenteredText( renderer, diagSymbol, diagnosticHit,
                                      1.35f * s,
                                      status.known ? diagTone : kMuted,
                                      FontWeight::Bold );
                }

                const Rect gearHit = model.GetItemGearRect( index );
                const bool hasSettings =
                    info.valid && !info.metadata.settings.empty();
                const bool gearEnabled = hasSettings && settingsAvailable;
                renderer.DrawGear( gearHit,
                                   gearEnabled ? kGear : kGearDisabled, kCard );

                const Rect switchHit = model.GetItemSwitchRect( index );
                // Instant visual state, matching the Hacks tab switches.
                renderer.DrawSwitch( switchHit, info.enabled,
                                     info.valid && settingsAvailable, kAccent,
                                     kSwitchOff, kKnob,
                                     info.enabled ? 1.0f : 0.0f );
            }

            void DrawModsSection( Renderer& renderer, const Model& model,
                                  const ModManager& mods,
                                  const ModListModel& list,
                                  bool settingsAvailable,
                                  const VfsStatusState& vfsStatus,
                                  const CompatibilityViewModel& compat )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;

                Rect labelArea = {
                    layout.content.x + 16.0f * s,
                    layout.content.y + 12.0f * s,
                    std::max( 0.0f, layout.refreshButton.x -
                                        layout.content.x - 28.0f * s ),
                    renderer.TextHeight( 1.8f * s )
                };
                renderer.DrawText( Localization::FromSpanish( "MODS INSTALADOS" ), labelArea.x,
                                   labelArea.y, 1.8f * s, kText,
                                   &layout.content, FontWeight::Bold );

                char summary[ 96 ];
                std::snprintf( summary, sizeof( summary ),
                               Localization::FromSpanish( "%u HABILITADOS  ·  %u ERRORES" ),
                               list.GetEnabledCount(), list.GetErrorCount() );
                renderer.DrawText(
                    summary, labelArea.x,
                    labelArea.y + renderer.TextHeight( 1.8f * s ) +
                        3.0f * s,
                    1.25f * s, kSecondary, &layout.content );

                renderer.FillRoundedRect( layout.refreshButton, 10.0f * s,
                                          kCard );
                renderer.DrawText(
                    Localization::FromSpanish( "ACTUALIZAR" ),
                    layout.refreshButton.x +
                        ( layout.refreshButton.width -
                          renderer.MeasureText( Localization::FromSpanish( "ACTUALIZAR" ), 1.4f * s,
                                                 FontWeight::Medium ) ) *
                            0.5f,
                    layout.refreshButton.y +
                        ( layout.refreshButton.height -
                          renderer.TextHeight( 1.4f * s ) ) *
                            0.5f,
                    1.4f * s, kAccent, &layout.refreshButton,
                    FontWeight::Medium );

                for( int i = 0; i < 2; ++i )
                {
                    const Rect chip = layout.filterChips[ i ];
                    const bool selected =
                        static_cast< int >( list.GetFilter() ) == i;
                    DrawCardBox( renderer, chip, 10.0f * s,
                                 selected ? kAccent : kCard,
                                 selected ? kAccent : kCardBorder,
                                 1.0f * s );
                    DrawCenteredText(
                        renderer,
                        Truncate( renderer,
                                  ModListModel::FilterLabel(
                                      static_cast< Filter >( i ) ),
                                  chip.width - 8.0f * s, 1.3f * s,
                                  FontWeight::Medium ),
                        chip, 1.3f * s,
                        selected ? kBlack : kSecondary, FontWeight::Medium );
                }
                DrawCardBox( renderer, layout.sortButton, 10.0f * s, kCard,
                             kCardBorder, 1.0f * s );
                DrawCenteredText(
                    renderer,
                    Truncate(
                        renderer,
                        std::string( Localization::FromSpanish( "ORDEN: " ) ) +
                            ModListModel::SortLabel( list.GetSort() ),
                        layout.sortButton.width - 8.0f * s, 1.3f * s,
                        FontWeight::Medium ),
                    layout.sortButton, 1.3f * s, kSecondary,
                    FontWeight::Medium );

                const std::vector< const ModInfo* >& visible =
                    list.GetVisible();
                if( visible.empty() )
                {
                    const Rect area = layout.listArea;
                    std::vector< std::string > lines;
                    if( mods.GetModsDirectory().empty() )
                    {
                        lines.push_back( Localization::FromSpanish( "CARPETA MODS NO CONFIGURADA" ) );
                        lines.push_back(
                            Localization::FromSpanish( "NO SE PUDO DETERMINAR LA RUTA DEL JUEGO." ) );
                    }
                    else if( !mods.GetLastError().empty() )
                    {
                        lines.push_back( Localization::FromSpanish( "NO SE PUDO LEER LA CARPETA MODS" ) );
                    }
                    else
                    {
                        lines.push_back( Localization::FromSpanish( "NO HAY MODS PARA ESTE FILTRO" ) );
                        lines.push_back(
                            Localization::FromSpanish( "CAMBIA EL FILTRO PARA VER OTROS MODS." ) );
                    }
                    float y = area.y + area.height * 0.5f -
                              static_cast< float >( lines.size() ) *
                                  ( renderer.TextHeight( 1.5f * s ) +
                                    10.0f * s ) *
                                  0.5f;
                    for( std::size_t i = 0; i < lines.size(); ++i )
                    {
                        Rect lineArea = { area.x + 16.0f * s, y,
                                          area.width - 32.0f * s,
                                          renderer.TextHeight( 1.5f * s ) };
                        DrawCenteredText(
                            renderer,
                            Truncate( renderer, lines[ i ],
                                      lineArea.width, 1.5f * s,
                                      i == 0 ? FontWeight::SemiBold
                                             : FontWeight::Regular ),
                            lineArea, 1.5f * s,
                            i == 0 ? kSecondary : kMuted,
                            i == 0 ? FontWeight::SemiBold
                                   : FontWeight::Regular );
                        y += renderer.TextHeight( 1.5f * s ) + 10.0f * s;
                    }
                }
                else
                {
                    renderer.PushClip( layout.listArea );
                    for( std::size_t i = 0; i < visible.size(); ++i )
                    {
                        const Rect itemRect =
                            model.GetItemRect(
                                static_cast< unsigned int >( i ) );
                        if( itemRect.Bottom() < layout.listArea.y )
                        {
                            continue;
                        }
                        if( itemRect.y > layout.listArea.Bottom() )
                        {
                            break;
                        }
                        DrawModCardAt( renderer, model, *visible[ i ], itemRect,
                                       static_cast< unsigned int >( i ),
                                       settingsAvailable, compat,
                                       compat.HasReport() );
                    }

                    const float maxScroll = model.GetMaxScroll();
                    if( maxScroll > 0.0f )
                    {
                        const float trackHeight = layout.listArea.height;
                        const float contentHeight =
                            static_cast< float >( visible.size() ) *
                                ( layout.itemHeight + layout.itemGap ) -
                            layout.itemGap;
                        const float thumbHeight = std::max(
                            24.0f * s,
                            trackHeight * trackHeight / contentHeight );
                        const float thumbY =
                            layout.listArea.y +
                            ( model.GetScrollOffset() / maxScroll ) *
                                ( trackHeight - thumbHeight );
                        renderer.FillRoundedRect(
                            Rect{ layout.listArea.Right() - 5.0f * s, thumbY,
                                  3.0f * s, thumbHeight },
                            1.5f * s, kAccent );
                    }
                    renderer.PopClip();
                }

                if( !settingsAvailable )
                {
                    Rect warning = {
                        layout.content.x + 14.0f * s,
                        layout.content.Bottom() - 30.0f * s,
                        layout.content.width - 28.0f * s,
                        renderer.TextHeight( 1.2f * s )
                    };
                    renderer.DrawText(
                        Truncate( renderer,
                                  Localization::FromSpanish( "SIN ALMACENAMIENTO PARA GUARDAR PREFERENCIAS" ),
                                  warning.width, 1.2f * s,
                                  FontWeight::Medium ),
                        warning.x, warning.y, 1.2f * s, kError,
                        &layout.content, FontWeight::Medium );
                }
                const std::string vfsText = VfsStatusText( vfsStatus );
                if( !vfsText.empty() )
                {
                    Rect status = {
                        layout.content.x + 14.0f * s,
                        layout.content.Bottom() - 16.0f * s,
                        layout.content.width - 28.0f * s,
                        renderer.TextHeight( 1.2f * s )
                    };
                    const Color statusColor =
                        VfsStatusColor( vfsStatus.tone );
                    renderer.DrawText(
                        Truncate( renderer, vfsText, status.width, 1.2f * s,
                                  FontWeight::Medium ),
                        status.x, status.y, 1.2f * s, statusColor,
                        &layout.content, FontWeight::Medium );
                }
            }

            Color HackStatusColor( const HackRow& row )
            {
                switch( row.status )
                {
                case CapabilityStatus::Supported:
                case CapabilityStatus::Partial:
                    return row.active ? kOk : kSecondary;
                case CapabilityStatus::Unsupported:
                    return kError;
                case CapabilityStatus::NotApplicable:
                default:
                    return kMuted;
                }
            }

            std::vector< unsigned int > BuildGroupStarts(
                const HackListModel& hacks )
            {
                std::vector< unsigned int > starts;
                const std::vector< HackRow >& rows = hacks.GetRows();
                std::string lastCategory;
                for( std::size_t i = 0; i < rows.size(); ++i )
                {
                    if( i == 0 || rows[ i ].category != lastCategory )
                    {
                        starts.push_back(
                            static_cast< unsigned int >( i ) );
                        lastCategory = rows[ i ].category;
                    }
                }
                return starts;
            }

            void ApplyModListLayout( Model& model, const ModListModel& list )
            {
                model.SetListGroups( std::vector< unsigned int >() );
                model.SetItemCount( static_cast< unsigned int >
                                        ( list.GetVisible().size() ) );
            }

            void ApplyHackListLayout( Model& model, const HackListModel& hacks )
            {
                model.SetItemCount( hacks.GetCount() );
                model.SetListGroups( BuildGroupStarts( hacks ) );
            }

            // When a mod is activated, any built-in hack it directly or
            // transitively requires (RequiredHack) is turned on, matching the
            // launcher's dependency behaviour. OptionalHack keeps its own
            // fallback/default so the user can still toggle it off explicitly.
            void AutoEnableRequiredBuiltinHacks( ModManager& mods,
                                                 const ModInfo& info )
            {
                const HackRegistry& registry = HackRegistry::GetInstance();
                const HackResolution resolution =
                    registry.Resolve( info.capabilities.requiredHacks );
                for( std::size_t i = 0;
                     i < resolution.requirements.size(); ++i )
                {
                    const HackRegistry::Entry* entry =
                        registry.Find( resolution.requirements[ i ].id );
                    if( entry == NULL || !entry->builtin ||
                        entry->status == CapabilityStatus::Unsupported ||
                        entry->status == CapabilityStatus::NotApplicable )
                    {
                        continue;
                    }
                    if( !mods.IsBuiltinHackEnabled(
                            entry->id, entry->enabledByDefault ) )
                    {
                        mods.SetBuiltinHackEnabled( entry->id, true );
                    }
                }
            }

            void DrawHackCategoryHeader( Renderer& renderer, const Model& model,
                                         const Rect& headerRect,
                                         const std::string& category )
            {
                const Layout& layout = model.GetLayout();
                if( headerRect.Bottom() < layout.listArea.y ||
                    headerRect.y > layout.listArea.Bottom() )
                {
                    return;
                }
                const float s = layout.scale;
                const float titleScale = 1.55f * s;
                Rect marker = { headerRect.x + 6.0f * s,
                                headerRect.y +
                                    ( headerRect.height -
                                      renderer.TextHeight( titleScale ) ) *
                                        0.5f,
                                4.0f * s,
                                renderer.TextHeight( titleScale ) };
                renderer.FillRoundedRect( marker, 2.0f * s, kAccent );
                const float textX = headerRect.x + 16.0f * s;
                const float textY =
                    headerRect.y +
                    ( headerRect.height -
                      renderer.TextHeight( titleScale ) ) *
                        0.5f;
                renderer.DrawText(
                    Truncate( renderer, category,
                              headerRect.width - 24.0f * s, titleScale,
                              FontWeight::SemiBold ),
                    textX, textY, titleScale, kAccent, &headerRect,
                    FontWeight::SemiBold );
                renderer.FillRect(
                    Rect{ headerRect.x + 16.0f * s,
                          headerRect.Bottom() - 1.0f,
                          headerRect.width - 32.0f * s, 1.0f },
                    kCardBorder );
            }

            void DrawHacksSection( Renderer& renderer, const Model& model,
                                   const HackListModel& hacks,
                                   bool settingsAvailable )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;
                const std::vector< HackRow >& rows = hacks.GetRows();
                unsigned int groupIndex = 0;
                std::string lastCategory;

                renderer.PushClip( layout.listArea );
                for( std::size_t i = 0; i < rows.size(); ++i )
                {
                    const HackRow& row = rows[ i ];
                    if( i == 0 || row.category != lastCategory )
                    {
                        lastCategory = row.category;
                        DrawHackCategoryHeader(
                            renderer, model,
                            model.GetGroupHeaderRect( groupIndex++ ),
                            row.category );
                    }

                    const Rect itemRect =
                        model.GetItemRect( static_cast< unsigned int >( i ) );
                    if( itemRect.Bottom() < layout.listArea.y )
                    {
                        continue;
                    }
                    if( itemRect.y > layout.listArea.Bottom() )
                    {
                        break;
                    }
                    Rect card = { itemRect.x + 2.0f * s, itemRect.y,
                                  itemRect.width - 4.0f * s, itemRect.height };
                    DrawCardBox( renderer, card, 12.0f * s, kCard, kCardBorder,
                                 1.2f * s );
                    const float pad = 16.0f * s;
                    const float titleScale = 1.9f * s;
                    const float metaScale = 1.35f * s;
                    const float bodyScale = 1.35f * s;
                    const float controlReserve = 180.0f * s;
                    const float textX = card.x + pad;
                    const float textWidth =
                        card.width - pad * 2.0f - controlReserve;

                    float y = card.y + 10.0f * s;
                    renderer.DrawText(
                        Truncate( renderer, row.title, textWidth, titleScale,
                                  FontWeight::SemiBold ),
                        textX, y, titleScale, kText, &card,
                        FontWeight::SemiBold );
                    y += renderer.TextHeight( titleScale ) + 3.0f * s;

                    std::string statusLine = row.statusLabel;
                    if( !row.activatedBy.empty() )
                    {
                        statusLine += "  ·  " + row.activatedBy;
                    }
                    renderer.DrawText(
                        Truncate( renderer, statusLine, textWidth, metaScale,
                                  FontWeight::Medium ),
                        textX, y, metaScale, HackStatusColor( row ), &card,
                        FontWeight::Medium );
                    y += renderer.TextHeight( metaScale ) + 2.0f * s;

                    const std::vector< std::string > lines = WrapText(
                        row.description, textWidth, 2,
                        [ &renderer, bodyScale ]( const std::string& text ) {
                            return renderer.MeasureText( text, bodyScale );
                        } );
                    for( std::size_t l = 0; l < lines.size(); ++l )
                    {
                        renderer.DrawText( lines[ l ], textX, y, bodyScale,
                                           kMuted, &card,
                                           FontWeight::Regular );
                        y += renderer.TextHeight( bodyScale ) +
                             1.0f * s;
                    }

                    // Gear button matching the Mods tab: unlocked when this
                    // hack exposes options, dimmed otherwise (no extra badge).
                    const Rect gearHit =
                        model.GetItemGearRect( static_cast< unsigned int >( i ) );
                    const bool gearEnabled =
                        row.hasOptions && settingsAvailable;
                    renderer.DrawGear( gearHit,
                                       gearEnabled ? kGear : kGearDisabled,
                                       kCard );

                    // Read-only switch reflecting the derived state.
                    const Rect toggleHit =
                        model.GetItemSwitchRect(
                            static_cast< unsigned int >( i ) );
                    const bool switchEnabled = row.canToggle ||
                        row.status == CapabilityStatus::Supported;
                    renderer.DrawSwitch(
                        toggleHit, row.switchOn, switchEnabled, kAccent,
                        kSwitchOff, kKnob, row.switchOn ? 1.0f : 0.0f );
                }
                renderer.PopClip();

                if( !rows.empty() )
                {
                    const float maxScroll = model.GetMaxScroll();
                    if( maxScroll > 0.0f )
                    {
                        const float trackHeight = layout.listArea.height;
                        const float contentHeight =
                            std::max( layout.itemHeight,
                                      model.GetListContentHeight() );
                        const float thumbHeight = std::max(
                            24.0f * s,
                            trackHeight * trackHeight / contentHeight );
                        const float thumbY =
                            layout.listArea.y +
                            ( model.GetScrollOffset() / maxScroll ) *
                                ( trackHeight - thumbHeight );
                        renderer.FillRoundedRect(
                            Rect{ layout.listArea.Right() - 5.0f * s, thumbY,
                                  3.0f * s, thumbHeight },
                            1.5f * s, kAccent );
                    }
                }
            }

            void DrawSettingsSection( Renderer& renderer, const Model& model,
                                      const ModManager& mods,
                                      bool settingsAvailable )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;
                const Rect card = layout.settingsCard;
                DrawCardBox( renderer, card, 14.0f * s, kCard, kCardBorder,
                             1.2f * s );

                const float rowHeight = card.height / 6.0f;
                const float pad = 18.0f * s;
                for( int i = 0; i < 6; ++i )
                {
                    if( i > 0 )
                    {
                        renderer.FillRect(
                            Rect{ card.x + pad, card.y +
                                      static_cast< float >( i ) * rowHeight,
                                  card.width - pad * 2.0f, 1.0f },
                            kCardBorder );
                    }
                }

                const float titleScale = 1.7f * s;
                const float descScale = 1.35f * s;
                const char* titles[ 6 ] = {
                    Localization::FromSpanish( "Panel lateral compacto" ),
                    Localization::FromSpanish( "Boton de dependencias" ),
                    Localization::FromSpanish( "Carpeta de mods" ),
                    Localization::FromSpanish( "Archivo de preferencias" ),
                    Localization::FromSpanish( "Ajustes por mod" ),
                    Localization::FromSpanish( "Idioma" )
                };
                const std::string paths[ 6 ] = {
                    Localization::FromSpanish( "Muestra solo los iconos y deja mas espacio a la lista." ),
                    Localization::FromSpanish( "Muestra el boton de dependencias, hacks y conflictos en cada mod." ),
                    mods.GetModsDirectory().empty()
                        ? std::string( Localization::FromSpanish( "NO CONFIGURADA" ) )
                        : mods.GetModsDirectory(),
                    mods.GetModSettingsPath().empty()
                        ? std::string( Localization::FromSpanish( "SIN ALMACENAMIENTO" ) )
                        : mods.GetModSettingsPath(),
                    ModConfiguration::GetInstance().GetPath().empty()
                        ? std::string( Localization::FromSpanish( "SIN ALMACENAMIENTO" ) )
                        : ModConfiguration::GetInstance().GetPath(),
                    Localization::FromSpanish( "Cambia el idioma de la interfaz del Mod Loader." )
                };

                for( int i = 0; i < 6; ++i )
                {
                    const float rowY =
                        card.y + static_cast< float >( i ) * rowHeight;
                    const float textY =
                        rowY + ( rowHeight -
                                 renderer.TextHeight( titleScale ) -
                                 renderer.TextHeight( descScale ) - 3.0f * s ) *
                                   0.5f;
                    renderer.DrawText(
                        titles[ i ], card.x + pad, textY, titleScale, kText,
                        &card, FontWeight::Medium );
                    const float valueWidth =
                        i < 2 ? card.width - pad * 2.0f -
                                    layout.switchHitWidth - 12.0f * s
                              : ( i == 5 ? card.width - pad * 2.0f -
                                               layout.languageChoice.width -
                                               12.0f * s
                                         : card.width - pad * 2.0f );
                    renderer.DrawText(
                        Truncate( renderer, paths[ i ], valueWidth, descScale,
                                  FontWeight::Regular ),
                        card.x + pad,
                        textY + renderer.TextHeight( titleScale ) + 3.0f * s,
                        descScale, kSecondary, &card, FontWeight::Regular );
                }

                DrawCardBox( renderer, layout.languageChoice, 8.0f * s,
                             kCard, kCardBorder, 1.2f * s );
                DrawCenteredText(
                    renderer,
                    Localization::LanguageDisplayName(
                        Localization::GetLanguage() ),
                    layout.languageChoice, 1.45f * s, kAccent,
                    FontWeight::SemiBold );

                const bool compact = model.IsSidebarCompact();
                renderer.DrawSwitch(
                    layout.compactToggle, compact, settingsAvailable, kAccent,
                    kSwitchOff, kKnob, compact ? 1.0f : 0.0f );

                const bool showDependencyButton =
                    model.IsModDependencyButtonVisible();
                renderer.DrawSwitch(
                    layout.modDependencyToggle, showDependencyButton,
                    settingsAvailable, kAccent, kSwitchOff, kKnob,
                    showDependencyButton ? 1.0f : 0.0f );

                if( !settingsAvailable )
                {
                    Rect warning = {
                        layout.content.x + 14.0f * s,
                        layout.content.Bottom() - 20.0f * s,
                        layout.content.width - 28.0f * s,
                        renderer.TextHeight( 1.2f * s )
                    };
                    renderer.DrawText(
                        Truncate( renderer,
                                  Localization::FromSpanish( "SIN ALMACENAMIENTO PARA GUARDAR LA PREFERENCIA" ),
                                  warning.width, 1.2f * s,
                                  FontWeight::Medium ),
                        warning.x, warning.y, 1.2f * s, kError,
                        &layout.content, FontWeight::Medium );
                }
            }

            void DrawAboutSection( Renderer& renderer, const Model& model )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;
                const Rect card = layout.aboutCard;
                DrawCardBox( renderer, card, 14.0f * s, kCard, kCardBorder,
                             1.2f * s );

                const char* labels[ 3 ] = { Localization::FromSpanish( "Version" ), Localization::FromSpanish( "Hecho por" ), Localization::FromSpanish( "Juego" ) };
                const std::string values[ 3 ] = {
                    std::string( "v" ) + GetVersion(),
                    "whyhuron",
                    "The Simpsons: Hit & Run (Android)"
                };
                const float labelScale = 1.5f * s;
                const float valueScale = 1.5f * s;

                for( int i = 0; i < 3; ++i )
                {
                    const Rect row = layout.aboutRows[ i ];
                    if( i > 0 )
                    {
                        renderer.FillRect(
                            Rect{ card.x + 18.0f * s, row.y,
                                  card.width - 36.0f * s, 1.0f },
                            kCardBorder );
                    }
                    const float y =
                        row.y + ( row.height -
                                  renderer.TextHeight( labelScale ) ) *
                                    0.5f;
                    renderer.DrawText( labels[ i ], card.x + 18.0f * s, y,
                                       labelScale, kSecondary, &card,
                                       FontWeight::Regular );
                    const std::string shown = Truncate(
                        renderer, values[ i ],
                        row.width - 36.0f * s, valueScale,
                        FontWeight::Medium );
                    const float width = renderer.MeasureText(
                        shown, valueScale, FontWeight::Medium );
                    renderer.DrawText(
                        shown, row.Right() - 18.0f * s - width, y,
                        valueScale, i == 1 ? kAccent : kText, &card,
                        FontWeight::Medium );
                }

                const Rect licRow = layout.aboutLicensesButton;
                renderer.FillRect(
                    Rect{ card.x + 18.0f * s, licRow.y,
                          card.width - 36.0f * s, 1.0f },
                    kCardBorder );
                const float licScale = 1.5f * s;
                renderer.DrawText(
                    Localization::FromSpanish( "Licencias y creditos" ), card.x + 18.0f * s,
                    licRow.y +
                        ( licRow.height -
                          renderer.TextHeight( licScale ) ) *
                            0.5f,
                    licScale, kSecondary, &card, FontWeight::Regular );
                Rect chevron = {
                    licRow.Right() - 18.0f * s - 18.0f * s,
                    licRow.y + ( licRow.height - 18.0f * s ) * 0.5f,
                    18.0f * s, 18.0f * s
                };
                renderer.DrawChevron( chevron,
                                      !model.IsAboutLicensesExpanded(),
                                      kSecondary );

                if( model.IsAboutLicensesExpanded() )
                {
                    const Rect area = layout.aboutLicensesArea;
                    const float bodyScale = 1.4f * s;
                    const char* credits[] = {
                        Localization::FromSpanish( "The Simpsons: Hit & Run pertenece a sus titulares; este port comunitario no esta afiliado a ellos." ),
                        Localization::FromSpanish( "Basado en Lucas' Simpsons Hit & Run Mod Launcher, desarrollado originalmente por Donut Team y Lucas Cardellini." )
                    };
                    float y = area.y + 8.0f * s;
                    for( std::size_t i = 0;
                         i < sizeof( credits ) / sizeof( credits[ 0 ] );
                         ++i )
                    {
                        const std::vector< std::string > lines = WrapText(
                                                            credits[ i ], area.width - 36.0f * s, 2,
                            [ &renderer, bodyScale ](
                                const std::string& text ) {
                                return renderer.MeasureText( text, bodyScale );
                            } );
                        for( std::size_t l = 0; l < lines.size(); ++l )
                        {
                            if( y + renderer.TextHeight( bodyScale ) >
                                area.Bottom() )
                            {
                                break;
                            }
                            renderer.DrawText( lines[ l ],
                                               area.x + 18.0f * s, y,
                                               bodyScale, kMuted, &area,
                                               FontWeight::Regular );
                            y += renderer.TextHeight( bodyScale ) +
                                 2.0f * s;
                        }
                        y += 2.0f * s;
                    }
                }
            }

            void DrawModalSettings( Renderer& renderer, const Model& model,
                                    const std::vector< SettingRowData >& rows,
                                    const std::string& modTitle,
                                    bool hackSettings )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;

                renderer.FillRect(
                    Rect{ 0.0f, 0.0f, layout.width, layout.height }, kDim );
                DrawCardBox( renderer, layout.settingsPanel, 14.0f * s,
                             kPanel, kAccent, 1.4f * s );

                const float titleScale = 2.0f * s;
                const char* modalSubtitle =
                    hackSettings ? Localization::FromSpanish( "AJUSTES DEL HACK" ) : Localization::FromSpanish( "AJUSTES DEL MOD" );
                renderer.DrawText(
                    Truncate( renderer,
                              modTitle.empty() ? modalSubtitle : modTitle,
                              layout.settingsTitle.width, titleScale,
                              FontWeight::Bold ),
                    layout.settingsTitle.x,
                    layout.settingsTitle.y + 8.0f * s, titleScale, kText,
                    &layout.settingsTitle, FontWeight::Bold );
                renderer.DrawText(
                    modalSubtitle, layout.settingsTitle.x,
                    layout.settingsTitle.y + 8.0f * s +
                        renderer.TextHeight( titleScale ) + 2.0f * s,
                    1.15f * s, kSecondary, &layout.settingsTitle,
                    FontWeight::Medium );
                renderer.FillRect(
                    Rect{ layout.settingsPanel.x,
                          layout.settingsPanel.y +
                              layout.settingsTitle.height - 1.0f,
                          layout.settingsPanel.width, 1.0f },
                    kCardBorder );

                for( unsigned int i = 0; i < layout.settingsRowCount; ++i )
                {
                    const int index = model.GetSettingsRowAt( i );
                    if( index < 0 ||
                        static_cast< std::size_t >( index ) >= rows.size() )
                    {
                        continue;
                    }
                    const SettingRowData& row =
                        rows[ static_cast< std::size_t >( index ) ];
                    const Rect r = layout.settingsRows[ i ];
                    renderer.FillRect(
                        Rect{ r.x, r.Bottom() - 1.0f, r.width, 1.0f },
                        kCardBorder );

                    const float controlReserve = 210.0f * s;
                    const float rowTitleScale = 1.5f * s;
                    renderer.DrawText(
                        Truncate( renderer, row.title,
                                  r.width - controlReserve, rowTitleScale,
                                  FontWeight::Medium ),
                        r.x + 10.0f * s,
                        r.y + ( r.height -
                                renderer.TextHeight( rowTitleScale ) ) *
                                  0.5f,
                        rowTitleScale, kText, &r, FontWeight::Medium );

                    if( row.type == "tickbox" )
                    {
                        Rect toggle = {
                            r.Right() - 102.0f * s,
                            r.y + ( r.height - 52.0f * s ) * 0.5f,
                            88.0f * s, 52.0f * s
                        };
                        const bool on = IsSettingOn( row.value );
                        renderer.DrawSwitch(
                            toggle, on, row.editable, kAccent, kSwitchOff,
                            kKnob, on ? 1.0f : 0.0f );
                    }
                    else if( row.type == "number" )
                    {
                        const float fieldWidth = 186.0f * s;
                        const float fieldHeight = 42.0f * s;
                        const Rect field = {
                            r.Right() - 10.0f * s - fieldWidth,
                            r.y + ( r.height - fieldHeight ) * 0.5f,
                            fieldWidth, fieldHeight
                        };
                        const bool selected =
                            row.editing && row.editReplaceAll;
                        DrawCardBox(
                            renderer, field, 8.0f * s,
                            selected ? kAccent : kCard,
                            row.editing ? kAccent : kCardBorder, 1.2f * s );
                        std::string display =
                            row.editing ? row.editText : DisplaySettingValue( row );
                        if( row.editing && display.empty() )
                        {
                            display = "|";
                        }
                        else if( row.editing && !row.editReplaceAll )
                        {
                            display += "|";
                        }
                        const float valueScale = 1.45f * s;
                        const Color valueColor = row.editing
                            ? ( selected ? kBlack : kAccent )
                            : ( row.editable ? kAccent : kSecondary );
                        const std::string shown = Truncate(
                            renderer, display, field.width - 20.0f * s,
                            valueScale, FontWeight::Medium );
                        renderer.DrawText(
                            shown, field.x + 10.0f * s,
                            field.y + ( field.height -
                                         renderer.TextHeight( valueScale ) ) *
                                           0.5f,
                            valueScale, valueColor, &field,
                            FontWeight::Medium );
                    }
                    else
                    {
                        const std::string display = DisplaySettingValue( row );
                        std::string text = display;
                        if( row.type == "multiplechoice" && row.editable )
                        {
                            text = "<  " + display + "  >";
                        }
                        const float valueScale = 1.45f * s;
                        const std::string shown = Truncate(
                            renderer, text, controlReserve - 16.0f * s,
                            valueScale, FontWeight::Medium );
                        const float width = renderer.MeasureText(
                            shown, valueScale, FontWeight::Medium );
                        renderer.DrawText(
                            shown, r.Right() - 10.0f * s - width,
                            r.y + ( r.height -
                                    renderer.TextHeight( valueScale ) ) *
                                      0.5f,
                            valueScale,
                            row.editable ? kAccent : kSecondary, &r,
                            FontWeight::Medium );
                    }
                }

                const unsigned int pages = model.GetSettingsPageCount();
                if( pages > 1 )
                {
                    DrawCenteredText( renderer, "<", layout.settingsPageUp,
                                      1.8f * s, kText, FontWeight::Bold );
                    DrawCenteredText( renderer, ">", layout.settingsPageDown,
                                      1.8f * s, kText, FontWeight::Bold );
                    char page[ 32 ];
                    std::snprintf( page, sizeof( page ), "%u/%u",
                                   model.GetSettingsPage() + 1, pages );
                    Rect area = layout.settingsPageUp;
                    area.x = layout.settingsPageUp.Right();
                    area.width = layout.settingsPageDown.x - area.x;
                    DrawCenteredText( renderer, page, area, 1.4f * s,
                                      kSecondary, FontWeight::Medium );
                }

                renderer.FillRoundedRect( layout.settingsClose, 10.0f * s,
                                          kAccent );
                DrawCenteredText( renderer, Localization::FromSpanish( "CERRAR" ), layout.settingsClose,
                                  1.55f * s, kBlack, FontWeight::Bold );
            }

            void DrawModalCompatibility( Renderer& renderer, const Model& model,
                                         const CompatibilityViewModel& compat,
                                         const std::string& title,
                                         const std::string& subtitle )
            {
                const Layout& layout = model.GetLayout();
                const float s = layout.scale;

                renderer.FillRect(
                    Rect{ 0.0f, 0.0f, layout.width, layout.height }, kDim );
                DrawCardBox( renderer, layout.compatibilityPanel, 14.0f * s,
                             kPanel, kAccent, 1.4f * s );

                const float titleScale = 1.9f * s;
                renderer.DrawText(
                    Truncate( renderer, title,
                              layout.compatibilityTitle.width, titleScale,
                              FontWeight::Bold ),
                    layout.compatibilityTitle.x,
                    layout.compatibilityTitle.y + 6.0f * s,
                    titleScale, kText, &layout.compatibilityTitle,
                    FontWeight::Bold );
                const float subtitleScale = 1.1f * s;
                renderer.DrawText(
                    Truncate( renderer, subtitle,
                              layout.compatibilityTitle.width, subtitleScale,
                              FontWeight::Medium ),
                    layout.compatibilityTitle.x,
                    layout.compatibilityTitle.y + 6.0f * s +
                        renderer.TextHeight( titleScale ) + 1.0f * s,
                    subtitleScale, kSecondary, &layout.compatibilityTitle,
                    FontWeight::Medium );
                renderer.FillRect(
                    Rect{ layout.compatibilityPanel.x,
                          layout.compatibilityPanel.y +
                              layout.compatibilityTitle.height - 1.0f,
                          layout.compatibilityPanel.width, 1.0f },
                    kCardBorder );

                const std::vector< CompatibilityRow >* rows = NULL;
                if( model.GetCompatibilityModalKind() ==
                    CompatibilityModalKind::Report )
                {
                    rows = &compat.GetGlobalRows();
                }
                else if( model.GetCompatibilityModalKind() ==
                         CompatibilityModalKind::ModDetail )
                {
                    rows = &compat.GetModDetailRows();
                }

                if( rows != NULL )
                {
                    const Rect list = layout.compatibilityList;
                    const unsigned int rowCount = std::min(
                        model.GetCompatibilityModalRowCount(),
                        static_cast< unsigned int >( rows->size() ) );
                    renderer.PushClip( list );
                    for( unsigned int i = 0; i < rowCount; ++i )
                    {
                        const Rect r = model.GetCompatibilityRowRect( i );
                        if( r.Bottom() < list.y )
                        {
                            continue;
                        }
                        if( r.y > list.Bottom() )
                        {
                            break;
                        }
                        const CompatibilityRow& row = ( *rows )[ i ];
                        if( row.kind == CompatibilityRowKind::Header )
                        {
                            const float headScale = 1.3f * s;
                            Rect marker = {
                                r.x + 4.0f * s,
                                r.y + ( r.height -
                                        renderer.TextHeight( headScale ) ) *
                                          0.5f,
                                4.0f * s,
                                renderer.TextHeight( headScale )
                            };
                            renderer.FillRoundedRect( marker, 2.0f * s,
                                                      kAccent );
                            renderer.DrawText(
                                Truncate(
                                    renderer,
                                    CompatibilityViewModel::SectionTitle(
                                        row.section ),
                                    r.width - 24.0f * s, headScale,
                                    FontWeight::Bold ),
                                r.x + 16.0f * s,
                                r.y + ( r.height -
                                        renderer.TextHeight( headScale ) ) *
                                          0.5f,
                                headScale, kAccent, &r,
                                FontWeight::Bold );
                            renderer.FillRect(
                                Rect{ r.x + 16.0f * s, r.Bottom() - 1.0f,
                                      r.width - 32.0f * s, 1.0f },
                                kCardBorder );
                            continue;
                        }

                        const Color tone =
                            CompatibilityToneColor( row.tone );
                        DrawCardBox( renderer, r, 10.0f * s, kCard, tone,
                                     1.2f * s );
                        const float textX = r.x + 12.0f * s;
                        const float maxWidth = r.width - 24.0f * s;
                        const float badgeScale = 1.0f * s;
                        const float rowTitleScale = 1.3f * s;
                        const float detailScale = 1.1f * s;

                        const std::string badge = Truncate(
                            renderer, compat.GetRowBadge( row ),
                            maxWidth * 0.38f, badgeScale, FontWeight::Bold );
                        renderer.DrawText(
                            badge, textX, r.y + 8.0f * s, badgeScale, tone,
                            &r, FontWeight::Bold );
                        const float badgeWidth = renderer.MeasureText(
                            badge, badgeScale, FontWeight::Bold );
                        const float titleX =
                            textX + badgeWidth + 10.0f * s;
                        const float titleWidth =
                            r.Right() - 12.0f * s - titleX;
                        if( titleWidth > 0.0f )
                        {
                            renderer.DrawText(
                                Truncate( renderer,
                                          compat.GetRowTitle( row ),
                                          titleWidth, rowTitleScale,
                                          FontWeight::SemiBold ),
                                titleX, r.y + 6.0f * s, rowTitleScale, kText,
                                &r, FontWeight::SemiBold );
                        }

                        const std::string detail =
                            compat.GetRowDetail( row );
                        if( !detail.empty() )
                        {
                            const std::vector< std::string > lines = WrapText(
                                detail, maxWidth, 2,
                                [ &renderer, detailScale ](
                                    const std::string& text ) {
                                    return renderer.MeasureText(
                                        text, detailScale, FontWeight::Regular );
                                } );
                            float y = r.y + 8.0f * s +
                                      renderer.TextHeight( rowTitleScale ) +
                                      2.0f * s;
                            for( std::size_t l = 0;
                                 l < lines.size() && l < 2; ++l )
                            {
                                renderer.DrawText(
                                    Truncate( renderer, lines[ l ],
                                              maxWidth, detailScale,
                                              FontWeight::Regular ),
                                    textX, y, detailScale, kSecondary, &r,
                                    FontWeight::Regular );
                                y += renderer.TextHeight( detailScale ) +
                                     2.0f * s;
                            }
                        }
                    }
                    renderer.PopClip();

                    const float maxScroll =
                        model.GetCompatibilityMaxScroll();
                    if( maxScroll > 0.0f )
                    {
                        const float contentHeight =
                            model.GetCompatibilityContentHeight();
                        if( contentHeight > 0.0f )
                        {
                            const float trackHeight = list.height;
                            const float thumbHeight = std::max(
                                24.0f * s,
                                trackHeight * trackHeight / contentHeight );
                            const float thumbY =
                                list.y +
                                ( model.GetCompatibilityScrollOffset() /
                                  maxScroll ) *
                                    ( trackHeight - thumbHeight );
                            renderer.FillRoundedRect(
                                Rect{ list.Right() - 5.0f * s, thumbY,
                                      3.0f * s, thumbHeight },
                                1.5f * s, kAccent );
                        }
                    }
                }

                renderer.FillRoundedRect( layout.compatibilityClose,
                                          10.0f * s, kAccent );
                DrawCenteredText( renderer, Localization::FromSpanish( "CERRAR" ),
                                  layout.compatibilityClose, 1.55f * s,
                                  kBlack, FontWeight::Bold );
            }

            void UpdateViewport( Model& model, SDL_Window* window )
            {
                int width = 0;
                int height = 0;
                SDL_GetWindowSize( window, &width, &height );
                model.SetViewport( static_cast< float >( width ),
                                   static_cast< float >( height ) );
            }
        }

        bool Run( ModManager& mods, SDL_Window* window )
        {
            if( window == NULL )
            {
                return false;
            }

            Renderer renderer;
            std::string error;
            if( !renderer.Initialize( window, error ) )
            {
                Log::Error( "[MobileModLoader] UI unavailable: %s",
                            error.c_str() );
                return false;
            }

            Model model;
            UpdateViewport( model, window );
            model.SetSidebarCompact( mods.IsSidebarCompact(), true );
            model.SetModDependencyButtonVisible(
                mods.IsModDependencyButtonVisible() );

            ModListModel list;
            list.SetSource( mods );
            HackListModel hacks;
            hacks.SetSource( mods );
            ApplyModListLayout( model, list );

            const bool settingsAvailable = mods.HasModSettingsStorage();
            VfsStatusState vfsStatus;
            ModContentRegistry& vfsRegistry =
                ModContentRegistry::GetInstance();
            ModContentRegistrySnapshotSource compatSource( vfsRegistry );
            JointCompatibilityController compatController( mods,
                                                           compatSource );
            CompatibilityViewModel compatView;
            unsigned long long compatViewRevision = 0;
            unsigned long long appliedRewardRevision = 0;
            std::string compatDetailTitle;
            std::string compatDetailSubtitle;

            const auto pollCompatibility =
                [ &mods, &list, &hacks, &model, &vfsStatus,
                  &vfsRegistry, &compatController, &compatView,
                  &compatViewRevision, &appliedRewardRevision,
                  &compatDetailTitle, &compatDetailSubtitle ]() {
                    compatController.Poll();
                    const JointCompatibilityReport* report =
                        compatController.GetCurrentReport();
                    const unsigned long long revision =
                        compatController.GetReportRevision();
                    if( report == NULL )
                    {
                        if( compatView.HasReport() ||
                            compatViewRevision != 0 )
                        {
                            compatView.Clear();
                        }
                        compatViewRevision = 0;
                    }
                    else if( !compatView.HasReport() ||
                             compatViewRevision != revision ||
                             compatView.GetReport() != report )
                    {
                        // Rebuild the whole presentation model; no row from a
                        // previous report/snapshot survives.
                        compatView.SetReport( report );
                        compatViewRevision = revision;
                    }

                    if( model.IsCompatibilityModalOpen() &&
                        ( report == NULL ||
                          compatViewRevision != revision ||
                          model.GetCompatibilityModalReportRevision() !=
                              revision ) )
                    {
                        // The report changed or is being updated: never reuse
                        // old indices in an open modal.
                        model.CloseCompatibilityModal();
                        compatDetailTitle.clear();
                        compatDetailSubtitle.clear();
                    }

                    switch( compatController.GetState() )
                    {
                    case JointCompatibilityState::Updating:
                        vfsStatus.spanish = "VFS: ACTUALIZANDO...";
                        vfsStatus.detail.clear();
                        vfsStatus.tone = VfsStatusTone::Accent;
                        break;
                    case JointCompatibilityState::Degraded:
                    {
                        const std::string error =
                            compatController.GetLastError();
                        if( error.empty() )
                        {
                            vfsStatus.spanish = "VFS: NO ACTUALIZADO";
                            vfsStatus.detail.clear();
                        }
                        else
                        {
                            vfsStatus.spanish = "VFS: NO ACTUALIZADO: ";
                            vfsStatus.detail = error;
                        }
                        vfsStatus.tone = VfsStatusTone::Error;
                        break;
                    }
                    case JointCompatibilityState::Ready:
                        if( appliedRewardRevision != revision )
                        {
                            appliedRewardRevision = revision;
                            mods.ApplyRewardScriptStatuses(
                                vfsRegistry.GetRewardScriptInfo() );
                            list.SetSource( mods );
                            hacks.SetSource( mods );
                            if( model.GetSection() == Section::Mods )
                            {
                                ApplyModListLayout( model, list );
                            }
                            else if( model.GetSection() ==
                                     Section::Hacks )
                            {
                                ApplyHackListLayout( model, hacks );
                            }
                        }
                        vfsStatus.spanish = "VFS: LISTO";
                        vfsStatus.detail.clear();
                        vfsStatus.tone = VfsStatusTone::Secondary;
                        break;
                    }
                };

            PointerController pointer;
            std::vector< SettingRowData > settingsRows;
            std::string settingsModFileName;
            std::string settingsModTitle;
            bool settingsIsHack = false;
            std::string settingsHackId;
            const auto findEditingRow = [ &settingsRows ]() -> int
            {
                for( std::size_t i = 0; i < settingsRows.size(); ++i )
                {
                    if( settingsRows[ i ].editing )
                    {
                        return static_cast< int >( i );
                    }
                }
                return -1;
            };
            const auto clearNumericEdit = [ &settingsRows ]()
            {
                for( std::size_t i = 0; i < settingsRows.size(); ++i )
                {
                    settingsRows[ i ].editing = false;
                    settingsRows[ i ].editText.clear();
                    settingsRows[ i ].editReplaceAll = false;
                }
                if( SDL_IsTextInputActive() )
                {
                    SDL_StopTextInput();
                }
            };
            const auto applyLanguageChange =
                [ &mods, &list, &hacks, &model, &compatController,
                  &compatView, &compatViewRevision, &settingsRows,
                  &settingsModFileName, &settingsIsHack, &settingsHackId,
                  &compatDetailTitle, &compatDetailSubtitle,
                  &clearNumericEdit ]()
            {
                clearNumericEdit();
                list.SetSource( mods );
                hacks.SetSource( mods );
                if( model.GetSection() == Section::Mods )
                {
                    ApplyModListLayout( model, list );
                }
                else if( model.GetSection() == Section::Hacks )
                {
                    ApplyHackListLayout( model, hacks );
                }

                if( compatController.HasCurrentReport() )
                {
                    // Re-evaluate the cached input in the newly selected
                    // language, then rebuild the view model's statuses and
                    // per-mod detail rows. The active modal keeps its scroll.
                    compatController.ReevaluateCurrentReport();
                    compatView.SetReport(
                        compatController.GetCurrentReport() );
                    compatViewRevision =
                        compatController.GetReportRevision();
                    model.SetCompatibilityModalReportRevision(
                        compatViewRevision );
                }

                if( model.IsSettingsOpen() )
                {
                    if( settingsIsHack )
                    {
                        const std::vector< HackRow >& rows =
                            hacks.GetRows();
                        for( std::size_t i = 0; i < rows.size(); ++i )
                        {
                            if( rows[ i ].id == settingsHackId )
                            {
                                BuildHackOptionRows(
                                    mods, rows[ i ], settingsRows );
                                break;
                            }
                        }
                    }
                    else
                    {
                        const std::vector< const ModInfo* >& visible =
                            list.GetVisible();
                        for( std::size_t i = 0; i < visible.size(); ++i )
                        {
                            if( visible[ i ]->fileName ==
                                settingsModFileName )
                            {
                                BuildSettingRows(
                                    *visible[ i ], settingsRows );
                                break;
                            }
                        }
                    }
                }

                if( model.IsCompatibilityModalOpen() &&
                    model.GetCompatibilityModalKind() ==
                        CompatibilityModalKind::ModDetail )
                {
                    const int modIndex =
                        model.GetCompatibilityModalModIndex();
                    if( modIndex >= 0 &&
                        static_cast< std::size_t >( modIndex ) <
                            list.GetVisible().size() )
                    {
                        const ModInfo& info = *list.GetVisible()[
                            static_cast< std::size_t >( modIndex ) ];
                        if( compatView.BuildModDetail( info.fileName ) )
                        {
                            compatDetailTitle =
                                info.metadata.name.empty()
                                    ? info.fileName : info.metadata.name;
                            const CompatibilityModStatus status =
                                compatView.GetModStatus( info.fileName );
                            char subtitle[ 160 ];
                            std::snprintf(
                                subtitle, sizeof( subtitle ),
                                Localization::FromSpanish(
                                    "%s  ·  %u INCIDENCIAS" ),
                                info.fileName.c_str(), status.issueCount );
                            compatDetailSubtitle = subtitle;
                        }
                    }
                }
            };
            const auto commitNumericEdit =
                [ &mods, &settingsHackId, &settingsModFileName, &settingsIsHack,
                  &settingsRows, &findEditingRow, &clearNumericEdit ]()
            {
                const int index = findEditingRow();
                if( index < 0 )
                {
                    if( SDL_IsTextInputActive() )
                    {
                        SDL_StopTextInput();
                    }
                    return;
                }
                SettingRowData& row = settingsRows[
                    static_cast< std::size_t >( index ) ];
                const std::string previous = row.value;
                float parsed = 0.0f;
                if( row.editable &&
                    HackSettings::ParseFloat(
                        TrimSpaces( row.editText ), row.minimumValue,
                        row.maximumValue, parsed ) )
                {
                    const std::string formatted =
                        HackSettings::FormatFloat( parsed );
                    if( formatted != row.value )
                    {
                        bool saved = false;
                        if( settingsIsHack )
                        {
                            saved = mods.SetBuiltinHackOption(
                                settingsHackId, row.name, formatted );
                        }
                        else
                        {
                            ModConfiguration& configuration =
                                ModConfiguration::GetInstance();
                            if( configuration.SetValue(
                                    settingsModFileName, row.name, formatted ) )
                            {
                                saved = configuration.Save();
                                if( !saved )
                                {
                                    configuration.SetValue(
                                        settingsModFileName, row.name,
                                        previous );
                                }
                            }
                        }
                        if( saved )
                        {
                            row.value = formatted;
                        }
                        else
                        {
                            row.value = previous;
                            if( settingsIsHack )
                            {
                                Log::Error(
                                    "[MobileModLoader] Could not save hack "
                                    "option '%s.%s'",
                                    settingsHackId.c_str(),
                                    row.name.c_str() );
                            }
                            else
                            {
                                Log::Error(
                                    "[MobileModLoader] Could not save mod "
                                    "setting '%s.%s'",
                                    settingsModFileName.c_str(),
                                    row.name.c_str() );
                            }
                        }
                    }
                }
                clearNumericEdit();
            };
            const auto beginNumericEdit =
                [ &settingsRows, &clearNumericEdit ](
                    int index, const Rect* rowRect )
            {
                clearNumericEdit();
                if( index < 0 ||
                    static_cast< std::size_t >( index ) >= settingsRows.size() )
                {
                    return;
                }
                SettingRowData& row = settingsRows[
                    static_cast< std::size_t >( index ) ];
                if( row.type != "number" || !row.editable )
                {
                    return;
                }
                row.editing = true;
                row.editText = row.value;
                row.editReplaceAll = true;
                if( rowRect != NULL )
                {
                    SDL_Rect inputRect;
                    inputRect.x = static_cast< int >( rowRect->x );
                    inputRect.y = static_cast< int >( rowRect->y );
                    inputRect.w = static_cast< int >( rowRect->width );
                    inputRect.h = static_cast< int >( rowRect->height );
                    SDL_SetTextInputRect( &inputRect );
                }
                if( !SDL_IsTextInputActive() )
                {
                    SDL_StartTextInput();
                }
            };
            bool running = true;
            // Animation time is measured between rendered frames, not inside
            // one frame. Using frameStart->now here only measured event
            // handling (usually 0-1 ms), so switches/sidebar stayed frozen
            // until an unrelated long operation (like REFRESCAR) forced a
            // large delta.
            Uint32 previousFrameTicks = SDL_GetTicks();

            while( running )
            {
                SDL_Event event;
                while( SDL_PollEvent( &event ) )
                {
                    switch( event.type )
                    {
                    case SDL_WINDOWEVENT:
                        if( event.window.event ==
                                SDL_WINDOWEVENT_SIZE_CHANGED ||
                            event.window.event == SDL_WINDOWEVENT_RESIZED )
                        {
                            UpdateViewport( model, window );
                            if( model.GetSection() == Section::Mods )
                            {
                                ApplyModListLayout( model, list );
                            }
                            else if( model.GetSection() == Section::Hacks )
                            {
                                ApplyHackListLayout( model, hacks );
                            }
                        }
                        else if( event.window.event == SDL_WINDOWEVENT_CLOSE )
                        {
                            running = false;
                        }
                        break;

                    case SDL_KEYDOWN:
                    {
                        const SDL_Keycode key = event.key.keysym.sym;
                        const int editIndex = findEditingRow();
                        if( editIndex >= 0 )
                        {
                            SettingRowData& editRow = settingsRows[
                                static_cast< std::size_t >( editIndex ) ];
                            if( key == SDLK_BACKSPACE )
                            {
                                if( editRow.editReplaceAll )
                                {
                                    editRow.editText.clear();
                                    editRow.editReplaceAll = false;
                                }
                                else if( !editRow.editText.empty() )
                                {
                                    editRow.editText.erase(
                                        editRow.editText.size() - 1 );
                                }
                            }
                            else if( key == SDLK_RETURN ||
                                     key == SDLK_KP_ENTER ||
                                     key == SDLK_AC_BACK ||
                                     key == SDLK_ESCAPE )
                            {
                                commitNumericEdit();
                            }
                            // Typed characters arrive through SDL_TEXTINPUT.
                            break;
                        }
                        if( key == SDLK_AC_BACK || key == SDLK_ESCAPE )
                        {
                            if( model.IsCompatibilityModalOpen() )
                            {
                                model.CloseCompatibilityModal();
                                compatDetailTitle.clear();
                                compatDetailSubtitle.clear();
                            }
                            else if( model.IsSettingsOpen() )
                            {
                                model.CloseSettings();
                                settingsRows.clear();
                                settingsModFileName.clear();
                                settingsHackId.clear();
                                settingsIsHack = false;
                            }
                            else if( model.GetSection() != Section::Mods )
                            {
                                model.SetSection( Section::Mods );
                                ApplyModListLayout( model, list );
                            }
                            else
                            {
                                running = false;
                            }
                        }
                        break;
                    }

                    case SDL_TEXTINPUT:
                    {
                        const int editIndex = findEditingRow();
                        if( editIndex >= 0 )
                        {
                            SettingRowData& editRow = settingsRows[
                                static_cast< std::size_t >( editIndex ) ];
                            bool commit = false;
                            const char* text = event.text.text;
                            for( std::size_t i = 0;
                                 text != NULL && text[ i ] != '\0'; ++i )
                            {
                                const char c = text[ i ];
                                if( c == '\n' || c == '\r' )
                                {
                                    commit = true;
                                    break;
                                }
                                const bool digit = c >= '0' && c <= '9';
                                const bool dot = c == '.' || c == ',';
                                const bool minus =
                                    c == '-' &&
                                    ( editRow.editReplaceAll ||
                                      editRow.editText.empty() );
                                if( !digit && !dot && !minus )
                                {
                                    continue;
                                }
                                if( dot && editRow.integerOnly )
                                {
                                    continue;
                                }
                                const std::string base =
                                    editRow.editReplaceAll
                                        ? std::string()
                                        : editRow.editText;
                                const char normalized =
                                    c == ',' ? '.' : c;
                                if( normalized == '.' &&
                                    base.find( '.' ) != std::string::npos )
                                {
                                    continue;
                                }
                                if( base.size() >= 16 )
                                {
                                    continue;
                                }
                                if( editRow.editReplaceAll )
                                {
                                    editRow.editText.clear();
                                    editRow.editReplaceAll = false;
                                }
                                editRow.editText.push_back( normalized );
                            }
                            if( commit )
                            {
                                commitNumericEdit();
                            }
                        }
                        break;
                    }

                    case SDL_FINGERDOWN:
                    case SDL_MOUSEBUTTONDOWN:
                    {
                        float x = 0.0f;
                        float y = 0.0f;
                        if( event.type == SDL_FINGERDOWN )
                        {
                            x = event.tfinger.x * model.GetWidth();
                            y = event.tfinger.y * model.GetHeight();
                        }
                        else
                        {
                            x = static_cast< float >( event.button.x );
                            y = static_cast< float >( event.button.y );
                        }
                        pointer.OnDown( model, x, y );
                        break;
                    }

                    case SDL_FINGERMOTION:
                    case SDL_MOUSEMOTION:
                    {
                        if( !pointer.IsActive() )
                        {
                            break;
                        }
                        float x = 0.0f;
                        float y = 0.0f;
                        if( event.type == SDL_FINGERMOTION )
                        {
                            x = event.tfinger.x * model.GetWidth();
                            y = event.tfinger.y * model.GetHeight();
                        }
                        else
                        {
                            x = static_cast< float >( event.motion.x );
                            y = static_cast< float >( event.motion.y );
                        }
                        pointer.OnMove( model, x, y );
                        break;
                    }

                    case SDL_FINGERUP:
                    case SDL_MOUSEBUTTONUP:
                    {
                        if( !pointer.IsActive() )
                        {
                            break;
                        }
                        float x = 0.0f;
                        float y = 0.0f;
                        if( event.type == SDL_FINGERUP )
                        {
                            x = event.tfinger.x * model.GetWidth();
                            y = event.tfinger.y * model.GetHeight();
                        }
                        else
                        {
                            x = static_cast< float >( event.button.x );
                            y = static_cast< float >( event.button.y );
                        }

                        const Hit released = pointer.OnUp( model, x, y );
                        const int editIndex = findEditingRow();
                        if( editIndex >= 0 &&
                            !( released.action == Action::SettingRow &&
                               released.index == editIndex ) )
                        {
                            commitNumericEdit();
                        }
                        switch( released.action )
                        {
                        case Action::Play:
                            running = false;
                            break;
                        case Action::OpenSection:
                            if( released.index >= 0 && released.index < 4 )
                            {
                                const Section section =
                                    static_cast< Section >( released.index );
                                model.SetSection( section );
                                if( section == Section::Mods )
                                {
                                    ApplyModListLayout( model, list );
                                }
                                else if( section == Section::Hacks )
                                {
                                    hacks.SetSource( mods );
                                    ApplyHackListLayout( model, hacks );
                                }
                            }
                            break;
                        case Action::Refresh:
                            mods.Refresh();
                            list.SetSource( mods );
                            hacks.SetSource( mods );
                            ApplyModListLayout( model, list );
                            // The controller observes the new scan generation
                            // and starts a single refresh on its own.
                            break;
                        case Action::Filter:
                            if( released.index >= 0 && released.index < 2 )
                            {
                                list.SetFilter(
                                    static_cast< Filter >( released.index ) );
                                model.SetItemCount( static_cast< unsigned int >
                                                        ( list.GetVisible().size() ) );
                                model.SetScrollOffset( 0.0f );
                            }
                            break;
                        case Action::Sort:
                            list.CycleSort();
                            model.SetItemCount( static_cast< unsigned int >
                                                    ( list.GetVisible().size() ) );
                            model.SetScrollOffset( 0.0f );
                            break;
                        case Action::ToggleMod:
                            if( released.index >= 0 &&
                                static_cast< std::size_t >( released.index ) <
                                    list.GetVisible().size() )
                            {
                                const ModInfo& info = *list.GetVisible()[
                                    static_cast< std::size_t >(
                                        released.index ) ];
                                if( info.valid && settingsAvailable )
                                {
                                    const std::string modName = info.fileName;
                                    const bool modEnabled = info.enabled;

                                    if( mods.SetModEnabled( modName, !modEnabled ) )
                                    {
                                        if( !modEnabled )
                                        {
                                            AutoEnableRequiredBuiltinHacks(
                                                mods, info );
                                        }
                                        list.SetSource( mods );
                                        hacks.SetSource( mods );
                                        ApplyModListLayout( model, list );
                                        // The controller detects the new
                                        // settings revision and refreshes
                                        // the VFS snapshot once.
                                    }
                                    else
                                    {
                                        vfsStatus.spanish =
                                            "NO SE PUDO GUARDAR LA PREFERENCIA.";
                                        vfsStatus.detail.clear();
                                        vfsStatus.tone = VfsStatusTone::Error;
                                        Log::Error(
                                            "[MobileModLoader] Could not save settings for '%s'",
                                            modName.c_str() );
                                    }
                                }
                            }
                            break;
                        case Action::OpenSettings:
                            if( released.index >= 0 &&
                                static_cast< std::size_t >( released.index ) <
                                    list.GetVisible().size() )
                            {
                                const ModInfo& info = *list.GetVisible()[
                                    static_cast< std::size_t >(
                                        released.index ) ];
                                if( info.valid && settingsAvailable &&
                                    !info.metadata.settings.empty() )
                                {
                                    settingsIsHack = false;
                                    settingsHackId.clear();
                                    settingsModFileName = info.fileName;
                                    settingsModTitle =
                                        info.metadata.name.empty()
                                            ? info.fileName
                                            : info.metadata.name;
                                    BuildSettingRows( info, settingsRows );
                                    compatDetailTitle.clear();
                                    compatDetailSubtitle.clear();
                                    model.OpenSettings(
                                        released.index,
                                        static_cast< unsigned int >
                                            ( settingsRows.size() ) );
                                }
                            }
                            break;
                        case Action::OpenHackSettings:
                            if( released.index >= 0 &&
                                static_cast< std::size_t >( released.index ) <
                                    hacks.GetCount() && settingsAvailable )
                            {
                                const HackRow& row =
                                    hacks.GetRows()[ static_cast< std::size_t >(
                                        released.index ) ];
                                if( row.hasOptions )
                                {
                                    settingsIsHack = true;
                                    settingsHackId = row.id;
                                    settingsModFileName.clear();
                                    settingsModTitle = row.title;
                                    BuildHackOptionRows( mods, row,
                                                         settingsRows );
                                    compatDetailTitle.clear();
                                    compatDetailSubtitle.clear();
                                    model.OpenSettings(
                                        released.index,
                                        static_cast< unsigned int >
                                            ( settingsRows.size() ) );
                                }
                            }
                            break;
                        case Action::OpenCompatibilityReport:
                        {
                            if( !compatView.HasReport() ||
                                !compatController.HasCurrentReport() )
                            {
                                break;
                            }
                            const unsigned long long revision =
                                compatController.GetReportRevision();
                            const unsigned int rows =
                                static_cast< unsigned int >(
                                    compatView.GetGlobalRows().size() );
                            compatDetailTitle.clear();
                            compatDetailSubtitle.clear();
                            model.OpenCompatibilityReport( rows, revision );
                            break;
                        }
                        case Action::OpenModDiagnostic:
                        {
                            if( released.index < 0 ||
                                static_cast< std::size_t >( released.index ) >=
                                    list.GetVisible().size() ||
                                !compatView.HasReport() ||
                                !compatController.HasCurrentReport() )
                            {
                                break;
                            }
                            const ModInfo& info = *list.GetVisible()[
                                static_cast< std::size_t >(
                                    released.index ) ];
                            if( !compatView.BuildModDetail( info.fileName ) )
                            {
                                // Unknown or duplicated identity: never guess
                                // which assessment belongs to this card.
                                break;
                            }
                            const unsigned long long revision =
                                compatController.GetReportRevision();
                            const unsigned int rows =
                                static_cast< unsigned int >(
                                    compatView.GetModDetailRows().size() );
                            compatDetailTitle =
                                info.metadata.name.empty()
                                    ? info.fileName : info.metadata.name;
                            const CompatibilityModStatus status =
                                compatView.GetModStatus( info.fileName );
                            char subtitle[ 160 ];
                            std::snprintf(
                                subtitle, sizeof( subtitle ),
                                Localization::FromSpanish( "%s  ·  %u INCIDENCIAS" ),
                                info.fileName.c_str(), status.issueCount );
                            compatDetailSubtitle = subtitle;
                            model.OpenModDetail( released.index, rows,
                                                 revision );
                            break;
                        }
                        case Action::CloseCompatibilityModal:
                            model.CloseCompatibilityModal();
                            compatDetailTitle.clear();
                            compatDetailSubtitle.clear();
                            break;
                        case Action::CloseSettings:
                            clearNumericEdit();
                            model.CloseSettings();
                            settingsRows.clear();
                            settingsModFileName.clear();
                            settingsHackId.clear();
                            settingsIsHack = false;
                            break;
                        case Action::SettingRow:
                            if( released.index >= 0 &&
                                static_cast< std::size_t >( released.index ) <
                                    settingsRows.size() )
                            {
                                SettingRowData& row =
                                    settingsRows[ static_cast< std::size_t >
                                                       ( released.index ) ];
                                if( row.type == "number" )
                                {
                                    if( !row.editing )
                                    {
                                        Rect rowRect = {
                                            0.0f, 0.0f, 0.0f, 0.0f
                                        };
                                        bool rowVisible = false;
                                        const Layout& layout =
                                            model.GetLayout();
                                        for( unsigned int pageRow = 0;
                                             pageRow <
                                             layout.settingsRowCount;
                                             ++pageRow )
                                        {
                                            if( model.GetSettingsRowAt(
                                                    pageRow ) ==
                                                released.index )
                                            {
                                                rowRect = layout
                                                    .settingsRows[ pageRow ];
                                                rowVisible = true;
                                                break;
                                            }
                                        }
                                        beginNumericEdit(
                                            released.index,
                                            rowVisible ? &rowRect : NULL );
                                    }
                                }
                                else if( settingsIsHack )
                                {
                                    ActivateHackOptionRow(
                                        mods, settingsHackId, row );
                                }
                                else
                                {
                                    ActivateSettingRow( settingsModFileName,
                                                        row );
                                }
                            }
                            break;
                        case Action::SettingsPageUp:
                            if( model.GetSettingsPage() > 0 )
                            {
                                model.SetSettingsPage(
                                    model.GetSettingsPage() - 1 );
                            }
                            break;
                        case Action::SettingsPageDown:
                            model.SetSettingsPage(
                                model.GetSettingsPage() + 1 );
                            break;
                        case Action::ToggleHack:
                            if( released.index >= 0 &&
                                static_cast< std::size_t >( released.index ) <
                                    hacks.GetCount() )
                            {
                                const std::vector< HackRow >& hackRows =
                                    hacks.GetRows();
                                const HackRow& row = hackRows[
                                    static_cast< std::size_t >(
                                        released.index ) ];
                                if( row.builtin && row.canToggle )
                                {
                                    if( mods.SetBuiltinHackEnabled(
                                            row.id, !row.switchOn ) )
                                    {
                                        hacks.SetSource( mods );
                                        ApplyHackListLayout( model, hacks );
                                    }
                                    else
                                    {
                                        vfsStatus.spanish =
                                            "NO SE PUDO GUARDAR EL HACK.";
                                        vfsStatus.detail.clear();
                                        vfsStatus.tone = VfsStatusTone::Error;
                                    }
                                }
                            }
                            break;
                        case Action::ToggleCompactSidebar:
                            if( settingsAvailable )
                            {
                                const bool compact =
                                    !model.IsSidebarCompact();
                                if( mods.SetSidebarCompact( compact ) )
                                {
                                    model.SetSidebarCompact( compact );
                                }
                                else
                                {
                                    vfsStatus.spanish =
                                        "NO SE PUDO GUARDAR LA PREFERENCIA.";
                                    vfsStatus.detail.clear();
                                    vfsStatus.tone = VfsStatusTone::Error;
                                }
                            }
                            break;
                        case Action::ToggleModDependencyButton:
                            if( settingsAvailable )
                            {
                                const bool visible =
                                    !model.IsModDependencyButtonVisible();
                                if( mods.SetModDependencyButtonVisible(
                                        visible ) )
                                {
                                    model.SetModDependencyButtonVisible(
                                        visible );
                                }
                                else
                                {
                                    vfsStatus.spanish =
                                        "NO SE PUDO GUARDAR LA PREFERENCIA.";
                                    vfsStatus.detail.clear();
                                    vfsStatus.tone = VfsStatusTone::Error;
                                }
                            }
                            break;
                        case Action::CycleLanguage:
                            if( settingsAvailable )
                            {
                                const Localization::Language next =
                                    Localization::NextLanguage(
                                        Localization::GetLanguage() );
                                if( mods.SetUiLanguage(
                                        Localization::LanguageCode( next ) ) )
                                {
                                    applyLanguageChange();
                                }
                                else
                                {
                                    vfsStatus.spanish =
                                        "NO SE PUDO GUARDAR LA PREFERENCIA.";
                                    vfsStatus.detail.clear();
                                    vfsStatus.tone = VfsStatusTone::Error;
                                }
                            }
                            break;
                        case Action::AboutLicenses:
                            model.SetAboutLicensesExpanded(
                                !model.IsAboutLicensesExpanded() );
                            break;
                        default:
                            break;
                        }
                        break;
                    }

                    case SDL_MOUSEWHEEL:
                        if( model.IsCompatibilityModalOpen() ||
                            model.GetSection() == Section::Mods ||
                            model.GetSection() == Section::Hacks )
                        {
                            model.ScrollBy(
                                -static_cast< float >( event.wheel.y ) *
                                model.GetLayout().itemHeight * 0.5f );
                        }
                        break;

                    case SDL_QUIT:
                        running = false;
                        break;

                    default:
                        break;
                    }
                }

                const Uint32 now = SDL_GetTicks();
                float deltaSeconds =
                    static_cast< float >( now - previousFrameTicks ) / 1000.0f;
                previousFrameTicks = now;
                // A long blocking operation (for example a mod rescan) should
                // not make animations jump wildly in one step.
                if( deltaSeconds > 0.25f )
                {
                    deltaSeconds = 0.25f;
                }
                model.Update( deltaSeconds );

                pollCompatibility();

                const Layout& layout = model.GetLayout();
                renderer.Clear( kBackground );
                DrawSidebar( renderer, model );
                DrawHeader( renderer, model );
                DrawCardBox( renderer, layout.content, 14.0f * layout.scale,
                             kPanel, kCardBorder, 1.0f );

                switch( model.GetSection() )
                {
                case Section::Mods:
                    DrawModsSection( renderer, model, mods, list,
                                     settingsAvailable, vfsStatus,
                                     compatView );
                    break;
                case Section::Hacks:
                    DrawHacksSection( renderer, model, hacks,
                                      settingsAvailable );
                    break;
                case Section::Settings:
                    DrawSettingsSection( renderer, model, mods,
                                         settingsAvailable );
                    break;
                case Section::About:
                    DrawAboutSection( renderer, model );
                    break;
                default:
                    break;
                }

                if( model.IsSettingsOpen() )
                {
                    DrawModalSettings( renderer, model, settingsRows,
                                       settingsModTitle, settingsIsHack );
                }
                if( model.IsCompatibilityModalOpen() &&
                    compatView.HasReport() )
                {
                    std::string modalTitle;
                    std::string modalSubtitle;
                    if( model.GetCompatibilityModalKind() ==
                        CompatibilityModalKind::Report )
                    {
                        modalTitle = Localization::FromSpanish( "INFORME DE COMPATIBILIDAD" );
                        const CompatibilitySummary& summary =
                            compatView.GetSummary();
                        char subtitle[ 224 ];
                        std::snprintf(
                            subtitle, sizeof( subtitle ),
                            Localization::Pick(
                                "ERRORES %u  ·  AVISOS %u  ·  "
                                "INDETERMINADOS %u  ·  COEXISTEN %u  ·  "
                                "REEMPLAZOS %u  ·  FUSIONES %u  ·  "
                                "CONSISTENCIA %u",
                                "ERRORS %u  ·  WARNINGS %u  ·  "
                                "UNDETERMINED %u  ·  COEXISTING %u  ·  "
                                "REPLACEMENTS %u  ·  MERGES %u  ·  "
                                "CONSISTENCY %u",
                                "ERREURS %u  ·  AVERTISSEMENTS %u  ·  "
                                "INDÉTERMINÉS %u  ·  COEXISTANTS %u  ·  "
                                "REMPLACEMENTS %u  ·  FUSIONS %u  ·  "
                                "COHÉRENCE %u",
                                "ERROS %u  ·  AVISOS %u  ·  "
                                "INDETERMINADOS %u  ·  COEXISTEM %u  ·  "
                                "SUBSTITUIÇÕES %u  ·  FUSÕES %u  ·  "
                                "CONSISTÊNCIA %u",
                                "FEHLER %u  ·  WARNUNGEN %u  ·  "
                                "UNBESTIMMT %u  ·  KOEXISTIEREND %u  ·  "
                                "ERSETZUNGEN %u  ·  ZUSAMMENFÜHRUNGEN %u  ·  "
                                "KONSISTENZ %u" ),
                            summary.errors, summary.warnings,
                            summary.undetermined, summary.coexisting,
                            summary.replacements, summary.mergeable,
                            summary.consistency );
                        modalSubtitle = subtitle;
                    }
                    else
                    {
                        modalTitle = compatDetailTitle;
                        modalSubtitle = compatDetailSubtitle;
                    }
                    DrawModalCompatibility( renderer, model, compatView,
                                            modalTitle, modalSubtitle );
                }
                renderer.EndFrame();
                SDL_Delay( 16 );
            }

            if( SDL_IsTextInputActive() )
            {
                SDL_StopTextInput();
            }
            SDL_FlushEvent( SDL_FINGERDOWN );
            SDL_FlushEvent( SDL_FINGERMOTION );
            SDL_FlushEvent( SDL_FINGERUP );
            SDL_FlushEvent( SDL_MOUSEBUTTONDOWN );
            SDL_FlushEvent( SDL_MOUSEBUTTONUP );
            SDL_FlushEvent( SDL_MOUSEMOTION );

            renderer.Shutdown();
            Log::Info( "[MobileModLoader] UI closed; continuing normal game flow" );
            return true;
        }
    }
}
