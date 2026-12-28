#include "platform.h"
#include "acme/_operating_system.h"
#pragma comment(lib, "Shlwapi.lib")
#include "NFSProg.h"
#include "FileTable.h"
#include <winioctl.h>
#include <string.h>
#include <io.h>
#include <direct.h>
#include <sys/stat.h>
#include <assert.h>
#include <string>
#include <windows.h>
#include <time.h>
#include <share.h>
#include <process.h>
#include "shlwapi.h"
#include "nfs.h"
#include "acme/filesystem/file/memory_file.h"
#include "acme/filesystem/filesystem/file_context.h"
#include "acme/parallelization/synchronous_lock.h"
#include "acme/platform/node.h"
#define BUFFER_SIZE 1000
#if defined(_DEBUG)
#define PRINT_EXTRA_LOG 9
#else
#define PRINT_EXTRA_LOG 9
#endif
#include <winnt.h>

::string NfsProcessPath(const_char_pointer path);

static ::u32 __stdcall NFS3ProcCleanupThreadProc(void * lpParameter)
{
   CNFS3Prog * pProg;

   pProg = (CNFS3Prog *)lpParameter;
   pProg->RunCleanup();

   return 0;
}
opaque::opaque()
{
    length = 0;
    contents = NULL;
}

opaque::opaque(uint32 len)
{
    contents = NULL;
    SetSize(len);
}

opaque::~opaque()
{
    delete[] contents;
}

void opaque::SetSize(uint32 len)
{
    delete[] contents;
    length = len;
    contents = new ::u8[length];
    memset(contents, 0, length);
}

nfs_fh3::nfs_fh3() : opaque(NFS3_FHSIZE)
{
}

nfs_fh3::~nfs_fh3()
{
}

filename3::filename3() : opaque()
{
    name = NULL;
}

filename3::~filename3()
{
}

void filename3::SetSize(uint32 len)
{
    opaque::SetSize(len + 1);
    length = len;
    name = (::i8 *)contents;
}

void filename3::Set(const_char_pointer str)
{
   auto len = strlen(str);
    SetSize((uint32) len);
    strcpy_s(name, (len + 1), str);
}

nfspath3::nfspath3() : opaque()
{
    path = NULL;
}

nfspath3::~nfspath3()
{
}

void nfspath3::SetSize(uint32 len)
{
    opaque::SetSize(len + 1);
    length = len;
    path = (::i8 *)contents;
}

void nfspath3::Set(const ::file::path &pathParam)
{
   auto len = strlen(pathParam);
    SetSize((uint32) len);
    strcpy_s(path, (len + 1), pathParam);
}

typedef nfsstat3(CNFS3Prog::*PPROC)(void);

CNFS3Prog::CNFS3Prog(nfs * pnfs) : CRPCProg(pnfs)
{
    m_nUID = m_nGID = 0;

    m_pmutexCleanup = m_pnfs->create_newø<::parallelization::mutex>();
    m_hThreadCleanup = (HANDLE)_beginthreadex(NULL, 0, NFS3ProcCleanupThreadProc, this, 0, &m_idThreadCleanup);  //begin thread
}

CNFS3Prog::~CNFS3Prog()
{
    m_bStopCleanup = true;
    if (m_hThreadCleanup != NULL) {
        WaitForSingleObject(m_hThreadCleanup, 2000);
        CloseHandle(m_hThreadCleanup);
        m_hThreadCleanup = NULL;
    }
}

void CNFS3Prog::SetUserID(::u32 nUID, ::u32 nGID)
{
    m_nUID = nUID;
    m_nGID = nGID;
}


void CNFS3Prog::CloseCachedFile(const_char_pointer path)
{
    if (path == NULL) {
        return;
    }

    _synchronous_lock synchronouslock(m_pmutexCleanup, m_pmutexCleanup, SYNCHRONOUS_LOCK_SUFFIX);
    auto pfileitem = get_item_by_path(path);
    if (pfileitem && pfileitem->m_t.m_pLastFile) {
        fflush(pfileitem->m_t.m_pLastFile);
        fclose(pfileitem->m_t.m_pLastFile);
        pfileitem->m_t.m_pLastFile = nullptr;
    }
}


void CNFS3Prog::FlushCachedFile(const_char_pointer path)
{
    if (path == NULL) {
        return;
    }

    _synchronous_lock synchronouslock(m_pmutexCleanup, m_pmutexCleanup, SYNCHRONOUS_LOCK_SUFFIX);
    auto pfileitem = get_item_by_path(path);
    if (pfileitem && pfileitem->m_t.m_pLastFile) {
        fflush(pfileitem->m_t.m_pLastFile);
    }
}


void CNFS3Prog::RunCleanup()
{

   while (!m_bStopCleanup)
   {

      Sleep(1000);

      if (m_bStopCleanup)
      {
         break;
      }

      {
         _synchronous_lock synchronouslock(m_pmutexCleanup, m_pmutexCleanup, SYNCHRONOUS_LOCK_SUFFIX);

         for (int i = 0; i < m_filehandleaCleanup.size(); )
         {

            ::u64 handleId = m_filehandleaCleanup[i];
            auto pNode = get_item_by_handle(handleId);

            if (pNode == NULL)
            {
               m_filehandleaCleanup.erase_at(i);

               continue;
            }

            auto pItem = &pNode->m_t;

            if (pItem->m_pLastFile == nullptr)
            {
               m_filehandleaCleanup.erase_at(i);

               continue;
            }

            if (pItem->m_timeLastFile.elapsed() > 1_s)
            {

               fflush(pItem->m_pLastFile);
               fclose(pItem->m_pLastFile);
               pItem->m_pLastFile = nullptr;

               m_filehandleaCleanup.erase_at(i);

               continue;

            }

            i++;

         }

      }

   }

}


int CNFS3Prog::Process(IInputStream *pInStream, IOutputStream *pOutStream, ProcessParam *pParam)
{
    static PPROC pf[] = { 
        &CNFS3Prog::ProcedureNULL, &CNFS3Prog::ProcedureGETATTR, &CNFS3Prog::ProcedureSETATTR, 
        &CNFS3Prog::ProcedureLOOKUP, &CNFS3Prog::ProcedureACCESS, &CNFS3Prog::ProcedureREADLINK, 
        &CNFS3Prog::ProcedureREAD, &CNFS3Prog::ProcedureWRITE1, &CNFS3Prog::ProcedureCREATE, 
        &CNFS3Prog::ProcedureMKDIR, &CNFS3Prog::ProcedureSYMLINK, &CNFS3Prog::ProcedureMKNOD, 
        &CNFS3Prog::ProcedureREMOVE, &CNFS3Prog::ProcedureRMDIR, &CNFS3Prog::ProcedureRENAME, 
        &CNFS3Prog::ProcedureLINK, &CNFS3Prog::ProcedureREADDIR, &CNFS3Prog::ProcedureREADDIRPLUS,
        &CNFS3Prog::ProcedureFSSTAT, &CNFS3Prog::ProcedureFSINFO, &CNFS3Prog::ProcedurePATHCONF,
        &CNFS3Prog::ProcedureCOMMIT
    };

    nfsstat3 stat = NULL;

	struct tm current;
	time_t now;

	time(&now);
	localtime_s(&current, &now);

	PrintLog("[%02d:%02d:%02d] NFS ", current.tm_hour, current.tm_min, current.tm_sec);

    if (pParam->nProc >= sizeof(pf) / sizeof(PPROC)) {
        ProcedureNOIMP();
        PrintLog("\n");

        return PRC_NOTIMP;
    }

    m_pInStream = pInStream;
    m_pOutStream = pOutStream;
    m_pParam = pParam;
    m_nResult = PRC_OK;

    try {
        stat = (this->*pf[pParam->nProc])();
    } catch (const std::runtime_error& re) {
        m_nResult = PRC_FAIL;
        PrintLog("Runtime error: ");
        PrintLog(re.what());
    } catch (const std::exception& ex) {
        m_nResult = PRC_FAIL;
        PrintLog("Exception: ");
        PrintLog(ex.what());
    } catch (...) {
        m_nResult = PRC_FAIL;
        PrintLog("Unknown failure: Possible memory corruption");
    }

    PrintLog(" ");

    if (stat != NULL) {
        switch (stat) {
            case NFS3_OK:
                PrintLog("OK");
                break;
            case NFS3ERR_PERM:
                PrintLog("PERM");
                break;
            case NFS3ERR_NOENT:
                PrintLog("NOENT");
                break;
            case NFS3ERR_IO:
                PrintLog("IO");
                break;
            case NFS3ERR_NXIO:
                PrintLog("NXIO");
                break;
            case NFS3ERR_ACCES:
                PrintLog("ACCESS");
                break;
            case NFS3ERR_EXIST:
                PrintLog("EXIST");
                break;
            case NFS3ERR_XDEV:
                PrintLog("XDEV");
                break;
            case NFS3ERR_NODEV:
                PrintLog("NODEV");
                break;
            case NFS3ERR_NOTDIR:
                PrintLog("NOTDIR");
                break;
            case NFS3ERR_ISDIR:
                PrintLog("ISDIR");
                break;
            case NFS3ERR_INVAL:
                PrintLog("INVAL");
                break;
            case NFS3ERR_FBIG:
                PrintLog("FBIG");
                break;
            case NFS3ERR_NOSPC:
                PrintLog("NOSPC");
                break;
            case NFS3ERR_ROFS:
                PrintLog("ROFS");
                break;
            case NFS3ERR_MLINK:
                PrintLog("MLINK");
                break;
            case NFS3ERR_NAMETOOLONG:
                PrintLog("NAMETOOLONG");
                break;
            case NFS3ERR_NOTEMPTY:
                PrintLog("NOTEMPTY");
                break;
            case NFS3ERR_DQUOT:
                PrintLog("DQUOT");
                break;
            case NFS3ERR_STALE:
                PrintLog("STALE");
                break;
            case NFS3ERR_REMOTE:
                PrintLog("REMOTE");
                break;
            case NFS3ERR_BADHANDLE:
                PrintLog("BADHANDLE");
                break;
            case NFS3ERR_NOT_SYNC:
                PrintLog("NOT_SYNC");
                break;
            case NFS3ERR_BAD_COOKIE:
                PrintLog("BAD_COOKIE");
                break;
            case NFS3ERR_NOTSUPP:
                PrintLog("NOTSUPP");
                break;
            case NFS3ERR_TOOSMALL:
                PrintLog("TOOSMALL");
                break;
            case NFS3ERR_SERVERFAULT:
                PrintLog("SERVERFAULT");
                break;
            case NFS3ERR_BADTYPE:
                PrintLog("BADTYPE");
                break;
            case NFS3ERR_JUKEBOX:
                PrintLog("JUKEBOX");
                break;
            default:
                assert(false);
                break;
        }
    }

    PrintLog("\n");

    return m_nResult;
}

nfsstat3 CNFS3Prog::ProcedureNULL(void)
{
    PrintLog("NULL");
    return NFS3_OK;
}

nfsstat3 CNFS3Prog::ProcedureGETATTR(void)
{
    ::file::path path;
    fattr3 obj_attributes;
    nfsstat3 stat;

    PrintLog("GETATTR");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    stat = CheckFile(cStr);
	//printf("\nscanned file %s\n", path);
    if (stat == NFS3ERR_NOENT) {
        stat = NFS3ERR_STALE;
    } else if (stat == NFS3_OK) {
        if (!GetFileAttributesForNFS(cStr, &obj_attributes)) {
            stat = NFS3ERR_IO;
        }
    }

    Write(&stat);

    if (stat == NFS3_OK) {
        Write(&obj_attributes);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureSETATTR(void)
{
   ::file::path path;
    sattr3 new_attributes;
    sattrguard3 guard;
    wcc_data obj_wcc;
    nfsstat3 stat;
    int nMode;
    FILE *pFile;
    HANDLE hFile;
    FILETIME fileTime;
    SYSTEMTIME systemTime;

    PrintLog("SETATTR");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    Read(&new_attributes);
    Read(&guard);
    stat = CheckFile(cStr);
    obj_wcc.before.attributes_follow = GetFileAttributesForNFS(cStr, &obj_wcc.before.attributes);

    if (stat == NFS3_OK) {
        CloseCachedFile(cStr);
        ::wstring wstrPath(NfsProcessPath(cStr));

        if (new_attributes.mode.set_it) {
            nMode = 0;

            if ((new_attributes.mode.mode & 0x100) != 0) {
                nMode |= S_IREAD;
            }

            // Always set read and write permissions (deliberately implemented this way)
            nMode |= S_IWRITE;

            if (_wchmod(wstrPath.c_str(), nMode) != 0) {
                stat = NFS3ERR_INVAL;
            }
        }

        // deliberately not implemented because we cannot reflect uid/gid on windows (easily)
        if (new_attributes.uid.set_it){}
        if (new_attributes.gid.set_it){}

        if (new_attributes.mtime.set_it != DONT_CHANGE || new_attributes.atime.set_it != DONT_CHANGE) {
            hFile = CreateFileW(wstrPath.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0);
            if (hFile != INVALID_HANDLE_VALUE) {
                GetSystemTime(&systemTime);
                SystemTimeToFileTime(&systemTime, &fileTime);
                FILETIME ftAtime{}, ftMtime{};
                const FILETIME * pAtime = NULL;
                const FILETIME * pMtime = NULL;

                if (new_attributes.atime.set_it == SET_TO_SERVER_TIME) {
                    pAtime = &fileTime;
                } else if (new_attributes.atime.set_it == SET_TO_CLIENT_TIME) {
                    ftAtime = POSIXToFileTime(new_attributes.atime.atime);
                    pAtime = &ftAtime;
                }

                if (new_attributes.mtime.set_it == SET_TO_SERVER_TIME) {
                    pMtime = &fileTime;
                } else if (new_attributes.mtime.set_it == SET_TO_CLIENT_TIME) {
                    ftMtime = POSIXToFileTime(new_attributes.mtime.mtime);
                    pMtime = &ftMtime;
                }

                SetFileTime(hFile, NULL, pAtime, pMtime);
                CloseHandle(hFile);
            }
        }

        if (new_attributes.size.set_it) {
            pFile = _wfsopen(wstrPath.c_str(), L"r+b", _SH_DENYNO);
            if (pFile != NULL) {
                int filedes = _fileno(pFile);
                _chsize_s(filedes, new_attributes.size.size);
                fclose(pFile);
            }
        }
    }

    obj_wcc.after.attributes_follow = GetFileAttributesForNFS(cStr, &obj_wcc.after.attributes);

    Write(&stat);
    Write(&obj_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureLOOKUP(void)
{
    ::i8 *path;
    nfs_fh3 object;
    post_op_attr obj_attributes;
    post_op_attr dir_attributes;
    nfsstat3 stat;

    PrintLog("LOOKUP");

    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);

    path = GetFullPath(dirName, fileName);
    stat = CheckFile((::i8*)dirName.c_str(), path);

    if (stat == NFS3_OK) {
        GetFileHandle(path, &object);
        obj_attributes.attributes_follow = GetFileAttributesForNFS(path, &obj_attributes.attributes);
    }

    dir_attributes.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_attributes.attributes);

    Write(&stat);

    if (stat == NFS3_OK) {
        Write(&object);
        Write(&obj_attributes);
    }

    Write(&dir_attributes);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureACCESS(void)
{
   ::file::path path;
    uint32 access;
    post_op_attr obj_attributes;
    nfsstat3 stat;

    PrintLog("ACCESS");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    Read(&access);
    stat = CheckFile(cStr);

    if (stat == NFS3ERR_NOENT) {
        stat = NFS3ERR_STALE;
    }

    obj_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &obj_attributes.attributes);

    Write(&stat);
    Write(&obj_attributes);

    if (stat == NFS3_OK) {
        Write(&access);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureREADLINK(void)
{
    PrintLog("READLINK");
    ::file::path path;
    ::i8 *pMBBuffer = 0;

    post_op_attr symlink_attributes;
    nfspath3 data = nfspath3();

    //opaque data;
    nfsstat3 stat;

    HANDLE hFile;
    REPARSE_DATA_BUFFER *lpOutBuffer;
    lpOutBuffer = (REPARSE_DATA_BUFFER*)malloc(MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
    DWORD bytesReturned;

    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    stat = CheckFile(cStr);
    if (stat == NFS3_OK) {

        hFile = CreateFile(wstring(cStr), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_REPARSE_POINT | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);

        if (hFile == INVALID_HANDLE_VALUE) {
            stat = NFS3ERR_IO;
        }
        else
        {
            lpOutBuffer = (REPARSE_DATA_BUFFER*)malloc(MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
            if (!lpOutBuffer) {
                stat = NFS3ERR_IO;
            }
            else {
                DeviceIoControl(hFile, FSCTL_GET_REPARSE_POINT, NULL, 0, lpOutBuffer, MAXIMUM_REPARSE_DATA_BUFFER_SIZE, &bytesReturned, NULL);
                ::string finalSymlinkPath;
                if (lpOutBuffer->ReparseTag == IO_REPARSE_TAG_SYMLINK || lpOutBuffer->ReparseTag == IO_REPARSE_TAG_MOUNT_POINT)
                {
                    if (lpOutBuffer->ReparseTag == IO_REPARSE_TAG_SYMLINK)
                    {
                        size_t plen = lpOutBuffer->SymbolicLinkReparseBuffer.PrintNameLength / sizeof(WCHAR);
                        WCHAR *szPrintName = new WCHAR[plen + 1];
                        wcsncpy_s(szPrintName, plen + 1, &lpOutBuffer->SymbolicLinkReparseBuffer.PathBuffer[lpOutBuffer->SymbolicLinkReparseBuffer.PrintNameOffset / sizeof(WCHAR)], plen);
                        szPrintName[plen] = 0;
                        wstring wStringTemp(szPrintName);
                        delete[] szPrintName;
                        ::string cPrintName(wStringTemp);
                        finalSymlinkPath.assign(cPrintName);
                        // TODO: Revisit with cleaner solution
                        if (!PathIsRelativeA(cPrintName.c_str()))
                        {
                            ::string strFromChar;
                            strFromChar.append("\\\\?\\");
                            strFromChar.append(cPrintName);
                            ::i8 *target = _strdup(strFromChar.c_str());
                            // remove last folder
                            auto lastFolderIndex = path.rear_find_index('\\');
                            if (lastFolderIndex>= 0) {
                                path = path.substr(0, lastFolderIndex);
                            }
                            ::i8 szOut[MAX_PATH] = "";
                            PathRelativePathToA(szOut, cStr, FILE_ATTRIBUTE_DIRECTORY, target, FILE_ATTRIBUTE_DIRECTORY);
                            ::string symlinkPath(szOut);
                            finalSymlinkPath.assign(symlinkPath);
                        }
                    }

                    // TODO: Revisit with cleaner solution
                    if (lpOutBuffer->ReparseTag == IO_REPARSE_TAG_MOUNT_POINT)
                    {
                        size_t slen = lpOutBuffer->MountPointReparseBuffer.SubstituteNameLength / sizeof(WCHAR);
                        WCHAR *szSubName = new WCHAR[slen + 1];
                        wcsncpy_s(szSubName, slen + 1, &lpOutBuffer->MountPointReparseBuffer.PathBuffer[lpOutBuffer->MountPointReparseBuffer.SubstituteNameOffset / sizeof(WCHAR)], slen);
                        szSubName[slen] = 0;
                        wstring wStringTemp(szSubName);
                        delete[] szSubName;
                        ::string target(wStringTemp);
                        target.index_erase((character_count)0, (character_count)2);
                        target.insert(0, '\\');
                        target.insert(0, '\\');
                        // remove last folder, see above
                        auto lastFolderIndex = path.rear_find_index('\\');
                        if (lastFolderIndex >= 0) {
                            path = path.substr(0, lastFolderIndex);
                        }
                        ::i8 szOut[MAX_PATH] = "";
                        PathRelativePathToA(szOut, cStr, FILE_ATTRIBUTE_DIRECTORY, target.c_str(), FILE_ATTRIBUTE_DIRECTORY);
                        ::string symlinkPath = szOut;
                        finalSymlinkPath.assign(symlinkPath);
                    }

                    // write path always with / separator, so windows created symlinks work too
                    /// std::replace(finalSymlinkPath.begin(), finalSymlinkPath.end(), '\\', '/');
                    //::i8 *result = _strdup(finalSymlinkPath.c_str());
                    ::file::path result(finalSymlinkPath);
                    data.Set(result);
                }
                free(lpOutBuffer);
            }
        }
        CloseHandle(hFile);
    }

    symlink_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &symlink_attributes.attributes);

    Write(&stat);
    Write(&symlink_attributes);
    if (stat == NFS3_OK) {
        Write(&data);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureREAD(void)
{
   ::file::path path;
    offset3 offset;
    count3 count;
    post_op_attr file_attributes{};
    bool eof = false;
    opaque data;
    nfsstat3 stat;

    PrintLog("READ");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    Read(&offset);
    Read(&count);

    if (cStr == NULL) {
        stat = NFS3ERR_STALE;
    } else {
        ::wstring wstrPath(NfsProcessPath(cStr));
        HANDLE hFile = CreateFileW(
            wstrPath.c_str(),
            GENERIC_READ | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

        if (hFile != INVALID_HANDLE_VALUE) {
            BY_HANDLE_FILE_INFORMATION info{};
            ULONGLONG fileSize = 0;
            if (GetFileInformationByHandle(hFile, &info)) {
                fileSize = ((ULONGLONG)info.nFileSizeHigh << 32) | info.nFileSizeLow;
                fattr3 & attr = file_attributes.attributes;
                attr.type = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? NF3LNK
                    : ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? NF3DIR : NF3REG);
                attr.mode = 0x49 | 0x124 | 0x92;
                attr.nlink = info.nNumberOfLinks;
                attr.uid = m_nUID;
                attr.gid = m_nGID;
                attr.size = fileSize;
                attr.used = fileSize;
                attr.rdev.specdata1 = 0;
                attr.rdev.specdata2 = 0;
                attr.fsid = 7;
                attr.fileid = get_file_handle(cStr).m_ll;
                FileTimeToNFSTime(info.ftLastAccessTime, attr.atime);
                FileTimeToNFSTime(info.ftLastWriteTime, attr.mtime);
                attr.ctime = attr.mtime;
                file_attributes.attributes_follow = true;
            }

            data.SetSize(count);
            LARGE_INTEGER liOffset{};
            liOffset.QuadPart = (LONGLONG)offset;
            DWORD dwRead = 0;

            if (SetFilePointerEx(hFile, liOffset, NULL, FILE_BEGIN) &&
                (count == 0 || ReadFile(hFile, data.contents, count, &dwRead, NULL))) {
                count = (count3)dwRead;
                data.length = count;
                eof = ((offset + (offset3)dwRead) >= fileSize);
                stat = NFS3_OK;
            } else {
                DWORD dwErr = GetLastError();
                stat = (dwErr == ERROR_ACCESS_DENIED) ? NFS3ERR_ACCES : NFS3ERR_IO;
            }

            CloseHandle(hFile);
        } else {
            DWORD dwErr = GetLastError();
            if (dwErr == ERROR_ACCESS_DENIED) {
                stat = NFS3ERR_ACCES;
            } else if (dwErr == ERROR_FILE_NOT_FOUND || dwErr == ERROR_PATH_NOT_FOUND) {
                stat = NFS3ERR_NOENT;
            } else {
                stat = NFS3ERR_IO;
            }
            if (stat != NFS3ERR_NOENT) {
                file_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &file_attributes.attributes);
            }
        }
    }

    Write(&stat);
    Write(&file_attributes);

    if (stat == NFS3_OK) {
        Write(&count);
        Write(&eof);
        Write(&data);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureWRITE1(void)
{
   ::file::path path;
   offset3 offset;
   count3 count;
   stable_how stable;
   opaque data;
   wcc_data file_wcc{};
   writeverf3 verf = 0;
   nfsstat3 stat;

   PrintLog("WRITE");
   bool validHandle = GetPath(path);
   const_char_pointer cStr = validHandle ? path.c_str() : NULL;
   Read(&offset);
   Read(&count);
   Read(&stable);
#if PRINT_EXTRA_LOG > 6
   {
   ::string strExtraLog;
   strExtraLog.formatf("[0x%016llx, 0x%08x](%lld, %d) %d valid_handle=%d", offset, count, offset, count, stable, validHandle);
   PrintLog(strExtraLog);
}
#endif
    Read(&data);

    if (cStr == NULL) {
        stat = NFS3ERR_STALE;
    } else {
        ::wstring wstrPath(NfsProcessPath(cStr));
        HANDLE hFile = CreateFileW(
            wstrPath.c_str(),
            GENERIC_WRITE | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

        if (hFile != INVALID_HANDLE_VALUE) {
            BY_HANDLE_FILE_INFORMATION infoBefore{};
            DWORD nLinks = 1;
            if (GetFileInformationByHandle(hFile, &infoBefore)) {
                file_wcc.before.attributes_follow = true;
                file_wcc.before.attributes.size = ((ULONGLONG)infoBefore.nFileSizeHigh << 32) | infoBefore.nFileSizeLow;
                FileTimeToNFSTime(infoBefore.ftLastWriteTime, file_wcc.before.attributes.mtime);
                file_wcc.before.attributes.ctime = file_wcc.before.attributes.mtime;
                nLinks = infoBefore.nNumberOfLinks;
            }

            LARGE_INTEGER liOffset{};
            liOffset.QuadPart = (LONGLONG)offset;
            DWORD dwWritten = 0;

            if (!SetFilePointerEx(hFile, liOffset, NULL, FILE_BEGIN) ||
                (data.length > 0 && !WriteFile(hFile, data.contents, data.length, &dwWritten, NULL))) {
                DWORD dwErr = GetLastError();
                stat = (dwErr == ERROR_ACCESS_DENIED) ? NFS3ERR_ACCES : NFS3ERR_IO;
            } else {
                count = (count3)dwWritten;
                if (stable != UNSTABLE) {
                    FlushFileBuffers(hFile);
                }
                // Report FILE_SYNC even for UNSTABLE writes (RFC 1813 permits committing
                // to a higher stability level). This prevents OpenBSD's nfs_flush() from
                // accumulating thousands of B_NEEDCOMMIT buffers and re-sending the entire
                // file as synchronous FILE_SYNC writes after its small COMMIT vector fills.
                stable = FILE_SYNC;
                stat = NFS3_OK;
            }

            // Close immediately so NTFS finalizes ftLastWriteTime and size
            // before file_wcc.after is read and returned to the client.
            CloseHandle(hFile);

            WIN32_FILE_ATTRIBUTE_DATA fadAfter{};
            if (GetFileAttributesExW(wstrPath.c_str(), GetFileExInfoStandard, &fadAfter)) {
                fattr3 & attr = file_wcc.after.attributes;
                attr.type = (fadAfter.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? NF3LNK
                    : ((fadAfter.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? NF3DIR : NF3REG);
                attr.mode = 0x49 | 0x124 | 0x92;
                attr.nlink = nLinks;
                attr.uid = m_nUID;
                attr.gid = m_nGID;
                attr.size = ((ULONGLONG)fadAfter.nFileSizeHigh << 32) | fadAfter.nFileSizeLow;
                attr.used = attr.size;
                attr.rdev.specdata1 = 0;
                attr.rdev.specdata2 = 0;
                attr.fsid = 7;
                attr.fileid = get_file_handle(cStr).m_ll;
                FileTimeToNFSTime(fadAfter.ftLastAccessTime, attr.atime);
                FileTimeToNFSTime(fadAfter.ftLastWriteTime, attr.mtime);
                attr.ctime = attr.mtime;
                file_wcc.after.attributes_follow = true;
            }
        } else {
            DWORD dwErr = GetLastError();
            if (dwErr == ERROR_ACCESS_DENIED) {
                stat = NFS3ERR_ACCES;
            } else if (dwErr == ERROR_FILE_NOT_FOUND || dwErr == ERROR_PATH_NOT_FOUND) {
                stat = NFS3ERR_STALE;
            } else {
                stat = NFS3ERR_IO;
            }
        }

        verf = system()->m_timeStart.m_iSecond;
    }

    Write(&stat);
    Write(&file_wcc);

    if (stat == NFS3_OK) {
        Write(&count);
        Write(&stable);
        Write(&verf);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureCREATE(void)
{
    ::i8 *path;
    createhow3 how;
    post_op_fh3 obj;
    post_op_attr obj_attributes;
    wcc_data dir_wcc;
    nfsstat3 stat;

    PrintLog("CREATE");
    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);
    path = GetFullPath(dirName, fileName);
    Read(&how);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    if (path == NULL) {
        stat = NFS3ERR_STALE;
    } else {
        CloseCachedFile(path);
        ::wstring wstrPath(NfsProcessPath(path));
        DWORD dwCreationDisposition = (how.mode == GUARDED || how.mode == EXCLUSIVE) ? CREATE_NEW : OPEN_ALWAYS;
        HANDLE hNewFile = CreateFileW(wstrPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, dwCreationDisposition, FILE_ATTRIBUTE_NORMAL, NULL);

        if (hNewFile != INVALID_HANDLE_VALUE) {
            if (how.mode == UNCHECKED && how.obj_attributes.size.set_it) {
                LARGE_INTEGER liSize;
                liSize.QuadPart = (LONGLONG)how.obj_attributes.size.size;
                SetFilePointerEx(hNewFile, liSize, NULL, FILE_BEGIN);
                SetEndOfFile(hNewFile);
            }
            CloseHandle(hNewFile);
            stat = NFS3_OK;
        } else {
            DWORD dwErr = GetLastError();
            if (dwErr == ERROR_FILE_EXISTS || dwErr == ERROR_ALREADY_EXISTS) {
                stat = NFS3ERR_EXIST;
            } else if (dwErr == ERROR_PATH_NOT_FOUND || dwErr == ERROR_FILE_NOT_FOUND) {
                stat = NFS3ERR_STALE;
            } else if (dwErr == ERROR_ACCESS_DENIED) {
                stat = NFS3ERR_ACCES;
            } else {
                stat = NFS3ERR_IO;
            }
        }
    }

    if (stat == NFS3_OK) {
        obj.handle_follows = GetFileHandle(path, &obj.handle);
        obj_attributes.attributes_follow = GetFileAttributesForNFS(path, &obj_attributes.attributes);
    }
    
    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);

    if (stat == NFS3_OK) {
        Write(&obj);
        Write(&obj_attributes);
    }

    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureMKDIR(void)
{
    ::i8 *path;
    sattr3 attributes;
    post_op_fh3 obj;
    post_op_attr obj_attributes;
    wcc_data dir_wcc;
    nfsstat3 stat;

    PrintLog("MKDIR");

    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);
    path = GetFullPath(dirName, fileName);
    Read(&attributes);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    int result = (path != NULL) ? _wmkdir(::wstring(NfsProcessPath(path)).c_str()) : -1;

    if (result == 0) {
        stat = NFS3_OK;
        obj.handle_follows = GetFileHandle(path, &obj.handle);
        obj_attributes.attributes_follow = GetFileAttributesForNFS(path, &obj_attributes.attributes);
    } else if (errno == EEXIST) {
        PrintLog("Directory already exists.");
        stat = NFS3ERR_EXIST;
    } else if (errno == ENOENT) {
        stat = NFS3ERR_NOENT;
    } else {
        stat = CheckFile(path);

        if (stat != NFS3_OK) {
            stat = NFS3ERR_IO;
        }
    }

    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);

    if (stat == NFS3_OK) {
        Write(&obj);
        Write(&obj_attributes);
    }

    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureSYMLINK(void)
{
    PrintLog("SYMLINK");

    ::i8* path;
    post_op_fh3 obj;
    post_op_attr obj_attributes;
    wcc_data dir_wcc{};
    nfsstat3 stat;

    diropargs3 where;
    symlinkdata3 symlink;

    DWORD targetFileAttr;
    DWORD dwFlags;

    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);
    path = GetFullPath(dirName, fileName);

    Read(&symlink);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    _In_ LPSTR lpSymlinkFileName = path; // symlink (full path)

    // TODO: Maybe revisit this later for a cleaner solution
    // Convert target path to windows path format, maybe this could also be done
    // in a safer way by a combination of PathRelativePathTo and GetFullPathName.
    // Without this conversion nested folder symlinks do not work cross platform.
    ::file::path strFromChar(symlink.symlink_data.path);
    //strFromChar.append(symlink.symlink_data.path); // target (should be relative path));
    // std::replace(strFromChar.begin(), strFromChar.end(), '/', '\\');
    _In_ LPSTR lpTargetFileName = const_cast<LPSTR>(strFromChar.c_str());

    ::string fullTargetPath = dirName + ::string("\\") + ::string(lpTargetFileName);

    // Relative path do not work with GetFileAttributes (directory are not recognized)
    // so we normalize the path before calling GetFileAttributes
    CHAR fullTargetPathNormalized[MAX_PATH];
    _In_ LPSTR fullTargetPathString = const_cast<LPSTR>(fullTargetPath.c_str());
    GetFullPathNameA(fullTargetPathString, MAX_PATH, fullTargetPathNormalized, NULL);
    targetFileAttr = GetFileAttributesA(fullTargetPathNormalized);

    dwFlags = 0x0;
	if (targetFileAttr & FILE_ATTRIBUTE_DIRECTORY) {
        dwFlags = SYMBOLIC_LINK_FLAG_DIRECTORY;
    }

    BOOLEAN failed = CreateSymbolicLinkW(wstring(lpSymlinkFileName), wstring(lpTargetFileName), dwFlags);

    if (failed != 0) {
        stat = NFS3_OK;
        obj.handle_follows = GetFileHandle(path, &obj.handle);
        obj_attributes.attributes_follow = GetFileAttributesForNFS(path, &obj_attributes.attributes);
    }
    else {
        stat = NFS3ERR_IO;
        PrintLog("An error occurs or file already exists.");
        stat = CheckFile(path);
        if (stat != NFS3_OK) {
            stat = NFS3ERR_IO;
        }
    }

    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);

    if (stat == NFS3_OK) {
        Write(&obj);
        Write(&obj_attributes);
    }

    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureMKNOD(void)
{
    diropargs3 where;
    ftype3 type;
    sattr3 attr;
    specdata3 spec;
    wcc_data dir_wcc{};
    nfsstat3 stat = NFS3ERR_NOTSUPP;

    PrintLog("MKNOD");
    Read(&where);
    Read(&type);

    if (type == NF3CHR || type == NF3BLK) {
        Read(&attr);
        Read(&spec.specdata1);
        Read(&spec.specdata2);
    } else if (type == NF3SOCK || type == NF3FIFO) {
        Read(&attr);
    }

    auto dirPath = GetFilePath(where.dir);
    if (dirPath.has_character()) {
        dir_wcc.before.attributes_follow = GetFileAttributesForNFS(dirPath.c_str(), &dir_wcc.before.attributes);
        dir_wcc.after.attributes_follow = GetFileAttributesForNFS(dirPath.c_str(), &dir_wcc.after.attributes);
    }

    Write(&stat);
    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureREMOVE(void)
{
    ::i8 *path;
    wcc_data dir_wcc;
    nfsstat3 stat;
    unsigned long returnCode;

    PrintLog("REMOVE");

    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);
    path = GetFullPath(dirName, fileName);
    stat = CheckFile((::i8*)dirName.c_str(), path);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    if (stat == NFS3_OK) {
        CloseCachedFile(path);
        DWORD fileAttr = GetFileAttributesW(::wstring(NfsProcessPath(path)).c_str());
        if (fileAttr != INVALID_FILE_ATTRIBUTES && (fileAttr & FILE_ATTRIBUTE_DIRECTORY) && (fileAttr & FILE_ATTRIBUTE_REPARSE_POINT)) {
            returnCode = EraseFolder(path);
            if (returnCode != 0) {
                if (returnCode == ERROR_DIR_NOT_EMPTY) {
                    stat = NFS3ERR_NOTEMPTY;
                } else {
                    stat = NFS3ERR_IO;
                }
            }
        } else {
            if (!EraseFile(path)) {
                stat = NFS3ERR_IO;
            }
        }
    }

    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);
    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureRMDIR(void)
{
    ::i8 *path;
    wcc_data dir_wcc;
    nfsstat3 stat;
    unsigned long returnCode;

    PrintLog("RMDIR");

    ::file::path dirName;
    ::string fileName;
    ReadDirectory(dirName, fileName);
    path = GetFullPath(dirName, fileName);
    stat = CheckFile((::i8*)dirName.c_str(), path);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    if (stat == NFS3_OK) {
        CloseCachedFile(path);
        returnCode = EraseFolder(path);
        if (returnCode != 0) {
            if (returnCode == ERROR_DIR_NOT_EMPTY) {
                stat = NFS3ERR_NOTEMPTY;
            } else {
                stat = NFS3ERR_IO;
            }
        }
    }
    
    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);
    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureRENAME(void)
{
    ::i8 pathFrom[MAXPATHLEN], *pathTo;
    wcc_data fromdir_wcc, todir_wcc;
    nfsstat3 stat;
    unsigned long returnCode;

    PrintLog("RENAME");

    ::file::path dirFromName;
    ::string fileFromName;
    ReadDirectory(dirFromName, fileFromName);
    strcpy_s(pathFrom, GetFullPath(dirFromName, fileFromName));

    ::file::path dirToName;
    ::string fileToName;
    ReadDirectory(dirToName, fileToName);
    pathTo = GetFullPath(dirToName, fileToName);

    stat = CheckFile((::i8*)dirFromName.c_str(), pathFrom);

    fromdir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirFromName.c_str(), &fromdir_wcc.before.attributes);
    todir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirToName.c_str(), &todir_wcc.before.attributes);
    
    if (stat == NFS3_OK) {
        CloseCachedFile(pathFrom);
        CloseCachedFile(pathTo);
    }

    if (stat == NFS3_OK && FileExists(pathTo)) {
		DWORD fileAttr = GetFileAttributesW(::wstring(NfsProcessPath(pathTo)).c_str());
		if (fileAttr != INVALID_FILE_ATTRIBUTES && (fileAttr & FILE_ATTRIBUTE_DIRECTORY)) {
			returnCode = EraseFolder(pathTo);
			if (returnCode != 0) {
				if (returnCode == ERROR_DIR_NOT_EMPTY) {
					stat = NFS3ERR_NOTEMPTY;
				} else {
					stat = NFS3ERR_IO;
				}
			}
		}
    } 
    
    if (stat == NFS3_OK) {
        errno_t errorNumber = RenameDirectory(pathFrom, pathTo);

        if (errorNumber != 0) {
            ::i8 buffer[BUFFER_SIZE];
            strerror_s(buffer, BUFFER_SIZE, errorNumber);
            PrintLog(buffer);

            if (errorNumber == 13) {
                stat = NFS3ERR_ACCES;
            } else {
                stat = NFS3ERR_IO;
            }
        }
    }

    fromdir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirFromName.c_str(), &fromdir_wcc.after.attributes);
    todir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirToName.c_str(), &todir_wcc.after.attributes);

    Write(&stat);
    Write(&fromdir_wcc);
    Write(&todir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureLINK(void)
{
    PrintLog("LINK");
    ::file::path path;
    ::file::path dirName;
    ::string fileName;
    nfsstat3 stat;
    post_op_attr obj_attributes{};
    wcc_data dir_wcc{};

    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    ReadDirectory(dirName, fileName);

    ::i8 *linkFullPath = GetFullPath(dirName, fileName);

    dir_wcc.before.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.before.attributes);

    stat = CheckFile(cStr);
    if (stat == NFS3_OK) {
        if (linkFullPath == NULL) {
            stat = NFS3ERR_STALE;
        } else if (CreateHardLinkW(::wstring(NfsProcessPath(linkFullPath)).c_str(), ::wstring(NfsProcessPath(cStr)).c_str(), NULL) == 0) {
            DWORD dwErr = GetLastError();
            if (dwErr == ERROR_ALREADY_EXISTS || dwErr == ERROR_FILE_EXISTS) {
                stat = NFS3ERR_EXIST;
            } else if (dwErr == ERROR_ACCESS_DENIED) {
                stat = NFS3ERR_ACCES;
            } else {
                stat = NFS3ERR_IO;
            }
        }
    }

    if (stat == NFS3_OK) {
        obj_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &obj_attributes.attributes);
    }

    dir_wcc.after.attributes_follow = GetFileAttributesForNFS((::i8*)dirName.c_str(), &dir_wcc.after.attributes);

    Write(&stat);
    Write(&obj_attributes);
    Write(&dir_wcc);

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureREADDIR(void)
{
    ::file::path path;
    cookie3 cookie;
    cookieverf3 cookieverf;
    count3 count;
    post_op_attr dir_attributes;
    fileid3 fileid;
    filename3 name;
    bool eof;
    bool bFollows;
    nfsstat3 stat;
    ::i8 filePath[MAXPATHLEN];
    ::i64 handle, nFound;
    struct _wfinddata_t fileinfo;
    ::u32 i;

    PrintLog("READDIR");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    Read(&cookie);
    Read(&cookieverf);
    Read(&count);
    stat = CheckFile(cStr);

    if (stat == NFS3_OK) {
        dir_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &dir_attributes.attributes);

        if (!dir_attributes.attributes_follow) {
            stat = NFS3ERR_IO;
        }    
    }

    Write(&stat);
    Write(&dir_attributes);

    if (stat == NFS3_OK) {
        Write(&cookieverf);
        sprintf_s(filePath, "%s/*", cStr);
        ::wstring wstrFilePath(NfsProcessPath(filePath));
        eof = true;
        handle = _wfindfirst(wstrFilePath.c_str(), &fileinfo);
        bFollows = true;

        if (handle != -1) {
            nFound = 0;

            for (i = (::u32)cookie; i > 0; i--) {
                nFound = _wfindnext(handle, &fileinfo);
                if (nFound != 0) {
                    break;
                }
            }

            if (nFound == 0) {
                // Overhead for status + dir_attributes + cookieverf + trailing bools (~120 bytes)
                ::u32 nBytesUsed = 128;
                bool bHasEntry = true;

                while (bHasEntry) {
                    ::string strName(fileinfo.name);
                    ::u32 nNameLen = (::u32)strName.size();
                    ::u32 nPaddedName = (nNameLen + 3) & ~3u;
                    ::u32 nEntrySize = 4 + 8 + 4 + nPaddedName + 8;

                    if (nBytesUsed + nEntrySize > count && nBytesUsed > 128) {
                        eof = false;
                        break;
                    }

                    Write(&bFollows); //value follows
                    sprintf_s(filePath, "%s/%s", cStr, strName.c_str());
                    fileid = m_pfiletable->get_file_id(filePath);
                    Write(&fileid); //file id
                    name.Set(strName);
                    Write(&name); //name
                    ++cookie;
                    Write(&cookie); //cookie
                    nBytesUsed += nEntrySize;

                    bHasEntry = (_wfindnext(handle, &fileinfo) == 0);
                }
            }

            _findclose(handle);
        }

        bFollows = false;
        Write(&bFollows);
        Write(&eof); //eof
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureREADDIRPLUS(void)
{
    ::file::path path;
    cookie3 cookie;
    cookieverf3 cookieverf;
    count3 dircount, maxcount;
    post_op_attr dir_attributes;
    fileid3 fileid;
    filename3 name;
    post_op_attr name_attributes;
    post_op_fh3 name_handle;
    bool eof;
    nfsstat3 stat;
    ::i8 filePath[MAXPATHLEN];
    ::i64 handle, nFound;
    struct _wfinddata_t fileinfo;
    ::u32 i;
    bool bFollows;

    PrintLog("READDIRPLUS");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    Read(&cookie);
    Read(&cookieverf);
    Read(&dircount);
    Read(&maxcount);
    stat = CheckFile(cStr);

    if (stat == NFS3_OK) {
        dir_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &dir_attributes.attributes);
        
        if (!dir_attributes.attributes_follow) {
            stat = NFS3ERR_IO;
        }
    }

    Write(&stat);
    Write(&dir_attributes);

    if (stat == NFS3_OK) {
        Write(&cookieverf);
        sprintf_s(filePath, "%s/*", cStr);
        handle = _wfindfirst(::wstring(NfsProcessPath(filePath)).c_str(), &fileinfo);
        eof = true;

        if (handle != -1) {
            nFound = 0;

            for (i = (::u32)cookie; i > 0; i--) {
                nFound = _wfindnext(handle, &fileinfo);
                if (nFound != 0) {
                    break;
                }
            }

            if (nFound == 0) {
                bFollows = true;
                // Reserve overhead for status + dir_attributes + cookieverf + trailing bools
                ::u32 nBytesUsed = 128;
                bool bHasEntry = true;

                while (bHasEntry) {
                    ::string strName(fileinfo.name);
                    ::u32 nNameLen = (::u32)strName.size();
                    ::u32 nPaddedName = (nNameLen + 3) & ~3u;
                    // Entry XDR size: bool(4) + fileid(8) + name(4+padded) + cookie(8) + post_op_attr(4+84) + post_op_fh3(4+4+64)
                    ::u32 nEntrySize = 4 + 8 + 4 + nPaddedName + 8 + 88 + 72;

                    if (nBytesUsed + nEntrySize > maxcount && nBytesUsed > 128) {
                        eof = false;
                        break;
                    }

                    Write(&bFollows); //value follows
                    sprintf_s(filePath, "%s/%s", cStr, strName.c_str());
                    fileid = get_file_handle(filePath).m_ll;
                    Write(&fileid); //file id
                    name.Set(strName);
                    Write(&name); //name
                    ++cookie;
                    Write(&cookie); //cookie
                    name_attributes.attributes_follow = GetFileAttributesForNFS(filePath, &name_attributes.attributes);
                    Write(&name_attributes);
                    name_handle.handle_follows = GetFileHandle(filePath, &name_handle.handle);
                    Write(&name_handle);
                    nBytesUsed += nEntrySize;

                    bHasEntry = (_wfindnext(handle, &fileinfo) == 0);
                }
            }

            _findclose(handle);
        }

        bFollows = false;
        Write(&bFollows); //value follows
        Write(&eof); //eof
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureFSSTAT(void)
{
    ::file::path path;
    post_op_attr obj_attributes;
    size3 tbytes, fbytes, abytes, tfiles, ffiles, afiles;
    uint32 invarsec;

    nfsstat3 stat;

    PrintLog("FSSTAT");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    stat = CheckFile(cStr);

    if (stat == NFS3_OK) {
        obj_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &obj_attributes.attributes);

        if (obj_attributes.attributes_follow
            && GetDiskFreeSpaceExW(::wstring(NfsProcessPath(cStr)).c_str(), (PULARGE_INTEGER)&abytes, (PULARGE_INTEGER)&tbytes, (PULARGE_INTEGER)&fbytes)
            ) {
            tfiles = 1000000000ULL;
            ffiles = 1000000000ULL;
            afiles = 1000000000ULL;
            invarsec = 0;
        } else {
            stat = NFS3ERR_IO;
        }
    }

    Write(&stat);
    Write(&obj_attributes);

    if (stat == NFS3_OK) {
        Write(&tbytes);
        Write(&fbytes);
        Write(&abytes);
        Write(&tfiles);
        Write(&ffiles);
        Write(&afiles);
        Write(&invarsec);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureFSINFO(void)
{
    ::file::path path;
    post_op_attr obj_attributes;
    uint32 rtmax, rtpref, rtmult, wtmax, wtpref, wtmult, dtpref;
    size3 maxfilesize;
    nfstime3 time_delta;
    uint32 properties;
    nfsstat3 stat;

    PrintLog("FSINFO");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    stat = CheckFile(cStr);

    if (stat == NFS3_OK) {
        obj_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &obj_attributes.attributes);

        if (obj_attributes.attributes_follow) {
            rtmax = 65536;
            rtpref = 32768;
            rtmult = 4096;
            wtmax = 65536;
            wtpref = 32768;
            wtmult = 4096;
            dtpref = 8192;
            maxfilesize = 0x7FFFFFFFFFFFFFFF;
            time_delta.seconds = 0;
            time_delta.nseconds = 100;
            properties = FSF3_LINK | FSF3_SYMLINK | FSF3_CANSETTIME;
        } else {
            stat = NFS3ERR_SERVERFAULT;
        }         
    }

    Write(&stat);
    Write(&obj_attributes);

    if (stat == NFS3_OK) {
        Write(&rtmax);
        Write(&rtpref);
        Write(&rtmult);
        Write(&wtmax);
        Write(&wtpref);
        Write(&wtmult);
        Write(&dtpref);
        Write(&maxfilesize);
        Write(&time_delta);
        Write(&properties);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedurePATHCONF(void)
{
    ::file::path path;
    post_op_attr obj_attributes;
    nfsstat3 stat;
    uint32 linkmax, name_max;
    bool no_trunc, chown_restricted, case_insensitive, case_preserving;

    PrintLog("PATHCONF");
    bool validHandle = GetPath(path);
    const_char_pointer cStr = validHandle ? path.c_str() : NULL;
    stat = CheckFile(cStr);

    if (stat == NFS3_OK) {
        obj_attributes.attributes_follow = GetFileAttributesForNFS(cStr, &obj_attributes.attributes);

        if (obj_attributes.attributes_follow) {
            linkmax = 1023;
            name_max = 255;
            no_trunc = true;
            chown_restricted = true;
            case_insensitive = true;
            case_preserving = true;
        } else {
            stat = NFS3ERR_SERVERFAULT;
        }
    }

    Write(&stat);
    Write(&obj_attributes);

    if (stat == NFS3_OK) {
        Write(&linkmax);
        Write(&name_max);
        Write(&no_trunc);
        Write(&chown_restricted);
        Write(&case_insensitive);
        Write(&case_preserving);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureCOMMIT(void)
{
    offset3 offset;
    count3 count;
    wcc_data file_wcc{};
    nfsstat3 stat;
    nfs_fh3 file;
    writeverf3 verf;

    PrintLog("COMMIT");
    Read(&file);
    auto path = GetFilePath(file);
    const_char_pointer cStr = path.has_character() ? path.c_str() : NULL;

    if (path.has_character()) {
        PrintLog(" %s ", path.c_str());
    } else {
        PrintLog(" File handle is invalid ");
    }

    Read(&offset);
    Read(&count);

    stat = CheckFile(cStr);
    file_wcc.before.attributes_follow = GetFileAttributesForNFS(cStr, &file_wcc.before.attributes);

    if (stat == NFS3_OK) {
        CloseCachedFile(cStr);
        ::wstring wstrPath(NfsProcessPath(cStr));
        HANDLE hFile = CreateFileW(
            wstrPath.c_str(),
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

        if (hFile != INVALID_HANDLE_VALUE) {
            FlushFileBuffers(hFile);
            CloseHandle(hFile);
        }
        stat = NFS3_OK;
    }

    file_wcc.after.attributes_follow = GetFileAttributesForNFS(cStr, &file_wcc.after.attributes);

    Write(&stat);
    Write(&file_wcc);

    if (stat == NFS3_OK) {
        verf = system()->m_timeStart.m_iSecond;
        Write(&verf);
    }

    return stat;
}

nfsstat3 CNFS3Prog::ProcedureNOIMP(void)
{
    PrintLog("NOIMP");
    m_nResult = PRC_NOTIMP;

    return NFS3_OK;
}

void CNFS3Prog::Read(bool *pBool)
{
    uint32 b;

    if (m_pInStream->Read(&b) < sizeof(uint32)) {
        throw __LINE__;
    }
        
    *pBool = b == 1;
}

void CNFS3Prog::Read(uint32 *pUint32)
{
    if (m_pInStream->Read(pUint32) < sizeof(uint32)) {
        throw __LINE__;
    }       
}

void CNFS3Prog::Read(uint64 *pUint64)
{
    if (m_pInStream->Read8(pUint64) < sizeof(uint64)) {
        throw __LINE__;
    }        
}

void CNFS3Prog::Read(sattr3 *pAttr)
{
    Read(&pAttr->mode.set_it);

    if (pAttr->mode.set_it) {
        Read(&pAttr->mode.mode);
    }
        
    Read(&pAttr->uid.set_it);

    if (pAttr->uid.set_it) {
        Read(&pAttr->uid.uid);
    }  

    Read(&pAttr->gid.set_it);

    if (pAttr->gid.set_it) {
        Read(&pAttr->gid.gid);
    }       

    Read(&pAttr->size.set_it);

    if (pAttr->size.set_it) {
        Read(&pAttr->size.size);
    }       

    Read(&pAttr->atime.set_it);

    if (pAttr->atime.set_it == SET_TO_CLIENT_TIME) {
        Read(&pAttr->atime.atime);
    }
        
    Read(&pAttr->mtime.set_it);

    if (pAttr->mtime.set_it == SET_TO_CLIENT_TIME) {
        Read(&pAttr->mtime.mtime);
    }        
}

void CNFS3Prog::Read(sattrguard3 *pGuard)
{
    Read(&pGuard->check);

    if (pGuard->check) {
        Read(&pGuard->obj_ctime);
    }        
}

void CNFS3Prog::Read(diropargs3 *pDir)
{
    Read(&pDir->dir);
    Read(&pDir->name);
}

void CNFS3Prog::Read(opaque *pOpaque)
{
    uint32 len, byte;

    Read(&len);
    pOpaque->SetSize(len);

    if (m_pInStream->Read(pOpaque->contents, len) < len) {
        throw __LINE__;
    }        

    len = 4 - (len & 3);

    if (len != 4) {
        if (m_pInStream->Read(&byte, len) < len) {
            throw __LINE__;
        }            
    }
}

void CNFS3Prog::Read(nfstime3 *pTime)
{
    Read(&pTime->seconds);
    Read(&pTime->nseconds);
}

void CNFS3Prog::Read(createhow3 *pHow)
{
    Read(&pHow->mode);

    if (pHow->mode == UNCHECKED || pHow->mode == GUARDED) {
        Read(&pHow->obj_attributes);
    } else {
        Read(&pHow->verf);
    }       
}

void CNFS3Prog::Read(symlinkdata3 *pSymlink)
{
	Read(&pSymlink->symlink_attributes);
	Read(&pSymlink->symlink_data);
}

void CNFS3Prog::Write(bool *pBool)
{
    m_pOutStream->Write(*pBool ? 1 : 0);
}

void CNFS3Prog::Write(uint32 *pUint32)
{
    m_pOutStream->Write(*pUint32);
}

void CNFS3Prog::Write(uint64 *pUint64)
{
    m_pOutStream->Write8(*pUint64);
}

void CNFS3Prog::Write(fattr3 *pAttr)
{
    Write(&pAttr->type);
    Write(&pAttr->mode);
    Write(&pAttr->nlink);
    Write(&pAttr->uid);
    Write(&pAttr->gid);
    Write(&pAttr->size);
    Write(&pAttr->used);
    Write(&pAttr->rdev);
    Write(&pAttr->fsid);
    Write(&pAttr->fileid);
    Write(&pAttr->atime);
    Write(&pAttr->mtime);
    Write(&pAttr->ctime);
}

void CNFS3Prog::Write(opaque *pOpaque)
{
    uint32 len, byte;

    Write(&pOpaque->length);
    m_pOutStream->Write(pOpaque->contents, pOpaque->length);
    len = pOpaque->length & 3;

    if (len != 0) {
        byte = 0;
        m_pOutStream->Write(&byte, 4 - len);
    }
}

void CNFS3Prog::Write(wcc_data *pWcc)
{
    Write(&pWcc->before);
    Write(&pWcc->after);
}

void CNFS3Prog::Write(post_op_attr *pAttr)
{
    Write(&pAttr->attributes_follow);

    if (pAttr->attributes_follow) {
        Write(&pAttr->attributes);
    }      
}

void CNFS3Prog::Write(pre_op_attr *pAttr)
{
    Write(&pAttr->attributes_follow);

    if (pAttr->attributes_follow) {
        Write(&pAttr->attributes);
    }    
}

void CNFS3Prog::Write(post_op_fh3 *pObj)
{
    Write(&pObj->handle_follows);

    if (pObj->handle_follows) {
        Write(&pObj->handle);
    }     
}

void CNFS3Prog::Write(nfstime3 *pTime)
{
    Write(&pTime->seconds);
    Write(&pTime->nseconds);
}

void CNFS3Prog::Write(specdata3 *pSpec)
{
    Write(&pSpec->specdata1);
    Write(&pSpec->specdata2);
}

void CNFS3Prog::Write(wcc_attr *pAttr)
{
    Write(&pAttr->size);
    Write(&pAttr->mtime);
    Write(&pAttr->ctime);
}

bool CNFS3Prog::GetPath(::file::path &path)
{
    nfs_fh3 object;

    Read(&object);
     path = GetFilePath(object);
     bool valid = path.has_character();
    if (valid) {
        PrintLog(" %s ", path.c_str());
    } else {
        PrintLog(" File handle is invalid ");
    }

    return valid;
}

bool CNFS3Prog::ReadDirectory(::file::path & dirName, ::string &fileName)
{
    diropargs3 fileRequest;
    Read(&fileRequest);

    dirName = GetFilePath(fileRequest.dir);

    if (dirName.has_character()) {
        fileName = ::string(fileRequest.name.name);
        return true;
    } else {
        return false;
    }

    //PrintLog(" %s | %s ", dirName.c_str(), fileName.c_str());
}

::i8 *CNFS3Prog::GetFullPath(::string &dirName, ::string &fileName)
{
    //TODO: Return ::string
    static ::i8 fullPath[MAXPATHLEN + 1];

    if (dirName.size() + 1 + fileName.size() > MAXPATHLEN) {
        return NULL;
    }

    sprintf_s(fullPath, "%s/%s", dirName.c_str(), fileName.c_str()); //concate path and filename
    PrintLog(" %s ", fullPath);

    return fullPath;
}

nfsstat3 CNFS3Prog::CheckFile(const_char_pointer fullPath)
{

   if (fullPath == NULL)
   {

      return NFS3ERR_STALE;

   }

   auto strFullPath = NfsProcessPath(fullPath);

   if (strFullPath.is_empty() || GetFileAttributesW(::wstring(strFullPath).c_str()) == INVALID_FILE_ATTRIBUTES)
   {

      return NFS3ERR_NOENT;

   }

   return NFS3_OK;

}

nfsstat3 CNFS3Prog::CheckFile(const_char_pointer directory, const_char_pointer fullPath)
{
    if (directory == NULL || (!FileExists(directory) && GetDriveTypeA(directory) < 2) || fullPath == NULL) {
        return NFS3ERR_STALE;
    }

    if (!FileExists(fullPath)) {
        return NFS3ERR_NOENT;
    }

    return NFS3_OK;
}

bool CNFS3Prog::GetFileHandle(const_char_pointer path, nfs_fh3 *pObject)
{

   auto filehandle = CFileTableAccessor::get_file_handle(path);
	if (!filehandle.m_ll) {
		PrintLog("no filehandle(path %s)", path);
		return false;
	}
    if (pObject->contents == NULL || pObject->length < sizeof(filehandle.m_ll)) {
        return false;
    }
    memset(pObject->contents, 0, pObject->length);
    memcpy(pObject->contents, &filehandle.m_ll, sizeof(filehandle.m_ll));

    return true;
}

bool CNFS3Prog::GetFileAttributesForNFS(const_char_pointer path, wcc_attr *pAttr)
{
    if (path == NULL) {
        return false;
    }

    auto strPath = NfsProcessPath(path);
    ::wstring wstrPath(strPath);

    DWORD fileAttr = GetFileAttributesW(wstrPath.c_str());
    if (fileAttr == INVALID_FILE_ATTRIBUTES) {
        return false;
    }

    DWORD dwFlags = FILE_ATTRIBUTE_NORMAL;
    if (fileAttr & FILE_ATTRIBUTE_REPARSE_POINT) {
        dwFlags = FILE_ATTRIBUTE_REPARSE_POINT | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS;
    } else if (fileAttr & FILE_ATTRIBUTE_DIRECTORY) {
        dwFlags = FILE_ATTRIBUTE_DIRECTORY | FILE_FLAG_BACKUP_SEMANTICS;
    }

    HANDLE hFile = CreateFileW(wstrPath.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, dwFlags, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    BY_HANDLE_FILE_INFORMATION info{};
    BOOL bOk = GetFileInformationByHandle(hFile, &info);
    CloseHandle(hFile);

    if (!bOk) {
        return false;
    }

    ULONGLONG fileSize = ((ULONGLONG)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    pAttr->size = fileSize;
    FileTimeToNFSTime(info.ftLastWriteTime, pAttr->mtime);
    pAttr->ctime = pAttr->mtime;

    return true;
}



bool CNFS3Prog::GetFileAttributesForNFS(FILE * pfile, const_char_pointer path, wcc_attr * pAttr)
{
    if (path == NULL || pfile == NULL) {
        return false;
    }

    HANDLE hFile = (HANDLE)_get_osfhandle(_fileno(pfile));
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(hFile, &info)) {
        return false;
    }

    ULONGLONG fileSize = ((ULONGLONG)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    pAttr->size = fileSize;
    FileTimeToNFSTime(info.ftLastWriteTime, pAttr->mtime);
    pAttr->ctime = pAttr->mtime;

    return true;
}


bool CNFS3Prog::GetUnstableFileAttributesForNFS(::memory_file * pfile, const_char_pointer path, fattr3 * pAttr)
{
   //DWORD fileAttr;
   //BY_HANDLE_FILE_INFORMATION lpFileInformation;
   //HANDLE hFile;
   DWORD dwFlagsAndAttributes;

   auto strPath = NfsProcessPath(path);

   ::wstring wstrPath(strPath);

   //fileAttr = GetFileAttributesW(wstrPath);

   if (path == NULL)
   {
      return false;
   }

   //dwFlagsAndAttributes = 0;
   //if (fileAttr & FILE_ATTRIBUTE_DIRECTORY) {
   //   pAttr->type = NF3DIR;
   //   dwFlagsAndAttributes = FILE_ATTRIBUTE_DIRECTORY | FILE_FLAG_BACKUP_SEMANTICS;
   //}
   //else if (fileAttr & FILE_ATTRIBUTE_ARCHIVE) {
   //   pAttr->type = NF3REG;
   //   dwFlagsAndAttributes = FILE_ATTRIBUTE_ARCHIVE | FILE_FLAG_OVERLAPPED;
   //}
   //else if (fileAttr & FILE_ATTRIBUTE_NORMAL) {
      pAttr->type = NF3REG;
      dwFlagsAndAttributes = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED;
//   }
   //else {
   //   pAttr->type = 0;
   //}

   //if (fileAttr & FILE_ATTRIBUTE_REPARSE_POINT) {
   //   pAttr->type = NF3LNK;
   //   dwFlagsAndAttributes = FILE_ATTRIBUTE_REPARSE_POINT | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS;
   //}

   //hFile = CreateFileW(wstrPath, FILE_READ_EA, FILE_SHARE_READ, NULL, OPEN_EXISTING, dwFlagsAndAttributes, NULL);

   //if (hFile == INVALID_HANDLE_VALUE) {
   //   return false;
   //}

   //GetFileInformationByHandle(hFile, &lpFileInformation);
   //CloseHandle(hFile);
   pAttr->mode = 0;

   // Set execution right for all
   pAttr->mode |= 0x49;

   // Set read right for all
   pAttr->mode |= 0x124;

   //if ((lpFileInformation.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0) {
   pAttr->mode |= 0x92;
   //}

   ULONGLONG fileSize = pfile->size();
   // fileSize <<= sizeof(lpFileInformation.nFileSizeHigh) * 8;
   //fileSize |= lpFileInformation.nFileSizeLow;
   class ::time time(now_t{});
   //pAttr->nlink = lpFileInformation.nNumberOfLinks;
   pAttr->nlink = 0;
   pAttr->uid = m_nUID;
   pAttr->gid = m_nGID;
   pAttr->size = fileSize;
   pAttr->used = pAttr->size;
   pAttr->rdev.specdata1 = 0;
   pAttr->rdev.specdata2 = 0;
   pAttr->fsid = 7; //NTFS //4; 
   pAttr->fileid = get_file_handle(path).m_ll;
   pAttr->atime.seconds = (uint32)time.m_iSecond;
   pAttr->atime.nseconds = 0;
   pAttr->mtime.seconds = (uint32)time.m_iSecond;
   pAttr->mtime.nseconds = 0;
   // This seems to be the changed time, not creation time
   pAttr->ctime.seconds = (uint32)time.m_iSecond;
   pAttr->ctime.nseconds = 0;

   return true;
}



bool CNFS3Prog::GetFileAttributesForNFS(const_char_pointer path, fattr3 *pAttr)
{
    DWORD fileAttr;
    BY_HANDLE_FILE_INFORMATION lpFileInformation;
    HANDLE hFile;
    DWORD dwFlagsAndAttributes;

    auto strPath = NfsProcessPath(path);

    ::wstring wstrPath(strPath);

    fileAttr = GetFileAttributesW(wstrPath);

    if (path == NULL || fileAttr == INVALID_FILE_ATTRIBUTES)
    {
        return false;
    }

    dwFlagsAndAttributes = 0;
    if (fileAttr & FILE_ATTRIBUTE_REPARSE_POINT) {
        pAttr->type = NF3LNK;
        dwFlagsAndAttributes = FILE_ATTRIBUTE_REPARSE_POINT | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS;
    }
    else if (fileAttr & FILE_ATTRIBUTE_DIRECTORY) {
        pAttr->type = NF3DIR;
        dwFlagsAndAttributes = FILE_ATTRIBUTE_DIRECTORY | FILE_FLAG_BACKUP_SEMANTICS;
    }
    else {
        pAttr->type = NF3REG;
        dwFlagsAndAttributes = FILE_ATTRIBUTE_NORMAL;
    }

    hFile = CreateFileW(wstrPath, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, dwFlagsAndAttributes, NULL);

    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    GetFileInformationByHandle(hFile, &lpFileInformation);
	CloseHandle(hFile);
    pAttr->mode = 0;

	// Set execution right for all
    pAttr->mode |= 0x49;

    // Set read right for all
    pAttr->mode |= 0x124;

    //if ((lpFileInformation.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0) {
        pAttr->mode |= 0x92;
    //}

    ULONGLONG fileSize = lpFileInformation.nFileSizeHigh;
    fileSize <<= sizeof(lpFileInformation.nFileSizeHigh) * 8;
    fileSize |= lpFileInformation.nFileSizeLow;

    pAttr->nlink = lpFileInformation.nNumberOfLinks;
    pAttr->uid = m_nUID;
    pAttr->gid = m_nGID;
    pAttr->size = fileSize;
    pAttr->used = pAttr->size;
    pAttr->rdev.specdata1 = 0;
    pAttr->rdev.specdata2 = 0;
    pAttr->fsid = 7; //NTFS //4; 
    pAttr->fileid = get_file_handle(path).m_ll;
    FileTimeToNFSTime(lpFileInformation.ftLastAccessTime, pAttr->atime);
    FileTimeToNFSTime(lpFileInformation.ftLastWriteTime, pAttr->mtime);
    pAttr->ctime = pAttr->mtime;

    return true;
}


bool CNFS3Prog::GetFileAttributesForNFS(FILE * pfile, tree_path_item<FILE_ITEM> * pfileitem, const_char_pointer path, fattr3 * pAttr)
{

   DWORD fileAttr;
   BY_HANDLE_FILE_INFORMATION lpFileInformation;
   HANDLE hFile;
   DWORD dwFlagsAndAttributes;

   auto strPath = NfsProcessPath(path);

   ::wstring wstrPath(strPath);

   class ::time timeNow(now_t{});

   if ((timeNow - pfileitem->m_t.m_timeLastFileAttribute) > 1_s)
   {

      pfileitem->m_t.m_uLastFileAttributes = GetFileAttributesW(wstrPath);

      pfileitem->m_t.m_timeLastFileAttribute = timeNow;

   }

   fileAttr = pfileitem->m_t.m_uLastFileAttributes;

   if (path == NULL || fileAttr == INVALID_FILE_ATTRIBUTES)
   {
      
      return false;

   }

   dwFlagsAndAttributes = 0;
   if (fileAttr & FILE_ATTRIBUTE_REPARSE_POINT) {
      pAttr->type = NF3LNK;
      dwFlagsAndAttributes = FILE_ATTRIBUTE_REPARSE_POINT | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS;
   }
   else if (fileAttr & FILE_ATTRIBUTE_DIRECTORY) {
      pAttr->type = NF3DIR;
      dwFlagsAndAttributes = FILE_ATTRIBUTE_DIRECTORY | FILE_FLAG_BACKUP_SEMANTICS;
   }
   else {
      pAttr->type = NF3REG;
      dwFlagsAndAttributes = FILE_ATTRIBUTE_NORMAL;
   }

   hFile = (HANDLE) _get_osfhandle(fileno(pfile));
      
   if (hFile == INVALID_HANDLE_VALUE) 
   {
      return false;
   }

   GetFileInformationByHandle(hFile, &lpFileInformation);
   // CloseHandle(hFile);
   pAttr->mode = 0;

   // Set execution right for all
   pAttr->mode |= 0x49;

   // Set read right for all
   pAttr->mode |= 0x124;

   //if ((lpFileInformation.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0) {
   pAttr->mode |= 0x92;
   //}

   ULONGLONG fileSize = lpFileInformation.nFileSizeHigh;
   fileSize <<= sizeof(lpFileInformation.nFileSizeHigh) * 8;
   fileSize |= lpFileInformation.nFileSizeLow;

   pAttr->nlink = lpFileInformation.nNumberOfLinks;
   pAttr->uid = m_nUID;
   pAttr->gid = m_nGID;
   pAttr->size = fileSize;
   pAttr->used = pAttr->size;
   pAttr->rdev.specdata1 = 0;
   pAttr->rdev.specdata2 = 0;
   pAttr->fsid = 7; //NTFS //4; 
   pAttr->fileid = get_file_handle(path).m_ll;
   FileTimeToNFSTime(lpFileInformation.ftLastAccessTime, pAttr->atime);
   FileTimeToNFSTime(lpFileInformation.ftLastWriteTime, pAttr->mtime);
   pAttr->ctime = pAttr->mtime;

   return true;
}

UINT32 CNFS3Prog::FileTimeToPOSIX(FILETIME ft)
{
    nfstime3 t{};
    FileTimeToNFSTime(ft, t);
    return t.seconds;
}

void CNFS3Prog::FileTimeToNFSTime(FILETIME ft, nfstime3 & out)
{
    LARGE_INTEGER date, adjust;
    date.HighPart = ft.dwHighDateTime;
    date.LowPart = ft.dwLowDateTime;

    // 100-nanoseconds between 1601-01-01 and 1970-01-01
    adjust.QuadPart = 116444736000000000LL;

    if (date.QuadPart <= adjust.QuadPart) {
        out.seconds = 0;
        out.nseconds = 0;
        return;
    }

    LONGLONG diff = date.QuadPart - adjust.QuadPart;
    out.seconds = (::u32)(diff / 10000000LL);
    out.nseconds = (::u32)((diff % 10000000LL) * 100LL);
}

FILETIME CNFS3Prog::POSIXToFileTime(const nfstime3 & t)
{
    LARGE_INTEGER li;
    li.QuadPart = ((LONGLONG)t.seconds * 10000000LL) + ((LONGLONG)t.nseconds / 100LL) + 116444736000000000LL;
    FILETIME ft;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    return ft;
}
