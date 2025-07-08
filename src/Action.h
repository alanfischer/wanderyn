#ifndef ACTION_H
#define ACTION_H

#include <vrtoad/Utilities/Functors.h>

class Action{
public:
	Action(){
		mActive=false;
		mActivateFunctor=0;
		mDeactivateFunctor=0;
		mUpdateFunctor=0;
	}

	virtual ~Action(){
		delete mActivateFunctor;
		delete mDeactivateFunctor;
		delete mUpdateFunctor;
	}

	virtual void destroy(){
		delete this;
	}

	virtual void activate(){
		mActive=true;
		if(mActivateFunctor){
			mActivateFunctor->call();
		}
	}
	virtual bool isActive(){return mActive;}
	virtual void deactivate(){
		mActive=false;
		if(mDeactivateFunctor){
			mDeactivateFunctor->call();
		}
	}

	virtual void setActivateFunctor(Functor *f){mActivateFunctor=f;}
	virtual void setDeactivateFunctor(Functor *f){mDeactivateFunctor=f;}
	virtual void setUpdateFunctor(UpdateFunctor *f){mUpdateFunctor=f;}

	virtual void update(float dt){
		if(mUpdateFunctor){
			mUpdateFunctor->call(dt);
		}
	}

protected:
	bool mActive;
	Functor *mActivateFunctor;
	Functor *mDeactivateFunctor;
	UpdateFunctor *mUpdateFunctor;
};

#endif

