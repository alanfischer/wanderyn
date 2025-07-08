#ifndef CREATURE_H
#define CREATURE_H

#include "TadpoleEntity.h"
#include "Action.h"

using namespace vrtoad;

class Creature:public TadpoleEntity{
public:
	setClassname(Creature,TadpoleEntity);

	Creature();
	virtual void create();
	virtual ~Creature();

	virtual void update(float dt);
	virtual void think();

	virtual void addAction(Action *action,const String &name);
	virtual void activateAction(const String &name);
	virtual void deactivateAction(const String &name);
	virtual void deactivateAllActions();
	virtual void updateActions(float dt);
	virtual bool isActionActive(const String &name);

	virtual void setTarget(TadpoleEntity *ent);
	virtual TadpoleEntity *getTarget(){return (TadpoleEntity*)mTarget.get();}
	virtual void setTargetDistance(float dist);

	virtual void attacked(TadpoleEntity *entity,float damage);
	virtual void setHealth(float h){mHealth=h;}
	virtual float getHealth(){return mHealth;}
	virtual void killed();
	virtual bool isAlive(){return mHealth>0;}

protected:
	virtual void turnToDirection(const Vector3 &direction,float maxdot,float dt);
	virtual void walk(float speed);

	EntityPtr mTarget;
	float mTargetDistance;

	typedef std::map<String,Action*> ActionMap;
	ActionMap mActions;
	float mHealth;
};

#endif

