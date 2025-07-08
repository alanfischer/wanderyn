#include "Creature.h"
#include "AnimationAction.h"
#include "TadpoleFactory.h"

#include <vrtoad/Engine/Entities/AudioEntity.h>

#define DARKLING_WALK_SPEED 14

extern Matrix4x4 gWorldHeadTransformation;

class Darkling:public Creature{
public:
	setClassname(Darkling,Creature);

	void create(){
		Super::create();

		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(1);
		setFriction(0.5f);
		setStairStep(0);

		mMesh->loadMesh("data/Models/Darkling/darkling.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		mMesh->setMaterialSkin(randomInt(0,mMesh->getNumMaterialSkins()));

		setCollisionAABox(AABox(Vector3(-5,-5,0),Vector3(5,5,20)));

		Action *act=0;
		act=new Action();
		addAction(act,"Spawn");

		act=new Action();
		act->setActivateFunctor(new MemberFunctor<Darkling>(this,&Darkling::startWait));
		addAction(act,"Wait");

		AnimationAction *action=0;
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","roll",true);
		action->setActivateFunctor(new MemberFunctor<Darkling>(this,&Darkling::startRoll));
		action->setUpdateFunctor(new MemberUpdateFunctor<Darkling>(this,&Darkling::rollUpdate));
		addAction(action,"Roll");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","rollToStand",false);
		action->setDeactivateFunctor(new MemberFunctor<Darkling>(this,&Darkling::stand));
		addAction(action,"RollToStand");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","idle",true);
		action->setFadeInOut(false,false);
		addAction(action,"Idle");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","walk",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Darkling>(this,&Darkling::walkUpdate));
		addAction(action,"Walk");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","attack1",false);
		action->setTimedFunctor(new MemberFunctor<Darkling>(this,&Darkling::attack),1.0f);
		addAction(action,"Attack");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","attack2",false);
		action->setTimedFunctor(new MemberFunctor<Darkling>(this,&Darkling::jump),0.2);
		addAction(action,"Jump");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","dieForward",false);
		action->addAnimation("Main","dieBackward",false);
		action->setFadeInOut(false,false);
		action->setKeepLastKeyframe(true);
		action->setTimedFunctor(new MemberFunctor<Darkling>(this,&Darkling::dead),5);
		addAction(action,"Die");

		activateAction("Spawn");

		mTargetForward=Vector3(1,0,0);
		mDieTime=0;

		mMeteor=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
		mMeteor->loadMesh("data/Models/Meteor/meteor.msh");
		RenderPass *pass=mMeteor->getSubMesh(0)->getMaterialResourcePtr()->getRenderPath(0)->getRenderPass(0);
		pass->setRenderState(new LightRenderState(false));
		pass->setRenderState(new BlendRenderState(BlendRenderState::BLEND_ALPHA));
		pass->setRenderState(new ColorRenderState(Vector4(1,1,1,0.6f)));
		pass->setRenderState(new AlphaTestRenderState(false));
		pass->setRenderState(new DepthWriteRenderState(false));
		mMeteor->reloadMaterial();

		mHealth=2;
		mActNormal=false;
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

		if(isActionActive("Die")==true){
			return;
		}
		else if(isActionActive("Spawn")==true){
			deactivateAllActions();
			activateAction("Wait");
			return;
		}
		else if(isActionActive("Wait")==true){
			// Search for targets
			TadpoleEntity *target=Story::getInstance()->findEntity(mTargetString);
			if(target){
				setTarget(target);
				Vector3 v1=target->getWorldTranslate();
				v1.z=0;
				Vector3 v2=getWorldTranslate();
				v2.z=0;
				if(length(v1-v2)<200){
					deactivateAllActions();
					activateAction("Roll");
				}
			}
			return;
		}
		else if(isActionActive("Idle")==true){
			// Wait for target to be close
			if(	mTarget.isValid() && (length((mTarget->getWorldTranslate()+Vector3(0,0,30))-getWorldTranslate())<80 ||
				mEngine->traceLine(getWorldTranslate(),mTarget->getWorldTranslate(),TraceParameters(this)).collision==false)){
				deactivateAction("Idle");
				mActNormal=true;
			}
		}
		else if(isActionActive("Roll")==true){
			return;
		}

		if(mTarget.isValid()==false){
			TadpoleEntity *target=Story::getInstance()->findEntity("Player");
			if(target){
				setTarget(target);
			}
		}

		// Run to the target
		if(mActNormal){
			mTargetForward=target-origin;
			normalize(mTargetForward);

			if(dist>=70){
				if(isActionActive("Walk")==false){
					deactivateAllActions();
					activateAction("Walk");
				}
			}
			else if(dist>60 && dist<70){
				if(isActionActive("Jump")==false && isActionActive("Attack")==false){
					deactivateAllActions();
					activateAction("Jump");
				}
			}
			else{
				if(isActionActive("Attack")==false && isActionActive("Jump")==false){
					deactivateAllActions();
					activateAction("Attack");
				}
			}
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

	void loadEntity(EntityPropertySet *set){
		Super::loadEntity(set);

		int body=0;
		set->getProperty("body",body);
		mMesh->setMaterialSkin(body);

		set->getProperty("target",mTargetString);

		if(body!=1){
			deactivateAction("Spawn");
			activateAction("Idle");
		}
	}

	void startWait(){
		unattachEntity(mMesh);
		setSolid(false);
		setPhysicsType(PHYSICS_NONE);
	}

	void startRoll(){
		attachEntity(mMesh);
		setSolid(true);
		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(0);

		setLocalTranslate(getLocalTranslate()+Vector3(200,0,400));

		attachEntity(mMeteor);

		AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		audio->playAudioResource("data/Sounds/rocketrumble1.ogg");
		audio->setLooping(true);
		audio->setGain(2);
		audio->setRolloffFactor(0.01f);
		attachEntity(audio);
		mAudio=mEngine->getEntityPtrFromEntity(audio);
		
		Super::update(0);
	}

	void rollUpdate(float dt){
		Vector3 dir=normalize(mTargetPoint-getWorldTranslate());
		if(dir.z>-0.5f){
			dir.z=-0.5f;
			dir=normalize(dir);
		}
		setVelocity(dir*200);
		if(mMeteor){
//			mMeteor->setLocalRotate(makeMatrix3x3(makeQuaternionFromVectorToVector(-vrForward,dir)));
		}
	}

	void attacked(TadpoleEntity *entity,float damage){
		if(entity->isInstanceOf("Darkling")==false){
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
	}

	void stand(){
		deactivateAllActions();
		activateAction("Walk");
		mActNormal=true;
	}

	void walkUpdate(float dt){
		walk(DARKLING_WALK_SPEED);
	}

	void attack(){
		AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
		audio->playAudioResource("data/Sounds/golem_attack2.ogg");
		audio->setRolloffFactor(0.1f);
		attachEntity(audio);
	}

	void jump(){
		setVelocity(getWorldRotate()*-vrForward*100+Vector3(0,0,100));
	}

	void killed(){
		if(isActionActive("Die")==false){
			deactivateAllActions();

			// In case we are killed in the air, remove the meteor effect
			removeMeteor();

			activateAction("Die");
		}
	}

	void dead(){
		setCollisionNone();
		mDieTime=mEngine->getTime()+2;
	}

	void handleCollision(const Collision &c){
		if(isActionActive("Roll") && isActionActive("RollToStand")==false){
			if(c.entity && c.entity->isInstanceOf("TadpoleEntity")){
				TadpoleEntity *entity=(TadpoleEntity*)c.entity;
				entity->attacked(this,1);
			}

			deactivateAllActions();
			activateAction("RollToStand");

			Vector3 dir=c.plane.normal;
			dir.z=0;

			if(length(dir)>vrEpsilon){
				normalize(dir);
			}
			else{
				dir=vrForward;
			}
			Matrix3x3 mat=makeMatrix3x3FromZ(getXYAngle(vrForward,dir));
			setLocalRotate(mat);

			setVelocity(mat*vrForward*-200);
			setGravityAmount(1);

			removeMeteor();

			AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
			audio->playAudioResource("data/Sounds/mortarhit.ogg");
			audio->setGain(2);
			audio->setRolloffFactor(0.01f);
			attachEntity(audio);
		}
	}

	void removeMeteor(){
		if(mMeteor){
			mMeteor->unregister();
			mMeteor=0;
		}

		if(mAudio.isValid()){
			mAudio->unregister();
		}
	}

	Vector3 mTargetForward;
	Vector3 mTargetPoint;
	float mDieTime;
	String mTargetString;
	MeshEntity *mMeteor;
	bool mActNormal;
	EntityPtr mAudio;
};

EntityFactory(Darkling);
EntityNamedFactory(wanderyn_monster_darkling,Darkling);

