#include <vrtoad/Engine/vrtoadIncludes.h>
#include <vrtoad/Engine/Colliders/SimpleCollider/SimpleSolidPeer.h>

#include "Creature.h"

Creature::Creature(){
	mNextThink=0;
	mTargetDistance=0;
	mHealth=0;
}

void Creature::create(){
	Super::create();

	mMesh=(MeshEntity*)mEngine->makeEntityFromClassname("MeshEntity");
	attachEntity(mMesh);
}

Creature::~Creature(){
	ActionMap::iterator it;
	for(it=mActions.begin();it!=mActions.end();++it){
		delete it->second;
	}
	mActions.clear();
}

void Creature::update(float dt){
	Super::update(dt);

	updateActions(dt);
}

void Creature::think(){
}

void Creature::addAction(Action *action,const String &name){
	if(mActions.find(name)!=mActions.end()){
		vrWarning("Creature::Adding a duplicate action:%s",name.c_str());
	}
	else{
		mActions[name]=action;
	}
}

void Creature::activateAction(const String &name){
	ActionMap::iterator it;
	it=mActions.find(name);
	if(it==mActions.end()){
		vrWarning("Creature::Action:%s not found",name.c_str());
	}
	else if(it->second->isActive()==false){
		it->second->activate();
	}
}

void Creature::deactivateAction(const String &name){
	ActionMap::iterator it;
	it=mActions.find(name);
	if(it==mActions.end()){
		vrWarning("Creature::Action:%s not found",name.c_str());
	}
	else if(it->second->isActive()==true){
		it->second->deactivate();
	}
}

void Creature::deactivateAllActions(){
	ActionMap::iterator it;
	for(it=mActions.begin();it!=mActions.end();it++){
		if(it->second->isActive()){
			it->second->deactivate();
		}
	}
}

void Creature::updateActions(float dt){
	ActionMap::iterator it;
	for(it=mActions.begin();it!=mActions.end();it++){
		if(it->second->isActive()){
			it->second->update(dt);
		}
	}
}

bool Creature::isActionActive(const String &name){
	ActionMap::iterator it;
	it=mActions.find(name);
	if(it==mActions.end()){
		vrWarning("Creature::Action:%s not found",name.c_str());
		return false;
	}
	else if(it->second->isActive()==true){
		return true;
	}
	else{
		return false;
	}
}

void Creature::turnToDirection(const Vector3 &dir,float maxdot,float dt){
	// Turn toward target
	Vector3 forward=getWorldRotate()*-vrForward;
	if(dot(forward,dir)<maxdot){
		float ang=getXYAngle(-vrForward,dir);
		float current=getXYAngle(-vrForward,forward);
		float t=dt*4.0f;

		if(ang-vrPi>current){
			ang-=vrPi*2;
		}
		if(ang+vrPi<current){
			ang+=vrPi*2;
		}

		if(ang>current){
			current+=t;
			if(current>ang){
				current=ang;
			}
		}
		else{
			current-=t;
			if(current<ang){
				current=ang;
			}
		}
		setLocalRotate(makeMatrix3x3FromZ(-current));
	}
}

void Creature::walk(float speed){
	if(getOnGround()){
		SimpleSolidPeer *peer=(SimpleSolidPeer*)getPeer();
		Vector3 start=getWorldTranslate();
		start=peer->getGroundPlane().projectPoint(start);
		Vector3 end=start+getWorldRotate()*-vrForward;
		end=peer->getGroundPlane().projectPoint(end);

		Vector3 forward=(end-start)*speed;
		setVelocity(forward);
	}
}

void Creature::setTarget(TadpoleEntity *ent){
	mTarget=mEngine->getEntityPtrFromEntity(ent);
}

void Creature::setTargetDistance(float dist){
	mTargetDistance=dist;
}

void Creature::attacked(TadpoleEntity *entity,float damage){
	mHealth-=damage;
	if(mHealth<=0){
		killed();
	}
}

void Creature::killed(){
	unregister();
}

