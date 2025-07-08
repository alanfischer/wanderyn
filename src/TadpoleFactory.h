#ifndef TADPOLEFACTORY_H
#define TADPOLEFACTORY_H

#include <vrtoad/Utilities/ObjectFactory.h>
#include <vrtoad/Engine/vrtoadIncludes.h>

namespace tadpole{

//Factory & functions
class TadpoleFactory:public vrtoad::ObjectFactory<vrtoad::Entity>,public vrtoad::EntityFactoryI{
public:
	virtual void destroy(){
		// Dont delete this, since we're a singleton
		//delete this;
	}

	virtual vrtoad::Entity *makeEntityFromClassname(const String &name){
		return makeObject(name.c_str());
	}

	//This brings in the getInstance
	ObjectFactory_Singleton(TadpoleFactory);
};

#define EntityFactory(x) ObjectFactory_Factory(x,vrtoad::Entity,tadpole::TadpoleFactory)
#define EntityNamedFactory(x,y) ObjectFactory_NamedFactory(x,y,vrtoad::Entity,tadpole::TadpoleFactory)
#define EntityCustomFactory(x,y) ObjectFactory_CustomFactory(x,y,vrtoad::Entity,tadpole::TadpoleFactory)

}

#endif

