#ifndef __GAME_SAVES_H__
#define __GAME_SAVES_H__

#include "Difficulty.h"
#include <cstdlib>
#include "../SharedDefines.h"
#include "BaseGameApp.h"
#include <sstream>

// Save is now supported on all platforms including Emscripten (via IndexedDB)
#define IS_SAVE_SUPPORTED true

// This can be refactored into classes, but this is not a pressing concern for me right now
// as it works as intended

const uint32 LEVELS_COUNT = 14;

// TODO: Should be data driven
Point GetSpawnPosition(uint32 levelNumber, uint32 checkpointNumber);

// A number from the saves file. std::stoi threw on the 3DS and the game did
// not start any more (a value out of int range, e.g. an undefined level number
// -1 written unsigned, or a damaged one); a value that is no number keeps the
// default instead.
inline int SaveInt(TiXmlElement* pElem, int fallback)
{
    const char* text = pElem ? pElem->GetText() : nullptr;
    if (!text) return fallback;
    char* end = nullptr;
    // (64-bit: an unsigned value written as 4294967295 comes back as -1)
    long long v = strtoll(text, &end, 10);
    return end == text ? fallback : (int)(unsigned int)(unsigned long long)v;
}

struct CheckpointSave
{
    CheckpointSave()
    {
        checkpointIdx = 0;
        score = 0;
        health = 0;
        lives = 0;
        bulletCount = 0;
        magicCount = 0;
        dynamiteCount = 0;
    }

    TiXmlElement* ToXml()
    {
        TiXmlElement* pCheckpointXml = new TiXmlElement("Checkpoint");
        XML_ADD_TEXT_ELEMENT("CheckpointNumber", ToStr(checkpointIdx).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("Score", ToStr(score).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("Health", ToStr(health).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("Lives", ToStr(lives).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("BulletCount", ToStr(bulletCount).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("MagicCount", ToStr(magicCount).c_str(), pCheckpointXml);
        XML_ADD_TEXT_ELEMENT("DynamiteCount", ToStr(dynamiteCount).c_str(), pCheckpointXml);

        return pCheckpointXml;
    }

    void LoadFromXml(TiXmlElement* pCheckpointXml)
    {
        assert(pCheckpointXml);

        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("CheckpointNumber"))
        {
            checkpointIdx = SaveInt(pElem, checkpointIdx);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("Score"))
        {
            score = SaveInt(pElem, score);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("Health"))
        {
            health = SaveInt(pElem, health);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("Lives"))
        {
            lives = SaveInt(pElem, lives);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("BulletCount"))
        {
            bulletCount = SaveInt(pElem, bulletCount);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("MagicCount"))
        {
            magicCount = SaveInt(pElem, magicCount);
        }
        if (TiXmlElement* pElem = pCheckpointXml->FirstChildElement("DynamiteCount"))
        {
            dynamiteCount = SaveInt(pElem, dynamiteCount);
        }

        assert(checkpointIdx <= 2);
    }

    // JSON serialization for IndexedDB storage (Emscripten)
    std::string ToJson() const
    {
        std::ostringstream ss;
        ss << "{";
        ss << "\"checkpointIdx\":" << checkpointIdx << ",";
        ss << "\"score\":" << score << ",";
        ss << "\"health\":" << health << ",";
        ss << "\"lives\":" << lives << ",";
        ss << "\"bulletCount\":" << bulletCount << ",";
        ss << "\"magicCount\":" << magicCount << ",";
        ss << "\"dynamiteCount\":" << dynamiteCount;
        ss << "}";
        return ss.str();
    }

    void LoadFromJson(const std::string& json)
    {
        // Simple JSON parsing - extract values between quotes/colons
        auto getValue = [&json](const std::string& key) -> uint32 {
            size_t pos = json.find("\"" + key + "\":");
            if (pos == std::string::npos) return 0;
            pos += key.length() + 3; // skip "key":
            size_t end = json.find_first_of(",}", pos);
            if (end == std::string::npos) return 0;
            return std::stoul(json.substr(pos, end - pos));
        };

        checkpointIdx = getValue("checkpointIdx");
        score = getValue("score");
        health = getValue("health");
        lives = getValue("lives");
        bulletCount = getValue("bulletCount");
        magicCount = getValue("magicCount");
        dynamiteCount = getValue("dynamiteCount");
    }

    // 0 - start / new game,
    // 1 - first checkpoint
    // 2 - second checkpoint
    uint32 checkpointIdx; 

    uint32 score;
    uint32 health;
    uint32 lives;
    uint32 bulletCount;
    uint32 magicCount;
    uint32 dynamiteCount;
};

struct LevelSave
{
    LevelSave()
    {
        levelNumber = -1; // Undefined
    }

    LevelSave(uint32 levelNumber, std::string levelName)
    {
        this->levelNumber = levelNumber;
        this->levelName = levelName;
    }

    LevelSave(TiXmlElement* pLevelXml)
    {
        LoadFromXml(pLevelXml);
    }

    TiXmlElement* ToXml()
    {
        TiXmlElement* pLevelXml = new TiXmlElement("Level");
        XML_ADD_TEXT_ELEMENT("LevelNumber", ToStr(levelNumber).c_str(), pLevelXml);
        XML_ADD_TEXT_ELEMENT("LevelName", levelName.c_str(), pLevelXml);
        for (auto saveIter : checkpointMap)
        {
            pLevelXml->LinkEndChild(saveIter.second.ToXml());
        }

        return pLevelXml;
    }

    void LoadFromXml(TiXmlElement* pLevelXml)
    {
        if (TiXmlElement* pElem = pLevelXml->FirstChildElement("LevelNumber"))
        {
            levelNumber = SaveInt(pElem, levelNumber);
        }

        if (TiXmlElement* pElem = pLevelXml->FirstChildElement("LevelName"))
        {
            levelName = pElem->GetText() ? pElem->GetText() : "";
        }

        for (TiXmlElement* pCheckpoint = pLevelXml->FirstChildElement("Checkpoint");
            pCheckpoint; pCheckpoint = pCheckpoint->NextSiblingElement("Checkpoint"))
        {
            CheckpointSave save;
            save.LoadFromXml(pCheckpoint);
            checkpointMap[save.checkpointIdx] = save;
        }

        //assert(!levelName.empty());
        if (levelName.empty())
        {
            LOG_WARNING("Leve name is empty ! Level number: " + ToStr(levelNumber));
        }
        LOG(ToStr(levelNumber));
    }

    void AddCheckpointSave(CheckpointSave& checkpointSave)
    {
        checkpointMap[checkpointSave.checkpointIdx] = checkpointSave;
    }

    CheckpointSave* GetLastCheckpointSave()
    {
        assert(!checkpointMap.empty());

        // Little bit unlucky when using map
        uint32 lastCheckpoint = 0;

        for (auto checkpointIter : checkpointMap)
        {
            if (checkpointIter.second.checkpointIdx > lastCheckpoint)
            {
                lastCheckpoint = checkpointIter.second.checkpointIdx;
            }
        }

        return &checkpointMap[lastCheckpoint];
    }

    // Can return NULL
    CheckpointSave* GetCheckpointSave(uint32 checkpointNumber)
    {
        auto findIt = checkpointMap.find(checkpointNumber);
        if (findIt == checkpointMap.end())
        {
            return NULL;
        }

        return &(findIt->second);
    }

    // JSON serialization for IndexedDB storage (Emscripten)
    std::string ToJson() const
    {
        std::ostringstream ss;
        ss << "{";
        ss << "\"levelNumber\":" << levelNumber << ",";
        ss << "\"levelName\":\"" << levelName << "\",";
        ss << "\"checkpoints\":[";
        bool first = true;
        for (const auto& cpPair : checkpointMap)
        {
            if (!first) ss << ",";
            first = false;
            ss << cpPair.second.ToJson();
        }
        ss << "]}";
        return ss.str();
    }

    void LoadFromJson(const std::string& json)
    {
        // Extract levelNumber
        size_t pos = json.find("\"levelNumber\":");
        if (pos != std::string::npos) {
            pos += 14;
            size_t end = json.find_first_of(",}", pos);
            levelNumber = std::stoul(json.substr(pos, end - pos));
        }

        // Extract levelName
        pos = json.find("\"levelName\":\"");
        if (pos != std::string::npos) {
            pos += 13;
            size_t end = json.find("\"", pos);
            levelName = json.substr(pos, end - pos);
        }

        // Extract checkpoints array
        pos = json.find("\"checkpoints\":[");
        if (pos != std::string::npos) {
            pos += 15;
            size_t arrayEnd = json.find("]", pos);
            std::string checkpointsStr = json.substr(pos, arrayEnd - pos);

            // Parse each checkpoint object
            size_t cpStart = 0;
            while ((cpStart = checkpointsStr.find("{", cpStart)) != std::string::npos) {
                size_t cpEnd = checkpointsStr.find("}", cpStart);
                if (cpEnd == std::string::npos) break;

                std::string cpJson = checkpointsStr.substr(cpStart, cpEnd - cpStart + 1);
                CheckpointSave cp;
                cp.LoadFromJson(cpJson);
                checkpointMap[cp.checkpointIdx] = cp;

                cpStart = cpEnd + 1;
            }
        }
    }

    uint32 levelNumber;
    std::string levelName;
    std::map<uint32, CheckpointSave> checkpointMap;
};

typedef std::map<uint32, LevelSave> LevelSaveMap;
class GameSaveMgr
{
public:
    bool Initialize(TiXmlElement* pGameSaveData)
    {
        if (g_pApp->GetGlobalOptions()->loadAllLevelSaves || !IsSaveSupported())
        {
            InitializeWithAllLevels();
            return true;
        }

        if (!pGameSaveData)
        {
            return false;
        }

        m_LevelSaveMap.clear();   // (also when the saves of another difficulty are loaded)
        for (TiXmlElement* pLevel = pGameSaveData->FirstChildElement("Level");
            pLevel; pLevel = pLevel->NextSiblingElement("Level"))
        {
            LevelSave levelSave(pLevel);
            assert(levelSave.levelNumber <= LEVELS_COUNT);

            m_LevelSaveMap[levelSave.levelNumber] = levelSave;
        }

        if (m_LevelSaveMap.empty())
        {
            LOG_ERROR("No saves were found. There should always be atleast first level.");
            return false;
        }

        return true;
    }

    void ResetToNewGame()
    {
        m_LevelSaveMap.clear();

        CheckpointSave startingCheckpoint;
        startingCheckpoint.bulletCount = 10;
        startingCheckpoint.checkpointIdx = 0;
        startingCheckpoint.dynamiteCount = 5;
        startingCheckpoint.health = 100;
        startingCheckpoint.lives = Difficulty::StartLives();
        startingCheckpoint.magicCount = 5;
        startingCheckpoint.score = 0;

        LevelSave level1;
        level1.levelNumber = 1;
        level1.levelName = "La Roca";
        level1.checkpointMap[0] = startingCheckpoint;

        m_LevelSaveMap[1] = level1;

        LOG("Game progress reset to new game state");
    }

    // Adds the levels and checkpoints reached in "harder" (the saves of a harder
    // difficulty) that are missing here; the ones already here stay as they are.
    // Lives: at least what a new game on this difficulty starts with.
    // Returns true when something was added.
    bool UnlockFrom(const GameSaveMgr& harder)
    {
        bool added = false;
        for (const auto& levelIter : harder.m_LevelSaveMap)
        {
            const LevelSave& from = levelIter.second;
            if (from.levelNumber < 1 || from.levelNumber > LEVELS_COUNT || from.checkpointMap.empty()) continue;

            auto findIt = m_LevelSaveMap.find(levelIter.first);
            if (findIt == m_LevelSaveMap.end())
            {
                findIt = m_LevelSaveMap.insert(std::make_pair(levelIter.first,
                    LevelSave(from.levelNumber, from.levelName))).first;
            }
            for (const auto& checkpointIter : from.checkpointMap)
            {
                if (findIt->second.checkpointMap.count(checkpointIter.first)) continue;
                CheckpointSave save = checkpointIter.second;
                const uint32 startLives = (uint32)Difficulty::StartLives();
                if (save.lives < startLives) save.lives = startLives;
                findIt->second.checkpointMap[checkpointIter.first] = save;
                added = true;
            }
        }
        return added;
    }

    void InitializeWithAllLevels()
    {
        int lastLevel = 13;

        CheckpointSave fullCheckpoint0;
        fullCheckpoint0.bulletCount = 15;
        fullCheckpoint0.checkpointIdx = 0;
        fullCheckpoint0.dynamiteCount = 10;
        fullCheckpoint0.health = 100;
        fullCheckpoint0.lives = 3;
        fullCheckpoint0.magicCount = 5;
        fullCheckpoint0.score = 0;

        CheckpointSave fullCheckpoint1;
        fullCheckpoint1.bulletCount = 15;
        fullCheckpoint1.checkpointIdx = 1;
        fullCheckpoint1.dynamiteCount = 10;
        fullCheckpoint1.health = 100;
        fullCheckpoint1.lives = 3;
        fullCheckpoint1.magicCount = 5;
        fullCheckpoint1.score = 0;

        CheckpointSave fullCheckpoint2;
        fullCheckpoint2.bulletCount = 15;
        fullCheckpoint2.checkpointIdx = 2;
        fullCheckpoint2.dynamiteCount = 10;
        fullCheckpoint2.health = 100;
        fullCheckpoint2.lives = 3;
        fullCheckpoint2.magicCount = 5;
        fullCheckpoint2.score = 0;

        for (int levelIdx = 1; levelIdx <= lastLevel; levelIdx++)
        {
            LevelSave levelSave;
            switch (levelIdx)
            {
                case 1: levelSave.levelName = "La Roca"; break;
                case 2: levelSave.levelName = "Battlements"; break;
                case 3: levelSave.levelName = "Thief's Forest"; break;
                case 4: levelSave.levelName = "Dark Woods"; break;
                case 5: levelSave.levelName = "Town"; break;
                case 6: levelSave.levelName = "Puerto De Lobo"; break;
                case 7: levelSave.levelName = "Docks"; break;
                case 8: levelSave.levelName = "Shipyards"; break;
                case 9: levelSave.levelName = "Pirate's Cove"; break;
                case 10: levelSave.levelName = "Cliffs"; break;
                case 11: levelSave.levelName = "Caverns"; break;
                case 12: levelSave.levelName = "Undersea Caves"; break;
                case 13: levelSave.levelName = "Tiger Island"; break;
                case 14: levelSave.levelName = "Temple"; break;
                default: assert(false); break;
            }
            levelSave.levelNumber = levelIdx;

            levelSave.checkpointMap[0] = fullCheckpoint0;
            levelSave.checkpointMap[1] = fullCheckpoint1;
            levelSave.checkpointMap[2] = fullCheckpoint2;

            m_LevelSaveMap[levelIdx] = levelSave;
        }
    }

    TiXmlElement* ToXml()
    {
        TiXmlElement* pGameSaves = new TiXmlElement("GameSaves");
        for (auto levelSave : m_LevelSaveMap)
        {
            pGameSaves->LinkEndChild(levelSave.second.ToXml());
        }

        return pGameSaves;
    }

    void AddLevelEntry(uint32 levelNumber, std::string levelName)
    {
        assert(levelNumber <= LEVELS_COUNT);

        m_LevelSaveMap[levelNumber] = LevelSave(levelNumber, levelName);
    }

    void AddCheckpointSave(uint32 levelNumber, CheckpointSave& save)
    {
        assert(levelNumber <= LEVELS_COUNT);

        auto findIt = m_LevelSaveMap.find(levelNumber);
        if (findIt == m_LevelSaveMap.end())
        {
            LOG_ERROR("Creating checkpoint for level save which is unitialized !");
            m_LevelSaveMap[levelNumber] = LevelSave(levelNumber, "Unknown");
        }

        m_LevelSaveMap[levelNumber].checkpointMap[save.checkpointIdx] = save;
    }

    // Can return NULL
    LevelSave* GetLevelSave(uint32 levelNumber)
    {
        assert(levelNumber <= LEVELS_COUNT);

        auto findIt = m_LevelSaveMap.find(levelNumber);
        if (findIt == m_LevelSaveMap.end())
        {
            return NULL;
        }

        return &(findIt->second);
    }

    bool HasLevelSave(uint32 levelNumber)
    {
        return (GetLevelSave(levelNumber) != NULL);
    }

    // Can return NULL
    const CheckpointSave* GetCheckpointSave(uint32 levelNumber, uint32 checkpointNumber)
    {
        LevelSave* pLevelSave = GetLevelSave(levelNumber);
        if (pLevelSave == NULL)
        {
            return NULL;
        }
        
        return pLevelSave->GetCheckpointSave(checkpointNumber);
    }

    bool HasCheckpointSave(uint32 levelNumber, uint32 checkpointNumber)
    {
        return (GetCheckpointSave(levelNumber, checkpointNumber) != NULL);
    }

    // Returns true when the player has progressed beyond the initial new-game state
    bool HasProgress()
    {
        return m_LevelSaveMap.size() > 1;
    }

    bool IsSaveSupported()
    {
        return IS_SAVE_SUPPORTED;
    }

    // JSON serialization for IndexedDB storage (Emscripten)
    std::string ToJson() const
    {
        std::ostringstream ss;
        ss << "{\"version\":1,\"levels\":[";
        bool first = true;
        for (const auto& levelPair : m_LevelSaveMap)
        {
            if (!first) ss << ",";
            first = false;
            ss << levelPair.second.ToJson();
        }
        ss << "]}";
        return ss.str();
    }

    bool InitializeFromJson(const std::string& json)
    {
        if (json.empty()) {
            return false;
        }

        m_LevelSaveMap.clear();

        // Find levels array
        size_t pos = json.find("\"levels\":[");
        if (pos == std::string::npos) {
            LOG_ERROR("Invalid save JSON: no levels array");
            return false;
        }

        pos += 10; // skip "levels":[
        size_t arrayEnd = json.rfind("]");
        if (arrayEnd == std::string::npos || arrayEnd <= pos) {
            LOG_ERROR("Invalid save JSON: malformed levels array");
            return false;
        }

        std::string levelsStr = json.substr(pos, arrayEnd - pos);

        // Parse each level object (they're nested, so we need to track braces)
        int braceCount = 0;
        size_t levelStart = std::string::npos;

        for (size_t i = 0; i < levelsStr.size(); i++) {
            if (levelsStr[i] == '{') {
                if (braceCount == 0) {
                    levelStart = i;
                }
                braceCount++;
            } else if (levelsStr[i] == '}') {
                braceCount--;
                if (braceCount == 0 && levelStart != std::string::npos) {
                    std::string levelJson = levelsStr.substr(levelStart, i - levelStart + 1);
                    LevelSave levelSave;
                    levelSave.LoadFromJson(levelJson);
                    if (levelSave.levelNumber > 0 && levelSave.levelNumber <= LEVELS_COUNT) {
                        m_LevelSaveMap[levelSave.levelNumber] = levelSave;
                    }
                    levelStart = std::string::npos;
                }
            }
        }

        if (m_LevelSaveMap.empty()) {
            LOG_ERROR("No valid levels found in save JSON");
            return false;
        }

        LOG("Loaded " + ToStr(m_LevelSaveMap.size()) + " levels from IndexedDB save");
        return true;
    }

private:
    LevelSaveMap m_LevelSaveMap;
};


#endif
