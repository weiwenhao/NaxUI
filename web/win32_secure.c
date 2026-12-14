// Windows private-file implementation for the Nax Web authenticated store.
//
// The POSIX backend relies on directory/file modes. Windows has no chmod
// equivalent for this security boundary, so the directory and every temporary
// file receive a protected DACL at creation. The DACL grants the process user,
// LOCAL SYSTEM and Administrators; inherited Users/Everyone ACEs cannot
// re-grant access.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <strsafe.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define NAXUI_TEMP_HEX_CHARS 32
#define NAXUI_TEMP_RANDOM_BYTES (NAXUI_TEMP_HEX_CHARS / 2)
#define NAXUI_TEMP_SUFFIX_CHARS 5
#define NAXUI_TEMP_ATTEMPTS 16

typedef BOOLEAN(APIENTRY *RtlGenRandomFn)(PVOID, ULONG);

static void set_win32_errno(DWORD error) {
    switch (error) {
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
            errno = EACCES;
            break;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            errno = ENOENT;
            break;
        case ERROR_FILE_EXISTS:
        case ERROR_ALREADY_EXISTS:
            errno = EEXIST;
            break;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            errno = ENOMEM;
            break;
        case ERROR_DISK_FULL:
            errno = ENOSPC;
            break;
        case ERROR_INVALID_NAME:
        case ERROR_BAD_PATHNAME:
        case ERROR_INVALID_PARAMETER:
            errno = EINVAL;
            break;
        default:
            errno = EIO;
            break;
    }
}

static wchar_t *utf8_to_wide(const char *text) {
    if (text == NULL) {
        errno = EINVAL;
        return NULL;
    }
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1,
                                     NULL, 0);
    if (length <= 0) {
        errno = EINVAL;
        return NULL;
    }
    wchar_t *wide = (wchar_t *)malloc((size_t)length * sizeof(wchar_t));
    if (wide == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide,
                            length) <= 0) {
        free(wide);
        errno = EINVAL;
        return NULL;
    }
    return wide;
}

static wchar_t *current_user_sid_string(void) {
    HANDLE token = NULL;
    TOKEN_USER *user = NULL;
    LPWSTR sid_string = NULL;
    DWORD size = 0;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        set_win32_errno(GetLastError());
        return NULL;
    }
    (void)GetTokenInformation(token, TokenUser, NULL, 0, &size);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        set_win32_errno(GetLastError());
        CloseHandle(token);
        return NULL;
    }
    user = (TOKEN_USER *)malloc(size);
    if (user == NULL) {
        errno = ENOMEM;
        CloseHandle(token);
        return NULL;
    }
    if (!GetTokenInformation(token, TokenUser, user, size, &size)) {
        set_win32_errno(GetLastError());
        free(user);
        CloseHandle(token);
        return NULL;
    }
    if (!ConvertSidToStringSidW(user->User.Sid, &sid_string)) {
        set_win32_errno(GetLastError());
        free(user);
        CloseHandle(token);
        return NULL;
    }
    free(user);
    CloseHandle(token);
    return (wchar_t *)sid_string;
}

static int build_private_security_descriptor(wchar_t **sid_out,
                                             PSECURITY_DESCRIPTOR *sd_out) {
    wchar_t *sid_string = current_user_sid_string();
    wchar_t sddl[256];
    PSECURITY_DESCRIPTOR sd = NULL;
    HRESULT format_result;

    if (sid_string == NULL) return -1;
    format_result = StringCchPrintfW(
        sddl, sizeof(sddl) / sizeof(sddl[0]),
        L"D:P(A;;FA;;;%s)(A;;FA;;;SY)(A;;FA;;;BA)", sid_string);
    if (FAILED(format_result)) {
        LocalFree(sid_string);
        errno = EINVAL;
        return -1;
    }
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl, SDDL_REVISION_1, &sd, NULL)) {
        set_win32_errno(GetLastError());
        LocalFree(sid_string);
        return -1;
    }
    *sid_out = sid_string;
    *sd_out = sd;
    return 0;
}

static int sid_is_allowed(PSID sid, PSID user_sid) {
    if (sid == NULL || user_sid == NULL) return 0;
    if (EqualSid(sid, user_sid)) return 1;
    if (IsWellKnownSid(sid, WinLocalSystemSid)) return 1;
    if (IsWellKnownSid(sid, WinBuiltinAdministratorsSid)) return 1;
    return 0;
}

static int verify_private_dacl(const wchar_t *wide_path,
                               const wchar_t *sid_string) {
    PSID user_sid = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    PACL dacl = NULL;
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    ACL_SIZE_INFORMATION info;
    DWORD status;
    int result = -1;

    if (!ConvertStringSidToSidW(sid_string, &user_sid)) {
        set_win32_errno(GetLastError());
        return -1;
    }
    status = GetNamedSecurityInfoW((LPWSTR)wide_path, SE_FILE_OBJECT,
                                   DACL_SECURITY_INFORMATION, NULL, NULL,
                                   &dacl, NULL, &sd);
    if (status != ERROR_SUCCESS) {
        set_win32_errno(status);
        LocalFree(user_sid);
        return -1;
    }
    if (dacl == NULL ||
        !GetSecurityDescriptorControl(sd, &control, &revision) ||
        (control & SE_DACL_PROTECTED) == 0 ||
        !GetAclInformation(dacl, &info, sizeof(info), AclSizeInformation) ||
        info.AceCount == 0) {
        errno = EIO;
        goto cleanup;
    }
    for (DWORD index = 0; index < info.AceCount; index++) {
        LPVOID raw_ace = NULL;
        ACE_HEADER *header;
        ACCESS_ALLOWED_ACE *ace;
        PSID ace_sid;

        if (!GetAce(dacl, index, &raw_ace) || raw_ace == NULL) {
            errno = EIO;
            goto cleanup;
        }
        header = (ACE_HEADER *)raw_ace;
        if (header->AceType != ACCESS_ALLOWED_ACE_TYPE ||
            (header->AceFlags & INHERITED_ACE) != 0) {
            errno = EIO;
            goto cleanup;
        }
        ace = (ACCESS_ALLOWED_ACE *)header;
        ace_sid = (PSID)&ace->SidStart;
        if (!sid_is_allowed(ace_sid, user_sid)) {
            errno = EIO;
            goto cleanup;
        }
    }
    result = 0;

cleanup:
    LocalFree(sd);
    LocalFree(user_sid);
    return result;
}

static int apply_private_dacl(const wchar_t *wide_path,
                              PSECURITY_DESCRIPTOR sd) {
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    PACL dacl = NULL;
    DWORD status;

    if (!GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted) ||
        !present || dacl == NULL) {
        errno = EINVAL;
        return -1;
    }
    (void)defaulted;
    status = SetNamedSecurityInfoW(
        (LPWSTR)wide_path, SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL,
        NULL, dacl, NULL);
    if (status != ERROR_SUCCESS) {
        set_win32_errno(status);
        return -1;
    }
    return 0;
}

static int ensure_private_directory(const wchar_t *wide_path,
                                    const wchar_t *sid_string,
                                    PSECURITY_DESCRIPTOR sd) {
    SECURITY_ATTRIBUTES attributes;
    DWORD attributes_mask;

    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = sd;
    attributes.bInheritHandle = FALSE;
    if (!CreateDirectoryW(wide_path, &attributes)) {
        DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) {
            set_win32_errno(error);
            return -1;
        }
        attributes_mask = GetFileAttributesW(wide_path);
        if (attributes_mask == INVALID_FILE_ATTRIBUTES) {
            set_win32_errno(GetLastError());
            return -1;
        }
        if ((attributes_mask & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            errno = ENOTDIR;
            return -1;
        }
        if ((attributes_mask & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            errno = EIO;
            return -1;
        }
    }
    if (apply_private_dacl(wide_path, sd) != 0) return -1;
    return verify_private_dacl(wide_path, sid_string);
}

static int random_bytes(unsigned char *buffer, size_t length) {
    HMODULE advapi = NULL;
    RtlGenRandomFn generate = NULL;

    if (length == 0) return 0;
    if (buffer == NULL || length > 256) {
        errno = EINVAL;
        return -1;
    }
    advapi = LoadLibraryW(L"advapi32.dll");
    if (advapi == NULL) {
        set_win32_errno(GetLastError());
        return -1;
    }
    generate = (RtlGenRandomFn)(uintptr_t)GetProcAddress(
        advapi, "SystemFunction036");
    if (generate == NULL) {
        FreeLibrary(advapi);
        errno = EIO;
        return -1;
    }
    if (!generate(buffer, (ULONG)length)) {
        FreeLibrary(advapi);
        errno = EIO;
        return -1;
    }
    FreeLibrary(advapi);
    return 0;
}

static wchar_t *make_temp_path(const wchar_t *destination) {
    size_t length = wcslen(destination);
    size_t capacity = length + NAXUI_TEMP_SUFFIX_CHARS +
                      NAXUI_TEMP_HEX_CHARS + 1;
    wchar_t *path;
    unsigned char random[NAXUI_TEMP_RANDOM_BYTES];
    static const wchar_t hex[] = L"0123456789abcdef";

    if (length > SIZE_MAX - capacity) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    path = (wchar_t *)malloc(capacity * sizeof(wchar_t));
    if (path == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    memcpy(path, destination, length * sizeof(wchar_t));
    memcpy(path + length, L".tmp-", NAXUI_TEMP_SUFFIX_CHARS * sizeof(wchar_t));
    if (random_bytes(random, sizeof(random)) != 0) {
        free(path);
        return NULL;
    }
    for (size_t index = 0; index < sizeof(random); index++) {
        path[length + NAXUI_TEMP_SUFFIX_CHARS + index * 2] =
            hex[(random[index] >> 4) & 0x0f];
        path[length + NAXUI_TEMP_SUFFIX_CHARS + index * 2 + 1] =
            hex[random[index] & 0x0f];
    }
    path[capacity - 1] = L'\0';
    return path;
}

static int write_all(HANDLE file, const char *data, int length) {
    size_t total;
    size_t offset = 0;

    if (length < 0 || (data == NULL && length != 0)) {
        errno = EINVAL;
        return -1;
    }
    total = (size_t)length;
    while (offset < total) {
        size_t remaining = total - offset;
        DWORD chunk = remaining > 1024U * 1024U ? 1024U * 1024U
                                                : (DWORD)remaining;
        DWORD written = 0;
        if (!WriteFile(file, data + offset, chunk, &written, NULL) ||
            written == 0) {
            set_win32_errno(GetLastError());
            return -1;
        }
        offset += written;
    }
    if (!FlushFileBuffers(file)) {
        set_win32_errno(GetLastError());
        return -1;
    }
    return 0;
}

static int write_private_file_windows(const wchar_t *wide_path,
                                      wchar_t *sid_string,
                                      PSECURITY_DESCRIPTOR sd,
                                      const char *content, int length) {
    SECURITY_ATTRIBUTES attributes;
    HANDLE file = INVALID_HANDLE_VALUE;
    wchar_t *temp_path = NULL;
    int result = -1;

    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = sd;
    attributes.bInheritHandle = FALSE;
    for (int attempt = 0; attempt < NAXUI_TEMP_ATTEMPTS; attempt++) {
        temp_path = make_temp_path(wide_path);
        if (temp_path == NULL) return -1;
        file = CreateFileW(temp_path, GENERIC_WRITE, 0, &attributes,
                           CREATE_NEW, FILE_ATTRIBUTE_NORMAL |
                                           FILE_FLAG_WRITE_THROUGH,
                           NULL);
        if (file != INVALID_HANDLE_VALUE) break;
        {
            DWORD error = GetLastError();
            free(temp_path);
            temp_path = NULL;
            if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) {
                set_win32_errno(error);
                return -1;
            }
        }
    }
    if (file == INVALID_HANDLE_VALUE) {
        errno = EEXIST;
        return -1;
    }
    if (write_all(file, content, length) != 0) goto cleanup;
    if (!CloseHandle(file)) {
        file = INVALID_HANDLE_VALUE;
        set_win32_errno(GetLastError());
        goto cleanup;
    }
    file = INVALID_HANDLE_VALUE;
    if (apply_private_dacl(temp_path, sd) != 0 ||
        verify_private_dacl(temp_path, sid_string) != 0) {
        goto cleanup;
    }
    if (!MoveFileExW(temp_path, (LPWSTR)wide_path,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        set_win32_errno(GetLastError());
        goto cleanup;
    }
    free(temp_path);
    temp_path = NULL;
    if (apply_private_dacl(wide_path, sd) != 0 ||
        verify_private_dacl(wide_path, sid_string) != 0) {
        return -1;
    }
    result = 0;

cleanup:
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (temp_path != NULL) {
        DeleteFileW(temp_path);
        free(temp_path);
    }
    return result;
}

int naxui_secure_private_dir(const char *path) {
    wchar_t *wide_path = NULL;
    wchar_t *sid_string = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    int result = -1;

    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    wide_path = utf8_to_wide(path);
    if (wide_path == NULL) return -1;
    if (build_private_security_descriptor(&sid_string, &sd) != 0) goto cleanup;
    result = ensure_private_directory(wide_path, sid_string, sd);

cleanup:
    LocalFree(sd);
    LocalFree(sid_string);
    free(wide_path);
    return result;
}

int naxui_write_private_file(const char *path, const char *content,
                             int length) {
    wchar_t *wide_path = NULL;
    wchar_t *sid_string = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    int result = -1;

    if (path == NULL || path[0] == '\0' || length < 0 ||
        (content == NULL && length != 0)) {
        errno = EINVAL;
        return -1;
    }
    wide_path = utf8_to_wide(path);
    if (wide_path == NULL) return -1;
    if (build_private_security_descriptor(&sid_string, &sd) != 0) goto cleanup;
    result = write_private_file_windows(wide_path, sid_string, sd, content,
                                        length);

cleanup:
    LocalFree(sd);
    LocalFree(sid_string);
    free(wide_path);
    return result;
}
