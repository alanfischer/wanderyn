#include "WanderynApp.h"

#include <vrj/Display/Projection.h>

#include <vrtoad/Engine/Entities/MeshEntity.h>
#include <vrtoad/Engine/Entities/AudioEntity.h>

#include <vrtoad/IOStreams/FileIOStreams.h>
#include <vrtoad/XML/XMLParser.h>
#include <vrtoad/PropertySet/XMLPropertySet.h>

#include <vrtoad/VRMLHandler/VRMLHandler.h>

#include "TadpoleFactory.h"
#include "Story.h"

#define SCALE (Vector3(1,1,1)/3.0f)
#define NEAR_PLANE 0.1f
#define FAR_PLANE 110
#define FOG_MIN 75
#define FOG_MAX 110

#define POPULATE_DIST 160.0f

enum{
	FADE_NONE,
	FADE_IN,
	FADE_OUT,
};

Matrix4x4 gWorldHeadTransformation;
Matrix4x4 gWorldWandTransformation;
WanderynApp *gWanderynApp;

WanderynApp::WanderynApp(vrj::Kernel *kernel):ToadApp(kernel){
	mAudioPlayerName="ALPlayer";
}

void WanderynApp::init(){
	vrAlert("WanderyApp: Loading data");

	ToadApp::init();

	mOutside=true;

	mHead.init("VJHead");
	mWand.init("VJWand");
	mForward.init("VJButton0");
	mTurn.init("VJButton1");
	mUse.init("VJButton2");

	vrj::Projection::setNearFar(NEAR_PLANE,FAR_PLANE);

	mEngine->registerEntityFactory(TadpoleFactory::getInstance());

	mBSP=(HLBSPEntity*)mEngine->makeEntityFromClassname("HLBSPEntity");
	mBSP->addWAD("data/Maps/textures.wad");
	mBSP->loadBSP("data/Maps/island.bsp");
	mBSP->setLocalScale(SCALE);
	mBSP->setLocalTranslate(Vector3(0,0,0));

	mBSP2=(HLBSPEntity*)mEngine->makeEntityFromClassname("HLBSPEntity");
	mBSP2->addWAD("data/Maps/textures.wad");
	mBSP2->loadBSP("data/Maps/cathedralNostep.bsp");
	mBSP2->setLightMaps(true);
	mBSP2->setLocalScale(SCALE);
	mBSP2->setLocalTranslate(Vector3(0,0,0));

	initializePlayer();

	mPatch=(TerrainPatchEntity*)mEngine->makeEntityFromClassname("TerrainPatchEntity");
	mPatch->setLocalScale(Vector3(64,64,4)*SCALE);
	mPatch->setLocalTranslate(Vector3(-4096,-4094,-400)*SCALE);
	mPatch->loadTerrain("data/Terrain/terrainForMap.bmp","data/Terrain/texture256.bmp","data/Terrain/detail.bmp",HEIGHTMAPTYPE_GREY);
	mPatch->setScale1(1.1);
	mPatch->setEntityToTrack(mPlayer);
	mPatch->setScale2(2.8);

	initializeSky();
	initializeWater();

	mCachedEntities.push_back(mEngine->makeEntityFromClassname("GolemRock"));
	mCachedEntities.push_back(mEngine->makeEntityFromClassname("Golem"));
	mCachedEntities.push_back(mEngine->makeEntityFromClassname("Darkling"));

	cacheEntity("GolemRock");
	cacheEntity("Golem");
	cacheEntity("Darkling");

	cacheSprite("data/Sprites/SmokeBallHL/smokeBallHL.txt");
	cacheSprite("data/Sprites/CrossbowExplode/crossbowExplode.txt");

	cacheAudio("data/Sounds/mortarhit.ogg");
	cacheAudio("data/Sounds/golem_roar.ogg");
	cacheAudio("data/Sounds/mortar.ogg");
	cacheAudio("data/Sounds/xbow_fire1.ogg");

	setViewMatrixOnModelview(true);

	mEngine->setNumThreads(0);

	mTalkingCount=0;

	mInfoVertexes.resize(VertexBufferType(VB_VERTEX|VB_TEXCOORD),4);
	float size=50;
	mInfoVertexes.vertex(0)=Vector3(-1,1.5f,0)*size;
	mInfoVertexes.texCoord(0)=Vector2(0,0);
	mInfoVertexes.vertex(1)=Vector3(1,1.5f,0)*size;
	mInfoVertexes.texCoord(1)=Vector2(1,0);
	mInfoVertexes.vertex(2)=Vector3(1,1.5f,2)*size;
	mInfoVertexes.texCoord(2)=Vector2(1,1);
	mInfoVertexes.vertex(3)=Vector3(-1,1.5f,2)*size;
	mInfoVertexes.texCoord(3)=Vector2(0,1);
	
	mInfoIndexes.resize(4);
	mInfoIndexes.index(0)=0;
	mInfoIndexes.index(1)=1;
	mInfoIndexes.index(2)=2;
	mInfoIndexes.index(3)=3;
	
	mFadeVertexes.resize(VertexBufferType(VB_VERTEX),4);
	mFadeVertexes.vertex(0)=Vector3(0,0,0);
	mFadeVertexes.vertex(1)=Vector3(1,0,0);
	mFadeVertexes.vertex(2)=Vector3(1,1,0);
	mFadeVertexes.vertex(3)=Vector3(0,1,0);
	
	gWanderynApp=this;
	
	mTitleScreen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynTitle.bmp");
	mControlsScreen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynControls.bmp");
	mCredits1Screen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynCredits1.bmp");
	mCredits2Screen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynCredits2.bmp");
	mCredits3Screen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynCredits3.bmp");
	mCredits4Screen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynCredits4.bmp");
	mCredits5Screen=mEngine->getTextureResourceManager()->loadResource("data/Textures/wanderynCredits5.bmp");
	
	infoScreen(mTitleScreen);
	mFade=FADE_IN;
	mFadeColor=Vector4(0,0,0,1);
	
	vrAlert("WanderynApp: Done loading data");

	mLastTime=getCurrentTime();
}

void WanderynApp::exit(){
	delete mSky;

	mCachedAudios.clear();
	mCachedEntities.clear();
	mCachedAnimatedTextures.clear();
	mWaterTexture=TextureResourcePtr();
	mBackgroundMusic=EntityPtr();

	mInfoTexture=TextureResourcePtr();
	
	mTitleScreen=TextureResourcePtr();
	mControlsScreen=TextureResourcePtr();
	mCredits1Screen=TextureResourcePtr();
	mCredits2Screen=TextureResourcePtr();
	mCredits3Screen=TextureResourcePtr();
	mCredits4Screen=TextureResourcePtr();
	mCredits5Screen=TextureResourcePtr();
	
	ToadApp::exit();
}

void WanderynApp::render(RendererI *r,Frustum *f){
	if(mOutside){
		r->setRenderState(FogRenderState(true));
		r->setRenderState(FogDistanceRenderState(FOG_MIN,FOG_MAX));

		setClearColor(mSky->getSkyColor());
	}
	else{
		r->setRenderState(FogRenderState(false));
		r->setRenderState(ColorRenderState(Vector4(1,1,1,1)));
		
		setClearColor(Vector4(0,0,0,0));
	}

	{
		r->pushRenderStates();
		// TODO: This alpha testing should probably be moved specifically to the models/materials that need it
		r->setRenderState(AlphaTestRenderState(0.5f));
		ToadApp::render(r,f);
	
		if(mInfoTexture.isValid()){
			r->setRenderState(LightRenderState(false));
			r->setRenderState(ColorRenderState(Vector4(1,1,1,1)));
			//r->setRenderState(CullFaceRenderState());
			r->setRenderState(TextureRenderState(mInfoTexture.get()));
			r->renderPrimitive(RendererI::PRIMITIVE_QUADS,&mInfoVertexes,&mInfoIndexes);
		}
		r->popRenderStates();
	}

	if(mOutside){
		renderWater(r,f);

		mSky->render(r,f);
	}

	// Render fading faces
	if(mFadeColor.w!=0){
		r->pushRenderStates();
		
		Matrix4x4 ortho=makeMatrix4x4FromOrtho(0,1,0,1,0,1);
		
		r->pushMatrix(RendererI::MATRIX_PROJECTION);
		r->loadMatrix(RendererI::MATRIX_PROJECTION,ortho);
		r->pushMatrix(RendererI::MATRIX_MODELVIEW);
		r->loadMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4FromScale(Vector3(1,1,1)) * makeMatrix4x4(Vector3(0,0,0)));

		r->setRenderState(BlendRenderState(BlendRenderState::BLEND_ALPHA));
		r->setRenderState(ColorRenderState(mFadeColor));
		r->setRenderState(LightRenderState(false));
		r->setRenderState(TextureRenderState());
		
		r->renderPrimitive(RendererI::PRIMITIVE_QUADS,&mFadeVertexes,&mInfoIndexes);
		
		r->popMatrix(RendererI::MATRIX_MODELVIEW);
		r->popMatrix(RendererI::MATRIX_PROJECTION);
		
		r->popRenderStates();
	}
}

void WanderynApp::update(float dt){
	ToadApp::update(dt);

	mSky->update(dt);

	if(mInfoTexture.isValid()){
		mLocalRotate=Matrix3x3();
	}
	
	Matrix4x4 transform=makeMatrix4x4(makeMatrix3x3FromX(toRad(180)));
	transform*=makeMatrix4x4FromScale(Vector3(0.18f,0.18f,0.18f));
	transform*=makeMatrix4x4(makeTranspose(mLocalRotate));
	transform*=makeMatrix4x4(-mPlayer->getWorldTranslate());
	setWorldTransform(transform);

	// Get Wand & Head in Toad space
	Matrix4x4 head=getJugglerMatrixInWorld(mHead->getData());
	Matrix4x4 wand=getJugglerMatrixInWorld(mWand->getData());

	gWorldHeadTransformation=head;
	gWorldWandTransformation=wand;

	if(mForward->getData()==gadget::Digital::ON){
		Matrix3x3 rot=makeMatrix3x3(wand);
		mPlayer->setVelocity(rot*vrForward*-40);
	}

	if(mTurn->getData()==gadget::Digital::ON){
		Matrix3x3 rot=makeMatrix3x3(getJugglerMatrixInLocal(mWand->getData()));
		Vector3 worldForward=Vector3(1,0,0);
		Vector3 localForward=rot*worldForward;
		float amt=1.0f-dot(localForward,worldForward);
		if(cross(localForward,worldForward).y>0){
			amt*=-1;
		}
		mLocalRotate=mLocalRotate*makeMatrix3x3FromZ(amt*dt);
	}

	if(mUse->getData()==gadget::Digital::TOGGLE_ON){
		mPlayer->useItem();
	}

	if(	mForward->getData()==gadget::Digital::ON &&
		mTurn->getData()==gadget::Digital::ON &&
		mUse->getData()==gadget::Digital::ON){
		
		infoScreen(mTitleScreen);
		mFadeColor=Vector4(0,0,0,1);
		mFade=FADE_IN;
		return;
	}
	
	Story::getInstance()->update(dt);

	mAudioPlayer->setListenerTranslation(makeVector3(head));
	mAudioPlayer->setListenerRotation(makeMatrix3x3(head));
	
	if(mPropNode.isValid() && mPropCheck<mEngine->getTime()){
		mPropCheck=mEngine->getTime()+0.1f;
		NodeEntity *propNode=(NodeEntity*)mPropNode.get();

		int i;
		for(i=0;i<propNode->getNumChildEntities();i++){
			TadpoleEntity *ent=(TadpoleEntity*)propNode->getChildEntity(i);
			float dist=length(ent->getWorldTranslate()-mPlayer->getWorldTranslate());
			
			MeshEntity *mesh=ent->getMesh();
			if(mesh){
				float alpha=1.0f-(dist-40)/(POPULATE_DIST-40);
				if(alpha<0){
					placeProp(ent);
					dist=length(ent->getLocalTranslate()-mPlayer->getWorldTranslate());
					alpha=1.0f-(dist-40)/(POPULATE_DIST-40);
				}
				if(alpha>1){alpha=1;}
				mesh->setColor(Vector4(1,1,1,alpha));
			}
		}
	}
	
	if(makeVector3(head).z<-80){
		Vector3 spawn;
		int i;
		for(i=0;i<mEngine->getSceneGraph()->getNumChildEntities();i++){
			Entity *ent=mEngine->getSceneGraph()->getChildEntity(i);
			if(ent->isInstanceOf("PlayerSpawn")){
				spawn=ent->getWorldTranslate();
			}
		}
		mPlayer->setLocalTranslate(spawn);
	}

	// Handle scene fading
	if(	mForward->getData()==gadget::Digital::TOGGLE_ON &&
		mFade==FADE_NONE &&
		mInfoTexture.isValid()){

		mFade=FADE_OUT;
	}
	
	if(mFade==FADE_OUT){
		mFadeColor.w+=dt;
		if(mFadeColor.w>=1){
			mFadeColor.w=1;
			
			transition();
			
			mFade=FADE_IN;
		}
	}
	else if(mFade==FADE_IN){
		mFadeColor.w-=dt;
		if(mFadeColor.w<=0){
			mFadeColor.w=0;
			mFade=FADE_NONE;
		}
	}
}

void WanderynApp::transition(){
	if(mInfoTexture==mTitleScreen){
		infoScreen(mControlsScreen);
	}
	else if(mInfoTexture==mControlsScreen){
		loadLevel1();
	}
	else if(mInfoTexture.isValid()==false){
		// Must be going to credits
		infoScreen(mCredits1Screen);
	}
	else if(mInfoTexture==mCredits1Screen){
		infoScreen(mCredits2Screen);
	}
	else if(mInfoTexture==mCredits2Screen){
		infoScreen(mCredits3Screen);
	}
	else if(mInfoTexture==mCredits3Screen){
		infoScreen(mCredits4Screen);
	}
	else if(mInfoTexture==mCredits4Screen){
		infoScreen(mCredits5Screen);
	}
	else if(mInfoTexture==mCredits5Screen){
		infoScreen(mTitleScreen);
	}
}

void WanderynApp::configure(){
	FileInputStream *in=new FileInputStream("Configuration.xml");

	if(in->isOpen()){
		XMLParser *parser=makeClass<XMLParser*>(mToadEngineLibrary,"new_XMLParser");
		XMLNode *node=parser->loadDocument(in);
		parser->destroy();
		
		XMLPropertySet *properties=makeClass<XMLPropertySet*>(mToadEngineLibrary,"new_XMLPropertySet");
		properties->loadFromXML(node,XMLPropertySet::FORMAT_ONE_NODE,false);
		delete node;

		MathPropertySet *set=makeClass<MathPropertySet*>(mToadEngineLibrary,"new_MathPropertySet");
		set->setBasePropertySet(properties);

		set->getProperty("AudioPlayer",mAudioPlayerName);

		bool profile=false;
		set->getProperty("Profile",profile);
		Logger::getInstance(VRTOAD_LOGGER_LIBRARY)->setProfile(profile);

		set->destroy();
		properties->destroy();
	}

	in->destroy();
}

void WanderynApp::loadAudioPlayer(){
	String create="new_"+mAudioPlayerName;
	mAudioPlayer=vrtoad::makeClass<vrtoad::AudioPlayerI*>(mToadEngineLibrary,create.c_str());
}

void WanderynApp::initializePlayer(){
	mPlayer=(Player*)mEngine->makeEntityFromClassname("Player");
	mPlayer->setPhysicsType(PHYSICS_SLIDE);
	mPlayer->setGravityAmount(0.5f);
	mPlayer->setFriction(0.5f);
	mPlayer->setSolid(false);
	mPlayer->setCollisionAABox(AABox(Vector3(-5,-5,0),Vector3(5,5,40)));
	mPlayer->setName("Player");
	mEngine->getSceneGraph()->attachEntity(mPlayer);

	spawnPlayer();
}

void WanderynApp::spawnPlayer(){
	Vector3 spawn=Vector3(0,0,0)*SCALE;
	int i;
	for(i=0;i<mEngine->getSceneGraph()->getNumChildEntities();i++){
		Entity *ent=mEngine->getSceneGraph()->getChildEntity(i);
		if(ent->isInstanceOf("PlayerSpawn")){
			spawn=ent->getWorldTranslate();
		}
	}
	mPlayer->setLocalTranslate(spawn);
	mPlayer->setVelocity(Vector3());
}

void WanderynApp::initializeSky(){
	mSky=new Sky(mEngine);
	mSky->setSkyScale(3048*SCALE[0]);
	{
		mMoon=(LightEntity*)mEngine->makeEntityFromClassname("LightEntity");
		mMoon->setType(LIGHTTYPE_DIRECTIONAL);
		mEngine->getSceneGraph()->attachEntity(mMoon);
		mSky->setSunLight(mMoon);
	}
	{
		mSun=(LightEntity*)mEngine->makeEntityFromClassname("LightEntity");
		mSun->setType(LIGHTTYPE_DIRECTIONAL);
		mEngine->getSceneGraph()->attachEntity(mSun);
		mSky->setMoonLight(mSun);
	}
}

void WanderynApp::createBSPEntities(HLBSPEntity *bsp){
	int i;
	for(i=0;i<bsp->getNumEntities();i++){
		PropertySet *prop=bsp->getEntity(i);
		String classname;
		prop->getProperty("classname",classname);

		Entity *entity=mEngine->makeEntityFromClassname(classname);
		if(entity!=0){
			EntityPropertySet pset(prop,mEngine);
			Vector3 origin;
			pset.getProperty("origin",origin);
			entity->setLocalTranslate(origin*SCALE);
			Vector3 angles;
			pset.getProperty("angles",angles);
			if(angles.y!=0){
				entity->setLocalRotate(makeMatrix3x3FromZ(toRad(angles.y)));
			}

			entity->loadEntity(&pset);
			mEngine->getSceneGraph()->attachEntity(entity);
			entity->update(0);
		}
	}
}

void WanderynApp::initializeWater(){
	int size=32;

	// Setup Vertexes
	mWaterVertexes.resize(VertexBufferType(VB_VERTEX|VB_TEXCOORD),(size+1)*(size+1));
	int i,j;
	int count=0;
	for(i=0;i<size+1;i++){
		for(j=0;j<size+1;j++){
			mWaterVertexes.vertex(count)=Vector3(i,j,0);
			mWaterVertexes.texCoord(count)=Vector2(i,j);
			count++;
		}
	}

	// Setup Indexes
	mWaterIndexes.resize(size*size*4);
	count=0;
	for(i=0;i<size;i++){
		for(j=0;j<size;j++){
			mWaterIndexes.index(count+0)=i*(size+1)+j;
			mWaterIndexes.index(count+1)=(i+1)*(size+1)+j;
			mWaterIndexes.index(count+2)=(i+1)*(size+1)+(j+1);
			mWaterIndexes.index(count+3)=i*(size+1)+(j+1);
			count+=4;
		}
	}

	mWaterTexture=mEngine->getTextureResourceManager()->loadResource("data/Textures/water1.bmp");
}

void WanderynApp::renderWater(RendererI *r,Frustum *f){
	r->setRenderState(ColorRenderState(Vector4(0.3f,0.3f,0.7f,1)));
	r->setRenderState(TextureRenderState(mWaterTexture.get()));
	r->setRenderState(LightRenderState(false));
	r->pushMatrix(RendererI::MATRIX_MODELVIEW);
	float height=-80+sin(mEngine->getTime()*0.25f)*5.0f;
	r->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4(Vector3(-2000,-2000,height)));
	r->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4FromScale(Vector3(150,150,1)));

	r->pushMatrix(RendererI::MATRIX_TEXTURE);
	r->multMatrix(RendererI::MATRIX_TEXTURE,makeMatrix4x4FromScale(Vector3(2,2,1))*makeMatrix4x4(Vector3(1,1,0)*mEngine->getTime()*0.01f));

	r->renderPrimitive(RendererI::PRIMITIVE_QUADS,&mWaterVertexes,&mWaterIndexes);

	r->popMatrix(RendererI::MATRIX_TEXTURE);

	r->popMatrix(RendererI::MATRIX_MODELVIEW);

	r->setRenderState(ColorRenderState(Vector4(1,1,1,1)));
}

void WanderynApp::placeProp(TadpoleEntity *ent){
	float pos=randomFloat(0,vrPi*2.0f);
	Vector3 offset(sin(pos)*POPULATE_DIST,cos(pos)*POPULATE_DIST,0);
	Vector3 trans=mPlayer->getLocalTranslate()+offset;
	Collision c=mEngine->traceLine(trans+Vector3(0,0,1000),trans-Vector3(0,0,1000));
	if(c.collision==false || (c.entity!=0 && c.entity->isInstanceOf("TerrainPatchEntity")==false)){
		ent->getMesh()->setVisible(false);
	}
	else{
		ent->getMesh()->setVisible(true);
	}
	ent->setLocalTranslate(c.point);
	ent->setLocalRotate(makeMatrix3x3FromZ(randomFloat(0,vrPi*2)));
}

void WanderynApp::infoScreen(TextureResourcePtr info){
	vrAlert("Going to info screen");
	
	Story::getInstance()->stop();
	
	NodeEntity *sg=mEngine->getSceneGraph();
	int i;
	for(i=0;i<sg->getNumChildEntities();i++){
		Entity *c=sg->getChildEntity(i);
		if(c->isInstanceOf("TerrainPatchEntity") || c->isInstanceOf("HLBSPEntity")){
			sg->unattachEntity(c);
			i--;
		}
		else if(c->isInstanceOf("LightEntity")==false && c->isInstanceOf("Player")==false){
			c->unregister();
			i--;
		}
	}
	
	mInfoTexture=info;
	mOutside=false;
	spawnPlayer();
	mPlayer->setPhysicsType(PHYSICS_NONE);

	if(mPlayer->getItem()){
		mPlayer->dropItem(mPlayer->getItem());
	}
}

void WanderynApp::loadLevel1(){
	vrAlert("Loading level 1");

	mInfoTexture=TextureResourcePtr();
	
	Story::getInstance()->reset();
	
	NodeEntity *sg=mEngine->getSceneGraph();
	int i;
	for(i=0;i<sg->getNumChildEntities();i++){
		Entity *c=sg->getChildEntity(i);
		if(c->isInstanceOf("TerrainPatchEntity") || c->isInstanceOf("HLBSPEntity")){
			sg->unattachEntity(c);
			i--;
		}
		else if(c->isInstanceOf("LightEntity")==false && c->isInstanceOf("Player")==false){
			c->unregister();
			i--;
		}
	}

	mSky->setTimeOfDay(0);
	mOutside=true;
	sg->attachEntity(mBSP);
	sg->attachEntity(mPatch);
	createBSPEntities(mBSP);
	spawnPlayer();

	mPlayer->setPhysicsType(PHYSICS_SLIDE);
	
	if(mPlayer->getItem()){
		mPlayer->dropItem(mPlayer->getItem());
	}

	NodeEntity *propNode=(NodeEntity*)mEngine->makeEntityFromClassname("NodeEntity");
	mEngine->getSceneGraph()->attachEntity(propNode);
	mPropNode=mEngine->getEntityPtrFromEntity(propNode);
	
	// Populate prop node
	for(i=0;i<10;i++){
		TadpoleEntity *ent=0;
		
		if(i<3){
			ent=(TadpoleEntity*)mEngine->makeEntityFromClassname("Frog");
		}
		else if(i<5){
			ent=(TadpoleEntity*)mEngine->makeEntityFromClassname("Rock");
		}
		else{
			ent=(TadpoleEntity*)mEngine->makeEntityFromClassname("Grass");
		}
		
		placeProp(ent);
		propNode->attachEntity(ent);

		// I know we'll be duplicating the blend-setting on some materials, but I dont really care.  Only happens
		// once per level load
		MeshEntity *mesh=ent->getMesh();
		if(mesh){
			int j;
			for(j=0;j<mesh->getNumSubMeshes();j++){
				// Assume simple materials for Wanderyn
				RenderPass *pass=mesh->getSubMesh(j)->getMaterialResourcePtr()->getRenderPath(0)->getRenderPass(0);
				pass->setRenderState(new BlendRenderState(BlendRenderState::BLEND_ALPHA));
				pass->setRenderState(new AlphaTestRenderState(false));
				pass->setRenderState(new DepthWriteRenderState(false));
			}
		}
	}

	playBackground("data/Music/MarkusSchneiderLordoftheRingsSoftMono.ogg");
}

void WanderynApp::loadLevel2(){
	vrAlert("Loading level 2");
	
	mInfoTexture=TextureResourcePtr();
	
	NodeEntity *sg=mEngine->getSceneGraph();
	int i;
	for(i=0;i<sg->getNumChildEntities();i++){
		Entity *c=sg->getChildEntity(i);
		if(c->isInstanceOf("TerrainPatchEntity") || c->isInstanceOf("HLBSPEntity")){
			sg->unattachEntity(c);
			i--;
		}
		else if(c->isInstanceOf("LightEntity")==false && c->isInstanceOf("Player")==false){
			c->unregister();
			i--;
		}
	}

	mOutside=false;
	sg->attachEntity(mBSP2);
	createBSPEntities(mBSP2);
	spawnPlayer();

	mPlayer->setPhysicsType(PHYSICS_SLIDE);

	mSun->setDiffuse(Vector4(0.5,0.4,0.4,0.4));
	mSun->setDirection(Vector3(0,0,1));
	mMoon->setDiffuse(Vector4());
	mSun->setAmbient(Vector4(0.1f,0.1f,0.1f,0.1f));
	mMoon->setAmbient(Vector4());

	playBackground("data/Music/glynRBrownGordianTombAdventuresSoftMono.ogg");
}

void WanderynApp::fadeToCredits(){
	mFade=FADE_OUT;
}

void WanderynApp::playBackground(const String &file){
	if(mBackgroundMusic.isValid()){
		mBackgroundMusic->unregister();
	}
	
	mEngine->update(0);
	
	if(file!=""){
		AudioEntity *music=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		music->streamAudioFromFile(file);
		music->setLooping(true);
		music->setGlobal(true);
		music->setGain(1);
		mEngine->getSceneGraph()->attachEntity(music);
		mBackgroundMusic=mEngine->getEntityPtrFromEntity(music);
	}
}

void WanderynApp::increaseTalkingCount(){
	mTalkingCount++;
	if(mTalkingCount==1 && mBackgroundMusic.isValid()){
		AudioEntity *audio=(AudioEntity*)mBackgroundMusic.get();
		audio->fadeToGain(0.25f,0.5f);
	}
}

void WanderynApp::decreaseTalkingCount(){
	mTalkingCount--;
	if(mTalkingCount==0 && mBackgroundMusic.isValid()){
		AudioEntity *audio=(AudioEntity*)mBackgroundMusic.get();
		audio->fadeToGain(1.0f,0.5f);
	}
}

