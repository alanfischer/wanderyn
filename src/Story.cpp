#include "Story.h"
#include "TadpoleEntity.h"
#include "Player.h"
#include "Creature.h"
#include "StoryPoint.h"
#include "WanderynApp.h"

extern Matrix4x4 gWorldHeadTransformation;
extern WanderynApp *gWanderynApp;

enum{
	STORY_NONE,
	STORY_BOB_WAIT_FOR_PLAYER_1,
	STORY_BOB_TALK_TO_PLAYER_1,
	STORY_BOB_WALK_TO_POINT_1,
	STORY_BOB_TALK_TO_PLAYER_2,
	STORY_BOB_WALK_TO_POINT_2,
	STORY_BOB_WALK_TO_POINT_3,
	STORY_JEFF_WAIT_FOR_PLAYER_1,
	STORY_JEFF_TALK_TO_PLAYER_1,
	STORY_FRED_TALK_TO_PLAYER_1,
	STORY_JEFF_TALK_TO_PLAYER_2,
	STORY_FRED_TALK_TO_PLAYER_2,
	STORY_JEFF_TALK_TO_PLAYER_3,
	STORY_FRED_TALK_TO_PLAYER_3,
	STORY_JEFF_TALK_TO_PLAYER_4,
	STORY_JEFF_WAIT_FOR_WEAPON,
	STORY_JEFF_FRED_WALK_TO_POINT_1,
	STORY_JEFF_TALK_TO_PLAYER_5,
	STORY_JEFF_FRED_WALK_TO_POINT_2,
	STORY_JEFF_FRED_WALK_TO_POINT_3,
	STORY_JEFF_WALK_TO_POINT_4,
	STORY_LEVEL_2,
	STORY_GOLEM_ROAR,
	STORY_GOLEM_BATTLE,
	STORY_GOLEM_DEAD,
};

Story::Story(){
	reset();
	mState=STORY_NONE;
}

void Story::reset(){
	mState=STORY_BOB_WAIT_FOR_PLAYER_1;
	mNextThink=0;
	mTime=0;
}

void Story::stop(){
	mState=STORY_NONE;
	mNextThink=0;
	mTime=0;
}

void Story::update(float dt){
	mTime+=dt;

	mNextThink+=dt;
	if(mNextThink>0.1f){
		think();
		mNextThink-=0.1f;
	}
}

void Story::think(){
	Player *player=(Player*)findEntity("Player");
	Vector3 playerPosition=makeVector3(gWorldHeadTransformation);

	if(mState==STORY_BOB_WAIT_FOR_PLAYER_1){
		Creature *bob=(Creature*)findEntity("Bob");
		if(length(bob->getWorldTranslate()-playerPosition)<60){
			bob->setTarget(player);
			bob->setTargetDistance(1000);
			bob->activateAction("BobTalk1");
			mState=STORY_BOB_TALK_TO_PLAYER_1;
		}
	}
	else if(mState==STORY_BOB_TALK_TO_PLAYER_1){
		Creature *bob=(Creature*)findEntity("Bob");
		if(bob->isActionActive("BobTalk1")==false){
			bob->setTarget(findStoryPoint("Bob",1));
			bob->setTargetDistance(50);
			mState=STORY_BOB_WALK_TO_POINT_1;
		}
	}
	else if(mState==STORY_BOB_WALK_TO_POINT_1){
		Creature *bob=(Creature*)findEntity("Bob");
		TadpoleEntity *story=findStoryPoint("Bob",1);
		if(length(bob->getWorldTranslate()-story->getWorldTranslate())<=50){
			bob->setTarget(player);
			bob->setTargetDistance(1000);
			bob->activateAction("BobTalk2");
			mState=STORY_BOB_TALK_TO_PLAYER_2;
		}
		
	}
	else if(mState==STORY_BOB_TALK_TO_PLAYER_2){
		Creature *bob=(Creature*)findEntity("Bob");
		if(bob->isActionActive("BobTalk2")==false){
			bob->setTarget(findStoryPoint("Bob",2));
			bob->setTargetDistance(0);
			mState=STORY_BOB_WALK_TO_POINT_2;
		}
	}
	else if(mState==STORY_BOB_WALK_TO_POINT_2){
		Creature *bob=(Creature*)findEntity("Bob");
		TadpoleEntity *story=findStoryPoint("Bob",2);
		if(length(bob->getWorldTranslate()-story->getWorldTranslate())<=50){
			bob->setTarget(findStoryPoint("Bob",3));
			bob->setTargetDistance(50);
			mState=STORY_BOB_WALK_TO_POINT_3;
		}
	}
	else if(mState==STORY_BOB_WALK_TO_POINT_3){
		mState=STORY_JEFF_WAIT_FOR_PLAYER_1;
	}
	else if(mState==STORY_JEFF_WAIT_FOR_PLAYER_1){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(length(jeff->getWorldTranslate()-playerPosition)<60){
			jeff->setTarget(player);
			jeff->setTargetDistance(60);
			fred->setTarget(jeff);
			fred->setTargetDistance(60);
			
			jeff->activateAction("JeffTalk1");
			mState=STORY_JEFF_TALK_TO_PLAYER_1;
		}
	}
	else if(mState==STORY_JEFF_TALK_TO_PLAYER_1){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(jeff->isActionActive("JeffTalk1")==false){
			jeff->setTarget(fred);
			jeff->setTargetDistance(60);
			fred->setTarget(player);
			fred->setTargetDistance(60);

			fred->activateAction("FredTalk1");
			mState=STORY_FRED_TALK_TO_PLAYER_1;
		}
	}
	else if(mState==STORY_FRED_TALK_TO_PLAYER_1){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(fred->isActionActive("FredTalk1")==false){
			jeff->setTarget(player);
			jeff->setTargetDistance(60);
			fred->setTarget(jeff);
			fred->setTargetDistance(60);
			
			jeff->activateAction("JeffTalk2");
			mState=STORY_JEFF_TALK_TO_PLAYER_2;
		}
	}
	else if(mState==STORY_JEFF_TALK_TO_PLAYER_2){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(jeff->isActionActive("JeffTalk2")==false){
			jeff->setTarget(fred);
			jeff->setTargetDistance(60);
			fred->setTarget(player);
			fred->setTargetDistance(60);

			fred->activateAction("FredTalk2");
			mState=STORY_FRED_TALK_TO_PLAYER_2;
		}
	}
	else if(mState==STORY_FRED_TALK_TO_PLAYER_2){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(fred->isActionActive("FredTalk2")==false){
			jeff->setTarget(player);
			jeff->setTargetDistance(60);
			fred->setTarget(jeff);
			fred->setTargetDistance(60);
			
			jeff->activateAction("JeffTalk3");
			mState=STORY_JEFF_TALK_TO_PLAYER_3;
		}
	}
	else if(mState==STORY_JEFF_TALK_TO_PLAYER_3){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(jeff->isActionActive("JeffTalk3")==false){
			jeff->setTarget(fred);
			jeff->setTargetDistance(60);
			fred->setTarget(player);
			fred->setTargetDistance(60);

			fred->activateAction("FredTalk3");
			mState=STORY_FRED_TALK_TO_PLAYER_3;
		}
	}
	else if(mState==STORY_FRED_TALK_TO_PLAYER_3){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(fred->isActionActive("FredTalk3")==false){
			jeff->setTarget(player);
			jeff->setTargetDistance(60);
			fred->setTarget(jeff);
			fred->setTargetDistance(60);
			
			jeff->activateAction("JeffTalk4");
			mState=STORY_JEFF_TALK_TO_PLAYER_4;
		}
	}
	else if(mState==STORY_JEFF_TALK_TO_PLAYER_4){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(jeff->isActionActive("JeffTalk4")==false){
			jeff->setTarget(findStoryPoint("Jeff",1));
			jeff->setTargetDistance(20);
			jeff->setSolid(false);
			fred->setTarget(findStoryPoint("Fred",1));
			fred->setTargetDistance(20);
			fred->setSolid(false);
			mState=STORY_JEFF_FRED_WALK_TO_POINT_1;
		}
	}
	else if(mState==STORY_JEFF_FRED_WALK_TO_POINT_1){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		TadpoleEntity *jeffStory=findStoryPoint("Jeff",1);
		TadpoleEntity *fredStory=findStoryPoint("Fred",1);
		if(	length(jeffStory->getWorldTranslate()-jeff->getWorldTranslate())<40 &&
			length(fredStory->getWorldTranslate()-fred->getWorldTranslate())<40){

			jeff->setTarget(player);
			jeff->setTargetDistance(1000);
			jeff->activateAction("JeffTalk5");
			jeff->setSolid(true);
			fred->setTarget(player);
			fred->setTargetDistance(1000);
			fred->setSolid(true);

			mState=STORY_JEFF_TALK_TO_PLAYER_5;
		}
	}
	else if(mState==STORY_JEFF_TALK_TO_PLAYER_5){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(jeff->isActionActive("JeffTalk5")==false){
			mState=STORY_JEFF_WAIT_FOR_WEAPON;
			jeff->setHealth(2);
		}
	}
	else if(mState==STORY_JEFF_WAIT_FOR_WEAPON){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		if(		player->getItem() && player->getItem()->isInstanceOf("Sword") &&
				length(jeff->getWorldTranslate()-playerPosition)<70){
			
			jeff->setTarget(findStoryPoint("Jeff",2));
			jeff->setTargetDistance(20);
			fred->setTarget(findStoryPoint("Fred",2));
			fred->setTargetDistance(20);
			mState=STORY_JEFF_FRED_WALK_TO_POINT_2;
		}
	}
	else if(mState==STORY_JEFF_FRED_WALK_TO_POINT_2){
		Creature *jeff=(Creature*)findEntity("Jeff");
		Creature *fred=(Creature*)findEntity("Fred");
		TadpoleEntity *jeffStory=findStoryPoint("Jeff",2);
		TadpoleEntity *fredStory=findStoryPoint("Fred",2);
		if(	length(jeffStory->getWorldTranslate()-jeff->getWorldTranslate())<50 &&
			length(fredStory->getWorldTranslate()-fred->getWorldTranslate())<50){

			jeff->setTarget(findStoryPoint("Jeff",3));
			jeff->setTargetDistance(20);
			fred->setTarget(findStoryPoint("Fred",3));
			fred->setTargetDistance(20);
			mState=STORY_JEFF_FRED_WALK_TO_POINT_3;
		}
	}
	else if(mState==STORY_JEFF_FRED_WALK_TO_POINT_3){
		Creature *jeff=(Creature*)findEntity("Jeff");
		if(jeff->getTarget()==player){
			jeff->setTarget(findStoryPoint("Jeff",4));
			mState=STORY_JEFF_WALK_TO_POINT_4;
		}
	}
	else if(mState==STORY_JEFF_WALK_TO_POINT_4){
		TadpoleEntity *story=findStoryPoint("LoadLevel2",0);
		if(length(story->getWorldTranslate()-playerPosition)<60){
			gWanderynApp->loadLevel2();
			// Initially turn off the portal sprite
			TadpoleEntity *sprite=findEntity("PortalSprite");
			if(sprite){
				sprite->use(sprite);
			}
			mState=STORY_LEVEL_2;
		}
	}
	else if(mState==STORY_LEVEL_2){
		Creature *golem=(Creature*)findEntity("Golem");
		if(golem->isActionActive("Roar")==true){
			gWanderynApp->playBackground("");
			mState=STORY_GOLEM_ROAR;
		}
	}
	else if(mState==STORY_GOLEM_ROAR){
		Creature *golem=(Creature*)findEntity("Golem");
		if(golem->isActionActive("Roar")==false){
			gWanderynApp->playBackground("data/Music/taximCooperationDemoSoftMono.ogg");
			mState=STORY_GOLEM_BATTLE;
		}
	}
	else if(mState==STORY_GOLEM_BATTLE){
		Creature *golem=(Creature*)findEntity("Golem");
		if(golem->isActionActive("Die")==true){
			gWanderynApp->playBackground("data/Music/fallenSoftMono.ogg");
			// Turn portal sprite back on
			TadpoleEntity *sprite=findEntity("PortalSprite");
			if(sprite){
				sprite->use(sprite);
			}
			mState=STORY_GOLEM_DEAD;
		}
	}
	else if(mState==STORY_GOLEM_DEAD){
		TadpoleEntity *sprite=findEntity("PortalSprite");
		if(sprite){
			if(lengthSquared(sprite->getWorldTranslate()-playerPosition)<50){
				gWanderynApp->fadeToCredits();
			}
		}
	}
}

void Story::registerEntity(TadpoleEntity *entity){
	mEntityList.push_back(entity);
}

void Story::unregisterEntity(TadpoleEntity *entity){
	std::vector<TadpoleEntity*>::iterator it=std::find(mEntityList.begin(),mEntityList.end(),entity);
	if(it!=mEntityList.end()){
		mEntityList.erase(it);
	}
}

TadpoleEntity *Story::findEntity(const String &name){
	int i;
	for(i=0;i<mEntityList.size();i++){
		if(mEntityList[i]->getName()==name){
			return mEntityList[i];
		}
	}

	return 0;
}

TadpoleEntity *Story::findStoryPoint(const String &targetname,int number){
	int i;
	for(i=0;i<mEntityList.size();i++){
		if(mEntityList[i]->isInstanceOf("StoryPoint")){
			StoryPoint *point=(StoryPoint*)mEntityList[i];
			if(point->getTargetName()==targetname && point->getNumber()==number){
				return point;
			}
		}
	}

	return 0;
}

