#ifndef ITEM_H
#define ITEM_H

#include "TadpoleEntity.h"

class Creature;

class Item:public TadpoleEntity{
public:
	setClassname(Item,TadpoleEntity);

	virtual void use()=0;
	virtual void dropped()=0;
	virtual void equipped(Creature *c)=0;
};

#endif

