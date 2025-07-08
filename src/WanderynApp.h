#ifndef WANDERYNAPP_H
#define WANDERYNAPP_H

#include <gadget/Type/PositionInterface.h>
#include <gadget/Type/DigitalInterface.h>

#include <vrtoad/Utilities/ToadApp.h>
#include <vrtoad/Engine/Entities/SolidEntity.h>
#include <vrtoad/HLBSPHandler/HLBSPEntity.h>
#include <vrtoad/Engine/Entities/TerrainPatchEntity.h>

#include "Sky.h"
#include "Player.h"

using namespace vrtoad;
using namespace tadpole;

class WanderynApp:public ToadApp{
public:
	WanderynApp(vrj::Kernel *kernel);
	virtual ~WanderynApp(){}

	void init();
	void exit();

	void render(RendererI *r,Frustum *f);
	void update(float dt);

	void configure();
	void loadAudioPlayer();

	void infoScreen(TextureResourcePtr panel);
	void loadLevel1();
	void loadLevel2();
	void fadeToCredits();
	void spawnPlayer();
	void playBackground(const String &file);
	void increaseTalkingCount();
	void decreaseTalkingCount();

protected:
	void transition();
	void initializePlayer();
	void initializeSky();
	void initializeWater();
	void placeProp(TadpoleEntity *ent);
	void createBSPEntities(HLBSPEntity *bsp);
	void renderWater(RendererI *r,Frustum *f);

	void cacheEntity(const String &name){
		mCachedEntities.push_back(mEngine->makeEntityFromClassname(name));
	}

	void cacheSprite(const String &name){
		mCachedAnimatedTextures.push_back(mEngine->getAnimatedTextureResourceManager()->loadResource(name));
	}

	void cacheAudio(const String &name){
		mCachedAudios.push_back(mEngine->getAudioResourceManager()->loadResource(name));
	}

	String mAudioPlayerName;

	gadget::PositionInterface mHead;
	gadget::PositionInterface mWand;
	gadget::DigitalInterface mForward;
	gadget::DigitalInterface mTurn;
	gadget::DigitalInterface mUse;
	Matrix3x3 mLocalRotate;

	IndexBuffer mWaterIndexes;
	VertexBuffer mWaterVertexes;
	TextureResourcePtr mWaterTexture;

	Player *mPlayer;
	Sky *mSky;
	HLBSPEntity *mBSP;
	HLBSPEntity *mBSP2;
	TerrainPatchEntity *mPatch;
	bool mOutside;

	EntityPtr mBackgroundMusic;
	EntityPtr mPropNode;
	float mPropCheck;

	LightEntity *mMoon;
	LightEntity *mSun;

	std::vector<Entity*> mCachedEntities;
	std::vector<AudioResourcePtr> mCachedAudios;
	std::vector<AnimatedTextureResourcePtr> mCachedAnimatedTextures;

	int mTalkingCount;

	TextureResourcePtr mTitleScreen;
	TextureResourcePtr mControlsScreen;
	TextureResourcePtr mCredits1Screen;
	TextureResourcePtr mCredits2Screen;
	TextureResourcePtr mCredits3Screen;
	TextureResourcePtr mCredits4Screen;
	TextureResourcePtr mCredits5Screen;
	
	IndexBuffer mInfoIndexes;
	VertexBuffer mInfoVertexes;
	TextureResourcePtr mInfoTexture;
	VertexBuffer mFadeVertexes;
	Vector4 mFadeColor;
	int mFade;
};

#endif

