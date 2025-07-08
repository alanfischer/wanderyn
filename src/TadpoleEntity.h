#ifndef TADPOLEENTITY_H
#define TADPOLEENTITY_H

#include <vrtoad/Engine/vrtoadIncludes.h>
#include <vrtoad/Engine/Entities/SolidEntity.h>

#include "Story.h"

using namespace vrtoad;

class TadpoleEntity:public SolidEntity{
public:
	setClassname(TadpoleEntity,SolidEntity);

	virtual void create(){
		Super::create();

		mNextThink=0;
		mMesh=0;

		setStairStep(8);

		Story::getInstance()->registerEntity(this);
	}

	virtual ~TadpoleEntity(){
		Story::getInstance()->unregisterEntity(this);
	}

	virtual const String &getName() const{
		return mName;
	}

	virtual void setName(const String &name){
		mName=name;
	}

	virtual void loadEntity(EntityPropertySet *set){
		Super::loadEntity(set);
		set->getProperty("targetname",mName);
	}

	virtual void update(float dt){
		Super::update(dt);

		mNextThink+=dt;
		if(mNextThink>0.1f){
			mNextThink-=0.1f;
			think();
		}
	}

	virtual void use(TadpoleEntity *user){}

	virtual void think(){}

	virtual void attacked(TadpoleEntity *entity,float damage){}
	virtual bool isAlive(){return true;}

	MeshEntity *getMesh(){return mMesh;}
	
protected:
	MeshEntity *mMesh;
	String mName;
	float mNextThink;
};

#endif

