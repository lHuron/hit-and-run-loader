#include "rewards/RewardSaveRecovery.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>

#if defined( _WIN32 )
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace MobileModLoader
{
    namespace
    {
        long ProcessId()
        {
#if defined( _WIN32 )
            return static_cast< long >( _getpid() );
#else
            return static_cast< long >( getpid() );
#endif
        }

        bool WriteNewFileSynced( const std::string& path,
                                 const std::string& bytes,
                                 std::string& error )
        {
#if defined( _WIN32 )
            const int fd = _open( path.c_str(),
                                  _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
                                  _S_IREAD | _S_IWRITE );
#else
            const int fd = open( path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600 );
#endif
            if( fd < 0 )
            {
                error = "cannot create temporary sidecar: " +
                        std::string( std::strerror( errno ) );
                return false;
            }

            std::size_t written = 0;
            while( written < bytes.size() )
            {
#if defined( _WIN32 )
                const int chunk = _write( fd, bytes.data() + written,
                                          static_cast< unsigned int >(
                                              bytes.size() - written ) );
#else
                const ssize_t chunk = write( fd, bytes.data() + written,
                                             bytes.size() - written );
#endif
                if( chunk <= 0 )
                {
                    error = "cannot write temporary sidecar: " +
                            std::string( std::strerror( errno ) );
#if defined( _WIN32 )
                    _close( fd );
#else
                    close( fd );
#endif
                    std::remove( path.c_str() );
                    return false;
                }
                written += static_cast< std::size_t >( chunk );
            }

#if defined( _WIN32 )
            const int syncResult = _commit( fd );
            const int closeResult = _close( fd );
#else
            const int syncResult = fsync( fd );
            const int closeResult = close( fd );
#endif
            if( syncResult != 0 || closeResult != 0 )
            {
                error = "cannot flush temporary sidecar: " +
                        std::string( std::strerror( errno ) );
                std::remove( path.c_str() );
                return false;
            }
            return true;
        }

        bool ReplaceFile( const std::string& from, const std::string& to,
                          std::string& error )
        {
#if defined( _WIN32 )
            if( !MoveFileExA( from.c_str(), to.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) )
            {
                error = "cannot replace sidecar";
                return false;
            }
            return true;
#else
            if( std::rename( from.c_str(), to.c_str() ) != 0 )
            {
                error = "cannot replace sidecar: " +
                        std::string( std::strerror( errno ) );
                return false;
            }
            return true;
#endif
        }

        bool SyncParentDirectory( const std::string& path )
        {
#if defined( _WIN32 )
            (void)path;
            return false;
#else
            const std::size_t separator = path.find_last_of( "/\\" );
            const std::string directory = separator == std::string::npos
                ? std::string( "." )
                : ( separator == 0 ? std::string( "/" )
                                   : path.substr( 0, separator ) );
            int flags = O_RDONLY;
#if defined( O_DIRECTORY )
            flags |= O_DIRECTORY;
#endif
            const int fd = open( directory.c_str(), flags );
            if( fd < 0 )
            {
                return false;
            }
            const bool ok = fsync( fd ) == 0;
            close( fd );
            return ok;
#endif
        }

        bool ShouldFail( const RewardSaveRecoveryOptions& options,
                         RewardSaveWriteStage stage )
        {
            return options.faultInjector != NULL &&
                   options.faultInjector->ShouldFail( stage );
        }
    }

    RewardSaveFaultInjector::~RewardSaveFaultInjector()
    {
    }

    RewardSaveRecoveryOptions::RewardSaveRecoveryOptions()
        : createBackup( true ),
          enableDirectorySync( true ),
          faultInjector( NULL )
    {
    }

    RewardSaveCommitResult::RewardSaveCommitResult()
        : success( false ),
          committed( false ),
          backupCreated( false ),
          directorySynced( false )
    {
    }

    std::string RewardSaveRecovery::TemporaryPath( const std::string& sidecarPath )
    {
        return sidecarPath + ".tmp";
    }

    std::string RewardSaveRecovery::BackupPath( const std::string& sidecarPath )
    {
        return sidecarPath + ".bak";
    }

    std::string RewardSaveRecovery::MakeCorruptPath( const std::string& sidecarPath )
    {
        const std::string base = sidecarPath + ".corrupt-" +
            std::to_string( static_cast< long long >( std::time( NULL ) ) ) + "-" +
            std::to_string( ProcessId() );
        std::string candidate = base;
        int suffix = 1;
        while( Exists( candidate ) && suffix < 100 )
        {
            candidate = base + "-" + std::to_string( suffix );
            ++suffix;
        }
        if( Exists( candidate ) )
        {
            return std::string();
        }
        return candidate;
    }

    bool RewardSaveRecovery::Exists( const std::string& path )
    {
#if defined( _WIN32 )
        struct _stat info;
        return _stat( path.c_str(), &info ) == 0;
#else
        struct stat info;
        return stat( path.c_str(), &info ) == 0;
#endif
    }

    bool RewardSaveRecovery::ReadFile( const std::string& path,
                                       std::string& bytes,
                                       std::size_t maxSize,
                                       std::string& error )
    {
        bytes.clear();
        error.clear();

        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        if( !input.is_open() )
        {
            error = "cannot open sidecar";
            return false;
        }
        input.seekg( 0, std::ios::end );
        const std::streamoff size = input.tellg();
        if( size < 0 )
        {
            error = "cannot determine sidecar size";
            return false;
        }
        if( static_cast< std::uint64_t >( size ) > maxSize )
        {
            error = "sidecar exceeds the maximum file size";
            return false;
        }
        input.seekg( 0, std::ios::beg );
        bytes.resize( static_cast< std::size_t >( size ) );
        if( size > 0 )
        {
            input.read( &bytes[ 0 ], size );
            if( !input )
            {
                error = "cannot read sidecar";
                bytes.clear();
                return false;
            }
        }
        return true;
    }

    bool RewardSaveRecovery::RemoveFile( const std::string& path )
    {
        if( std::remove( path.c_str() ) == 0 )
        {
            return true;
        }
        return !Exists( path );
    }

    bool RewardSaveRecovery::Quarantine( const std::string& path,
                                         std::string& quarantinedPath,
                                         std::string& error )
    {
        quarantinedPath.clear();
        error.clear();

        if( !Exists( path ) )
        {
            error = "cannot quarantine a missing sidecar";
            return false;
        }
        const std::string candidate = MakeCorruptPath( path );
        if( candidate.empty() )
        {
            error = "cannot allocate a unique quarantine name";
            return false;
        }
        if( !ReplaceFile( path, candidate, error ) )
        {
            return false;
        }
        quarantinedPath = candidate;
        return true;
    }

    RewardSaveCommitResult RewardSaveRecovery::Commit(
        const std::string& sidecarPath,
        const std::string& bytes,
        const RewardSaveRecoveryOptions& options,
        std::size_t maxSize )
    {
        RewardSaveCommitResult result;
        if( sidecarPath.empty() )
        {
            result.error = "empty sidecar path";
            return result;
        }
        if( bytes.empty() )
        {
            result.error = "refusing to write an empty sidecar";
            return result;
        }
        if( bytes.size() > maxSize )
        {
            result.error = "sidecar exceeds the maximum file size";
            return result;
        }
        if( ShouldFail( options, RewardSaveWriteStage::BeforeTemporaryWrite ) )
        {
            result.error = "simulated interruption before the temporary write";
            return result;
        }

        const std::string temporary = TemporaryPath( sidecarPath );
        const std::string backup = BackupPath( sidecarPath );
        const std::string backupTemporary = backup + ".tmp";

        RemoveFile( temporary );
        if( !WriteNewFileSynced( temporary, bytes, result.error ) )
        {
            return result;
        }
        if( ShouldFail( options, RewardSaveWriteStage::AfterTemporaryWrite ) )
        {
            result.error = "simulated interruption after the temporary write";
            return result;
        }
        if( ShouldFail( options, RewardSaveWriteStage::AfterTemporarySync ) )
        {
            result.error = "simulated interruption after the temporary sync";
            return result;
        }

        std::string verified;
        std::string verifyError;
        if( !ReadFile( temporary, verified, maxSize, verifyError ) ||
            verified != bytes )
        {
            RemoveFile( temporary );
            result.error = "temporary sidecar verification failed";
            return result;
        }

        if( Exists( sidecarPath ) && options.createBackup )
        {
            if( ShouldFail( options, RewardSaveWriteStage::BeforeBackupWrite ) )
            {
                result.error = "simulated interruption before the backup";
                return result;
            }
            std::string existing;
            if( !ReadFile( sidecarPath, existing, maxSize, result.error ) )
            {
                RemoveFile( temporary );
                return result;
            }
            RemoveFile( backupTemporary );
            if( !WriteNewFileSynced( backupTemporary, existing, result.error ) )
            {
                RemoveFile( temporary );
                return result;
            }
            std::string backupVerified;
            if( !ReadFile( backupTemporary, backupVerified, maxSize, verifyError ) ||
                backupVerified != existing )
            {
                RemoveFile( backupTemporary );
                RemoveFile( temporary );
                result.error = "backup verification failed";
                return result;
            }
            if( !ReplaceFile( backupTemporary, backup, result.error ) )
            {
                RemoveFile( backupTemporary );
                RemoveFile( temporary );
                return result;
            }
            result.backupCreated = true;
            if( ShouldFail( options, RewardSaveWriteStage::AfterBackupWrite ) )
            {
                result.error = "simulated interruption after the backup";
                return result;
            }
        }

        if( ShouldFail( options, RewardSaveWriteStage::BeforeRename ) )
        {
            result.error = "simulated interruption before the rename";
            return result;
        }
        if( !ReplaceFile( temporary, sidecarPath, result.error ) )
        {
            RemoveFile( temporary );
            return result;
        }
        result.committed = true;

        if( ShouldFail( options, RewardSaveWriteStage::AfterRename ) )
        {
            result.error = "simulated interruption after the rename";
            return result;
        }

        if( options.enableDirectorySync )
        {
            if( ShouldFail( options, RewardSaveWriteStage::BeforeDirectorySync ) )
            {
                result.error = "simulated interruption before the directory sync";
                return result;
            }
            result.directorySynced = SyncParentDirectory( sidecarPath );
            if( ShouldFail( options, RewardSaveWriteStage::AfterDirectorySync ) )
            {
                result.error = "simulated interruption after the directory sync";
                return result;
            }
        }

        result.success = true;
        return result;
    }
}
