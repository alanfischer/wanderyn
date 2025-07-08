#ifndef STORYPOINT_H
#define STORYPOINT_H

#include "TadpoleEntity.h"

class StoryPoint:public TadpoleEntity{
public:
	setClassname(StoryPoint,TadpoleEntity);

	StoryPoint();

	virtual void loadEntity(EntityPropertySet *set);

	const String &getTargetName(){
		return mTargetName;
	}

	int getNumber(){
		return mNumber;
	}

protected:
	String mTargetName;
	int mNumber;
};

#endif

