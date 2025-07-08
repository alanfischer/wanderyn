#ifndef PLAYER_H
#define PLAYER_H

#include "Creature.h"
#include "Item.h"

using namespace vrtoad;

class Player:public Creature{
public:
	setClassname(Player,Creature);

	virtual void create();

	virtual void update(float dt);

	virtual void useItem();
	virtual void pickupItem(Item *item);
	virtual void dropItem(Item *item);
	virtual Item *getItem(){return mItem;}

protected:
	Item *mItem;
};

#endif

