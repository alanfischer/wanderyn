#include "TadpoleFactory.h"
#include "StoryPoint.h"

StoryPoint::StoryPoint(){
	mNumber=0;
}

void StoryPoint::loadEntity(EntityPropertySet *set){
	set->getProperty("targetname",mTargetName);
	set->getProperty("number",mNumber);
}

EntityFactory(StoryPoint);
EntityNamedFactory(wanderyn_story,StoryPoint);

