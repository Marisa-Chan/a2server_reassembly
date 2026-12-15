#include "utils.h"
#include "config.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <windows.h>

using namespace std;

bool FileExists(const string& filename)
{
    ifstream f_temp;
    f_temp.open(filename.c_str(), ios::in | ios::binary);
    if (!f_temp.is_open()) {
        return false;
    }
    f_temp.close();
    return true;
}

bool Directory::Open(const string& what)
{
    this->Close();
    this->directory = opendir(what.c_str());
    if (!this->directory) {
        return false;
    }
    return true;
}

bool Directory::Read(DirectoryEntry& where)
{
    if (!this->directory) {
        return false;
    }
    struct dirent* dp = readdir(this->directory);
    if (!dp) {
        return false;
    }
    if (dp->d_name[0] == '.') {
        return this->Read(where);
    }
    where.name.assign(dp->d_name);
    return true;
}

void Directory::Close()
{
    if (this->directory) {
        closedir(this->directory);
    }
    this->directory = NULL;
}

Directory::~Directory()
{
    this->Close();
}

Directory::Directory()
{
    this->directory = NULL;
}

HANDLE PrintfMutex = NULL;

void Printf(unsigned long level, std::string format, ...)
{
    if (Config::LogLevel < level) {
        return;
    }
    if (!PrintfMutex) {
        PrintfMutex = CreateMutex(NULL, TRUE, NULL);
    } else {
        WaitForSingleObject(PrintfMutex, INFINITE);
    }

    char* line = NULL;
    va_list list;
    va_start(list, format);
    size_t linesize = (vsnprintf(NULL, 0, format.c_str(), list) + 1);
    line = new char[linesize + 1];
    if (!line) {
        ReleaseMutex(PrintfMutex);
        return;
    }
    line[linesize] = 0;
    vsnprintf(line, linesize, format.c_str(), list);
    va_end(list);

    time_t t;
    struct tm* tm;
    time(&t);
    tm = localtime(&t);

    printf("[%2u.%02u.%04u %2u:%02u:%02u] %s",
           tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900,
           tm->tm_hour, tm->tm_min, tm->tm_sec, line);

    FILE* f_log = fopen(Config::LogFile.c_str(), "a");
    if (f_log) {
        fprintf(f_log, "[%2u.%02u.%04u %2u:%02u:%02u] %s",
                tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900,
                tm->tm_hour, tm->tm_min, tm->tm_sec, line);
        fclose(f_log);
    }

    delete[] line;

    ReleaseMutex(PrintfMutex);
}

void PrintfT(unsigned long level, std::string format, ...)
{
    if (Config::LogLevel < level) {
        return;
    }
    if (!PrintfMutex) {
        PrintfMutex = CreateMutex(NULL, TRUE, NULL);
    } else {
        WaitForSingleObject(PrintfMutex, INFINITE);
    }

    char* line = NULL;
    va_list list;
    va_start(list, format);
    size_t linesize = (vsnprintf(NULL, 0, format.c_str(), list) + 1);
    line = new char[linesize + 1];
    if (!line) {
        ReleaseMutex(PrintfMutex);
        return;
    }
    line[linesize] = 0;
    vsnprintf(line, linesize, format.c_str(), list);
    va_end(list);

    printf(line);

    FILE* f_log = fopen(Config::LogFile.c_str(), "a");
    if (f_log) {
        fprintf(f_log, line);
        fclose(f_log);
    }

    delete[] line;

    ReleaseMutex(PrintfMutex);
}
