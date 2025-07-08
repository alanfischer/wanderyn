#include "Player.h"
#include "TadpoleFactory.h"
#include <vrtoad/Engine/Entities/AudioEntity.h>

extern Matrix4x4 gWorldWandTransformation;

void Player::create(){
	Super::create();

	setStairStep(6);

	mItem=0;
	mHealth=10000;
}

void Player::update(float dt){
	Super::update(dt);

	if(mItem){
		mItem->setLocalTranslate(makeVector3(gWorldWandTransformation)-getWorldTranslate());
		mItem->setLocalRotate(makeMatrix3x3(gWorldWandTransformation) * makeMatrix3x3FromY(toRad(180)));
		mItem->NodeEntity::update(0);
	}
}

void Player::useItem(){
	if(mItem){
		mItem->use();
	}
}

void Player::pickupItem(Item *item){
	if(mItem){
		mItem->unregister();
	}

	mItem=item;
	mItem->setLocalRotate(Matrix3x3());
	mItem->setLocalTranslate(Vector3());
	mItem->equipped(this);
	attachEntity(mItem);

	AudioEntity *audio=(AudioEntity*)mEngine->makeEntityFromClassname("AudioEntity");
	audio->playAudioResource("data/Sounds/gunpickup2.ogg");
	audio->setRolloffFactor(0.1f);
	attachEntity(audio);
}

void Player::dropItem(Item *item){
	mEngine->getSceneGraph()->attachEntity(item);
	item->dropped();
	item->setVelocity(getWorldRotate()*vrForward*-50+Vector3(0,0,50));

	if(item==mItem){
		mItem=0;
	}
}

EntityFactory(Player);

