#pragma once

#include <bcrypt.h>
#include <sddl.h>

namespace slintBundle {
constexpr int ResourceId=106;
inline std::wstring directory,executable;
inline HANDLE directoryLock=INVALID_HANDLE_VALUE,fileLock=INVALID_HANDLE_VALUE;

inline bool available(HINSTANCE instance){return FindResourceW(instance,MAKEINTRESOURCEW(ResourceId),RT_RCDATA)!=nullptr;}
inline void cleanup(){
    if(fileLock!=INVALID_HANDLE_VALUE){CloseHandle(fileLock);fileLock=INVALID_HANDLE_VALUE;}
    if(!executable.empty())DeleteFileW(executable.c_str());
    if(directoryLock!=INVALID_HANDLE_VALUE){CloseHandle(directoryLock);directoryLock=INVALID_HANDLE_VALUE;}
    if(!directory.empty())RemoveDirectoryW(directory.c_str());
    directory.clear();executable.clear();
}
inline std::wstring prepare(HINSTANCE instance,bool elevated){
    if(fileLock!=INVALID_HANDLE_VALUE)return executable;
    HRSRC resource=FindResourceW(instance,MAKEINTRESOURCEW(ResourceId),RT_RCDATA);
    if(!resource)return {};
    HGLOBAL data=LoadResource(instance,resource);
    const void* bytes=data?LockResource(data):nullptr;
    DWORD size=SizeofResource(instance,resource);
    if(!bytes||!size)return {};

    wchar_t root[MAX_PATH]{};
    std::wstring parent;
    PSECURITY_DESCRIPTOR descriptor=nullptr;
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,FALSE};
    if(elevated){
        UINT length=GetSystemWindowsDirectoryW(root,ARRAYSIZE(root));
        if(!length||length>=ARRAYSIZE(root))return {};
        parent=std::wstring(root,length)+L"\\Temp";
        // A medium-integrity copy of the same user's token must not replace elevated panel code.
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)S:(ML;OICI;NW;;;HI)",
            SDDL_REVISION_1,&descriptor,nullptr))return {};
        security.lpSecurityDescriptor=descriptor;
        DWORD attributes=GetFileAttributesW(parent.c_str());
        if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_DIRECTORY)||(attributes&FILE_ATTRIBUTE_REPARSE_POINT)){
            LocalFree(descriptor);return {};
        }
    }else{
        if(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,root)!=S_OK)return {};
        parent=root;
    }
    unsigned char random[16];
    bool generated=BCryptGenRandom(nullptr,random,sizeof(random),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0;
    std::wstring candidate=parent+L"\\ShuWeiBing-panel-";
    if(generated){
        constexpr wchar_t digits[]=L"0123456789abcdef";
        for(auto byte:random){candidate+=digits[byte>>4];candidate+=digits[byte&15];}
    }
    bool created=generated&&CreateDirectoryW(candidate.c_str(),descriptor?&security:nullptr);
    if(descriptor)LocalFree(descriptor);
    if(!created)return {};
    directory=candidate;
    directoryLock=CreateFileW(directory.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
        OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    if(directoryLock==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(directoryLock,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){
        cleanup();return {};
    }
    executable=directory+L"\\鼠卫兵.exe";
    HANDLE output=CreateFileW(executable.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(output==INVALID_HANDLE_VALUE){executable.clear();cleanup();return {};}
    DWORD written=0;
    bool ok=WriteFile(output,bytes,size,&written,nullptr)&&written==size&&FlushFileBuffers(output);
    CloseHandle(output);
    if(ok)fileLock=CreateFileW(executable.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(fileLock==INVALID_HANDLE_VALUE){cleanup();return {};}
    return executable;
}
}
