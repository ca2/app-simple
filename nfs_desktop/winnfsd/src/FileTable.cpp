#include "platform.h"
#include "FileTable.h"
#include "NFS3Prog.h"
#include <string.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <sys/stat.h>
#include <vector>
#include <algorithm>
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

   m_uNextHandle = 1;
   m_uForcedHandle = 0;
   m_bLoadingTable = false;
   m_pfileHandles = nullptr;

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

   LoadHandleTable();

}


CFileTable::~CFileTable()
{

   if (m_pfileHandles)
   {

      fclose(m_pfileHandles);
      m_pfileHandles = nullptr;

   }

   // Delete all child subtrees cleanly
   auto children = m_itema;
   m_itema.clear();
   m_mapHandleToNode.clear();

   for (auto * pchild : children)
   {

      UnregisterSubtree(pchild);

   }

}


void CFileTable::LoadHandleTable()
{

   m_bLoadingTable = true;

   FILE * fp = _wfopen(m_wstrHandleFilePath.c_str(), L"rb");

   if (fp != nullptr)
   {

      char szLine[4096];

      while (fgets(szLine, sizeof(szLine), fp) != nullptr)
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

         if (handleId == 0 || pEnd == szLine + 2)
         {

            continue;

         }

         if (handleId >= m_uNextHandle)
         {

            m_uNextHandle = handleId + 1;

         }

         if (chOp == 'A' && *pEnd == ' ')
         {

            ::string strPath = NfsProcessPath(pEnd + 1);

            if (strPath.is_empty())
            {

               continue;

            }

            ::file::path pathObj(strPath);
            ::string strName = pathObj.name();
            ::file::path pathParent = pathObj.folder();

            auto * pParent = pathParent.has_character() ? CFileTree::get_item(pathParent) : static_cast<tree_path_item<FILE_ITEM>*>(this);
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
               ::file::path pathObj(strNewPath);
               ::string strNewName = pathObj.name();
               ::file::path pathNewParent = pathObj.folder();

               auto * pNewParent = pathNewParent.has_character() ? CFileTree::get_item(pathNewParent) : static_cast<tree_path_item<FILE_ITEM>*>(this);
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

      fclose(fp);

   }

   m_bLoadingTable = false;

   SaveHandleTableCompact();

}


void CFileTable::SaveHandleTableCompact()
{

   if (m_pfileHandles)
   {

      fclose(m_pfileHandles);
      m_pfileHandles = nullptr;

   }

   ::wstring wstrTmp = m_wstrHandleFilePath + L".tmp";
   FILE * fp = _wfopen(wstrTmp.c_str(), L"wb");

   if (fp != nullptr)
   {

      // Sort by handle ID so parent nodes are written before children
      std::vector<std::pair<::u64, tree_path_item<FILE_ITEM>*>> entries;
      entries.reserve(m_mapHandleToNode.size());

      for (const auto & kv : m_mapHandleToNode)
      {

         if (kv.second != nullptr)
         {

            entries.push_back(kv);

         }

      }

      std::sort(entries.begin(), entries.end(),
         [](const auto & a, const auto & b) { return a.first < b.first; });

      for (const auto & kv : entries)
      {

         ::string strPath = NfsProcessPath(kv.second->path().c_str());

         if (strPath.has_character())
         {

            fprintf(fp, "A %llu %s\n", (unsigned long long)kv.first, strPath.c_str());

         }

      }

      fflush(fp);
      fclose(fp);

      MoveFileExW(wstrTmp.c_str(), m_wstrHandleFilePath.c_str(), MOVEFILE_REPLACE_EXISTING);

   }

   m_pfileHandles = _wfopen(m_wstrHandleFilePath.c_str(), L"ab");

}


void CFileTable::PersistAdd(::u64 handle, const ::scoped_string & scopedstrPath)
{

   if (m_bLoadingTable || !m_pfileHandles)
   {

      return;

   }

   ::string strPath = NfsProcessPath(::string(scopedstrPath).c_str());

   if (strPath.has_character())
   {

      fprintf(m_pfileHandles, "A %llu %s\n", (unsigned long long)handle, strPath.c_str());
      fflush(m_pfileHandles);

   }

}


void CFileTable::PersistRename(::u64 handle, const ::scoped_string & scopedstrNewPath)
{

   if (m_bLoadingTable || !m_pfileHandles)
   {

      return;

   }

   ::string strPath = NfsProcessPath(::string(scopedstrNewPath).c_str());

   if (strPath.has_character())
   {

      fprintf(m_pfileHandles, "R %llu %s\n", (unsigned long long)handle, strPath.c_str());
      fflush(m_pfileHandles);

   }

}


void CFileTable::PersistDelete(::u64 handle)
{

   if (m_bLoadingTable || !m_pfileHandles)
   {

      return;

   }

   fprintf(m_pfileHandles, "D %llu\n", (unsigned long long)handle);
   fflush(m_pfileHandles);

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
      PersistDelete(handle);

   }

   delete pitem;

}


file_handle CFileTable::get_file_handle(const ::scoped_string & scopedstr)
{

   auto pitem = get_item(scopedstr);

   if (pitem == NULL)
   {

      return {};

   }

   return pitem->m_t.handle;

}


tree_path_item <FILE_ITEM> * CFileTable::create_new_tree_path_item(tree_path_item * pitemParent, const ::scoped_string & scopedstr)
{

   auto pitem = new tree_path_item <FILE_ITEM>(pitemParent, scopedstr);

   ::u64 handle = (m_uForcedHandle != 0) ? m_uForcedHandle : m_uNextHandle++;

   if (handle >= m_uNextHandle)
   {

      m_uNextHandle = handle + 1;

   }

   pitem->m_t.handle.m_ll = handle;
   m_mapHandleToNode[handle] = pitem;

   PersistAdd(handle, pitem->path());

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

   tree_path_item<FILE_ITEM>* foundDeletedItem = CFileTree::find_item(strPath);

   if (foundDeletedItem != NULL && foundDeletedItem != this)
   {

      if (foundDeletedItem->m_pitemParent)
      {

         foundDeletedItem->m_pitemParent->erase_child(foundDeletedItem);

      }

      UnregisterSubtree(foundDeletedItem);

      return true;

   }

   return false;

}


void CFileTable::_RenameItem(const ::scoped_string & scopedstrFrom, const ::scoped_string & scopedstrTo)
{

   auto strFrom = NfsProcessPath(::string(scopedstrFrom).c_str());
   auto strTo = NfsProcessPath(::string(scopedstrTo).c_str());

   if (strFrom.is_empty() || strTo.is_empty())
   {

      return;

   }

   auto * pFrom = CFileTree::find_item(strFrom);

   if (!pFrom || pFrom == this)
   {

      return;

   }

   // If destination already exists in the tree (and is not the same node), remove it
   auto * pExistingTo = CFileTree::find_item(strTo);

   if (pExistingTo && pExistingTo != pFrom && pExistingTo != this)
   {

      if (pExistingTo->m_pitemParent)
      {

         pExistingTo->m_pitemParent->erase_child(pExistingTo);

      }

      UnregisterSubtree(pExistingTo);

   }

   ::file::path pathTo(strTo);
   ::string strNewName = pathTo.name();
   ::file::path pathNewParent = pathTo.folder();

   auto * pNewParent = pathNewParent.has_character() ? CFileTree::get_item(pathNewParent) : static_cast<tree_path_item<FILE_ITEM>*>(this);

   CFileTree::reparent_item(pFrom, pNewParent, strNewName);

   PersistRename(pFrom->m_t.handle.m_ll, strTo);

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

   auto pitem = get_item_by_handle(handle.m_ll);

   if (!pitem)
   {

      return {};

   }

   return pitem->path();

}


int CFileTable::RenameFile(const ::scoped_string & scopedstrFrom, const ::scoped_string & scopedstrTo)
{

   auto strPathFrom = NfsProcessPath(::string(scopedstrFrom).c_str());
   auto strPathTo = NfsProcessPath(::string(scopedstrTo).c_str());

   if (strPathFrom.is_empty() || strPathTo.is_empty())
   {

      return EINVAL;

   }

   ::wstring wstrFrom(strPathFrom);
   ::wstring wstrTo(strPathTo);

   if (MoveFileExW(wstrFrom.c_str(), wstrTo.c_str(), MOVEFILE_REPLACE_EXISTING) != 0)
   {

      _RenameItem(strPathFrom, strPathTo);
      return 0;

   }

   DWORD dwErr = GetLastError();

   if (dwErr == ERROR_ACCESS_DENIED || dwErr == ERROR_SHARING_VIOLATION)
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

   if (DeleteFileW(wstrPath.c_str()) != 0)
   {

      _EraseItem(strPath);
      return true;

   }

   return false;

}


int CFileTable::EraseFolder(const ::scoped_string & scopedstr)
{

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

   if (RemoveDirectoryW(wstrPath.c_str()) != 0)
   {

      _EraseItem(strPath);
      return 0;

   }

   return (int)GetLastError();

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
