#include "Creature.h"
#include "AnimationAction.h"
#include "TadpoleFactory.h"

enum{
	FROG_IDLE=1,
	FROG_HOP,
};

class Frog:public Creature{
public:
	setClassname(Frog,Creature);

	void create(){
		Super::create();

		setPhysicsType(PHYSICS_SLIDE);
		setGravityAmount(1);
		setFriction(0.5f);
		setStairStep(0);
		setSolid(false);

		mMesh->loadMesh("data/Models/Frog/frog.msh");
		mMesh->getSkeletalSystem()->addController("Main");
		mMesh->setMaterialSkin(randomInt(0,mMesh->getNumMaterialSkins()));

		setCollisionAABox(mMesh->getTightBox());

		//mEngine->getAudioResourceManager()->precacheResource("sounds/ribbet2.ogg");
		//mEngine->getAudioResourceManager()->precacheResource("sounds/ribbet3.ogg");

		// Set up Actions
		AnimationAction *action=0;
		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","frogHop",false);
		action->setDeactivateFunctor(new MemberFunctor<Frog>(this,&Frog::hopDone));
		addAction(action,"Hop");

		action=new AnimationAction(mMesh->getSkeletalSystemPtr());
		action->addAnimation("Main","frogIdle",true);
		action->setUpdateFunctor(new MemberUpdateFunctor<Frog>(this,&Frog::idleUpdate));
		addAction(action,"Idle");

		activateAction("Hop");
	}

	void think(){
		Creature::think();

		if(randomFloat(0,1)<.05){
/*			AudioEntity *audio=(AudioEntity*)theEngine->makeEntityFromClassname("AudioEntity");
			if(randomInt(0,2)==0){
				audio->loadAudio("sounds/ribbet2.ogg",AudioEntity::GLOBAL_NO,AudioEntity::LOOP_NO,.2,1);
			}
			else{
				audio->loadAudio("sounds/ribbet3.ogg",AudioEntity::GLOBAL_NO,AudioEntity::LOOP_NO,.2,1);
			}
			attachClientEntityToWorld(audio);
			audio->setLocalTranslate(getWorldTranslate());
*/		}
	}

	void idleUpdate(float dt){
		if(randomInt(0,10)==1){
			setLocalRotate(makeMatrix3x3FromZ(randomFloat(0,2*vrPi)));
			Vector3 forward=getLocalRotate()*-vrForward;
			setVelocity(forward*50+Vector3(0,0,1)*50);

			deactivateAllActions();
			activateAction("Hop");
		}
	}

	void hopDone(){
		activateAction("Idle");
	}

	void handleCollision(Collision c){
		if(isActionActive("Hop")){
			deactivateAllActions();
			activateAction("Idle");
		}
	}
};

EntityFactory(Frog);

