/*
 * MapAssetOwnersTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"

#include "client/mapView/MapRenderer.h"
#include "client/mapView/IMapRendererContext.h"
#include "client/render/CAnimation.h"
#include "client/render/IRenderHandler.h"
#include "render/Canvas.h"
#include "lib/CCreatureHandler.h"
#include "lib/GameLibrary.h"
#include "lib/mapObjects/CGObjectInstance.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGCreature.h"
#include "lib/mapObjects/MiscObjects.h"
#include "lib/mapObjects/ObjectTemplate.h"
#include "lib/mapping/TerrainTile.h"
#include "test/mock/mock_IGameInfoCallback.h"

namespace
{
using AnimationKey = std::pair<AnimationPath, EImageBlitMode>;

class OwnerImage : public IImage
{
public:
	void draw(SDL_Surface * surface, const Point & pos, const Rect * source, int scaling) const override
	{
		auto canvas = Canvas::createFromSurface(surface, CanvasScalingPolicy::IGNORE);
		canvas.drawColor(Rect(pos, (source ? source->dimensions() : dimensions()) * scaling), ColorRGBA(40, 80, 120, 255));
	}
	void scaleTo(const Point &, EScalingAlgorithm) override {}
	void exportBitmap(const boost::filesystem::path &) const override {}
	void playerColored(const PlayerColor &) override {}
	bool isTransparent(const Point &) const override { return false; }
	Rect contentRect() const override { return Rect(Point(0, 0), dimensions()); }
	Point dimensions() const override { return {32, 32}; }
	void shiftPalette(uint32_t, uint32_t, uint32_t) override {}
	void adjustPalette(const ColorFilter &, uint32_t) override {}
	void setAlpha(uint8_t) override {}
	void setOverlayColor(const ColorRGBA &) override {}
	void setEffectColor(const ColorRGBA &) override {}
#ifdef VCMI_SDL3
	bool drawTexture(SDL_Renderer *, const Point &, const Rect *, int) const override { return false; }
#endif
};

class OwnerRenderHandler : public IRenderHandler
{
public:

	std::map<AnimationKey, std::weak_ptr<CAnimation>> animations;
	std::map<ImagePath, std::weak_ptr<IImage>> images;
	int animationLoads = 0;
	int frames = 0;

	void onLibraryLoadingFinished(const Services *) override {}
	std::shared_ptr<IImage> loadImage(const ImageLocator &) override { throw std::logic_error("Unexpected frame load"); }
	std::shared_ptr<IImage> loadImage(const ImagePath & path, EImageBlitMode) override
	{
		auto image = std::make_shared<OwnerImage>();
		images[path] = image;
		return image;
	}
	std::shared_ptr<IImage> loadImage(const AnimationPath &, int, int, EImageBlitMode) override { throw std::logic_error("Unexpected frame load"); }
	std::shared_ptr<SDLImageShared> loadScaledImage(const ImageLocator &) override { return {}; }
	std::shared_ptr<CanvasImage> createImage(const Point &, CanvasScalingPolicy) override { return {}; }
	std::shared_ptr<CAnimation> loadAnimation(const AnimationPath & path, EImageBlitMode mode) override
	{
		// Empty/static groups exercise ownership without the global frame-image loader.
		auto animation = std::make_shared<CAnimation>(path, std::map<size_t, std::vector<ImageLocator>>{{0, std::vector<ImageLocator>(frames)}}, mode);
		animations[{path, mode}] = animation;
		++animationLoads;
		return animation;
	}
	std::shared_ptr<const IFont> loadFont(EFonts) override { return {}; }
	void exportGeneratedAssets() override {}
	std::shared_ptr<AssetGenerator> getAssetGenerator() override { return {}; }
	void updateGeneratedAssets() override {}
	uint32_t getPlaceholderDrawCount() const override { return 0; }
};

class OwnerContext : public IMapRendererContext
{
	TerrainTile terrain;
public:
	std::vector<const CGObjectInstance *> objects;
	MapObjectsList visible;
	int attackDirection = -1;
	int3 getMapSize() const override { return {1, 1, 1}; }
	bool isInMap(const int3 &) const override { return true; }
	bool tileAnimated(const int3 &) const override { return false; }
	const TerrainTile & getMapTile(const int3 &) const override { return terrain; }
	const MapObjectsList & getObjects(const int3 &) const override { return visible; }
	const CGObjectInstance * getObject(ObjectInstanceID id) const override
	{
		for(const auto * object : objects)
			if(object->id == id)
				return object;
		return nullptr;
	}
	const CGPath * currentPath() const override { return nullptr; }
	bool isVisible(const int3 &) const override { return true; }
	bool isActiveHero(const CGObjectInstance *) const override { return false; }
	int attackedMonsterDirection(const CGObjectInstance *) const override { return attackDirection; }
	size_t objectGroupIndex(ObjectInstanceID) const override { return 0; }
	Point objectImageOffset(ObjectInstanceID, const int3 &) const override { return {0, 0}; }
	double objectTransparency(ObjectInstanceID, const int3 &) const override { return 1; }
	size_t objectImageIndex(ObjectInstanceID, size_t) const override { return 0; }
	size_t overlayImageIndex(const int3 &) const override { return 0; }
	MapTextOverlay overlayText(const int3 &) const override { return {}; }
	size_t terrainImageIndex(size_t) const override { return 0; }
	double viewTransitionProgress() const override { return 0; }
	bool filterGrayscale() const override { return false; }
	bool showRoads() const override { return true; }
	bool showRivers() const override { return true; }
	bool showBorder() const override { return true; }
	bool showImageOverlay() const override { return false; }
	bool showTextOverlay() const override { return false; }
	bool showGrid() const override { return false; }
	bool showVisitable() const override { return false; }
	bool showBlocked() const override { return false; }
	bool showInvisible() const override { return false; }
	bool showSpellRange(const int3 &) const override { return false; }
};

void initializeObject(CGObjectInstance & object, int id, const std::string & path, MapObjectID type = Obj::MINE)
{
	object.id = ObjectInstanceID(id);
	object.ID = type;
	object.tempOwner = PlayerColor(0);
	auto appearance = std::make_shared<ObjectTemplate>();
	appearance->id = object.ID;
	appearance->animationFile = AnimationPath::builtin(path);
	object.appearance = std::move(appearance);
}

class MapAssetOwnersTest : public ::testing::Test
{
protected:
	OwnerRenderHandler handler;
	MapRendererObjects renderer{handler};
	OwnerContext context;
	CGObjectInstance object{nullptr};

	void SetUp() override
	{
		initializeObject(object, 1, "owner-test");
		context.objects = {&object};
		context.visible = {object.id};
	}

	void checksumFrame()
	{
		renderer.prepareFrame();
		renderer.checksum(context, {0, 0, 0});
		renderer.finishFrame();
	}

	void renderedFrame()
	{
		Canvas canvas(Point(32, 32), CanvasScalingPolicy::IGNORE);
		renderer.prepareFrame();
		renderer.checksum(context, {0, 0, 0});
		renderer.renderTile(context, canvas, {0, 0, 0});
		renderer.finishFrame();
	}
};
}

TEST_F(MapAssetOwnersTest, ReleasesOffscreenReferencesOnlyAfterCompletedScan)
{
	checksumFrame();
	const auto previous = handler.animations;
	ASSERT_FALSE(previous.empty());
	context.visible.clear();
	renderer.prepareFrame();
	for(const auto & [key, asset] : previous)
		EXPECT_FALSE(asset.expired());
	renderer.checksum(context, {0, 0, 0});
	renderer.finishFrame();
	for(const auto & [key, asset] : previous)
		EXPECT_TRUE(asset.expired());
}

TEST_F(MapAssetOwnersTest, ChecksumOnlyFrameRetainsBodyShadowAndPlayerColorLayers)
{
	renderedFrame();
	const auto previous = handler.animations;
	ASSERT_EQ(previous.size(), 3);
	const int initialLoads = handler.animationLoads;
	checksumFrame();
	EXPECT_EQ(handler.animationLoads, initialLoads);
	for(const auto & [key, asset] : previous)
		EXPECT_FALSE(asset.expired());
}

TEST_F(MapAssetOwnersTest, SharedVisibleAssetSurvivesObjectRemovalAndExternalPinSurvivesSweep)
{
	CGObjectInstance alias{nullptr};
	initializeObject(alias, 2, "owner-test");
	context.objects.push_back(&alias);
	context.visible.push_back(alias.id);
	checksumFrame();
	ASSERT_EQ(handler.animations.size(), 3);
	const auto previous = handler.animations;
	auto pinned = previous.begin()->second.lock();
	context.visible = {alias.id};
	checksumFrame();
	for(const auto & [key, asset] : previous)
		EXPECT_FALSE(asset.expired());
	context.visible.clear();
	checksumFrame();
	for(const auto & [key, asset] : previous)
		EXPECT_EQ(asset.expired(), key != previous.begin()->first);
	pinned.reset();
	EXPECT_TRUE(previous.begin()->second.expired());
}

TEST_F(MapAssetOwnersTest, ReturningToAnOffscreenObjectReloadsItsReleasedAssets)
{
	checksumFrame();
	const int initialLoads = handler.animationLoads;
	context.visible.clear();
	checksumFrame();
	context.visible.push_back(object.id);
	checksumFrame();
	EXPECT_EQ(handler.animationLoads, initialLoads * 2);
}

TEST_F(MapAssetOwnersTest, ScrollingAcrossDistinctObjectsRetainsOnlyCurrentViewOwners)
{
	for(int view = 0; view < 64; ++view)
	{
		const auto previous = handler.animations;
		initializeObject(object, 1, "owner-view-" + std::to_string(view));
		checksumFrame();
		for(const auto & [key, asset] : previous)
			EXPECT_TRUE(asset.expired());
		size_t alive = 0;
		for(const auto & [key, asset] : handler.animations)
			alive += !asset.expired();
		EXPECT_EQ(alive, 3);
	}
}

TEST_F(MapAssetOwnersTest, ChecksumOnlyFrameRetainsBoardedBoatFlagAndWaves)
{
	testing::NiceMock<IGameInfoCallbackMock> callback;
	CGHeroInstance hero{&callback};
	hero.id = ObjectInstanceID(3);
	hero.tempOwner = PlayerColor(0);
	CGBoat boat{&callback};
	initializeObject(boat, 4, "boat-owner-test", Obj::BOAT);
	boat.actualAnimation = AnimationPath::builtin("boat-body");
	boat.flagAnimations[0] = AnimationPath::builtin("boat-flag");
	boat.overlayAnimation = AnimationPath::builtin("boat-waves");
	boat.setBoardedHero(&hero);
	ON_CALL(callback, getHero(hero.id)).WillByDefault(testing::Return(&hero));
	context.objects = {&boat};
	context.visible = {boat.id};
	renderedFrame();
	ASSERT_EQ(handler.animations.size(), 3);
	const auto previous = handler.animations;
	const int initialLoads = handler.animationLoads;
	checksumFrame();
	EXPECT_EQ(handler.animationLoads, initialLoads);
	for(const auto & [key, asset] : previous)
		EXPECT_FALSE(asset.expired());
	context.visible.clear();
	checksumFrame();
	for(const auto & [key, asset] : previous)
		EXPECT_TRUE(asset.expired());
}

TEST_F(MapAssetOwnersTest, AttackImageSurvivesChecksumOnlyFrameAndRegeneratesIdenticalPixels)
{
	CGCreature monster{nullptr};
	initializeObject(monster, 5, "monster-owner-test", Obj::MONSTER);
	const auto * creature = (*LIBRARY->creh)[monster.appearance->subid];
	const ImagePath attackPath = creature->mapAttackFromRight;
	ASSERT_FALSE(attackPath.empty());
	monster.tempOwner = PlayerColor::UNFLAGGABLE;
	context.objects = {&monster};
	context.visible = {monster.id};
	context.attackDirection = 1;
	handler.frames = 1;
	Canvas canvas(Point(32, 32), CanvasScalingPolicy::IGNORE);

	auto drawFrame = [&]
	{
		renderer.prepareFrame();
		const auto checksum = renderer.checksum(context, {0, 0, 0});
		renderer.renderTile(context, canvas, {0, 0, 0});
		renderer.finishFrame();
		return checksum;
	};
	const auto checksum = drawFrame();
	const auto image = handler.images.at(attackPath);
	ASSERT_FALSE(image.expired());
	std::vector<ColorRGBA> before;
	for(int y = 0; y < 32; ++y)
		for(int x = 0; x < 32; ++x)
			before.push_back(canvas.getPixel({x, y}));
	EXPECT_EQ(before.front(), ColorRGBA(40, 80, 120, 255));
	checksumFrame();
	EXPECT_FALSE(image.expired());
	context.visible.clear();
	checksumFrame();
	EXPECT_TRUE(image.expired());
	context.visible = {monster.id};
	EXPECT_EQ(drawFrame(), checksum);
	for(int y = 0; y < 32; ++y)
		for(int x = 0; x < 32; ++x)
			EXPECT_EQ(canvas.getPixel({x, y}), before[y * 32 + x]);
}
