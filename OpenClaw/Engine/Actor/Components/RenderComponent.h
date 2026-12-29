#ifndef RENDERCOMPONENT_H_
#define RENDERCOMPONENT_H_

#include "../../SharedDefines.h"
#include "../ActorComponent.h"

class Image;
typedef std::map<std::string, shared_ptr<Image>> ImageMap;

// An actor's pictures by name. Small consoles: actors with the same pictures
// (300 coins...) share one map once it is made (Share); a change makes a copy.
class SharedImageMap
{
public:
    typedef ImageMap::const_iterator const_iterator;
    const ImageMap& Get() const { static const ImageMap s_None; return m_pMap ? *m_pMap : s_None; }
    operator const ImageMap&() const { return Get(); }
    const_iterator begin() const { return Get().begin(); }
    const_iterator end() const { return Get().end(); }
    const_iterator find(const std::string& name) const { return Get().find(name); }
    size_t count(const std::string& name) const { return Get().count(name); }
    size_t size() const { return Get().size(); }
    bool empty() const { return Get().empty(); }
    shared_ptr<Image> operator[](const std::string& name) const
    {
        auto it = find(name);
        return it != end() ? it->second : shared_ptr<Image>();
    }
    void insert(const ImageMap::value_type& v) { Own().insert(v); }
    void clear() { m_pMap.reset(); }
    SharedImageMap& operator=(const ImageMap& map) { m_pMap = std::make_shared<ImageMap>(map); return *this; }
    void Share();

private:
    ImageMap& Own()
    {
        if (!m_pMap) m_pMap = std::make_shared<ImageMap>();
        else if (m_pMap.use_count() > 1) m_pMap = std::make_shared<ImageMap>(*m_pMap);
        return *m_pMap;
    }
    std::shared_ptr<ImageMap> m_pMap;
};

//=================================================================================================
// BaseRenderComponent Declaration
//

class PositionComponent;
class SceneNode;
class BaseRenderComponent : public ActorComponent
{
public:
    virtual bool VInit(TiXmlElement* data) override;
    virtual TiXmlElement* VGenerateXml() override;
    virtual void VPostInit() override;
    virtual void VOnChanged() override;

    weak_ptr<Image> GetImage(std::string imageName);
    weak_ptr<Image> GetImage(uint32 imageId);
    bool HasImage(std::string imageName);
    bool HasImage(int32 imageId);

    uint32 GetImagesCount() const { return m_ImageMap.size(); }

    // Gets actor's X-Y-W-H
    virtual SDL_Rect VGetPositionRect() = 0;

    shared_ptr<SceneNode> GetScneNodePublicTest() { return GetSceneNode(); }

protected:
    // loads the SceneNode specific data (represented in the <SceneNode> tag)
    virtual bool VDelegateInit(TiXmlElement* pData) { return true; }
    virtual shared_ptr<SceneNode> VCreateSceneNode(void) = 0;  // factory method to create the appropriate scene node

    // editor stuff
    virtual TiXmlElement* VCreateBaseElement(void) { return NULL; /*return new TiXmlElement(VGetName());*/ }
    virtual void VCreateInheritedXmlElements(TiXmlElement* pBaseElement) = 0;

    SharedImageMap m_ImageMap;
    bool m_HasImagePathElements;
    bool m_AllImageDirsEmpty;

    shared_ptr<SceneNode> m_pSceneNode;

    PositionComponent* m_pPositionComponent;

private:
    shared_ptr<SceneNode> GetSceneNode();
};

//=================================================================================================


//=================================================================================================
// ActorRenderComponent Declaration
//

class ActorRenderComponent : public BaseRenderComponent
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    ActorRenderComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VDelegateInit(TiXmlElement* pXmlData) override;

    virtual SDL_Rect VGetPositionRect() override;

    // It was very expensive set of functions. ALL WORLD ACTORS (even invisible) each time
    // try to find an image in the image map.
    // Now it is lazy functions. It does not update image until a GetCurrentImage call.
    weak_ptr<Image> GetCurrentImage();
    // offsetX, offsetY: how far from the actor's position it is drawn (AnimationFrame)
    void SetImage(std::string imageName, int32 offsetX = 0, int32 offsetY = 0);
    inline int32 GetFrameOffsetX() const { return m_FrameOffsetX; }
    inline int32 GetFrameOffsetY() const { return m_FrameOffsetY; }

    void SetMirrored(bool mirrored) { m_IsMirrored = mirrored; }
    void SetInverted(bool inverted) { m_IsInverted = inverted; }
    // (scripts of custom levels: another image set)
    void SetImages(const ImageMap& images)
    {
        m_ImageMap = images;
        m_CurrentImageName.clear();
        if (!m_ImageMap.empty()) m_CachedImage = m_ImageMap.begin()->second;
        else m_CachedImage.reset();
        m_IsCachedImageExpired = false;
    }

    inline void SetVisible(bool visible) { m_IsVisible = visible; }
    inline bool IsVisible() { return m_IsVisible; }
    const std::string& GetCurrentImageName() const { return m_CurrentImageName; }
    inline bool IsMirrored() { return m_IsMirrored; }
    inline bool IsInverted() { return m_IsInverted; }
    inline int GetAlpha() { return m_Alpha; }
    inline void SetAlpha(int alpha) { m_Alpha = alpha; }
    inline SDL_Color GetColorMod() { return m_ColorMod; }
    void SetColorMod(const SDL_Color& color) { m_ColorMod = color; }

protected:
    virtual shared_ptr<SceneNode> VCreateSceneNode() override;

    // Editor stuff
    virtual void VCreateInheritedXmlElements(TiXmlElement* pBaseElement) override;

    void UpdateCurrentImage();

    shared_ptr<Image> m_CachedImage;
    std::string m_CurrentImageName;
    bool m_IsCachedImageExpired;
    int32 m_FrameOffsetX = 0, m_FrameOffsetY = 0;

private:
    bool m_IsVisible;
    bool m_IsMirrored;
    bool m_IsInverted;
    int m_Alpha;
    SDL_Color m_ColorMod;
    int32 m_ZCoord;
};

//=================================================================================================


//=================================================================================================
// TilePlaneRenderComponent Declaration
//

enum TilePlaneRenderPosition
{
    TilePlaneRenderPosition_Background,
    TilePlaneRenderPosition_Action,
    TilePlaneRenderPosition_Foreground
};

#if defined(RECLAW_LOWMEM)
// Small consoles: two bytes a tile (a number in the list of the plane's
// pictures) instead of a pointer - 0.5 to 0.8 MB less in a level.
class TileImageList
{
public:
    void push_back(Image* image)
    {
        if (m_Last >= m_Images.size() || m_Images[m_Last] != image)
        {
            m_Last = 0;
            while (m_Last < m_Images.size() && m_Images[m_Last] != image) ++m_Last;
            if (m_Last == m_Images.size()) m_Images.push_back(image);
        }
        m_Tiles.push_back((uint16_t)m_Last);
    }
    Image* operator[](size_t i) const { return m_Images[m_Tiles[i]]; }
    void reserve(size_t n) { m_Tiles.reserve(n); }
    void shrink_to_fit() { m_Tiles.shrink_to_fit(); m_Images.shrink_to_fit(); }
    bool empty() const { return m_Tiles.empty(); }
    size_t Bytes() const { return m_Tiles.capacity() * sizeof(uint16_t); }

private:
    std::vector<uint16_t> m_Tiles;
    std::vector<Image*> m_Images;
    size_t m_Last = 0;
};
#else
typedef std::vector<Image*> TileImageList;
#endif

struct TilePlaneProperties
{
    std::string name;

    int tilePixelWidth;
    int tilePixelHeight;

    int tilesOnAxisX;
    int tilesOnAxisY;

    int planePixelWidth;
    int planePixelHeight;

    int movementPercentX;
    int movementPercentY;

    int fillColor;

    int zCoord;

    bool isMainPlane;
    bool isDrawable;
    bool isWrappedX;
    bool isWrappedY;
    bool isTileAutosized;
};

// Helper struct
struct TileInfo
{
    int tileId;
    int x;
    int y;
};

typedef std::vector<int> TileList;
class TilePlaneRenderComponent : public BaseRenderComponent
{
public:
    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VDelegateInit(TiXmlElement* pXmlData) override;

    virtual SDL_Rect VGetPositionRect() override;

    const TilePlaneProperties* const GetTilePlaneProperties() const { return &m_PlaneProperties; }
    const TileImageList* const GetTileImageList() const { return &m_TileImageList; }

protected:
    virtual shared_ptr<SceneNode> VCreateSceneNode() override;

    // Editor stuff
    virtual void VCreateInheritedXmlElements(TiXmlElement* pBaseElement) override;

private:
    void ProcessMainPlaneTiles(const TileList& tileList);
    TileList GetAllContinuousTiles(const TileList& tileList, int fromTileIdx);
    TileInfo GetTileInfo(const TileList& tileList, int tileIdx);

    // Background, action, foreground
    TilePlaneRenderPosition m_RenderLocation;

    std::string m_PlaneName;

    TilePlaneProperties m_PlaneProperties;

    // This is 1D array representing all tiles from top left to bottom right corner
    TileImageList m_TileImageList;

    // Fill color
    shared_ptr<Image> m_pFillImage;

    // How far does this plane span
    SDL_Rect m_PositionRect;
};

//=================================================================================================

//=================================================================================================
// HUDRenderComponent Declaration
//

class HUDRenderComponent : public ActorRenderComponent
{
public:
    HUDRenderComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }
    virtual bool VDelegateInit(TiXmlElement* pXmlData) override;

    virtual SDL_Rect VGetPositionRect() override;

    bool IsAnchoredRight() { return m_IsAnchoredRight; }
    bool IsAnchoredBottom() { return m_IsAnchoredBottom; }

protected:
    virtual shared_ptr<SceneNode> VCreateSceneNode() override;

    // Editor stuff
    virtual void VCreateInheritedXmlElements(TiXmlElement* pBaseElement) override;

private:
    bool m_IsAnchoredRight;
    bool m_IsAnchoredBottom;
    std::string m_HUDElementKey;
};

//=================================================================================================

#endif
