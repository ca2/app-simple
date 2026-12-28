#include "platform.h"
#include "FileTable.h"
#include "NFS3Prog.h"
#include "database_sqlite3/_.h"
#include "database_sqlite3/database.h"
#include <string.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <sys/stat.h>
#include <memory>
#include "tree_path_item.h"


::string NfsProcessPath(const_char_pointer path)
{

   if (path == nullptr || *path == '\0')
   {

      return {};

   }

   ::string strPath(path);

   strPath.find_replace("\\", "/");

   while (strPath.contains("//"))
   {

      strPath.find_replace("//", "/");

   }

   bool bChanged = false;

   do
   {

      bChanged = false;

      if (strPath.ends_eat("/."))
      {

         bChanged = true;

      }
      else if (strPath.ends_eat("/.."))
      {

         auto iFind = strPath.rear_find_index('/');

         if (iFind >= 0)
         {

            strPath.truncate(iFind);

         }

         bChanged = true;

      }
      else if (strPath.contains("/./"))
      {

         strPath.find_replace("/./", "/");

         bChanged = true;

      }
      else
      {

         auto iFind = strPath.find_index("/../");

         if (iFind == 0)
         {

            strPath = strPath.substr(3);
            bChanged = true;

         }
         else if (iFind > 0)
         {

            auto iPrev = strPath.rear_find_index('/', iFind - 1);

            if (iPrev >= 0 && iPrev < iFind)
            {

               strPath = strPath.left(iPrev) + strPath.substr(iFind + 3);
               bChanged = true;

            }
            else if (iPrev < 0)
            {

               strPath = strPath.substr(iFind + 4);
               bChanged = true;

            }

         }

      }

   } while (bChanged);

   // Strip trailing slash except for root "/" or drive root "X:/"
   while (strPath.size() > 1 && strPath.ends("/"))
   {

      if (strPath.size() == 3 && strPath[1] == ':')
      {

         break;

      }

      strPath.truncate(strPath.size() - 1);

   }

   return strPath;

}


#define FHSIZE 32
#define NFS3_FHSIZE 64


CFileTable::CFileTable()
{

   m_uForcedHandle = 0;
   m_bLoadingTable = false;

   wchar_t wszProfile[MAX_PATH]{};
   DWORD dwLen = GetEnvironmentVariableW(L"USERPROFILE", wszProfile, MAX_PATH);

   if (dwLen > 0 && dwLen < MAX_PATH)
   {

      m_wstrHandleFilePath = ::wstring(wszProfile) + L"\\nfs_handles.txt";

   }
   else
   {

      m_wstrHandleFilePath = L"nfs_handles.txt";

   }

   OpenHandleDatabase();

}


CFileTable::~CFileTable()
{

   ClearHandleTree();
}


void CFileTable::ClearHandleTree()
{
   // Delete all child subtrees cleanly
   auto children = m_itema;
   m_itema.clear();
   m_mapHandleToNode.clear();

   for (auto * pchild : children)
   {

      UnregisterSubtree(pchild);

   }

   m_mapHandleToNode.rehash(0);
}


::u64 CFileTable::HashPath64(const ::scoped_string & scopedstrPath)
{

   ::string strNorm = NfsProcessPath(::string(scopedstrPath).c_str());

   // 64-bit FNV-1a over ASCII-lowercased canonical UTF-8 path (Windows case-insensitive)
   ::u64 h = 14695981039346656037ULL;

   for (size_t i = 0; i < (size_t)strNorm.size(); i++)
   {

      unsigned char c = (unsigned char)strNorm[i];

      if (c >= 'A' && c <= 'Z')
      {

         c = (unsigned char)(c - 'A' + 'a');

      }

      h ^= (::u64)c;
      h *= 1099511628211ULL;

   }

   // SplitMix64 finalizer for strong avalanche
   h ^= h >> 30;
   h *= 0xbf58476d1ce4e5b9ULL;
   h ^= h >> 27;
   h *= 0x94d049bb133111ebULL;
   h ^= h >> 31;

   // Never return 0 (invalid handle) or small sequential IDs (< 0x10000)
   if (h < 0x10000ULL)
   {

      h |= 0x8000000000000000ULL;

   }

   return h;

}


void CFileTable::LoadHandleTable()
{

   m_bLoadingTable = true;

   std::unique_ptr<FILE, decltype(&fclose)> journal(
      _wfopen(m_wstrHandleFilePath.c_str(), L"rb"), &fclose);
   auto * fp = journal.get();

   if (fp != nullptr)
   {

      char szLine[4096];
      bool bValidVersion = false;

      if (fgets(szLine, sizeof(szLine), fp) != nullptr)
      {

         if (strncmp(szLine, "# v2", 4) == 0)
         {

            bValidVersion = true;

         }

      }

      while (bValidVersion && fgets(szLine, sizeof(szLine), fp) != nullptr)
      {

         size_t len = strlen(szLine);

         while (len > 0 && (szLine[len - 1] == '\n' || szLine[len - 1] == '\r'))
         {

            szLine[--len] = '\0';

         }

         if (len < 3)
         {

            continue;

         }

         char chOp = szLine[0];

         if (szLine[1] != ' ')
         {

            continue;

         }

         char * pEnd = nullptr;
         ::u64 handleId = _strtoui64(szLine + 2, &pEnd, 10);

         if (handleId < 0x10000ULL || pEnd == szLine + 2)
         {

            continue;

         }

         if (chOp == 'A' && *pEnd == ' ')
         {

            ::string strPath = NfsProcessPath(pEnd + 1);

            if (strPath.is_empty())
            {

               continue;

            }

            auto iSlash = strPath.rear_find_index('/');
            ::string strParent;
            ::string strName;
            if (iSlash >= 0) {
               strParent = strPath.left(iSlash);
               strName = strPath.substr(iSlash + 1);
            } else {
               strName = strPath;
            }

            if (strName.is_empty())
            {

               continue;

            }

            auto * pParent = strParent.has_character() ? CFileTree::get_item(strParent) : static_cast<tree_path_item<FILE_ITEM>*>(this);
            auto * pExisting = pParent->find_child(strName);

            if (pExisting)
            {

               if (pExisting->m_t.handle.m_ll != handleId)
               {

                  m_mapHandleToNode.erase(pExisting->m_t.handle.m_ll);
                  pExisting->m_t.handle.m_ll = handleId;
                  m_mapHandleToNode[handleId] = pExisting;

               }

            }
            else
            {

               m_uForcedHandle = handleId;
               pParent->get_child(strName);
               m_uForcedHandle = 0;

            }

         }
         else if (chOp == 'R' && *pEnd == ' ')
         {

            ::string strNewPath = NfsProcessPath(pEnd + 1);
            auto it = m_mapHandleToNode.find(handleId);

            if (it != m_mapHandleToNode.end() && it->second != nullptr && strNewPath.has_character())
            {

               auto * pNode = it->second;
               auto iSlash = strNewPath.rear_find_index('/');
               ::string strNewParent;
               ::string strNewName;
               if (iSlash >= 0) {
                  strNewParent = strNewPath.left(iSlash);
                  strNewName = strNewPath.substr(iSlash + 1);
               } else {
                  strNewName = strNewPath;
               }

               if (strNewName.is_empty())
               {

                  continue;

               }

               auto * pNewParent = strNewParent.has_character() ? CFileTree::get_item(strNewParent) : static_cast<tree_path_item<FILE_ITEM>*>(this);
               auto * pTargetExisting = pNewParent->find_child(strNewName);

               if (pTargetExisting && pTargetExisting != pNode)
               {

                  pNewParent->erase_child(pTargetExisting);
                  UnregisterSubtree(pTargetExisting);

               }

               CFileTree::reparent_item(pNode, pNewParent, strNewName);

            }

         }
         else if (chOp == 'D')
         {

            auto it = m_mapHandleToNode.find(handleId);

            if (it != m_mapHandleToNode.end() && it->second != nullptr)
            {

               auto * pNode = it->second;

               if (pNode->m_pitemParent)
               {

                  pNode->m_pitemParent->erase_child(pNode);

               }

               UnregisterSubtree(pNode);

            }

         }

      }

      if (ferror(fp) != 0 || !bValidVersion)
      {
         throw ::exception(error_failed, "Cannot read the NFS handle journal");
      }
   }
   else if (errno != ENOENT)
   {
      throw ::exception(error_failed, "Cannot open the NFS handle journal");
   }

   m_bLoadingTable = false;

}


namespace
{
   ::string HandlePath(const ::scoped_string & value)
   {
      auto path = NfsProcessPath(::string(value).c_str());
      if (path.size() == 3 && path[1] == ':' && path[2] == '/')
      {
         path.truncate(2);
      }
      return path;
   }

   ::string SqlText(const ::scoped_string & value)
   {
      ::string escaped(value);
      escaped.find_replace("'", "''");
      return "'" + escaped + "'";
   }

   ::string SqlHandle(::u64 handle)
   {
      ::string result;
      result.formatf("'%llu'", static_cast<unsigned long long>(handle));
      return result;
   }

   ::string SubtreePredicate(const ::string & path)
   {
      const bool trailingSlash = path.ends("/");
      auto lower = SqlText(trailingSlash ? path : path + "/");
      auto upper = SqlText(trailingSlash ? path.left(path.size() - 1) + "0" : path + "0");
      return "(path = " + SqlText(path) + " OR (path >= " + lower + " AND path < " + upper + "))";
   }
}


void CFileTable::ExecuteHandleSql(const ::scoped_string & sql)
{
   if (!m_handleDatabase->exec(sql))
   {
      throw ::exception(error_failed, "NFS handle database write failed", m_handleDatabase->get_error_message());
   }
}


void CFileTable::OpenHandleDatabase()
{
   auto databasePath = m_wstrHandleFilePath + L".sqlite3";
   m_handleDatabase = allocateø ::sqlite::database();
   m_handleDatabase->connect(::string(databasePath));
   ExecuteHandleSql("PRAGMA busy_timeout=5000");
   ExecuteHandleSql("PRAGMA cache_size=-8192");
   ExecuteHandleSql("BEGIN IMMEDIATE");
   try
   {
      ExecuteHandleSql("CREATE TABLE IF NOT EXISTS handles "
         "(handle TEXT PRIMARY KEY NOT NULL, path TEXT COLLATE NOCASE UNIQUE NOT NULL)");
      ExecuteHandleSql("CREATE TABLE IF NOT EXISTS handle_migrations (version INTEGER PRIMARY KEY)");
      auto migrated = m_handleDatabase->query_item("SELECT count(*) FROM handle_migrations WHERE version=1");
      if (migrated.as_string() != "1")
      {
         LoadHandleTable();
         for (const auto & [handle, node] : m_mapHandleToNode)
         {
            auto path = HandlePath(node->path().c_str());
            if (path.has_character())
            {
               StoreDatabaseHandle(handle, path);
            }
         }
         ClearHandleTree();
         ExecuteHandleSql("INSERT INTO handle_migrations VALUES (1)");
      }
      ExecuteHandleSql("COMMIT");
   }
   catch (...)
   {
      m_handleDatabase->exec("ROLLBACK");
      ClearHandleTree();
      throw;
   }
}


::u64 CFileTable::FindDatabaseHandle(const ::scoped_string & path)
{
   auto value = m_handleDatabase->query_item(
      "SELECT coalesce((SELECT handle FROM handles WHERE path = " + SqlText(path) + "), '0')").as_string();
   if (value.is_empty())
   {
      throw ::exception(error_failed, "NFS handle database lookup failed");
   }
   return _strtoui64(value.c_str(), nullptr, 10);
}


::string CFileTable::FindDatabasePath(::u64 handle)
{
   auto path = m_handleDatabase->query_item(
      "SELECT coalesce((SELECT path FROM handles WHERE handle = " + SqlHandle(handle) + "), char(1))").as_string();
   if (path.is_empty())
   {
      throw ::exception(error_failed, "NFS handle database lookup failed");
   }
   return path == "\x01" ? ::string() : path;
}


void CFileTable::StoreDatabaseHandle(::u64 handle, const ::scoped_string & path)
{
   ExecuteHandleSql("INSERT INTO handles (handle, path) VALUES (" + SqlHandle(handle) + ", " + SqlText(path) + ")");
}


void CFileTable::DeleteDatabaseSubtree(const ::scoped_string & path)
{
   ExecuteHandleSql("DELETE FROM handles WHERE " + SubtreePredicate(::string(path)));
}


void CFileTable::RenameDatabaseSubtree(const ::scoped_string & from, const ::scoped_string & to)
{
   ::string oldPath(from);
   ::string newPath(to);
   ExecuteHandleSql("BEGIN IMMEDIATE");
   try
   {
      if (_stricmp(oldPath.c_str(), newPath.c_str()) != 0)
      {
         DeleteDatabaseSubtree(newPath);
      }
      auto oldSql = SqlText(oldPath);
      ExecuteHandleSql("UPDATE handles SET path = " + SqlText(newPath)
         + " || substr(path, length(" + oldSql + ") + 1) WHERE " + SubtreePredicate(oldPath));
      ExecuteHandleSql("COMMIT");
   }
   catch (...)
   {
      m_handleDatabase->exec("ROLLBACK");
      throw;
   }
}


void CFileTable::UnregisterSubtree(tree_path_item<FILE_ITEM> * pitem)
{

   if (!pitem)
   {

      return;

   }

   for (auto * pchild : pitem->m_itema)
   {

      UnregisterSubtree(pchild);

   }

   pitem->m_itema.clear();

   if (pitem->m_t.m_pLastFile)
   {

      fclose(pitem->m_t.m_pLastFile);
      pitem->m_t.m_pLastFile = nullptr;

   }

   ::u64 handle = pitem->m_t.handle.m_ll;

   if (handle != 0)
   {

      m_mapHandleToNode.erase(handle);

   }

   delete pitem;

}


file_handle CFileTable::get_file_handle(const ::scoped_string & scopedstr)
{

   std::lock_guard lock(m_handleMutex);
   auto path = HandlePath(scopedstr);
   if (path.is_empty())
   {
      return {};
   }

   file_handle handle;
   handle.m_ll = FindDatabaseHandle(path);
   if (handle.m_ll == 0)
   {
      ExecuteHandleSql("BEGIN IMMEDIATE");
      try
      {
         handle.m_ll = FindDatabaseHandle(path);
         if (handle.m_ll == 0)
         {
            handle.m_ll = available_handle(path);
            StoreDatabaseHandle(handle.m_ll, path);
         }
         ExecuteHandleSql("COMMIT");
      }
      catch (...)
      {
         m_handleDatabase->exec("ROLLBACK");
         throw;
      }
   }
   return handle;
}


::u64 CFileTable::get_file_id(const ::scoped_string & scopedstr)
{
   std::lock_guard lock(m_handleMutex);
   auto strPath = HandlePath(scopedstr);
   if (strPath.is_empty())
   {
      return 0;
   }

   if (auto handle = FindDatabaseHandle(strPath))
   {
      return handle;
   }

   return available_handle(strPath);
}


::u64 CFileTable::available_handle(const ::scoped_string & scopedstrPath)
{
   auto handle = HashPath64(scopedstrPath);
   while (handle < 0x10000ULL || (m_bLoadingTable ? m_mapHandleToNode.find(handle) != m_mapHandleToNode.end() : FindDatabasePath(handle).has_character()))
   {
      handle++;
   }
   return handle;
}


tree_path_item <FILE_ITEM> * CFileTable::create_new_tree_path_item(tree_path_item * pitemParent, const ::scoped_string & scopedstr)
{

   auto pitem = new tree_path_item <FILE_ITEM>(pitemParent, scopedstr);

   ::string strFullPath = NfsProcessPath(pitem->path().c_str());
   ::u64 handle = m_uForcedHandle != 0 ? m_uForcedHandle : available_handle(strFullPath);

   pitem->m_t.handle.m_ll = handle;
   m_mapHandleToNode[handle] = pitem;


   return pitem;

}


::string CFileTable::get_path_by_handle(::u64 handle)
{

   auto pitem = get_item_by_handle(handle);

   if (!pitem)
   {

      return {};

   }

   return pitem->path();

}


tree_path_item<FILE_ITEM>* CFileTable::find_item_by_path(const ::scoped_string & scopedstr)
{

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return nullptr;

   }

   return CFileTree::find_item(strPath);

}


tree_path_item<FILE_ITEM>* CFileTable::get_item(const ::scoped_string & scopedstr)
{

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return nullptr;

   }

   return CFileTree::get_item(strPath);

}


tree_path_item<FILE_ITEM>* CFileTable::get_item_by_handle(::u64 handle)
{

   if (handle == 0)
   {

      return nullptr;

   }

   auto it = m_mapHandleToNode.find(handle);

   if (it == m_mapHandleToNode.end())
   {

      return nullptr;

   }

   return it->second;

}


bool CFileTable::_EraseItem(const ::scoped_string & scopedstr)
{

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return false;

   }

   DeleteDatabaseSubtree(strPath);
   return true;
}


void CFileTable::_RenameItem(const ::scoped_string & scopedstrFrom, const ::scoped_string & scopedstrTo)
{

   auto strFrom = NfsProcessPath(::string(scopedstrFrom).c_str());
   auto strTo = NfsProcessPath(::string(scopedstrTo).c_str());

   if (strFrom.is_empty() || strTo.is_empty())
   {

      return;

   }

   RenameDatabaseSubtree(strFrom, strTo);
}


bool CFileTable::FileExists(const ::scoped_string & path)
{

   auto strPath = NfsProcessPath(::string(path).c_str());

   if (strPath.is_empty())
   {

      return false;

   }

   ::wstring wstrPath(strPath);

   DWORD dwAttr = GetFileAttributesW(wstrPath.c_str());

   return dwAttr != INVALID_FILE_ATTRIBUTES;

}


tree_path_item<FILE_ITEM> * CFileTable::get_item_by_path(const ::scoped_string & scopedstr)
{

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return nullptr;

   }

   return CFileTree::find_item(strPath);

}


::file::path CFileTable::GetFilePath(file_handle handle)
{

   std::lock_guard lock(m_handleMutex);
   return handle.m_ll ? FindDatabasePath(handle.m_ll) : ::string();
}


int CFileTable::RenameFile(const ::scoped_string & scopedstrFrom, const ::scoped_string & scopedstrTo)
{
   std::lock_guard lock(m_handleMutex);

   auto strPathFrom = NfsProcessPath(::string(scopedstrFrom).c_str());
   auto strPathTo = NfsProcessPath(::string(scopedstrTo).c_str());

   if (strPathFrom.is_empty() || strPathTo.is_empty())
   {

      return EINVAL;

   }

   ::wstring wstrFrom(strPathFrom);
   ::wstring wstrTo(strPathTo);

   // Clear read-only attribute on destination if present, as MoveFileExW fails with ERROR_ACCESS_DENIED otherwise.
   DWORD dwToAttr = GetFileAttributesW(wstrTo.c_str());

   if (dwToAttr != INVALID_FILE_ATTRIBUTES && (dwToAttr & FILE_ATTRIBUTE_READONLY))
   {

      SetFileAttributesW(wstrTo.c_str(), dwToAttr & ~FILE_ATTRIBUTE_READONLY);

   }

   // Retry briefly on ERROR_SHARING_VIOLATION / ERROR_ACCESS_DENIED caused by
   // Windows Defender, Dropbox sync, or Search Indexer briefly scanning newly written temp files.
   DWORD dwErr = 0;

   for (int iAttempt = 0; iAttempt < 20; iAttempt++)
   {

      if (MoveFileExW(wstrFrom.c_str(), wstrTo.c_str(), MOVEFILE_REPLACE_EXISTING) != 0)
      {

         _RenameItem(strPathFrom, strPathTo);
         return 0;

      }

      dwErr = GetLastError();

      if (dwErr != ERROR_SHARING_VIOLATION && dwErr != ERROR_ACCESS_DENIED && dwErr != ERROR_LOCK_VIOLATION)
      {

         break;

      }

      Sleep(25);

   }

   if (dwErr == ERROR_ACCESS_DENIED || dwErr == ERROR_SHARING_VIOLATION || dwErr == ERROR_LOCK_VIOLATION)
   {

      return EACCES;

   }
   else if (dwErr == ERROR_FILE_NOT_FOUND || dwErr == ERROR_PATH_NOT_FOUND)
   {

      return ENOENT;

   }

   return EIO;

}


int CFileTable::RenameDirectory(const ::scoped_string & scopedstrFrom, const ::scoped_string & scopedstrTo)
{

   return RenameFile(scopedstrFrom, scopedstrTo);

}


bool CFileTable::EraseFile(const ::scoped_string & scopedstr)
{
   std::lock_guard lock(m_handleMutex);

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return false;

   }

   ::wstring wstrPath(strPath);

   DWORD dwAttr = GetFileAttributesW(wstrPath.c_str());

   if (dwAttr != INVALID_FILE_ATTRIBUTES && (dwAttr & FILE_ATTRIBUTE_READONLY))
   {

      SetFileAttributesW(wstrPath.c_str(), dwAttr & ~FILE_ATTRIBUTE_READONLY);

   }

   for (int iAttempt = 0; iAttempt < 20; iAttempt++)
   {

      if (DeleteFileW(wstrPath.c_str()) != 0)
      {

         _EraseItem(strPath);
         return true;

      }

      DWORD dwErr = GetLastError();

      if (dwErr != ERROR_SHARING_VIOLATION && dwErr != ERROR_ACCESS_DENIED && dwErr != ERROR_LOCK_VIOLATION)
      {

         break;

      }

      Sleep(25);

   }

   return false;

}


int CFileTable::EraseFolder(const ::scoped_string & scopedstr)
{
   std::lock_guard lock(m_handleMutex);

   auto strPath = NfsProcessPath(::string(scopedstr).c_str());

   if (strPath.is_empty())
   {

      return ERROR_INVALID_PARAMETER;

   }

   ::wstring wstrPath(strPath);

   DWORD dwAttr = GetFileAttributesW(wstrPath.c_str());

   if (dwAttr != INVALID_FILE_ATTRIBUTES && (dwAttr & FILE_ATTRIBUTE_READONLY))
   {

      SetFileAttributesW(wstrPath.c_str(), dwAttr & ~FILE_ATTRIBUTE_READONLY);

   }

   DWORD dwErr = 0;

   for (int iAttempt = 0; iAttempt < 20; iAttempt++)
   {

      if (RemoveDirectoryW(wstrPath.c_str()) != 0)
      {

         _EraseItem(strPath);
         return 0;

      }

      dwErr = GetLastError();

      if (dwErr != ERROR_SHARING_VIOLATION && dwErr != ERROR_ACCESS_DENIED && dwErr != ERROR_LOCK_VIOLATION)
      {

         break;

      }

      Sleep(25);

   }

   return (int)dwErr;

}


::file::path CFileTableAccessor::GetFilePath(const nfs_fh3 & filehandle)
{

   if (filehandle.contents == nullptr || filehandle.length < sizeof(::u64))
   {

      return {};

   }

   file_handle handle;
   memcpy(&handle.m_ll, filehandle.contents, sizeof(handle.m_ll));
   return GetFilePath(handle);

}
