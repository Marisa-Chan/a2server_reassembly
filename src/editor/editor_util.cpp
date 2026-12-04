#include "editor_util.h"

#include <cctype>
#include <cstring>

#include "util.h"

int g_PathLower = 1; // editor: 47da6c

void pathStrCpy(const char* src, char* dst) {
    if (g_PathLower) {
        for (const char* a = src; *a != 0; a++, dst++) {
            *dst = static_cast<char>(tolower(static_cast<unsigned char>(*a)));
        }
        *dst = 0;
    } else {
        strcpy(dst, src);
    }
}

// editor: 430470
const char* GetFileExceptionErrorString(const CFileException* e) {
    switch (e->m_cause) {
    case CFileException::none:
        return "No error occurred.";
    case CFileException::fileNotFound:
        return "The file could not be located.";
    case CFileException::badPath:
        return "All or part of the path is invalid.";
    case CFileException::tooManyOpenFiles:
        return "The permitted number of open files was exceeded.";
    case CFileException::accessDenied:
        return "The file could not be accessed.";
    case CFileException::invalidFile:
        return "There was an attempt to use an invalid file handle.";
    case CFileException::removeCurrentDir:
        return "The current working directory cannot be removed.";
    case CFileException::directoryFull:
        return "There are no more directory entries.";
    case CFileException::badSeek:
        return "There was an error trying to set the file pointer.";
    case CFileException::hardIO:
        return "There was a hardware error.";
    case CFileException::sharingViolation:
        return "SHARE.EXE was not loaded, or a shared region was locked.";
    case CFileException::lockViolation:
        return "There was an attempt to lock a region that was already locked.";
    case CFileException::diskFull:
        return "The disk is full.";
    case CFileException::endOfFile:
        return "The end of file was reached.";
    default:
        return "An unspecified error occurred.";
    }
}
