#include "Creature.h"
#include "AnimationAction.h"
#include "TadpoleFactory.h"

#include <vrtoad/Engine/Entities/SpriteEntity.h>
#include <vrtoad/Engine/Entities/AudioEntity.h>

#define DARKLING_WALK_SPEED 14

extern Matrix4x4 gWorldHeadTransformation;

class GolemRock:public TadpoleEntity{
public:
	setClassname(GolemRock,TadpoleEntity);

	void create(){
		Super::create();

		mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMesh->loadMesh("data/Models/Rocks/rocka.msh");
		attachEntity(mMesh);

		setCollisionAABox(mMesh->getTightBox());
		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(0);
		setFriction(0);

		AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		audio->playAudioResource("data/Sounds/mortar.ogg");
		audio->setRolloffFactor(0.1f);
		attachEntity(audio);
	}

	void handleCollision(const Collision &c){
		SpriteEntity *sprite=(SpriteEntity*)mEngine->makeEntityFromClassname("SpriteEntity");
		sprite->loadSprite("data/Sprites/SmokeBallHL/smokeBallHL.txt");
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
		
		unregister();
	}
	
protected:
	MeshEntity *mMesh;
};

EntityFactory(GolemRock);

class Golem:public Creature{
public:
	setClassname(Golem,Creature);

	void create(){
		Super::create();

		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(1);
		setFriction(0.5f);
		setStairStep(0);

		mMesh->loadMesh("data/Models/Golem/golem.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		mMesh->setMaterialSkin(randomInt(0,mMesh->getNumMaterialSkins()));

		setCollisionAABox(AABox(Vector3(-8,-8,0),Vector3(8,8,40)));

		AnimationAction *action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","stand",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Golem>(this,&Golem::searchForTarget));
		addAction(action,"Stand");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","walk",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Golem>(this,&Golem::walkUpdate));
		addAction(action,"Walk");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","throw",false);
		action->setTimedFunctor(new MemberFunctor<Golem>(this,&Golem::attack),0.7f);
		addAction(action,"Throw");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","roar",false);
		action->setDeactivateFunctor(new MemberFunctor<Golem>(this,&Golem::roarDone));
		addAction(action,"Roar");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","die",false);
		action->setFadeInOut(false,false);
		action->setKeepLastKeyframe(true);
		action->setTimedFunctor(new MemberFunctor<Golem>(this,&Golem::dead),5);
		addAction(action,"Die");

		activateAction("Stand");

		mTargetForward=Vector3(1,0,0);
		mDieTime=0;

		mHealth=40;
	}

	void think(){
		Super::think();

		Vector3 target=mTargetPoint;
		target.z=0;
		Vector3 origin=getWorldTranslate();
		origin.z=0;
		float dist=length(target-origin);

		if(mDieTime!=0){
			if(mDieTime<=mEngine->getTime()){
				unregister();
			}
			else{
				return;
			}
		}

		if(isActionActive("Die") || isActionActive("Roar") || isActionActive("Stand") || isActionActive("Throw")){
			return;
		}
		
		mTargetForward=target-origin;
		normalize(mTargetForward);

		if(dist>=100){
			if(isActionActive("Walk")==false){
				deactivateAllActions();
				activateAction("Walk");
			}
		}
		else{
			deactivateAllActions();
			activateAction("Throw");
		}
	}

	void update(float dt){
		if(mTarget.isValid() && ((TadpoleEntity*)mTarget.get())->isAlive()==false){
			mTarget=EntityPtr();
		}

		if(mTarget.isValid()==false){
			TadpoleEntity *entity=Story::getInstance()->findEntity("Player");
			if(entity){
				mTarget=mEngine->getEntityPtrFromEntity(Story::getInstance()->findEntity("Player"));
			}
		}

		if(mTarget.isValid()){
			TadpoleEntity *target=(TadpoleEntity*)mTarget.get();
			if(target->getName()=="Player"){
				mTargetPoint=makeVector3(gWorldHeadTransformation);
			}
			else{
				mTargetPoint=target->getWorldTranslate()+Vector3(0,0,25); // Look at the head of the target
			}
		}

		turnToDirection(mTargetForward,1,dt);

		Super::update(dt);
	}

	void searchForTarget(float dt){
		if(mTarget.isValid() && length(mTarget->getWorldTranslate()-getWorldTranslate())<100){
			deactivateAction("Stand");
			activateAction("Roar");

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/golem_roar.ogg");
			audio->setGain(2);
			audio->setRolloffFactor(0.1f);
			attachEntity(audio);
		}
	}
	
	void roarDone(){
		activateAction("Walk");
	}

	void attacked(TadpoleEntity *entity,float damage){
		Super::attacked(entity,damage);

		if(mHealth>0){
			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			char sound[1024];
			sprintf(sound,"data/Sounds/monster_pain%d.ogg",randomInt(1,6));
			audio->playAudioResource(sound);
			audio->setRolloffFactor(0.1f);
			attachEntity(audio);
		}
	}

	void attack(){
		GolemRock *rock=(GolemRock*)mEngine->makeEntityFromClassname("GolemRock");
		rock->setLocalTranslate(getWorldTranslate()+getWorldRotate()*Vector3(-20,0,30));
		Vector3 v=normalize(mTargetPoint-rock->getLocalTranslate());
		rock->setVelocity(v*200);
		mEngine->getSceneGraph()->attachEntity(rock);
	}

	void walkUpdate(float dt){
		walk(DARKLING_WALK_SPEED);
	}

	void killed(){
		if(isActionActive("Die")==false){
			deactivateAllActions();
			activateAction("Die");
			setSolid(false);

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/biggun3.ogg");
			audio->setGain(1);
			audio->setRolloffFactor(0.01f);
			attachEntity(audio);
		}
	}

	void dead(){
		//setCollisionNone();
		//mDieTime=mEngine->getTime()+2;
	}

	Vector3 mTargetForward;
	Vector3 mTargetPoint;
	float mDieTime;
	EntityPtr mAudio;
};

EntityFactory(Golem);
EntityNamedFactory(wanderyn_monster_golem,Golem);

