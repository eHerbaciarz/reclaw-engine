#include <vector>
#include <fstream>
#include <algorithm>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include "../OpenClaw/Engine/Util/SdlMutex.h"
#include <map>
#include <string>
#include <string.h>
#include <cctype>

#include "libwap.h"
#include "WapIO.h"
#include <iostream>
#if defined(RECLAW_DREAMCAST)
#include <malloc.h>
#endif

using namespace std;

/*************************************************************************/
/**************************** PRIVATE STRUCTURES *************************/
/*************************************************************************/

// CLAW.REZ is read in many small pieces (its directory, then one picture or
// sound at a time). std::ifstream drops its small buffer on every seek, so
// each piece became a separate read from the card - very slow on the PS Vita
// and the 3DS. RezStream keeps blocks of the file in memory and serves
// nearby reads from them; big reads go straight to the file.
class RezStream
{
public:
    explicit RezStream(const char* path)
    {
        m_File = fopen(path, "rb");
        if (m_File)
        {
            setvbuf(m_File, NULL, _IONBF, 0);
            fseek(m_File, 0, SEEK_END);
            m_Size = ftell(m_File);
            fseek(m_File, 0, SEEK_SET);
            m_Blocks.resize(kBlocks);
        }
    }
    ~RezStream() { if (m_File) fclose(m_File); }

    bool is_open() const { return m_File != NULL; }
    void seekg(long long off, std::ios::seekdir dir)
    {
        if (dir == std::ios::beg) m_Pos = off;
        else if (dir == std::ios::cur) m_Pos += off;
        else m_Pos = m_Size + off;
    }
    long long tellg() const { return m_Pos; }
    int get()
    {
        char c = 0;
        return read(&c, 1) == 1 ? (unsigned char)c : EOF;
    }
    size_t read(char* dest, size_t n)
    {
        if (!m_File || n == 0) return 0;
        if (m_Pos + (long long)n > m_Size) n = m_Pos < m_Size ? (size_t)(m_Size - m_Pos) : 0;
        size_t done = 0;
#if !defined(RECLAW_DREAMCAST)   // (there: only into the blocks, see BlockData)
        if (n >= kBlock)
        {
            // big piece (a picture, a sound): straight from the file
            fseek(m_File, (long)m_Pos, SEEK_SET);
            done = fread(dest, 1, n, m_File);
            m_Pos += done;
            return done;
        }
#endif
        while (done < n)
        {
            long long index = m_Pos / kBlock;
            const Block* blk = Get(index);
            if (!blk || blk->len == 0) break;
            size_t at = (size_t)(m_Pos - index * (long long)kBlock);
            if (at >= blk->len) break;
            size_t take = std::min(n - done, blk->len - at);
            memcpy(dest + done, blk->data.data() + at, take);
            done += take;
            m_Pos += take;
        }
        return done;
    }

private:
    // The REZ directory jumps between its folders, so several blocks are kept
    // (least recently used one is replaced).
    static const size_t kBlock = 32 * 1024;
#if defined(RECLAW_LOWMEM)
    static const size_t kBlocks = 8;    // (2 MB of 32 was too much on the PS2)
#else
    static const size_t kBlocks = 64;
#endif
    // Dreamcast: on a 32-byte boundary - KallistiOS then reads the whole block
    // by DMA in one go; anywhere else it asks the drive for each 2 KB sector
    // (16 ms each: a quarter of a second for every block of CLAW.REZ).
    struct BlockData
    {
#if defined(RECLAW_DREAMCAST)
        ~BlockData() { free(p); }
        bool empty() const { return !p; }
        void resize(size_t n) { if (!p) p = (char*)memalign(32, n); }
        char* data() { return p; }
        const char* data() const { return p; }
        char* p = NULL;
#else
        bool empty() const { return v.empty(); }
        void resize(size_t n) { v.resize(n); }
        char* data() { return v.data(); }
        const char* data() const { return v.data(); }
        std::vector<char> v;
#endif
    };
    struct Block { long long index = -1; size_t len = 0; unsigned long long used = 0; BlockData data; };

    const Block* Get(long long index)
    {
        Block* victim = &m_Blocks[0];
        for (Block& b : m_Blocks)
        {
            if (b.index == index) { b.used = ++m_Clock; return &b; }
            if (b.used < victim->used) victim = &b;
        }
        if (victim->data.empty()) victim->data.resize(kBlock);
        fseek(m_File, (long)(index * (long long)kBlock), SEEK_SET);
        victim->len = fread(victim->data.data(), 1, kBlock, m_File);
        victim->index = index;
        victim->used = ++m_Clock;
        return victim;
    }

    FILE* m_File = NULL;
    long long m_Size = 0, m_Pos = 0;
    unsigned long long m_Clock = 0;
    std::vector<Block> m_Blocks;
};

struct RezArchiveFileEntry
{
    RezArchive* rezArchive;
    RezStream* fileStream;
    SdlMutex mutex;
};

/*************************************************************************/
/******************** PRIVATE DATA GLOBAL VARIABLES **********************/
/*************************************************************************/

typedef std::vector<RezFile*> RezFileVec;

static std::map<RezArchive*, RezArchiveFileEntry*> g_rezArchiveFileEntryMap;
static std::map<RezFile*, char*> g_rezFileDataMap;
static std::map<RezArchive*, RezFileVec*> g_rezArchiveFilesMap;

uint8_t directorySeparator = '/';

/*************************************************************************/
/*************************** HELPER FUNCTIONS ****************************/
/*************************************************************************/

template<typename T>
static void FileRead(T* dest, RezStream* file, int32_t offset)
{
    file->seekg(offset, std::ios::beg);
    file->read((char*)dest, sizeof(*dest));
    // REZ archives are little-endian (PowerPC consoles: Wii U, PS3)
    if (sizeof(*dest) > 1 && system_is_big_endian())
    {
        std::reverse((char*)dest, (char*)dest + sizeof(*dest));
    }
}

static char* StdStringToCharArray(std::string source)
{
    char* ret = new char[source.length() + 1];
    strcpy(ret, source.c_str());
    return ret;
}

static std::vector<std::string> SplitStringIntoTokens(const char* input, char delim)
{
    uint32_t i;
    uint32_t inputLength = strlen(input);
    std::string token;
    std::vector<std::string> tokensVector;

    // Validity check
    if ((input == NULL) || (inputLength == 0))
    {
        // Return empty vector
        return tokensVector;
    }

    for (i = 0; i < inputLength; i++)
    {
        if (input[i] == delim)
        {
            if (token.empty())
            {
                continue;
            }

            tokensVector.push_back(token);
            token.clear();
            continue;
        }
        token += input[i];
    }

    // Add leftover token if there is any
    if (token.length() > 0)
    {
        tokensVector.push_back(token);
    }

    return tokensVector;
}

void ToLower(char* string)
{
    if (string == NULL)
    {
        return;
    }

    size_t len = strlen(string);
    std::transform(string, string + len, string, (int(*)(int)) std::tolower);
}

/*************************************************************************/
/************************** API IMPLEMENTATIONS **************************/
/*************************************************************************/

int WAP_ReadRezFileData(RezFile* rezFile, char* out)
{
    // (ReClaw: straight into the caller's buffer - WAP_GetRezFileData reads
    // into a buffer of its own first, a second copy of every file at load;
    // on the PS2 a 650 KB sound needed 1.3 MB and did not fit)
    if ((rezFile == NULL) || (rezFile->owner == NULL) || (out == NULL))
    {
        return 0;
    }
    if (g_rezFileDataMap.count(rezFile) != 0)
    {
        memcpy(out, g_rezFileDataMap[rezFile], rezFile->size);
        return 1;
    }
    if (g_rezArchiveFileEntryMap.count(rezFile->owner) == 0)
    {
        return 0;
    }
    RezArchiveFileEntry* rezArchiveFileEntry = g_rezArchiveFileEntryMap[rezFile->owner];
    SdlLockGuard<SdlMutex> lock(rezArchiveFileEntry->mutex);
    rezArchiveFileEntry->fileStream->seekg(rezFile->offset, std::ios::beg);
    return rezArchiveFileEntry->fileStream->read(out, rezFile->size) == (size_t)rezFile->size ? 1 : 0;
}

char* WAP_GetRezFileData(RezFile* rezFile)
{
    // Check if we got valid input
    if ((rezFile == NULL) || (rezFile->owner == NULL))
    {
        return NULL;
    }

    // Check if we already accessed this file
    if (g_rezFileDataMap.count(rezFile) != 0)
    {
        return g_rezFileDataMap[rezFile];
    }
    else
    {
        // First time accessing it, we have to allocate it and load it

        // Check if there is REZ archive entry
        if (g_rezArchiveFileEntryMap.count(rezFile->owner) == 0)
        {
            return NULL;
        }

        // Create new entry for rez file and allocate its data buffer
        g_rezFileDataMap.insert(std::pair<RezFile*, char*>(rezFile, new char[rezFile->size]));

        RezArchiveFileEntry* rezArchiveFileEntry = g_rezArchiveFileEntryMap[rezFile->owner];

        SdlLockGuard<SdlMutex> lock(rezArchiveFileEntry->mutex);

        // Seek to file's offset within REZ file and load it
        rezArchiveFileEntry->fileStream->seekg(rezFile->offset, std::ios::beg);
        rezArchiveFileEntry->fileStream->read(g_rezFileDataMap[rezFile], rezFile->size);
    }

    return g_rezFileDataMap[rezFile];
}

void WAP_FreeFileData(RezFile* rezFile)
{
    // Check validity
    if (rezFile == NULL)
    {
        return;
    }

    // Check if file data for this REZ file are loaded
    if (g_rezFileDataMap.count(rezFile) == 0)
    {
        // Nothing to do
        return;
    }

    delete[] g_rezFileDataMap[rezFile];
    g_rezFileDataMap[rezFile] = NULL;
    g_rezFileDataMap.erase(rezFile);
}

static RezFile* GetChildFile(RezDirectory* rezFileDirectory, std::string fileName)
{
    uint32_t i;
    RezFile* searchedFile = NULL;

    // Check validity
    if ((rezFileDirectory == NULL) || (rezFileDirectory->directoryContents == NULL) ||
        (fileName.length() == 0))
    {
        return NULL;
    }

    for (i = 0; i < rezFileDirectory->directoryContents->rezFilesCount; i++)
    {
        std::string rezFileName(rezFileDirectory->directoryContents->rezFiles[i]->name);
        rezFileName.append(".").append(rezFileDirectory->directoryContents->rezFiles[i]->extension);
        if (fileName.compare(rezFileName) == 0)
        {
            searchedFile = rezFileDirectory->directoryContents->rezFiles[i];
            break;
        }
    }

    return searchedFile;
}

static RezDirectory* GetChildDirectory(RezDirectory* currentDirectory, std::string& searchedDirectoryName)
{
    uint32_t i;
    RezDirectory* searchedDirectory = NULL;

    // Check validity
    if ((currentDirectory == NULL) || (currentDirectory->directoryContents == NULL))   // (an empty directory)
    {
        return NULL;
    }

    for (i = 0; i < currentDirectory->directoryContents->rezDirectoriesCount; i++)
    {
        if (strcmp(currentDirectory->directoryContents->rezDirectories[i]->name, searchedDirectoryName.c_str()) == 0)
        {
            searchedDirectory = currentDirectory->directoryContents->rezDirectories[i];
            break;
        }
    }

    return searchedDirectory;
}

RezDirectory* WAP_GetRezDirectoryFromRezArchive(RezArchive* rezArchive, const char* rezDirectoryPath)
{
    // Check if we got valid input
    if (rezArchive == NULL)
    {
        return NULL;
    }

    // If given path to searched directory is NULL or empty, return root directory
    if ((rezDirectoryPath == NULL) || (strcmp(rezDirectoryPath, "") == 0))
    {
        return rezArchive->rootDirectory;
    }

    return WAP_GetRezDirectoryFromRezDirectory(rezArchive->rootDirectory, rezDirectoryPath);
}

RezDirectory* WAP_GetRezDirectoryFromRezDirectory(RezDirectory* rezDirectory, const char* rezDirectoryPath)
{
    // Check validity
    if (rezDirectory == NULL)
    {
        return NULL;
    }

    // Transform directory path to lower case
    std::string path = rezDirectoryPath;
    std::transform(path.begin(), path.end(), path.begin(), (int(*)(int)) std::tolower);

    // Get path to searched directory in form of tokens, each representing directory
    std::vector<std::string> directoriesTokens = SplitStringIntoTokens(path.c_str(), directorySeparator);
    if (directoriesTokens.empty())
    {
        return rezDirectory;
    }

    RezDirectory* currentDirectory = rezDirectory;
    for (auto rezDirectoryName : directoriesTokens)
    {
        if (currentDirectory == NULL)
        {
            return NULL;
        }

        currentDirectory = GetChildDirectory(currentDirectory, rezDirectoryName);
    }

    return currentDirectory;
}

RezFile* WAP_GetRezFileFromRezArchive(RezArchive* rezArchive, const char* rezFilePath)
{
    // Check if we got valid input
    if ((rezArchive == NULL) || (rezArchive->rootDirectory == NULL) ||
        (rezFilePath == NULL) || (strlen(rezFilePath) == 0))
    {
        return NULL;
    }

    return WAP_GetRezFileFromRezDirectory(rezArchive->rootDirectory, rezFilePath);

    //--- Remnants of the past, possible optimalization for the future, saves ~3 microseconds upon each lookup

    // We always start from root. Make it easier for users to be able to
    // specify path both as "LEVEL1/IMAGES/ASDF.PID" same as "/LEVEL1/IMAGES/ASDF.PID"
    /*std::string fileKey(rezFilePath);
    if (fileKey[0] != directorySeparator)
    {
        fileKey.insert(0, 1, directorySeparator);
    }
    
    // Critical section
    std::lock_guard<std::mutex> lock(mutex);

    if (g_rezArchiveFileMap.count(rezArchive) == 0)
    {
        return NULL;
    }

    return (*g_rezArchiveFileMap[rezArchive])[std::string(fileKey)];*/
}

RezFile* WAP_GetRezFileFromRezDirectory(RezDirectory* rezDirectory, const char* rezFilePath)
{
    // Check if we got valid input
    if ((rezDirectory == NULL) || (rezDirectory->directoryContents == NULL) ||
        (rezFilePath == NULL) || (strlen(rezFilePath) == 0))
    {
        return NULL;
    }

    std::string fullFilePath(rezFilePath);

    // Transform file path to lower case
    std::transform(fullFilePath.begin(), fullFilePath.end(), fullFilePath.begin(), (int(*)(int)) std::tolower);

    size_t fileNamePos = fullFilePath.find_last_of(directorySeparator);
    // In case rezFilePath is only filename, like CLAW.PID and not /CLAW/IMAGE/CLAW.PID
    if (fileNamePos == std::string::npos)
    {
        return GetChildFile(rezDirectory, std::string(fullFilePath.c_str()));
    }

    std::string fullFileName = fullFilePath.substr(fileNamePos + 1);
    std::string directoryPath = fullFilePath.substr(0, fileNamePos);

    // Try to get directory in which searched file resides
    RezDirectory* searchedFileDirectory = WAP_GetRezDirectoryFromRezDirectory(rezDirectory, directoryPath.c_str());
    if (searchedFileDirectory == NULL)
    {
        return NULL;
    }

    // Try to retrieve file from its directory
    return GetChildFile(searchedFileDirectory, fullFileName);
}

static void RegisterRezArchiveFile(RezArchive* rezArchive, RezStream* rezArchiveFileStream)
{
    // Create loaded REZ file entry
    RezArchiveFileEntry* rezArchiveFileEntry = new RezArchiveFileEntry;
    rezArchiveFileEntry->rezArchive = rezArchive;
    rezArchiveFileEntry->fileStream = rezArchiveFileStream;

    g_rezArchiveFileEntryMap.insert(std::pair<RezArchive*, RezArchiveFileEntry*>(rezArchive, rezArchiveFileEntry));
}

static void UnregisterRezArchiveFile(RezArchive* rezArchive)
{
    // First check if there is given rez archive registered
    if (g_rezArchiveFileEntryMap.count(rezArchive) != 0)
    {
        // Unregister loaded REZ file entry
        RezArchiveFileEntry* rezArchiveFileEntry = g_rezArchiveFileEntryMap[rezArchive];
        delete rezArchiveFileEntry->fileStream;
        delete rezArchiveFileEntry;
        rezArchiveFileEntry = NULL;
        g_rezArchiveFileEntryMap.erase(rezArchive);
    }
}

static std::string GetRezFileFullPath(RezFile* rezFile)
{
    if (rezFile == NULL)
    {
        return "";
    }

    std::string dirPath;

    RezDirectory* parentDir = rezFile->parent;
    while (parentDir != NULL)
    {
        dirPath = std::string(parentDir->name) + (char)directorySeparator + dirPath;
        parentDir = parentDir->parent;
    }

    std::string fullPath = dirPath + rezFile->name + '.' + rezFile->extension;

    return fullPath;
}

void WAP_GetRezFileFullPath(RezFile* rezFile, char* out, uint32_t outSize)
{
    if (out == NULL || outSize == 0) return;
    const std::string path = GetRezFileFullPath(rezFile);
    snprintf(out, outSize, "%s", path.c_str());
}

void FillRezFileMapWithDirectoryFiles(RezFileVec*& rezFileVec, RezDirectory* rezDirectory)
{
    if (rezDirectory->directoryContents == NULL)
    {
        return;
    }
    
    for (uint32_t fileIdx = 0; fileIdx < rezDirectory->directoryContents->rezFilesCount; fileIdx++)
    {
        RezFile* rezFile = rezDirectory->directoryContents->rezFiles[fileIdx];

        rezFileVec->push_back(rezFile);
    }

    for (uint32_t dirIdx = 0; dirIdx < rezDirectory->directoryContents->rezDirectoriesCount; dirIdx++)
    {
        FillRezFileMapWithDirectoryFiles(rezFileVec, rezDirectory->directoryContents->rezDirectories[dirIdx]);
    }
}

static void CreateRezArchiveFileMap(RezArchive* rezArchive)
{
    if (g_rezArchiveFilesMap.count(rezArchive) != 0)
    {
        return;
    }

    RezFileVec* rezFileVec = new RezFileVec;
    g_rezArchiveFilesMap.insert(std::make_pair(rezArchive, rezFileVec));

    RezDirectory* rootDirectory = rezArchive->rootDirectory;
    
    FillRezFileMapWithDirectoryFiles(rezFileVec, rootDirectory);
#if defined(RECLAW_LOWMEM)
    rezFileVec->shrink_to_fit();
#endif
}

void DestroyRezArchiveFileMap(RezArchive* rezArchive)
{
    if (g_rezArchiveFilesMap.count(rezArchive) == 0)
    {
        return;
    }

    RezFileVec* rezFileVec = g_rezArchiveFilesMap[rezArchive];

    rezFileVec->clear();
    delete rezFileVec;
    g_rezArchiveFilesMap.erase(rezArchive);
    rezFileVec = NULL;
}

RezFile* WAP_GetRezFileFromFileIdx(RezArchive* rezArchive, uint32_t rezFileIdx)
{
    if (g_rezArchiveFilesMap.count(rezArchive) == 0)
    {
        return NULL;
    }

    return g_rezArchiveFilesMap[rezArchive]->at(rezFileIdx);
}

uint32_t WAP_GetRezFilesCount(RezArchive* rezArchive)
{
    if (g_rezArchiveFilesMap.count(rezArchive) == 0)
    {
        return 0;
    }

    return g_rezArchiveFilesMap[rezArchive]->size();
}

static void ReadRezDirectory(RezArchive*& rezArchive, RezDirectory* rezDirectory, RezStream* fileStream)
{
    uint32_t i;
    uint32_t currentOffset = rezDirectory->offset;
    // Keeps track of how many more bytes need to be read in this directory - it
    // specifies how much more of files/directories are remaining to be read
    int32_t remainingBytes = (int32_t)rezDirectory->size;

    // Vectors which temporarily store loaded rez directories and files
    std::vector<RezDirectory*> loadedRezDirectories;
    std::vector<RezFile*> loadedRezFiles;

    while (remainingBytes > 0)
    {
        uint32_t bytesRead = 0;
        uint32_t isDirectoryFlag;
        // This directory contains something, make sure directory contents are allocated
        if (rezDirectory->directoryContents == NULL)
        {
            rezDirectory->directoryContents = new RezDirectoryContents;
            // Initialize to default values
            (*rezDirectory->directoryContents) = { 0 };
        }
        // Determine whether next element is file or another directory
        FileRead(&isDirectoryFlag, fileStream, currentOffset);
        if (isDirectoryFlag)
        {
            // Create new rez directory
            RezDirectory* newRezDirectory = new RezDirectory;
            (*newRezDirectory) = { 0 };
            newRezDirectory->parent = rezDirectory;

            loadedRezDirectories.emplace_back(newRezDirectory);

            FileRead(&(newRezDirectory->offset),      fileStream, currentOffset + 4);
            FileRead(&(newRezDirectory->size),        fileStream, currentOffset + 8);
            FileRead(&(newRezDirectory->dateAndTime), fileStream, currentOffset + 12);

            // Move cursor to directory name's offset
            fileStream->seekg(currentOffset + 16, std::ios::beg);
            std::string directoryName("");
            // Read directory name. Directory name is terminated by null character
            while (true)
            {
                char c = fileStream->get();
                if (c == 0)
                {
                    break;
                }
                directoryName += c;
            }
            // Convert C++ string to char*
            newRezDirectory->name = StdStringToCharArray(directoryName);
            // Convert to lowercase to maintain consistency
            ToLower(newRezDirectory->name);

            bytesRead = 16 + directoryName.length() + 1;
            remainingBytes -= bytesRead;
            currentOffset += bytesRead;

            // Recursively read all directories
            ReadRezDirectory(rezArchive, newRezDirectory, fileStream);
        }
        else
        {
            uint32_t unk;

            // Create new rez file
            RezFile* newRezFile = new RezFile;
            (*newRezFile) = { 0 };
            newRezFile->parent = rezDirectory;
            newRezFile->owner = rezArchive;

            loadedRezFiles.emplace_back(newRezFile);

            FileRead(&(newRezFile->offset), fileStream, currentOffset + 4);
            FileRead(&(newRezFile->size), fileStream, currentOffset + 8);
#if defined(RECLAW_LOWMEM)
            fileStream->seekg(currentOffset + 20, std::ios::beg);
#else
            FileRead(&(newRezFile->dateAndTime), fileStream, currentOffset + 12);
            FileRead(&(newRezFile->fileId), fileStream, currentOffset + 16);
#endif
            // Extension in reverse order
            fileStream->read(newRezFile->extension, 4);
            std::reverse(newRezFile->extension, newRezFile->extension + strlen(newRezFile->extension));
            // Unknown dummy value
            FileRead(&unk, fileStream, currentOffset + 24);

            fileStream->seekg(currentOffset + 28, std::ios::beg);
            std::string fileName("");
            // Read file name. File name is terminated by null character
            while (true)
            {
                char c = fileStream->get();
                if (c == 0)
                {
                    break;
                }
                fileName += c;
            }
            // Bare file name
            newRezFile->name = StdStringToCharArray(fileName);

#if !defined(RECLAW_LOWMEM)
            // Full filename with path, name and file extension
            std::string fileFullPath = GetRezFileFullPath(newRezFile);
            newRezFile->fullPathAndName = StdStringToCharArray(fileFullPath);
#endif

            // Random NULL char
            char c = fileStream->get();
            
            bytesRead = 28 + fileName.length() + 1 + 1;
            remainingBytes -= bytesRead;
            currentOffset += bytesRead;

            // Convert everything to lower case to maintain consistency
            ToLower(newRezFile->name);
            ToLower(newRezFile->extension);
#if !defined(RECLAW_LOWMEM)
            ToLower(newRezFile->fullPathAndName);
#endif
        }
    }

    // Dont save anything to empty directories
    if (rezDirectory->directoryContents == NULL)
    {
        return;
    }

    // Allocate memory for loaded rez directories
    rezDirectory->directoryContents->rezDirectoriesCount = loadedRezDirectories.size();
    rezDirectory->directoryContents->rezDirectories = new RezDirectory*[loadedRezDirectories.size()];

    // Store loaded rez directories
    i = 0;
    for (auto rezDirectoryIter : loadedRezDirectories)
    {
        rezDirectory->directoryContents->rezDirectories[i] = rezDirectoryIter;
        i++;
    }

#if defined(RECLAW_LOWMEM)
    // Memory: a folder's files in one block and their names in another
    // (13000 files with a few allocations each took ~1 MB more)
    if (!loadedRezFiles.empty())
    {
        size_t nameBytes = 0;
        for (RezFile* f : loadedRezFiles) nameBytes += strlen(f->name) + 1;
        RezFile* block = new RezFile[loadedRezFiles.size()];
        char* names = new char[nameBytes];
        for (size_t n = 0; n < loadedRezFiles.size(); ++n)
        {
            RezFile* f = loadedRezFiles[n];
            const size_t len = strlen(f->name) + 1;
            memcpy(names, f->name, len);
            delete[] f->name;
            block[n] = *f;
            block[n].name = names;
            names += len;
            delete f;
            loadedRezFiles[n] = &block[n];
        }
    }
#endif

    // Allocate memory for loaded rez files
    rezDirectory->directoryContents->rezFilesCount = loadedRezFiles.size();
    rezDirectory->directoryContents->rezFiles = new RezFile*[loadedRezFiles.size()];

    // Store loaded rez files
    i = 0;
    for (auto rezFileIter : loadedRezFiles)
    {
        rezDirectory->directoryContents->rezFiles[i] = rezFileIter;
        i++;
    }
}

RezArchive* WAP_LoadRezArchive(const char* rezFilePath)
{
    RezStream* fileStream = new RezStream(rezFilePath);
    if (!fileStream->is_open())
    {
        delete fileStream;
        return NULL;
    }

    RezArchive* rezArchive = new RezArchive;
    rezArchive->rootDirectory = new RezDirectory;
    // Initialize to default values
    (*rezArchive->rootDirectory) = { 0 };
    rezArchive->rootDirectory->name = StdStringToCharArray(std::string(""));

    // Read rez file header which is 127 bytes long
    fileStream->read(rezArchive->header, 127);
    // Read rez file version
    FileRead(&(rezArchive->version), fileStream, 127);
    // Read rez payload offset (offset of first directory)
    FileRead(&(rezArchive->rootDirectory->offset), fileStream, 131);
    // 
    FileRead(&(rezArchive->rootDirectory->size), fileStream, 135);

    // Checksum, offset to last archive + its node size should == file size
    uint32_t expectedRezArchiveSize = rezArchive->rootDirectory->offset + rezArchive->rootDirectory->size;
    // Get actual size of file we opened
    fileStream->seekg(0, std::ios::end);
    std::streamoff actualLoadedFileSize = fileStream->tellg();
    // If this check fails, we did not load valid REZ file. A longer file is
    // fine: repacked archives (the Russian Russobit-M release, "Leonardo's
    // Claw game packer") keep the old directory after the new one.
    if (expectedRezArchiveSize == 0 || (std::streamoff)expectedRezArchiveSize > actualLoadedFileSize)
    {
        WAP_DestroyRezArchive(rezArchive);
        return NULL;
    }

    // Recursively read all directories
    ReadRezDirectory(rezArchive, rezArchive->rootDirectory, fileStream);

    // Register loaded REZ archive file
    RegisterRezArchiveFile(rezArchive, fileStream);

    // Create map of REZ files with key being their full file path
    //START_QUERY_PERFORMANCE_TIMER;
    CreateRezArchiveFileMap(rezArchive);
    //END_QUERY_PERFORMANCE_TIMER;
    return rezArchive;
}

static void DestroyRezDirectory(RezDirectory* rezDirectory)
{
    // Directory name is always set, delete
    delete[] rezDirectory->name;
    // Skip if there is nothing in this directory
    if (rezDirectory->directoryContents == NULL)
    {
        return;
    }

    // Recursively delete all sub directories
    for (int i = 0; i < rezDirectory->directoryContents->rezDirectoriesCount; i++)
    {
        DestroyRezDirectory(rezDirectory->directoryContents->rezDirectories[i]);
        delete rezDirectory->directoryContents->rezDirectories[i];
    }
    delete[] rezDirectory->directoryContents->rezDirectories;

    // Delete all files
    for (int i = 0; i < rezDirectory->directoryContents->rezFilesCount; i++)
    {
        WAP_FreeFileData(rezDirectory->directoryContents->rezFiles[i]);
#if !defined(RECLAW_LOWMEM)
        delete[] rezDirectory->directoryContents->rezFiles[i]->fullPathAndName;
        delete[] rezDirectory->directoryContents->rezFiles[i]->name;
        delete rezDirectory->directoryContents->rezFiles[i];
#endif
    }
#if defined(RECLAW_LOWMEM)
    if (rezDirectory->directoryContents->rezFilesCount > 0)
    {
        delete[] rezDirectory->directoryContents->rezFiles[0]->name;   // (all the names)
        delete[] rezDirectory->directoryContents->rezFiles[0];         // (all the files)
    }
#endif
    delete[] rezDirectory->directoryContents->rezFiles;

    // Delete directory contents metadata
    delete rezDirectory->directoryContents;
}

// Valgrind - "All heap blocks were freed -- no leaks are possible"
void WAP_DestroyRezArchive(RezArchive* rezArchive)
{
    // Unregister loaded REZ file entry
    UnregisterRezArchiveFile(rezArchive);

    DestroyRezDirectory(rezArchive->rootDirectory);

    // Clear file map associated with this archive
    DestroyRezArchiveFileMap(rezArchive);

    delete rezArchive->rootDirectory;
    delete rezArchive;
}

LIBWAP_API void WAP_SetDirectorySeparator(uint8_t separator)
{
    directorySeparator = separator;
}

LIBWAP_API uint8_t WAP_GetDirectorySeparator()
{
    return directorySeparator;
}