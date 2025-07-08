#include "TadpoleFactory.h"
#include "Item.h"
#include "Player.h"
#include <vrtoad/Engine/Entities/MeshEntity.h>
#include <vrtoad/Engine/Entities/SpriteEntity.h>
#include <vrtoad/Engine/Entities/AudioEntity.h>

using namespace vrtoad;

class Oar:public Item{
public:
	setClassname(Oar,Item);

	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Oar/oar.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		attachEntity(mMesh);

		setLocalRotate(makeMatrix3x3FromZ(toRad(180)) * makeMatrix3x3FromX(toRad(-24)));

		setFriction(0.5f);
		setSolid(false);

		dropped();
	}

	void handleCollision(const Collision &c){
		if(mOwner==0 && c.entity->isInstanceOf("Player")){
			Player *player=(Player*)c.entity;
			player->pickupItem(this);
		}
	}

	void update(float dt){
		Super::update(dt);

		if(mEquipped && mMesh->getSkeletalSystem()->getController("Main")->isAnimating()==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("hold",true);
		}
	}

	void use(){
		if(mMesh->getSkeletalSystem()->getController("Main")->isAnimationAnimating("attack")==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("attack",false,1,true);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			int i=randomInt(1,7);
			char sound[1024];
			sprintf(sound,"data/Sounds/sword_swing%d.ogg",i);
			audio->playAudioResource(sound);
			audio->setRolloffFactor(0.1f);
			attachEntity(audio);
		}

		bool hit=false;
		VectorEntityCollection c;
		mEngine->getEntitiesInBox(AABox(Vector3(-20,-20,-20),Vector3(20,20,20))+getWorldTranslate(),&c);
		int i;	
		for(i=0;i<c.getNumEntities();i++){
			if(c.getEntity(i)->isInstanceOf("TadpoleEntity") && c.getEntity(i)!=mOwner){
				TadpoleEntity *t=(TadpoleEntity*)c.getEntity(i);
				t->attacked(mOwner,1);
			}
			if(c.getEntity(i)->isInstanceOf("Creature") && c.getEntity(i)!=mOwner){
				hit=true;
			}
		}
		if(hit){
			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			char sound[1024];
			sprintf(sound,"data/Sounds/cbar_hitbod%d.ogg",randomInt(1,3));
			audio->playAudioResource(sound);
			attachEntity(audio);
		}
	}

	void equipped(Creature *c){
		setPhysicsType(PHYSICS_NONE);
		setCollisionAABox(AABox());
		setLocalRotate(Matrix3x3());
		mEquipped=true;
		setLocalScale(Vector3(0.5,0.5,0.5));
		mOwner=c;
	}

	void dropped(){
		setCollisionAABox(AABox(Vector3(-20,-20,-2),Vector3(20,20,20)));
		setPhysicsType(PHYSICS_SLIDE);
		mEquipped=false;
		setLocalScale(Vector3(1,1,1));
		mOwner=0;
	}

protected:
	bool mEquipped;
	TadpoleEntity *mOwner;
};

EntityFactory(Oar);
EntityNamedFactory(wanderyn_weapon_oar,Oar);

class Lifeboat:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Lifeboat/lifeboat.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_SLIDE);
		setFriction(0.5f);

		setLocalRotate(makeMatrix3x3FromX(toRad(30)) * makeMatrix3x3FromY(toRad(-8)));
	}
};

EntityFactory(Lifeboat);
EntityNamedFactory(wanderyn_item_lifeboat,Lifeboat);

class Sword:public Item{
public:
	setClassname(Sword,Item);

	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Sword/sword.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		attachEntity(mMesh);

		setFriction(0.5f);
		setSolid(false);

		dropped();
	}

	void handleCollision(const Collision &c){
		if(mOwner==0 && c.entity->isInstanceOf("Player")){
			Player *player=(Player*)c.entity;
			player->pickupItem(this);
		}
	}

	void update(float dt){
		Super::update(dt);

		if(mEquipped && mMesh->getSkeletalSystem()->getController("Main")->isAnimating()==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("hold",true);
		}
	}

	void use(){
		if(mMesh->getSkeletalSystem()->getController("Main")->isAnimationAnimating("attack")==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("attack",false,1,true);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			int i=randomInt(1,7);
			char sound[1024];
			sprintf(sound,"data/Sounds/sword_swing%d.ogg",i);
			audio->playAudioResource(sound);
			audio->setRolloffFactor(0.1f);
			attachEntity(audio);
		}

		bool hit=false;
		VectorEntityCollection c;
		mEngine->getEntitiesInBox(AABox(Vector3(-20,-20,-20),Vector3(20,20,20))+getWorldTranslate(),&c);
		int i;	
		for(i=0;i<c.getNumEntities();i++){
			if(c.getEntity(i)->isInstanceOf("TadpoleEntity") && c.getEntity(i)!=mOwner){
				TadpoleEntity *t=(TadpoleEntity*)c.getEntity(i);
				t->attacked(mOwner,1);
			}
			if(c.getEntity(i)->isInstanceOf("Creature") && c.getEntity(i)!=mOwner){
				hit=true;
			}
		}
		if(hit){
			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			char sound[1024];
			sprintf(sound,"data/Sounds/cbar_hitbod%d.ogg",randomInt(1,3));
			audio->playAudioResource(sound);
			attachEntity(audio);
		}
	}

	void equipped(Creature *c){
		setPhysicsType(PHYSICS_NONE);
		setCollisionAABox(AABox());
		setLocalRotate(Matrix3x3());
		mEquipped=true;
		mOwner=c;
	}

	void dropped(){
		setCollisionAABox(AABox(Vector3(-10,-10,0),Vector3(10,10,5)));
		setPhysicsType(PHYSICS_SLIDE);
		mEquipped=false;
		mOwner=0;
	}

protected:
	bool mEquipped;
	TadpoleEntity *mOwner;
};

EntityFactory(Sword);
EntityNamedFactory(wanderyn_weapon_sword,Sword);

class Candle:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Candle/candle.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}
};

EntityFactory(Candle);
EntityNamedFactory(wanderyn_item_candle,Candle);

class Book:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Book/book.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}
};

EntityFactory(Book);
EntityNamedFactory(wanderyn_item_book,Book);

class Talltorch:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Talltorch/talltorch.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}
};

EntityFactory(Talltorch);
EntityNamedFactory(wanderyn_item_talltorch,Talltorch);

class Torch:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Torch/torch.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}
};

EntityFactory(Torch);
EntityNamedFactory(wanderyn_item_torch,Torch);

class Effect:public TadpoleEntity{
public:
	setClassname(Effect,TadpoleEntity);

	void create(){
		Super::create();

		mSprite=0;
	}

	void loadEntity(EntityPropertySet *set){
		Super::loadEntity(set);

		int type=0;
		set->getProperty("type",type);

		if(type==0){
			mSprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
			mSprite->loadSprite("data/Sprites/Firefire/firefire.txt");
			mSprite->setLocalScale(Vector3(40,40,40));
			mSprite->setLocalTranslate(Vector3(0,0,10));
			mSprite->setBlending(true);
			mSprite->setFramerate(10);
			attachEntity(mSprite);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/burning1.ogg");
			audio->setLooping(true);
			audio->setRolloffFactor(0.25);
			attachEntity(audio);
		}
		if(type==1){
			mSprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
			mSprite->loadSprite("data/Sprites/Terfire2/terfire2.txt");
			mSprite->setLocalScale(Vector3(40,40,40));
			mSprite->setLocalTranslate(Vector3(0,0,10));
			mSprite->setBlending(true);
			mSprite->setFramerate(10);
			attachEntity(mSprite);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/burning1.ogg");
			audio->setLooping(true);
			audio->setRolloffFactor(0.25);
			attachEntity(audio);
		}
		if(type==2){
			mSprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
			mSprite->loadSprite("data/Sprites/FireHL/fireHL.txt");
			mSprite->setLocalScale(Vector3(80,80,80));
			mSprite->setLocalTranslate(Vector3(0,0,10));
			mSprite->setBlending(true);
			mSprite->setFramerate(10);
			attachEntity(mSprite);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/burning1.ogg");
			audio->setLooping(true);
			audio->setRolloffFactor(0.25);
			attachEntity(audio);
		}
		if(type==3){
			mSprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
			mSprite->loadSprite("data/Sprites/Portal/portal.txt");
			mSprite->setType(SpriteEntity::SPRITETYPE_ABSOLUTE);
			mSprite->setLocalScale(Vector3(21,21,21));
			mSprite->setLocalTranslate(Vector3(0,0,24.5));
			mSprite->setBlending(true);
			mSprite->setFramerate(10);
			attachEntity(mSprite);
		}
	}

	void use(TadpoleEntity *user){
		if(mSprite){
			mSprite->setVisible(!mSprite->getVisible());
		}
	}

protected:
	SpriteEntity *mSprite;
};

EntityFactory(Effect);
EntityNamedFactory(wanderyn_effect,Effect);

class Bolt:public TadpoleEntity{
public:
	setClassname(Bolt,TadpoleEntity);

	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Arrow/arrow.msh");
		attachEntity(mMesh);

		//setCollisionAABox(mMesh->getTightBox());
		setCollisionSphere(Sphere(Vector3(),0));

		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(0);
		setFriction(0);
	}

	void handleCollision(const Collision &c){
		SpriteEntity *sprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
		sprite->loadSprite("data/Sprites/CrossbowExplode/crossbowExplode.txt");
		sprite->setFramerate(16);
		sprite->setLocalScale(Vector3(80,80,80));
		sprite->setLocalTranslate(getWorldTranslate());
		sprite->setBlending(true);
		sprite->setLooping(false);
		mEngine->getSceneGraph()->attachEntity(sprite);
		
		AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		audio->playAudioResource("data/Sounds/mortarhit.ogg");
		audio->setGain(2);
		audio->setRolloffFactor(0.01f);
		audio->setLocalTranslate(getWorldTranslate());
		mEngine->getSceneGraph()->attachEntity(audio);
		
//		if(c.entity && c.entity->isInstanceOf("Creature")){
//			((Creature*)c.entity)->attacked(this,4);
//		}

		VectorEntityCollection col;
		mEngine->getEntitiesInBox(AABox(Vector3(-16,-16,-16),Vector3(16,16,16))+getWorldTranslate(),&col);

		int i;
		for(i=0;i<col.getNumEntities();i++){
			if(col.getEntity(i)->isInstanceOf("Creature")){
				((Creature*)col.getEntity(i))->attacked(this,4);
			}
		}

		unregister();
	}
};

EntityFactory(Bolt);

class Crossbow:public Item{
public:
	setClassname(Crossbow,Item);

	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Crossbow/crossbow.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		attachEntity(mMesh);

		setFriction(0.5f);
		setSolid(false);

		dropped();
	}

	void handleCollision(const Collision &c){
		if(mOwner==0 && c.entity->isInstanceOf("Player")){
			Player *player=(Player*)c.entity;
			player->pickupItem(this);
			setLocalScale(Vector3(0.5,0.5,0.5));
		}
	}

	void update(float dt){
		Super::update(dt);

		if(mEquipped && mMesh->getSkeletalSystem()->getController("Main")->isAnimating()==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("armed",true);
		}
	}

	void use(){
		if(mMesh->getSkeletalSystem()->getController("Main")->isAnimationAnimating("fire")==false){
			mMesh->getSkeletalSystem()->getController("Main")->stopAllAnimations();
			mMesh->getSkeletalSystem()->getController("Main")->startAnimation("fire",false,1,true);

			Bolt *b=(Bolt*)mEngine->makeEntityFromClassname("Bolt");
			b->setLocalTranslate(getWorldTranslate()+getWorldRotate()*Vector3(0,0,2));
			b->setLocalRotate(getWorldRotate());
			b->setVelocity(b->getLocalRotate()*-vrForward*200);
			b->setEntityToIgnore(mOwner);
			mEngine->getSceneGraph()->attachEntity(b);
			
			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/xbow_fire1.ogg");
			audio->setRolloffFactor(0.1f);
			attachEntity(audio);
		}
	}

	void equipped(Creature *c){
		setPhysicsType(PHYSICS_NONE);
		setCollisionAABox(AABox());
		setLocalRotate(Matrix3x3());
		mEquipped=true;
		mOwner=c;
	}

	void dropped(){
		setCollisionAABox(AABox(Vector3(-20,-20,-2),Vector3(20,20,20)));
		setPhysicsType(PHYSICS_SLIDE);
		mEquipped=false;
		setLocalScale(Vector3(1,1,1));
		mOwner=0;
	}

protected:
	bool mEquipped;
	TadpoleEntity *mOwner;
};

EntityFactory(Crossbow);
EntityNamedFactory(wanderyn_weapon_crossbow,Crossbow);

class Portal:public TadpoleEntity{
public:
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Portal/portal.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());

		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}
};

EntityFactory(Portal);
EntityNamedFactory(wanderyn_item_portal,Portal);

class Rock:public TadpoleEntity{
public:
	setClassname(Rock,TadpoleEntity);
	
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		int i=randomInt(0,4);
		if(i==0){
			mMesh->loadMesh("data/Models/Rocks/rocka.msh");
		}
		else if(i==1){
			mMesh->loadMesh("data/Models/Rocks/rockb.msh");
		}
		else if(i==2){
			mMesh->loadMesh("data/Models/Rocks/rockc.msh");
		}
		else{
			mMesh->loadMesh("data/Models/Rocks/rockd.msh");
		}
		mMesh->setMaterialSkin(randomInt(0,3));
		mMesh->setLocalScale(Vector3(0.1,0.1,0.1));
		attachEntity(mMesh);
		
		setCollisionAABox(AABox());
		setSolid(false);
		setPhysicsType(PHYSICS_SLIDE);
		setFriction(1);
	}
};

EntityFactory(Rock);

class Grass:public TadpoleEntity{
public:
	setClassname(Grass,TadpoleEntity);
	
	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		int i=randomInt(0,2);
		if(i==0){
			mMesh->loadMesh("data/Models/Grass/grass1.msh");
		}
		else{
			mMesh->loadMesh("data/Models/Grass/grass2.msh");
		}
		mMesh->setLocalScale(Vector3(0.5,0.5,0.5));
		attachEntity(mMesh);
		
		setCollisionAABox(AABox());
		setSolid(false);
		setPhysicsType(PHYSICS_SLIDE);
		setFriction(1);
	}
};

EntityFactory(Grass);


