#include "Creature.h"
#include "AnimationAction.h"
#include "TadpoleFactory.h"
#include "Story.h"
#include "Item.h"
#include "WanderynApp.h"

#include <vrtoad/Engine/Entities/AttachmentEntity.h>
#include <vrtoad/Engine/Entities/AudioEntity.h>

#define SOLDIER_WALK_SPEED 13
#define SOLDIER_RUN_SPEED 38

#define NECK 8
#define LEFT_EYE 28
#define RIGHT_EYE 27
#define EYE_PARENT 9

extern Matrix4x4 gWorldHeadTransformation;
extern WanderynApp *gWanderynApp;

class Soldier:public Creature{
public:
	setClassname(Soldier,Creature);

	void create(){
		Super::create();

		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(1);
		setFriction(0.5f);
		setStairStep(0);

		mMesh->loadMesh("data/Models/Soldier/soldier.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		mMesh->setMaterialSkin(randomInt(0,mMesh->getNumMaterialSkins()));

		setCollisionAABox(AABox(Vector3(-5,-5,0),Vector3(5,5,30)));

		AnimationAction *action=0;
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","walk",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::walkUpdate));
		addAction(action,"Walk");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","run",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::runUpdate));
		addAction(action,"Run");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","idle1",false);
		action->addAnimation("Main","idle2",false);
		action->addAnimation("Main","idle3",false);
		action->setLoopAnimations(true);
		addAction(action,"Idle");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","dieForward",false);
		action->addAnimation("Main","dieBackward",false);
		action->setFadeInOut(false,false);
		action->setKeepLastKeyframe(true);
		action->setTimedFunctor(new MemberFunctor<Soldier>(this,&Soldier::dead),5);
		addAction(action,"Die");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::bobTalk1));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::bobTalk1Update));
		addAction(action,"BobTalk1");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::bobTalk2));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::bobTalk2Update));
		addAction(action,"BobTalk2");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::jeffTalk1));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::jeffTalk1Update));
		addAction(action,"JeffTalk1");
		
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::jeffTalk2));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::jeffTalk2Update));
		addAction(action,"JeffTalk2");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::jeffTalk3));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::jeffTalk3Update));
		addAction(action,"JeffTalk3");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::jeffTalk4));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::jeffTalk4Update));
		addAction(action,"JeffTalk4");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::jeffTalk5));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::jeffTalk5Update));
		addAction(action,"JeffTalk5");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::fredTalk1));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::fredTalk1Update));
		addAction(action,"FredTalk1");
		
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::fredTalk2));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::fredTalk2Update));
		addAction(action,"FredTalk2");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","talk",true);
		action->setActivateFunctor(new MemberFunctor<Soldier>(this,&Soldier::fredTalk3));
		action->setUpdateFunctor(new MemberUpdateFunctor<Soldier>(this,&Soldier::fredTalk3Update));
		addAction(action,"FredTalk3");

		activateAction("Idle");

		setStairStep(16);
		
		mTargetForward=Vector3(1,0,0);
		mTargetDistance=50;
		mHealth=1;
		mDieTime=0;
		mHostile=false;
		mItem=0;
	}

	void holdCrossbow(){
		mMesh->getSkeletalSystem()->addController("Arms","Bip01 Spine1");
		mMesh->getSkeletalSystem()->addController("Main","Bip01 Neck");
		mMesh->getSkeletalSystem()->addController("Arms","Bip01 R Arm");
		mMesh->getSkeletalSystem()->addController("Arms","Bip01 L Arm");

		AnimationAction *action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Arms","holdCrossBow",true);
		addAction(action,"HoldCrossbow");

		AttachmentEntity *hand=(AttachmentEntity*)mEngine->makeEntityFromClassname("AttachmentEntity");
		hand->setSkeletalSystemFromMesh(mMesh,"Bip01 R Fing");
		hand->setLocalRotate(makeMatrix3x3FromY(toRad(90))*makeMatrix3x3FromZ(toRad(-90)));
		attachEntity(hand);
		mItem=(Item*)mEngine->makeEntityFromClassname("Sword");
		hand->attachEntity(mItem);
		mItem->equipped(this);
		activateAction("HoldCrossbow");
	}

	void holdSword(){
		mMesh->getSkeletalSystem()->addController("Arm","Bip01 R Arm");

		AnimationAction *action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Arm","swordHoldStand",true);
		addAction(action,"SwordIdle");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Arm","run",true);
		addAction(action,"SwordRun");
		
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Arm","walk",true);
		addAction(action,"SwordWalk");
		
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Arm","swordAttack",false);
		addAction(action,"SwordAttack");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","swordAttack",false);
		action->setTimedFunctor(new MemberFunctor<Soldier>(this,&Soldier::attackTarget),0.5);
		addAction(action,"Attack");

		AttachmentEntity *hand=(AttachmentEntity*)mEngine->makeEntityFromClassname("AttachmentEntity");
		hand->setSkeletalSystemFromMesh(mMesh,"Bip01 R Fing");
		hand->setLocalRotate(makeMatrix3x3FromY(toRad(90)));
		attachEntity(hand);
		mItem=(Item*)mEngine->makeEntityFromClassname("Sword");
		hand->attachEntity(mItem);
		mItem->equipped(this);

		activateAction("SwordIdle");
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

		if(isActionActive("Die")==true || mHealth<=0){
			return;
		}

		mTargetForward=target-origin;
		normalize(mTargetForward);
		
		if(mHostile){
			if(mTarget==0 || (mTarget->isInstanceOf("Creature") && ((Creature*)mTarget.get())->getHealth()<=0)){
				setTarget(Story::getInstance()->findEntity("Player"));
			}
			else if(isActionActive("Attack")==false){
				deactivateAction("Walk");
				deactivateAction("Idle");
				deactivateAction("Run");

				deactivateAction("SwordWalk");
				deactivateAction("SwordIdle");
				deactivateAction("SwordRun");
				
				activateAction("Attack");
				activateAction("SwordAttack");
			}
		}
		// Run to the target
		else if(dist>=mTargetDistance*2){
			if(isActionActive("Run")==false){
				deactivateAction("Walk");
				deactivateAction("Idle");

				activateAction("Run");

				if(mItem){
					deactivateAction("SwordIdle");
					deactivateAction("SwordWalk");
					activateAction("SwordRun");
				}
			}
		}
		// Walk to the target
		else if(dist<mTargetDistance*2 && dist>=mTargetDistance){
			if(isActionActive("Walk")==false){
				deactivateAction("Run");
				deactivateAction("Idle");
				activateAction("Walk");

				if(mItem){
					deactivateAction("SwordRun");
					deactivateAction("SwordIdle");
					activateAction("SwordWalk");
				}
			}
		}
		// Look at target and idle
		else if(dist<mTargetDistance){
			if(isActionActive("Idle")==false){
				deactivateAction("Walk");
				deactivateAction("Run");
				activateAction("Idle");

				if(mItem){
					deactivateAction("SwordWalk");
					deactivateAction("SwordRun");
					activateAction("SwordIdle");
				}
			}
		}
	}

	void update(float dt){
		Super::update(dt);

		if(mHealth>0){
			if(mTarget.isValid()){
				TadpoleEntity *target=(TadpoleEntity*)mTarget.get();
				if(target->getName()=="Player"){
					mTargetPoint=makeVector3(gWorldHeadTransformation);
				}
				else{
					mTargetPoint=target->getWorldTranslate();
				}
			}
			else{
				mTargetPoint=getWorldTranslate()+Vector3(0,0,30) + getWorldRotate()*-vrForward*30;
			}

			if(isActionActive("Walk") || isActionActive("Run") || isActionActive("Attack")){
				turnToDirection(mTargetForward,1,dt);
			}
			else{
				turnToDirection(mTargetForward,0.5f,dt);
			}
		}

		// Update neck and eyes
		if(mHealth>0){
			float t;
			Vector3 forward;

			SkeletalSystem *sys=mMesh->getSkeletalSystem();

			Matrix3x3 invBase=makeTranspose(getWorldRotate() * sys->getBoneRotate(EYE_PARENT));

			Vector3 v1=getWorldRotate()*(-vrForward);
			Vector3 v2=mTargetPoint-getWorldTranslate();
			v2.z=0;
			v2=normalize(v2);
			t=fabs(dot(v1,v2));

			if(t<0.8)t=0.8f;
			float sign=(cross(v1,v2).z>0)?-1:1;
			t=(1.0f-t)*vrPi*sign;

			// TODO: This isnt right.  But it should work
			Quaternion neckRot=makeQuaternion(makeMatrix3x3FromZ(t));
			t=dt*10.0f;t=clamp(0,1,t);
			mNeckRotation=slerp(mNeckRotation,neckRot,t);
			sys->setRotationOverride(NECK,mNeckRotation);

			int eyes[2];
			eyes[0]=LEFT_EYE;
			eyes[1]=RIGHT_EYE;
			int i;
			for(i=0;i<2;i++){
				Vector3 origin=getWorldTranslate()+sys->getBoneTranslate(eyes[i]);
		
				Vector3 forward=normalize(mTargetPoint-origin);

				Matrix3x3 mat=invBase * makeMatrix3x3(makeQuaternionFromVectorToVector(vrForward,forward));
				sys->setRotationOverride(eyes[i],makeQuaternion(makeEulerAngle(mat)));
			}
		}
	}

	void attacked(TadpoleEntity *entity,float damage){
		if(entity->isInstanceOf("Player")==false && entity->isInstanceOf("Soldier")==false){
			Super::attacked(entity,damage);

			setTarget(entity);
			mHostile=true;
		}
	}

	void loadEntity(EntityPropertySet *set){
		Super::loadEntity(set);

		int body=0;
		set->getProperty("body",body);
		mMesh->setMaterialSkin(body);

		if(getName()!="Bob"){
			holdSword();
		}
		else{
			Action *a=new Action();
			addAction(a,"Attack");
		}
	}

	void attackTarget(){
		if(mTarget.isValid()){
//			((TadpoleEntity*)mTarget.get())->attacked(this,1);
		}
	}
	
	void killed(){
		deactivateAllActions();
		activateAction("Die");
		sayFile("data/Sounds/man_die2.ogg");
	}

	void dead(){
		setCollisionNone();
		mDieTime=mEngine->getTime()+2;
	}

	void walkUpdate(float dt){
		walk(SOLDIER_WALK_SPEED);
	}

	void runUpdate(float dt){
		walk(SOLDIER_RUN_SPEED);
	}

	void sayFile(const String &file){
		if(mVoice.isValid()){
			mVoice->unregister();
		}

		AudioEntity *voice=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		voice->playAudioResource(file);
		voice->setLocalTranslate(Vector3(0,0,30));
		voice->setGain(2);
		voice->setRolloffFactor(0.01f);
		attachEntity(voice);
		mVoice=mEngine->getEntityPtrFromEntity(voice);
	}
	
	void bobTalk1(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/bobLine1.ogg");
	}

	void bobTalk1Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("BobTalk1");
		}
	}
	
	void bobTalk2(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/bobLine2.ogg");
	}

	void bobTalk2Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("BobTalk2");
		}
	}

	void jeffTalk1(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/jeffLine1.ogg");
	}

	void jeffTalk1Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("JeffTalk1");
		}
	}

	void jeffTalk2(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/jeffLine2.ogg");
	}

	void jeffTalk2Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("JeffTalk2");
		}
	}

	void jeffTalk3(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/jeffLine3.ogg");
	}

	void jeffTalk3Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("JeffTalk3");
		}
	}

	void jeffTalk4(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/jeffLine4.ogg");
	}

	void jeffTalk4Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("JeffTalk4");
		}
	}

	void jeffTalk5(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/jeffLine5.ogg");
	}

	void jeffTalk5Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("JeffTalk5");
		}
	}

	void fredTalk1(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/fredLine1.ogg");
	}

	void fredTalk1Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("FredTalk1");
		}
	}

	void fredTalk2(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/fredLine2.ogg");
	}

	void fredTalk2Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("FredTalk2");
		}
	}

	void fredTalk3(){
		gWanderynApp->increaseTalkingCount();
		sayFile("data/Voices/fredLine3.ogg");
	}

	void fredTalk3Update(float dt){
		if(mVoice.isValid()==false){
			gWanderynApp->decreaseTalkingCount();
			deactivateAction("FredTalk3");
		}
	}

	void setTarget(TadpoleEntity *ent){
		Super::setTarget(ent);
		mHostile=false;
	}

	Quaternion mNeckRotation;
	Vector3 mTargetForward;
	Vector3 mTargetPoint;
	float mDieTime;
	EntityPtr mVoice;
	bool mHostile;
	Item *mItem;
};

EntityFactory(Soldier);
EntityNamedFactory(wanderyn_monster_soldier,Soldier);

