#include <vector>
#include <fstream>
#include <algorithm>
#include <string.h>
#include <stdint.h>
#include <string.h>
#include <exception>
#include <memory>

#include "libwap.h"
#include "WapIO.h"
#include "Miniz.h"
#include "Util.h"

const uint32_t EXPECTED_HEADER_SIZE = 1524;

static void ReadRect(InputStream &stream, WwdRect &rect) 
{
    stream.read(rect.left, rect.top, rect.right, rect.bottom);
}

static void ReadPlaneTiles(WwdPlane* plane, InputStream& inputStream)
{
    uint32_t i;

    if (plane->tilesCount > 0)
    {
        inputStream.seek(plane->properties.tilesOffset);
        if (plane->tilesCount > inputStream.remaining() / 4) throw std::runtime_error("Invalid WWD tiles count");
        plane->tiles = new int32_t[plane->tilesCount];

        // Read plane's tiles
        for (i = 0; i < plane->tilesCount; i++)
        {
            inputStream.read(plane->tiles[i]);
        }
    }
}

static void ReadPlaneImageSets(WwdPlane* plane, InputStream& inputStream)
{
    uint32_t i;

    if (plane->imageSetsCount > 0)
    {
        // Allocate space for plane's image sets
        inputStream.seek(plane->properties.imageSetsOffset);
        if (plane->imageSetsCount > inputStream.remaining()) throw std::runtime_error("Invalid WWD imageSets count");
        plane->imageSets = new char*[plane->imageSetsCount]();

        for (i = 0; i < plane->imageSetsCount; i++)
        {
            // Allocate and set read null terminated string
            plane->imageSets[i] = ReadNullTerminatedString(inputStream);
        }
    }
}

static void ReadPlaneObjects(WwdPlane* plane, InputStream& inputStream)
{
    uint32_t i;

    if (plane->objectsCount > 0)
    {
        // Allocate space for plane's objects
        inputStream.seek(plane->properties.objectsOffset);
        if (plane->objectsCount > inputStream.remaining() / 284) throw std::runtime_error("Invalid WWD objects count");
        plane->objects = new WwdObject[plane->objectsCount]();

        for (i = 0; i < plane->objectsCount; i++)
        {
            inputStream.read(plane->objects[i].id,
                plane->objects[i].nameLength,
                plane->objects[i].logicLength,
                plane->objects[i].imageSetLength,
                plane->objects[i].soundLength,
                plane->objects[i].x,
                plane->objects[i].y,
                plane->objects[i].z,
                plane->objects[i].i,
                plane->objects[i].addFlags,
                plane->objects[i].dynamicFlags,
                plane->objects[i].drawFlags,
                plane->objects[i].userFlags,
                plane->objects[i].score,
                plane->objects[i].points,
                plane->objects[i].powerup,
                plane->objects[i].damage,
                plane->objects[i].smarts,
                plane->objects[i].health);

            ReadRect(inputStream, plane->objects[i].moveRect);
            ReadRect(inputStream, plane->objects[i].hitRect);
            ReadRect(inputStream, plane->objects[i].attackRect);
            ReadRect(inputStream, plane->objects[i].clipRect);
            ReadRect(inputStream, plane->objects[i].userRect1);
            ReadRect(inputStream, plane->objects[i].userRect2);

            inputStream.read(plane->objects[i].userValue1,
                plane->objects[i].userValue2,
                plane->objects[i].userValue3,
                plane->objects[i].userValue4,
                plane->objects[i].userValue5,
                plane->objects[i].userValue6,
                plane->objects[i].userValue7,
                plane->objects[i].userValue8,
                plane->objects[i].minX,
                plane->objects[i].minY,
                plane->objects[i].maxX,
                plane->objects[i].maxY,
                plane->objects[i].speedX,
                plane->objects[i].speedY,
                plane->objects[i].tweakX,
                plane->objects[i].tweakY,
                plane->objects[i].counter,
                plane->objects[i].speed,
                plane->objects[i].width,
                plane->objects[i].height,
                plane->objects[i].direction,
                plane->objects[i].faceDir,
                plane->objects[i].timeDelay,
                plane->objects[i].frameDelay,
                plane->objects[i].objectType,
                plane->objects[i].hitTypeFlags,
                plane->objects[i].moveResX,
                plane->objects[i].moveResY);

            const WwdObject& object = plane->objects[i];
            if (uint64_t(object.nameLength) + object.imageSetLength + object.soundLength + object.logicLength > inputStream.remaining())
                throw std::runtime_error("Invalid WWD object strings");
            plane->objects[i].name = ReadAndAllocateString(inputStream, plane->objects[i].nameLength);
            plane->objects[i].logic = ReadAndAllocateString(inputStream, plane->objects[i].logicLength);
            plane->objects[i].imageSet = ReadAndAllocateString(inputStream, plane->objects[i].imageSetLength);
            plane->objects[i].sound = ReadAndAllocateString(inputStream, plane->objects[i].soundLength);
            //cout << "Logic = " << plane->objects[i].logic << endl;
        }
    }
}

static void ReadPlanes(WapWwd* wapWwd, InputStream& inputStream)
{
    uint32_t i;

    // Allocate space for WWD planes
    inputStream.seek(wapWwd->properties.planesOffset);
    if (wapWwd->planesCount > inputStream.remaining() / 160) throw std::runtime_error("Invalid WWD plane count");
    wapWwd->planes = new WwdPlane[wapWwd->planesCount]();

    // Read WWD planes
    for (i = 0; i < wapWwd->planesCount; i++)
    {
        // Set default values
        wapWwd->planes[i] = { 0 };

        /********************** PLANE'S PROPERTIES **********************/

        // Read plane's properties
        inputStream.read(wapWwd->planes[i].properties.signature,
            wapWwd->planes[i].properties.null0,
            wapWwd->planes[i].properties.flags,
            wapWwd->planes[i].properties.null1,
            wapWwd->planes[i].properties.name,
            wapWwd->planes[i].properties.pixelWidth,
            wapWwd->planes[i].properties.pixelHeight,
            wapWwd->planes[i].properties.tilePixelWidth,
            wapWwd->planes[i].properties.tilePixelHeight,
            wapWwd->planes[i].properties.tilesOnAxisX,
            wapWwd->planes[i].properties.tilesOnAxisY,
            wapWwd->planes[i].properties.null2,
            wapWwd->planes[i].properties.null3,
            wapWwd->planes[i].properties.movementPercentX,
            wapWwd->planes[i].properties.movementPercentY,
            wapWwd->planes[i].properties.fillColor,
            wapWwd->planes[i].properties.imageSetsCount,
            wapWwd->planes[i].properties.objectsCount,
            wapWwd->planes[i].properties.tilesOffset,
            wapWwd->planes[i].properties.imageSetsOffset,
            wapWwd->planes[i].properties.objectsOffset,
            wapWwd->planes[i].properties.coordZ,
            wapWwd->planes[i].properties.null4,
            wapWwd->planes[i].properties.null5,
            wapWwd->planes[i].properties.null6);

        // Data duplication for sanity reasons
        const auto& props = wapWwd->planes[i].properties;
        const uint64_t count = uint64_t(props.tilesOnAxisX) * props.tilesOnAxisY;
        if (count > UINT32_MAX) throw std::runtime_error("Invalid WWD dimensions");
        wapWwd->planes[i].tilesCount = (uint32_t)count;
        wapWwd->planes[i].imageSetsCount = wapWwd->planes[i].properties.imageSetsCount;
        wapWwd->planes[i].objectsCount = wapWwd->planes[i].properties.objectsCount;
    }

    // WWD stores tile grids together, then image sets, then objects. Visit
    // sections in file order so a streaming inflater rarely has to rewind.
    struct Section { uint32_t offset; WwdPlane* plane; void (*read)(WwdPlane*, InputStream&); };
    std::vector<Section> sections;
    for (i = 0; i < wapWwd->planesCount; ++i)
    {
        WwdPlane* p = &wapWwd->planes[i];
        if (p->tilesCount) sections.push_back({p->properties.tilesOffset, p, ReadPlaneTiles});
        if (p->imageSetsCount) sections.push_back({p->properties.imageSetsOffset, p, ReadPlaneImageSets});
        if (p->objectsCount) sections.push_back({p->properties.objectsOffset, p, ReadPlaneObjects});
    }
    std::sort(sections.begin(), sections.end(), [](const Section& a, const Section& b) { return a.offset < b.offset; });
    for (const Section& section : sections) section.read(section.plane, inputStream);
}

// Tile description with an attribute for every pixel, only in custom levels (Arcana, CAFTA
// Part 13, Paradise Cove ...): width * height bytes follow. The game knows rectangles only,
// so it becomes one: the box around the most frequent attribute. Masks with values no
// attribute has (left-over memory of the editor) count as clear.
static const uint32_t TILE_TYPE_MASK = 3;

static void ReadMaskTile(WwdTileDescription& tile, InputStream& inputStream)
{
    if (tile.width > 1024 || tile.height > 1024)
    {
        throw std::runtime_error("Error: Invalid mask tile\n");
    }

    std::vector<uint8_t> mask(tile.width * tile.height);
    inputStream.read_buffer(mask.data(), mask.size());

    size_t counts[5] = { 0 };
    bool valid = true;
    for (uint8_t attrib : mask)
    {
        if (attrib > 4) { valid = false; break; }
        counts[attrib]++;
    }
    uint8_t best = 0;
    for (uint8_t attrib = 1; valid && attrib <= 4; attrib++)
    {
        if (counts[attrib] > (best ? counts[best] : 0)) best = attrib;
    }

    tile.type = WAP_TILE_TYPE_SINGLE;
    tile.outsideAttrib = WAP_TILE_ATTRIBUTE_CLEAR;
    tile.insideAttrib = best;
    if (best == 0) return;

    int32_t left = tile.width, top = tile.height, right = -1, bottom = -1;
    for (int32_t y = 0; y < (int32_t)tile.height; y++)
    {
        for (int32_t x = 0; x < (int32_t)tile.width; x++)
        {
            if (mask[y * tile.width + x] != best) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (left == 0 && top == 0 && right == (int32_t)tile.width - 1 && bottom == (int32_t)tile.height - 1) return;

    tile.type = WAP_TILE_TYPE_DOUBLE;
    tile.rect.left = left;
    tile.rect.top = top;
    tile.rect.right = right;
    tile.rect.bottom = bottom;
}

void ReadTileDescriptions(WapWwd* wapWwd, InputStream& inputStream)
{
    uint32_t i;

    // Move cursor to WWD tile descriptions beginning
    inputStream.seek(wapWwd->properties.tileDescriptionsOffset);

    // Read count of tile descriptions along with junk values
    inputStream.read(32, 0, wapWwd->tileDescriptionsCount, 0, 0, 0, 0, 0);

    // Allocate space for WWD tile descriptions
    if (wapWwd->tileDescriptionsCount > inputStream.remaining() / 16) throw std::runtime_error("Invalid tile descriptions");
    wapWwd->tileDescriptions = new WwdTileDescription[wapWwd->tileDescriptionsCount];

    for (i = 0; i < wapWwd->tileDescriptionsCount; i++)
    {
        inputStream.read(wapWwd->tileDescriptions[i].type,
            wapWwd->tileDescriptions[i].unk0,
            wapWwd->tileDescriptions[i].width,
            wapWwd->tileDescriptions[i].height);

        if (wapWwd->tileDescriptions[i].type == WAP_TILE_TYPE_SINGLE)
        {
            inputStream.read(wapWwd->tileDescriptions[i].insideAttrib);
        }
        else if (wapWwd->tileDescriptions[i].type == TILE_TYPE_MASK)
        {
            ReadMaskTile(wapWwd->tileDescriptions[i], inputStream);
        }
        else
        {
            inputStream.read(wapWwd->tileDescriptions[i].outsideAttrib,
                wapWwd->tileDescriptions[i].insideAttrib);

            ReadRect(inputStream, wapWwd->tileDescriptions[i].rect);
        }
    }
}

#if defined(RECLAW_LOWMEM) || defined(__3DS__)
// Keep a small output window in addition to miniz's own deflate dictionary.
// WWD offsets are absolute and a field may straddle a window boundary.
class WwdInflater final : public WapInputSource
{
    const char* source;
    uint32_t length, base, limit;
    std::vector<unsigned char> window;
    mz_stream stream{};
    size_t begin = 0, end = 0;
    bool done = false;

    void Start()
    {
        stream = mz_stream{};
        if (mz_inflateInit(&stream) != MZ_OK) throw std::bad_alloc();
        stream.next_in = reinterpret_cast<const unsigned char*>(source);
        stream.avail_in = length;
        begin = end = base;
        done = false;
    }

    void Next()
    {
        if (done) throw std::runtime_error("Truncated WWD block");
        stream.next_out = window.data();
        stream.avail_out = (unsigned)window.size();
        const int status = mz_inflate(&stream, MZ_NO_FLUSH);
        done = status == MZ_STREAM_END;
        const size_t produced = window.size() - stream.avail_out;
        if ((!done && (status != MZ_OK || !produced)) || produced > limit - end)
            throw std::runtime_error("Invalid compressed WWD block");
        begin = end;
        end += produced;
    }

public:
    WwdInflater(const char* data, uint32_t n, uint32_t offset, uint32_t size)
        : source(data), length(n), base(offset), limit(offset + size), window(16384) { Start(); }
    ~WwdInflater() { mz_inflateEnd(&stream); }

    void ReadAt(size_t offset, char* dest, size_t count) override
    {
        if (offset < base) throw std::runtime_error("Invalid WWD section offset");
        if (offset < begin) { mz_inflateEnd(&stream); Start(); }
        while (count)
        {
            while (offset >= end) Next();
            const size_t n = std::min(count, end - offset);
            memcpy(dest, window.data() + (offset - begin), n);
            dest += n;
            offset += n;
            count -= n;
        }
    }

    uint32_t Finish()
    {
        while (!done) Next(); // Also verify the zlib trailer after the last requested field.
        return (uint32_t)(end - base);
    }
};
#endif

WapWwd* WAP_TryWwdLoadFromImpl(char* data, uint32_t length)
{
    WapWwd* wapWwd = NULL;

    if (data == NULL)
    {
        return NULL;
    }

    /********************** WWD HEADER/PROPERTIES **********************/

    std::unique_ptr<WapWwd, decltype(&WAP_WwdDestroy)> owner(new WapWwd(), WAP_WwdDestroy);
    wapWwd = owner.get();

    // Set default values
    (*wapWwd) = { 0 };

    InputStream wwdFileStream(data, length);
    wwdFileStream.read(wapWwd->properties.wwdSignature);
    // Signature holds WWD header size, if size doesnt match then it is not
    // supported WWD file
    if (wapWwd->properties.wwdSignature != EXPECTED_HEADER_SIZE)
    {
        return NULL;
    }

    wwdFileStream.read(wapWwd->properties.null0,
        wapWwd->properties.flags,
        wapWwd->properties.null1,
        wapWwd->properties.levelName,
        wapWwd->properties.author,
        wapWwd->properties.birth,
        wapWwd->properties.rezFile,
        wapWwd->properties.imageDirectoryPath,
        wapWwd->properties.rezPalettePath,
        wapWwd->properties.startX,
        wapWwd->properties.startY,
        wapWwd->properties.null2,
        wapWwd->properties.numPlanes,
        wapWwd->properties.planesOffset,
        wapWwd->properties.tileDescriptionsOffset,
        wapWwd->properties.mainBlockLength,
        wapWwd->properties.checksum,
        wapWwd->properties.null3,
        wapWwd->properties.launchApp,
        wapWwd->properties.imageSet1,
        wapWwd->properties.imageSet2,
        wapWwd->properties.imageSet3,
        wapWwd->properties.imageSet4,
        wapWwd->properties.prefix1,
        wapWwd->properties.prefix2,
        wapWwd->properties.prefix3,
        wapWwd->properties.prefix4);

    // Data duplication for sanity reasons
    wapWwd->planesCount = wapWwd->properties.numPlanes;

    const uint32_t base = wapWwd->properties.planesOffset;
    const uint32_t size = wapWwd->properties.mainBlockLength;
    if (base < EXPECTED_HEADER_SIZE || base > length || size > 256u * 1024u * 1024u ||
        base > UINT32_MAX - size) return NULL;
    const char* compressedMainBlock = data + base;
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
    if (wapWwd->properties.flags & 2)
    {
        WwdInflater inflater(compressedMainBlock, length - base, base, size);
        InputStream input(inflater, base + size);
        ReadPlanes(wapWwd, input);
        ReadTileDescriptions(wapWwd, input);
        wapWwd->properties.mainBlockLength = inflater.Finish();
    }
    else
    {
        InputStream input(data, length);
        ReadPlanes(wapWwd, input);
        ReadTileDescriptions(wapWwd, input);
    }
#else
    size_t compressedMainBlockSize = length - base;
    // Uncompressed WWD file payload info
    std::vector<char> decompressedMainBlockVector(wapWwd->properties.planesOffset + wapWwd->properties.mainBlockLength);
    memcpy(decompressedMainBlockVector.data(), data, wapWwd->properties.planesOffset);
    char* decompressedMainBlock = decompressedMainBlockVector.data() + wapWwd->properties.planesOffset;

    // Inflate compressed WWD file payload. Without the header's flag 2 the payload is
    // stored as it is (CLAW.EXE 0x4cbea0 takes both kinds)
    int32_t ret = Z_OK;
    if (wapWwd->properties.flags & 2)
    {
        // (uLong has 64 bits on Linux, macOS and Switch: a pointer to the 32-bit field
        // took the checksum behind it as part of the length)
        uLong mainBlockLength = wapWwd->properties.mainBlockLength;
        ret = uncompress((Bytef*)decompressedMainBlock, &mainBlockLength,
            (Bytef*)compressedMainBlock, compressedMainBlockSize);
        wapWwd->properties.mainBlockLength = (uint32_t)mainBlockLength;
    }
    else
    {
        memcpy(decompressedMainBlock, compressedMainBlock,
            std::min(compressedMainBlockSize, (size_t)wapWwd->properties.mainBlockLength));
    }
    // Check if inflation succeeded, if not, free allocated resources and return NULL
    if (ret != Z_OK)
    {
        return NULL;
    }

    // Create new file stream from inflated WWD file payload
    InputStream wwdFileStreamInflated(decompressedMainBlockVector.data(), decompressedMainBlockVector.size());

    /**************************************************************************************/
    /***************************** READ LEVEL INFORMATIONS ********************************/
    /**************************************************************************************/

    /********************** WWD PLANES **********************/

    ReadPlanes(wapWwd, wwdFileStreamInflated);

    /********************** WWD TILE DESCRIPTIONS **********************/

    ReadTileDescriptions(wapWwd, wwdFileStreamInflated);
#endif

    /*******************************************************************/

    return owner.release();
}

WapWwd* WAP_WwdLoadFromData(char* data, uint32_t length)
{
    try
    {
        return WAP_TryWwdLoadFromImpl(data, length);
    }
    catch (...)
    {
        return NULL;
    }
}

WapWwd* WAP_WwdLoadFromFile(char* wwdFilePath)
{
    std::ifstream wwdFileStream(wwdFilePath, std::ios::binary);
    if (!wwdFileStream.is_open())
    {
        return NULL;
    }

    // Read whole file
    std::vector<char> wwdFileContents((std::istreambuf_iterator<char>(wwdFileStream)), std::istreambuf_iterator<char>());
    if (!wwdFileStream.good())
    {
        return NULL;
    }

    return WAP_WwdLoadFromData(wwdFileContents.data(), wwdFileContents.size());
}

WapWwd* WAP_WwdLoadFromRezFile(RezFile* rezFile)
{
    // Check input validity
    if (rezFile == NULL)
    {
        return NULL;
    }

    char* data = WAP_GetRezFileData(rezFile);
    if (data == NULL)
    {
        return NULL;
    }

    return WAP_WwdLoadFromData(data, rezFile->size);
}

WapWwd* WAP_WwdLoadFromRezArchive(RezArchive* rezArchive, const char* wwdFilePath)
{
    // Check input validity
    if ((rezArchive == NULL) || (wwdFilePath == NULL))
    {
        return NULL;
    }

    RezFile* wwdRezFile = WAP_GetRezFileFromRezArchive(rezArchive, wwdFilePath);
    if (wwdRezFile == NULL)
    {
        return NULL;
    }

    return WAP_WwdLoadFromRezFile(wwdRezFile);
}

RezDirectory* FindRezSubDirectory(RezDirectory* rezDirectory, char* searchedName)
{
    uint32_t i;
    RezDirectory* searchedDirectory = NULL;
    // Check for validity
    if (rezDirectory == NULL || rezDirectory->directoryContents == NULL)
    {
        return NULL;
    }
    // Find folder according to levelName
    for (i = 0; i < rezDirectory->directoryContents->rezDirectoriesCount; i++)
    {
        if (strcmp(searchedName, rezDirectory->directoryContents->rezDirectories[i]->name) == 0)
        {
            searchedDirectory = rezDirectory->directoryContents->rezDirectories[i];
            break;
        }
    }

    return searchedDirectory;
}

RezFile* FindRezFile(RezDirectory* rezDirectory, char* name, char* extension)
{
    uint32_t i;
    RezFile* searchedRezFile = NULL;
    // Check for validity
    if (rezDirectory == NULL || rezDirectory->directoryContents == NULL)
    {
        return NULL;
    }

    // Find folder according to levelName
    for (i = 0; i < rezDirectory->directoryContents->rezFilesCount; i++)
    {
        if ((strcmp(name, rezDirectory->directoryContents->rezFiles[i]->name) == 0) &&
            (strcmp(extension, rezDirectory->directoryContents->rezFiles[i]->extension) == 0))
        {
            searchedRezFile = rezDirectory->directoryContents->rezFiles[i];
            break;
        }
    }

    return searchedRezFile;
}

// Valgrind - "All heap blocks were freed -- no leaks are possible"
void WAP_WwdDestroy(WapWwd* wapWwd)
{
    uint32_t i;

    // Check for sanity
    if (wapWwd == NULL)
    {
        return;
    }

    // Partially read files also reach this path.
    for (i = 0; wapWwd->planes && i < wapWwd->planesCount; i++)
    {
        uint32_t j;

        // Delete plane's image sets
        for (j = 0; wapWwd->planes[i].imageSets && j < wapWwd->planes[i].imageSetsCount; j++)
        {
            delete[] wapWwd->planes[i].imageSets[j];
        }
        delete[] wapWwd->planes[i].imageSets;

        // Delete plane's tiles
        delete[] wapWwd->planes[i].tiles;

        // Delete plane's object names
        for (j = 0; wapWwd->planes[i].objects && j < wapWwd->planes[i].objectsCount; j++)
        {
            delete[] wapWwd->planes[i].objects[j].name;
            delete[] wapWwd->planes[i].objects[j].logic;
            delete[] wapWwd->planes[i].objects[j].imageSet;
            delete[] wapWwd->planes[i].objects[j].sound;
        }

        // Delete plane's objects
        delete[] wapWwd->planes[i].objects;
    }
    // Delete planes itselves
    delete[] wapWwd->planes;

    // Delete tile descriptions
    delete[] wapWwd->tileDescriptions;

    // Delete WAP_WWD
    delete wapWwd;
    wapWwd = NULL;
}