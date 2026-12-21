// Installateur Sybil : un seul .exe, le plugin est embarque en ressource.
// SYBIL_TEST_DEST (tests uniquement) remplace le dossier VST3 commun.
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

static int say (const std::wstring& text, UINT flags)
{
    return MessageBoxW (nullptr, text.c_str(), L"Installation de Sybil", flags | MB_SETFOREGROUND | MB_TOPMOST);
}

static fs::path vst3Folder()
{
   #ifdef SYBIL_TEST_DEST
    return SYBIL_TEST_DEST;
   #else
    PWSTR raw = nullptr;
    fs::path result;
    if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_ProgramFilesCommonX64, 0, nullptr, &raw)))
        result = fs::path (raw) / L"VST3";
    CoTaskMemFree (raw);
    return result;
   #endif
}

// Ecrit a cote puis remplace : une version deja installee reste intacte en cas d'echec.
static DWORD writeResource (int id, const fs::path& target)
{
    auto info = FindResourceW (nullptr, MAKEINTRESOURCEW (id), RT_RCDATA);
    if (info == nullptr) return GetLastError();
    auto data = LockResource (LoadResource (nullptr, info));
    const DWORD size = SizeofResource (nullptr, info);
    if (data == nullptr || size == 0) return ERROR_RESOURCE_DATA_NOT_FOUND;

    std::error_code ec;
    fs::create_directories (target.parent_path(), ec);
    if (ec) return (DWORD) ec.value();

    const auto temp = target.wstring() + L".new";
    auto file = CreateFileW (temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD written = 0, error = ERROR_SUCCESS;
    if (! WriteFile (file, data, size, &written, nullptr)) error = GetLastError();
    else if (written != size) error = ERROR_WRITE_FAULT;
    CloseHandle (file);

    if (error == ERROR_SUCCESS && ! MoveFileExW (temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        error = GetLastError();
    if (error != ERROR_SUCCESS) DeleteFileW (temp.c_str());
    return error;
}

int WINAPI wWinMain (HINSTANCE, HINSTANCE, PWSTR, int)
{
    const auto folder = vst3Folder();
    if (folder.empty())
    {
        say (L"Il faut un Windows 64 bits pour Sybil.", MB_OK | MB_ICONERROR);
        return 1;
    }

    const auto contents = folder / L"Sybil.vst3" / L"Contents";
    for (;;)
    {
        // Le plugin d'abord : c'est lui que FL verrouille.
        auto error = writeResource (1, contents / L"x86_64-win" / L"Sybil.vst3");
        if (error == ERROR_SUCCESS) error = writeResource (2, contents / L"Resources" / L"moduleinfo.json");
        if (error == ERROR_SUCCESS) error = writeResource (3, contents / L"Resources" / L"licences-polices.txt");
        if (error == ERROR_SUCCESS) break;

        if (say (L"Sybil n'a pas pu être installé.\n\nFerme FL Studio, puis clique sur Réessayer.\n\n(Erreur Windows "
                     + std::to_wstring (error) + L")", MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY)
            return 2;
    }

    say (L"C'est installé !\n\nMaintenant, dans FL Studio (64 bits) :\n\n"
         L"1. Menu Options > Manage plugins\n"
         L"2. Clique sur « Find installed plugins » et attends la fin\n"
         L"3. Ouvre le Mixer, clique sur un emplacement d'effet vide de la voix et choisis Sybil\n"
         L"4. Clique sur ÉCOUTER, puis lance la lecture sur un passage avec des S", MB_OK | MB_ICONINFORMATION);
    return 0;
}
