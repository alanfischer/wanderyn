#ifndef STORY_H
#define STORY_H

#include "TadpoleFactory.h"

class TadpoleEntity;

class Story{
public:
	ObjectFactory_Singleton(Story);

	Story();

	void registerEntity(TadpoleEntity *entity);
	void unregisterEntity(TadpoleEntity *entity);

	TadpoleEntity *findEntity(const String &name);
	TadpoleEntity *findStoryPoint(const String &targetname,int number);

	void update(float dt);
	void think();

	void stop();
	void reset();

protected:
	std::vector<TadpoleEntity*> mEntityList;

	float mNextThink;
	int mState;
	float mTime;
};

#endif

