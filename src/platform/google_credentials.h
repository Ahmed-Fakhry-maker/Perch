#pragma once
#include "windows_util.h"
#include <wincrypt.h>
#include <vector>

namespace dayapp {
inline void secureErase(void* data,std::size_t size) {
    volatile unsigned char* bytes=static_cast<volatile unsigned char*>(data);
    while(size--)*bytes++=0;
}
inline std::string secureRandom(unsigned bytes) {
    if(!bytes||bytes>1024)throw std::invalid_argument("Invalid random value size.");
    HCRYPTPROV provider=0;
    if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))throw std::runtime_error("Windows secure random generator is unavailable.");
    std::string value(bytes,'\0');BOOL ok=CryptGenRandom(provider,bytes,reinterpret_cast<BYTE*>(&value[0]));CryptReleaseContext(provider,0);
    if(!ok)throw std::runtime_error("Could not create secure sign-in state.");
    return value;
}
inline std::string sha256(const std::string& text) {
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))throw std::runtime_error("Windows cryptography is unavailable.");
    std::string value(32,'\0');DWORD length=32;
    bool ok=CryptCreateHash(provider,0x800c,0,0,&hash)&&CryptHashData(hash,reinterpret_cast<BYTE*>(const_cast<char*>(text.data())),static_cast<DWORD>(text.size()),0)&&CryptGetHashParam(hash,HP_HASHVAL,reinterpret_cast<BYTE*>(&value[0]),&length,0);
    if(hash)CryptDestroyHash(hash);
    CryptReleaseContext(provider,0);
    if(!ok||length!=32)throw std::runtime_error("Could not create the PKCE challenge.");
    return value;
}
inline std::string base64Url(const std::string& text) {
    const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;unsigned bits=0;int available=0;
    for(unsigned char c:text) {bits=(bits<<8)|c;available+=8;while(available>=6){available-=6;out+=alphabet[(bits>>available)&63];}}
    if(available)out+=alphabet[(bits<<(6-available))&63];
    return out;
}
// Documented CREDENTIALW ABI, for the project's older MinGW SDK.
struct GoogleCredential {
    DWORD flags,type;LPWSTR target,comment;FILETIME written;DWORD size;LPBYTE blob;
    DWORD persist,count;void* attributes;LPWSTR alias,user;
};
class GoogleCredentialApi {
    HMODULE library=nullptr;
public:
    BOOL(WINAPI *read)(LPCWSTR,DWORD,DWORD,GoogleCredential**)=nullptr;
    BOOL(WINAPI *write)(GoogleCredential*,DWORD)=nullptr;
    BOOL(WINAPI *remove)(LPCWSTR,DWORD,DWORD)=nullptr;
    VOID(WINAPI *free)(PVOID)=nullptr;
    GoogleCredentialApi() {
        wchar_t system[MAX_PATH]{};if(!GetSystemDirectoryW(system,MAX_PATH))throw std::runtime_error("Cannot locate Windows Credential Manager.");
        library=LoadLibraryW((std::wstring(system)+L"\\advapi32.dll").c_str());
        if(library){read=reinterpret_cast<decltype(read)>(GetProcAddress(library,"CredReadW"));write=reinterpret_cast<decltype(write)>(GetProcAddress(library,"CredWriteW"));remove=reinterpret_cast<decltype(remove)>(GetProcAddress(library,"CredDeleteW"));free=reinterpret_cast<decltype(free)>(GetProcAddress(library,"CredFree"));}
        if(!read||!write||!remove||!free){if(library)FreeLibrary(library);throw std::runtime_error("Windows Credential Manager is unavailable.");}
    }
    ~GoogleCredentialApi(){if(library)FreeLibrary(library);}
};
inline std::wstring googleCredentialTarget(const std::wstring& database,const std::wstring& client,const std::wstring& subject) {
    return L"Perch.Google."+database+L"."+client+L"."+subject;
}
inline std::string readGoogleToken(const std::wstring& target) {
    GoogleCredentialApi api;GoogleCredential* c=nullptr;
    if(!api.read(target.c_str(),1,0,&c)) {
        if(GetLastError()==ERROR_NOT_FOUND)return {};
        throw std::runtime_error("Could not read Google sign-in from Windows Credential Manager.");
    }
    std::string token;
    if(c&&c->size<=2560)token.assign(reinterpret_cast<char*>(c->blob),c->size);
    if(c){if(c->blob)secureErase(c->blob,c->size);api.free(c);}return token;
}
inline void saveGoogleToken(const std::wstring& target,const std::string& token) {
    if(token.empty()||token.size()>2560)throw std::runtime_error("Google sign-in token exceeds Windows Credential Manager's limit.");
    GoogleCredentialApi api;GoogleCredential c{};c.type=1;c.target=const_cast<wchar_t*>(target.c_str());c.size=static_cast<DWORD>(token.size());c.blob=reinterpret_cast<BYTE*>(const_cast<char*>(token.data()));c.persist=2;
    if(!api.write(&c,0))throw std::runtime_error("Could not save Google sign-in in Windows Credential Manager.");
}
inline void removeGoogleToken(const std::wstring& target) {
    GoogleCredentialApi api;
    if(!api.remove(target.c_str(),1,0)&&GetLastError()!=ERROR_NOT_FOUND)throw std::runtime_error("Could not remove Google sign-in from Windows Credential Manager.");
}
}
