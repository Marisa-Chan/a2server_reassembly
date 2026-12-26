#include "core/cred_store.h"

#ifdef _WIN32

#include <windows.h>
#include <wincred.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "core/charset.h"

namespace cred_store {

namespace {

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    int needed = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], needed);
    return out;
}

std::string WideToUtf8(const wchar_t* wide) {
    if (wide == nullptr || wide[0] == L'\0') {
        return {};
    }
    int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return {};
    }
    std::string out(static_cast<size_t>(needed - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, &out[0], needed, nullptr, nullptr);
    return out;
}

} // namespace

bool Load(const std::string& target, std::string& out_login, std::string& out_password) {
    if (target.empty()) {
        return false;
    }

    std::wstring wtarget = Utf8ToWide(target);
    if (wtarget.empty()) {
        return false;
    }

    PCREDENTIALW cred = nullptr;
    if (!::CredReadW(wtarget.c_str(), CRED_TYPE_GENERIC, 0, &cred) || cred == nullptr) {
        return false;
    }

    std::string login_utf8 = WideToUtf8(cred->UserName);
    out_login = Utf8ToCp866(login_utf8);

    if (cred->CredentialBlob != nullptr && cred->CredentialBlobSize > 0) {
        out_password.assign(reinterpret_cast<const char*>(cred->CredentialBlob),
                            static_cast<size_t>(cred->CredentialBlobSize));
    } else {
        out_password.clear();
    }

    ::CredFree(cred);
    return true;
}

bool Save(const std::string& target, const std::string& login, const std::string& password) {
    if (target.empty()) {
        return false;
    }

    std::wstring wtarget = Utf8ToWide(target);
    if (wtarget.empty()) {
        return false;
    }

    // Store login as readable UTF-16 UserName in Windows Credential Manager,
    // and raw password bytes in the DPAPI-encrypted CredentialBlob.
    std::wstring wuser = Utf8ToWide(Cp866ToUtf8(login));

    CREDENTIALW cred = {};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(wtarget.c_str());
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = const_cast<LPWSTR>(wuser.c_str());
    if (!password.empty()) {
        cred.CredentialBlobSize = static_cast<DWORD>(password.size());
        cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(password.data()));
    }

    return ::CredWriteW(&cred, 0) != FALSE;
}

bool Delete(const std::string& target) {
    if (target.empty()) {
        return false;
    }

    std::wstring wtarget = Utf8ToWide(target);
    if (wtarget.empty()) {
        return false;
    }

    if (::CredDeleteW(wtarget.c_str(), CRED_TYPE_GENERIC, 0) != FALSE) {
        return true;
    }
    return ::GetLastError() == ERROR_NOT_FOUND;
}

} // namespace cred_store

#else

// Non-Windows platforms (Linux/POSIX): placeholder for OS keyring integration
// (e.g. libsecret / org.freedesktop.secrets). Credentials are not persisted in
// settings.conf on platforms without a backend yet.
namespace cred_store {

bool Load(const std::string& target, std::string& out_login, std::string& out_password) {
    (void)target;
    (void)out_login;
    (void)out_password;
    return false;
}

bool Save(const std::string& target, const std::string& login, const std::string& password) {
    (void)target;
    (void)login;
    (void)password;
    return false;
}

bool Delete(const std::string& target) {
    (void)target;
    return true;
}

} // namespace cred_store

#endif
